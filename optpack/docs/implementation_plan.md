# implementation_plan.md — hiện thực hóa `packopt.md` vào `optpack/src/esaco/packing/packing.cpp`

Ngày: 2026-11-22 (**đã triển khai + verify; xem §10**). Bản thiết kế sau review lần 4. Nguồn: `packopt.md`. Đối tượng: `../src/esaco/packing/packing.cpp` (bản 483 dòng, đã qua `packimple.md`). Tham chiếu: `packimple.md`, `touropt.md`, `../verification/verification_summary.md`, `../verification/correctness_report.md`.

> **Đã đối chiếu trực tiếp `packing.cpp`** theo yêu cầu review: xác nhận (a) `prefix_time[s]` là thời gian **đến** station `s`, `prefix_weight[s]` là trọng lượng lũy tích **qua** station `s`, được ghi lại ở vòng `temp_prefix_*` (:384-412); (b) insert/rollback dịch `active_indices` **và** `active_gap` (:334-352, :421-438); (c) `is_new_station` làm đổi geometry; (d) khởi tạo `active_indices[0] = tourLen-1` (dest), dest luôn cuối vì công thức insert (:320) dừng trước phần tử có tour-index lớn hơn, `prefix_time[0] = head_gap/vmax`, `suffixActive[num_active-1] = 0` là đúng. Hai lỗi review đều là **lỗi trong bản plan cũ**, không phải lỗi có sẵn trong code. Review lần 2 đã kiểm tra lại trực tiếp: `head_gap` được lưu phục hồi ở đầu attempt (:290) và khi insert/rollback (:330, :346, :429); `temp_prefix_time/temp_prefix_weight` chỉ được ghi trong sweep (:393-394) và copy sang `prefix_*` khi accept (:409-412), rollback bỏ qua → đúng. Kết thúc attempt (:442-464) snapshot best **trước** rồi mới reset `weight_accumulated` (:457-463) — nên `finalizePackingAttempt()` (§3.3(g2)) phải đặt **giữa hai đoạn này**. Bổ sung: item tại destination là hợp lệ (`u = num_active-1`, `D=0`) ⇒ bỏ assertion `u < num_active-1` ở bản trước. Review 3 kiểm tra thêm: `D=0` **không** được accept vô điều kiện; hơn nữa baseline hiện tại cho item dest **vượt qua vòng lặp time-check** (`start_s = num_active` ⇒ `violate=false`, :384-398) nên một "sửa" bằng cách thêm kiểm tra feasibility sẽ **đổi hành vi** so với baseline. Vì A1 phải bit-exact ⇒ **bỏ hẳn shortcut `D=0`**, giữ nguyên exact path cho mọi existing station (xem §2, §3.3(f+g)). Review 4 chốt thêm: `D=0` phải bỏ **cả bound-reject** (vì `LB=0` nhưng `T_exact > maxTime+epsBound` vẫn loại item mà baseline accept), `commitExactTime()` gọi **sau** copy `prefix_*`, và tách test REGRESSION khỏi FEASIBILITY.

## 0. Ánh xạ lý thuyết → hiện trạng code

| `packopt.md` | Hiện trạng | Việc cần làm |
|---|---|---|
| §2.2 suffix-only sweep | **ĐÃ CÓ**: `start_s` (:366-396) | Giữ nguyên |
| §4 segment state | **ĐÃ CÓ**: `active_indices`, `active_gap`, `prefix_time`, `prefix_weight` | Chuẩn hóa/cách ly chính xác state (Phase 1), chưa vội đổi thuật toán |
| §5 log-score | **ĐÃ CÓ** (:124-140, :263-278) | Top-`L` chỉ ở Giai đoạn B |
| §3 Fenwick/`std::map` | **KHÔNG CẦN**: `q_r = prefix_weight[u]`, `u = station_active_pos[node]` O(1) | Giữ quyết định này |
| §3 LB/UB + interval | **CHƯA CÓ** | Trọng tâm: làm A1 trước, A2 sau khi có materialization |

**Đòn bẩy:** pack ~18% search, tour ~81% (`touropt.md`). Mục tiêu là giảm feasibility evaluation, không thay thế tối ưu tour.

---

## 1. Quyết định thiết kế đã sửa theo review

**1.1 Ánh xạ trọng lượng.** `nu = lambda = (maxSpeed-minSpeed)/capacity`. Với active station `i`:
- cạnh **vào** `A[i]` là `head_gap` (i=0) hoặc `active_gap[i-1]`, được tiêu thụ ở sweep khi `s=i` (`packing.cpp:387-389`);
- cạnh **ra** `A[i]` là `active_gap[i]`, có tải trọng `q_i = prefix_weight[i]`;
- `q_total = total_weight`; `speed = maxSpeed - nu*q`; capacity hard ⇒ mẫu dương.

**1.2 `suffixActive` — SỬA LỖI 1.**
`suffixActive[s] = Σ_{i=s}^{num_active-2} active_gap[i]`, tức **độ dài các cạnh đi ra sau station `s`**. Nó **chỉ phụ thuộc geometry** (`active_gap`), không phụ thuộc trọng lượng ⇒ thêm item vào station cũ **không đổi** `suffixActive`.

- **Không dùng cập nhật "từ vị trí chèn tới cuối" như bản cũ.** Đổi `active_gap[i]` làm đổi `suffixActive[j]` cho **mọi `j ≤ i`** (phía trước), không phải phía sau. Ví dụ review (đã sửa theo review 2): `d=[10,20] ⇒ D=[30,20,0]`; chèn station mới tách cạnh 20 thành `[8,15]` ⇒ `d'=[10,8,15]`, số station tăng 1 ⇒ `D'=[33,23,15,0]` — `D_0` đổi dù nằm trước cạnh bị sửa.
- Cách đúng: **rebuild ngược từ cuối về đầu** sau khi một insertion được **chấp nhận**:
  ```cpp
  suffixActive[num_active - 1] = 0;
  for (int i = num_active - 2; i >= 0; --i)
      suffixActive[i] = active_gap[i] + suffixActive[i + 1];   // O(s)
  ```
- Chỉ rebuild khi **station mới được accept** (geometry đổi). Insert rồi rollback → geometry trở lại y hệt ⇒ không đụng `suffixActive`. Bound được hỏi ở đầu vòng lặp item, tức **trước** khi insertion của item đó xảy ra ⇒ không bao giờ đọc suffix của trạng thái thử. Điều này đòi rollback phải khôi phục **toàn bộ** `active_gap`, `active_indices`, `station_active_pos`, `head_gap` (đã đúng trong code :421-438).
- **Tối ưu lazy (review 2):** tổng chi phí eager là `Σ_{insert} O(s)` → `O(N_insert²)` nếu 10.000 station được thêm lần lượt. Vì `suffixActive` chỉ được đọc khi tính bound, có thể thay bằng cờ `geometryDirty`: insert accept → `geometryDirty = true` (O(1)); **trước lần tính bound đầu tiên** mà `geometryDirty` → rebuild + xóa cờ; existing-station accept không đánh dấu. Invariant `suffixActive` chỉ phải đúng khi `geometryDirty == false` (§4.6). Cờ `--lazy-suffix 0|1`, mặc định `0` (eager) lúc đầu để dễ assert; benchmark ở Giai đoạn 2b rồi mới đổi mặc định.
- **Sửa lập luận §1.2 bản cũ:** không phải "full-tour suffix luôn lớn hơn active suffix". Với `lround(sqrt)` bỏ city trung gian có thể **tăng** quãng đường (`A=(0,0), B=(-4,-2), C=(-5,-3)`: `d(A,B)=4, d(B,C)=1, d(A,C)=6 > 5`). **Không có quan hệ thứ tự bảo đảm**, nên bounds phải dùng chính geometry active hiện tại. Kết luận "không thay bằng full-tour suffix" vẫn đúng nhưng lý do là *không có quan hệ*, không phải *luôn lớn hơn*.

**1.3 Bound chỉ cho station đã active.** Với station mới, insert đổi `active_gap`, `ΔT` có thể âm (verification đã có ca `maxTime=8`) ⇒ công thức `packopt.md` §3 không còn là cận. `is_new_station` luôn exact; đếm `skipped_new_station`.

**1.4 A1 trước, A2 sau — SỬA LỖI 2.**
- **A1 (`--bounds 1 --interval 0`)**: `T` luôn exact, bound chỉ để reject, **không có state bất đồng bộ**. Làm trước.
- **A2 (`--bounds 1 --interval 1`)**: bound-accept ghi `weight_accumulated[node] += w` (state chuẩn) nhưng **không tính được `prefix_time/prefix_weight` mới** — nhận item tại `u` đổi trọng lượng lũy tích tại **mọi station sau `u`** (`[0,2,2,3] + w=4 tại u=1 ⇒ [0,6,6,7]`, bản cũ chỉ ghi `[0,6,2,3]`). Bắt buộc cơ chế **dirty + lazy materialization** (§3.3(g)) trước bất kỳ exact sweep nào. Chưa làm A2 theo bản plan cũ.

**1.5 Tolerance bảo thủ — SỬA.** `T_upper + UB <= maxTime - epsBound` (yêu cầu cận trên thấp hơn limit một biên an toàn), `T_lower + LB > maxTime + epsBound` (yêu cầu bằng chứng rõ ràng mới reject). Dùng **cùng một** `epsBound` cho cả 3 chỗ, định nghĩa 1 lần/gọi pack: `epsBound = 1e-7 * max(1.0, maxTime)`; bỏ hằng tuyệt đối `1e-7` rời rạc ở §2 bản cũ. Lưu ý thêm: `LB/UB` là cận toán học nhưng bị sai số làm tròn khi tính — nếu cần bảo đảm nghiêm ngặt phải chứng minh sai số của chính cận, không chỉ dựa vào epsilon cố định.

**1.6 Overflow.** `suffixActive` kiểu `int64_t` (tổng `active_gap` trên large-scale vượt `int32_t`); capacity check dùng `if (w > capacity - total_weight) continue;` để tránh cộng tràn trước khi so.

**1.7 Mặc định.** Cờ mới mặc định `0`; giữ nguyên 3 lần `ran01` mỗi attempt (:237-239) và mọi flag cũ.

---

## 2. Công thức (miền hợp lệ đã chốt)

Với `u = station_active_pos[node]` (chỉ `!is_new_station`), `D = suffixActive[u]`, `q_r = prefix_weight[u]`, `Q = total_weight`, `w = items[j].weight`, `L = nu*w`:

```
f_bound(q) = L / ((maxSpeed - nu*q) * (maxSpeed - nu*(q + w)))
LB = f_bound(q_r) * D        (q_r ≤ q_i ⇒ LB ≤ ΔT)
UB = f_bound(Q)  * D         (Q  ≥ q_i ⇒ UB ≥ ΔT)
```

Assert: `!is_new_station`, `w <= capacity - total_weight`, `maxSpeed - nu*(Q+w) >= minSpeed > 0`, `D >= 0`, **`u <= num_active-1`** (không dùng `<`).

**Trường hợp destination / `D=0` (sửa theo review 3 — BỎ SHORTCUT):** code xếp dest vào `active_indices[0]` lúc khởi tạo và nó luôn là station cuối sau các insert (:286, :320). Item ở city dest là `is_new_station = false` (:313-315) ⇒ được phép xét, với `u = num_active-1`, `suffixActive[u] = 0`, `ΔT = 0` chính xác. Công thức cho `LB = UB = 0` **đúng về mặt toán học**, nhưng `ΔT=0` **không đồng nghĩa accept**: điều kiện greedy vẫn là `T_current + ΔT ≤ T_max`, tức `T_current ≤ T_max`. Hơn nữa baseline hiện tại của dest item **không chạy vòng time-check** (`start_s = num_active` ⇒ loop :384-396 không thực hiện ⇒ `violate = false`) nên nó accept ngay cả khi `T_current > T_max` (có thể xảy ra ở instance thoái hóa `d(0,dest)/vmax > maxTime`). Thêm kiểm tra feasibility ở đây sẽ **làm lệch greedy baseline**. Kết luận: **không tối ưu riêng `D=0`**; mọi existing-station item (kể cả dest và station giữa có mọi `active_gap=0` phía sau) đi nguyên exact path cũ. Chỉ giữ `u <= num_active-1` thay vì `<` để không assert hỏng. Review 4 bổ sung: không chỉ bỏ bound-**accept**, mà phải **bỏ toàn bộ bound logic** khi `D=0` (kể cả bound-**reject**) — nếu `T_exact > maxTime + epsBound` thì `T_exact + LB = T_exact + 0 > maxTime + epsBound` ⇒ A1 vẫn reject, trong khi baseline accept ⇒ lệch greedy. Quy tắc: `D == 0 ⇒` bỏ qua LB/UB, đi thẳng exact path.

```
ΔT_existing(u,w) = Σ_{i=u}^{num_active-2} active_gap[i]
                     * L / ((maxSpeed - nu*prefix_weight[i])
                            * (maxSpeed - nu*(prefix_weight[i] + w)))
```
(closed-form đối chiếu, chưa thay sweep).

So sánh: A1 `T + LB > maxTime + epsBound ⇒ reject`; A2 `T_upper + UB <= maxTime - epsBound ⇒ accept`, `T_lower + LB > maxTime + epsBound ⇒ reject`.

> Với A2, `prefix_weight[u']` có thể **stale (thấp hơn thực tế)** sau bound-accept ở station trước đó. Vì `f(q;w)` không giảm theo `q` (`q_stale ≤ q_actual ⇒ f(q_stale) ≤ f(q_actual)`) nên `LB_stale ≤ ΔT_actual` — vẫn là cận dưới hợp lệ, chỉ yếu hơn. `UB` dùng `Q = total_weight` (được cập nhật ngay khi accept) ⇒ vẫn đúng. Nên **không cần rebuild trước mỗi lần tính LB/UB**; chỉ bắt buộc materialize trước các thao tác cần **exact state** (exact sweep, insert/rollback đọc `prefix_*`) và trước khi kết thúc attempt nếu có consumer đọc thời gian exact. Đây là phân tích toán học của review 2, xác nhận A2 đúng hướng.

---

## 3. Thay đổi chi tiết

### 3.1 `problem/thopproblem.cpp` (`Parameter`, :4-35)
```cpp
int bounds = 0;      // 0=tắt; 1=LB/UB cho existing stations
int interval = 0;    // 0=reject-only (A1); 1=accept-by-bound (A2, sau materialization)
int lazySuffix = 0;  // 0=eager rebuild sau accepted insertion; 1=rebuild khi cần bound
```

### 3.2 `main.cpp`
```cpp
else if (a == "--bounds")      p.bounds = stoi(v);
else if (a == "--interval")    p.interval = stoi(v);
else if (a == "--lazy-suffix") p.lazySuffix = stoi(v);
```
Ghi vào log report cạnh `--logscore/--sparse/...`.

### 3.3 `packing/packing.cpp`

**(a) `PackParameter`** thêm `bounds`, `interval`, `lazySuffix`; copy từ `params` cạnh dòng `packParams.csr = params.csr` trong `main.cpp`.

**(b) State mới:**
```cpp
static int64_t suffixActive[MAX_CITIES];
static double epsBound, T_lower, T_upper, T_exact;
static bool prefixDirty = false, geometryDirty = false;
static int earliestDirty = MAX_CITIES;
static int64_t cntBoundAccept=0, cntBoundReject=0, cntExactEval=0,
               cntSkippedNew=0, cntSuffixRebuild=0;
inline double marginalLB(double q_r, double D, double w);
inline double marginalUB(double Q,    double D, double w);
```

**(c) Phase 1 — chuẩn hóa exact state (làm đầu, chưa bật bound).** Xác nhận bằng independent evaluator các bất biến:

```
T_exact       = thời gian active route hiện tại
prefix_time[s] = thời gian ĐẾN station s   (prefix_time[0] = head_gap/vmax)
prefix_weight[s] = trọng lượng lũy tích QUA station s
active_gap[s]  = d(A[s], A[s+1]),  s = 0..num_active-2
suffixActive[s] = Σ active_gap[s..num_active-2],  suffixActive[num_active-1] = 0
```
Terminal đúng vì dest (`tourLen-1`) có tour-index lớn nhất nên luôn là `A[num_active-1]`, không có cạnh ra; cạnh vào `A[0]` là `head_gap` nằm trong `prefix_time[0]`. `T_exact = prefix_time[num_active-1]`.

**(d) Duy trì `suffixActive` (eager + lazy):**
```cpp
void rebuildSuffixActive(int num_active) {
    suffixActive[num_active - 1] = 0;
    for (int i = num_active - 2; i >= 0; --i)
        suffixActive[i] = active_gap[i] + suffixActive[i + 1]; // O(s), ngược
    ++cntSuffixRebuild;
    geometryDirty = false;
}
```
- Đầu attempt (:285-295): `num_active=1`, `suffixActive[0]=0`, `geometryDirty=false`.
- Eager (`lazySuffix=0`): ngay sau khi accept station mới → `rebuildSuffixActive(num_active)`.
- Lazy (`lazySuffix=1`): sau accept station mới → `geometryDirty=true` (O(1)); **trước khi tính LB/UB** (nhánh existing-station) → `if (geometryDirty) rebuildSuffixActive(num_active);`.
- Rollback insertion / existing-station accept: không đụng suffix. Assert `suffixActive[s] == Σ active_gap[s..]` chỉ khi `!geometryDirty` (§4.6).

**(e) Time state sau mọi exact accept — `commitExactTime()` (bổ sung review 3):**
```cpp
void commitExactTime(double newTime) {   // gọi SAU khi canonical state + prefix_* đã đúng
    T_exact = newTime;
    T_lower = newTime;
    T_upper = newTime;
    prefixDirty = false;
    earliestDirty = MAX_CITIES;
}
```
Thay vì chỉ `T_exact = t_time;` (:404), gọi `commitExactTime(t_time)` ở **mọi** nhánh accept exact: existing-station, **và new-station** (geometry đổi có thể làm thời gian giảm, ví dụ `[10,10] → 7`). Nếu quên, interval `[10,10]` cũ tiếp tục dùng cho bound-reject ⇒ loại nhầm item.

**Thứ tự gọi bắt buộc (review 4)** — `commitExactTime()` đặt `prefixDirty = false` nên chỉ được gọi sau khi mọi derived state đã đúng:
```cpp
// 1. canonical packing state: weight_accumulated[node] += w,
//    total_weight/total_profit, tmp_packing, picked_items  (:399-402)
// 2. copy temp_prefix_time/temp_prefix_weight -> prefix_time/prefix_weight (:409-412)
// 3. cập nhật mapping active-station nếu cần (:337-352 / :406-408)
// 4. CUỐI CÙNG:
commitExactTime(t_time);
```
Nếu gọi ở vị trí cũ `:404` (trước bước 2), invariant `!prefixDirty ⇒ prefix_*` đúng sẽ **sai** trong khoảng ngắn đó. Dời lời gọi xuống sau vòng copy `:409-412` trong cùng nhánh `if (!violate)`. Với A1 interval không dùng nhưng việc reset vô hại. `epsBound = 1e-7 * max(1.0, maxTime)` tính 1 lần/gọi pack. Invariant kèm theo: khi `!prefixDirty` thì `T_lower == T_exact == T_upper` (sai số FP nhỏ). Tên `T_exact` chỉ đúng khi `!prefixDirty`; khi `prefixDirty == true` nó là giá trị cũ — mọi consumer phải đi qua `finalizePackingAttempt()` trước khi đọc.

**(f)+(g) MỘT nhánh A1/A2 duy nhất** (đặt sau capacity check :303 và sau khi có `node/is_new_station` :310-315). Không tách thành hai đoạn rời rạc như bản cũ — tránh trường hợp cả hai cùng xử lý một item:
```cpp
if (packParams.bounds && !is_new_station) {
    if (geometryDirty) rebuildSuffixActive(num_active);        // lazy

    int u = station_active_pos[node];
    assert(u >= 0 && u < num_active
           && tour[active_indices[u]] == node);                // mapping invariant
    double D = static_cast<double>(suffixActive[u]);
    assert(D >= 0 && w <= capacity - total_weight);
    if (!packParams.interval) assert(!prefixDirty);            // A1 không set dirty

    // Review 4: D == 0 ⇒ BỎ TOÀN BỘ bound logic (accept LẪN reject).
    // LB = 0 nhưng T_exact > maxTime + epsBound vẫn gây bound-reject,
    // trong khi baseline accept item dest (loop time-check không chạy).
    if (D > 0.0) {
        double q_r = prefix_weight[u];           // A1 sạch; A2 có thể stale (§2)
        double LB  = marginalLB(q_r, D, (double)w);

        if (!packParams.interval) {
            // ---------- A1: reject-only, T_exact luôn đúng ----------
            if (T_exact + LB > maxTime + epsBound) {
                ++cntBoundReject;
                PACK_DECISION(..., 0, /*reason=*/5, ...);       // BOUND_REJECT
                continue;                                       // không đụng state
            }
        } else {
            // ---------- A2: interval ----------
            double UB = marginalUB((double)total_weight, D, (double)w);
            if (T_upper + UB <= maxTime - epsBound) {
                acceptByBound(itemId, u, node, (int64_t)w, LB, UB);
                PACK_DECISION(..., 1, /*reason=*/6, ...);       // BOUND_ACCEPT
                continue;
            }
            if (T_lower + LB > maxTime + epsBound) {
                ++cntBoundReject;
                PACK_DECISION(..., 0, /*reason=*/5, ...);
                continue;
            }
        }
    }
    // D == 0 HOẶC bound chưa kết luận → đi tiếp exact path baseline.
    if (packParams.interval && prefixDirty) rebuildExactPrefixState();
} else if (packParams.bounds) {
    ++cntSkippedNew;                                           // station mới luôn exact
}
```
> **Vị trí chèn quan trọng:** nhánh bound đặt **trước** `weight_accumulated[node] += w` (:357) và trước sweep. Không có accept shortcut nào trong nhánh này — mọi accept đều đi qua path accept cũ (A1) hoặc `acceptByBound()` (A2). Lý do bỏ shortcut `D=0` (review 3/4): (i) `ΔT=0` không bảo đảm `T_current ≤ T_max`; (ii) riêng item dest, baseline hiện tại **accept ngay cả khi `T_current > T_max`** vì vòng time-check không chạy — thêm check sẽ đổi decision; (iii) nếu tự cập nhật `prefix_weight[u] += w` thì các prefix phía sau bị stale (`[0,2,2,3]+4@tại u=1` cần thành `[0,6,6,7]`, không phải `[0,6,2,3]`), ảnh hưởng insertion sau này; (iv) **review 4**: dù không accept, A1 vẫn có thể `T_exact + 0 > maxTime + epsBound` ⇒ bound-**reject** item mà baseline accept. Vì vậy `D=0` phải bỏ qua **cả** bound-accept lẫn bound-reject. Mọi `continue` (bound-reject) phải **không** đụng `weight_accumulated` — đúng hành vi reject.

`T_exact` vẫn đúng sau mỗi accept ⇒ **A1 bảo toàn bit-exact greedy**.

**Hàm A2 — signature đầy đủ, không phụ thuộc biến global ngoài state packing canonical:**
```cpp
void acceptByBound(int itemId, int activePos, int node, int64_t weight,
                   double lowerBound, double upperBound) {
    weight_accumulated[node] += weight;   // canonical: dùng cho rebuild sau này
    total_weight += weight;
    total_profit += items[itemId].profit;
    tmp_packing[itemId] = true;
    picked_items[num_picked++] = itemId;
    prefixDirty = true;                   // prefix_* là derived state
    earliestDirty = min(earliestDirty, activePos);
    T_lower += lowerBound;  T_upper += upperBound;
    ++cntBoundAccept;
}

void rebuildExactPrefixState() {          // O(s), materialize prefix + exact time
    double tt = head_gap * inv_vmax;
    int64_t cw = 0;
    for (int s = 0; s < num_active; ++s) {
        if (s > 0) tt += active_gap[s-1] / (maxSpeed - nu*cw);
        cw += weight_accumulated[tour[active_indices[s]]];
        prefix_time[s]   = tt;            // đến station s
        prefix_weight[s] = cw;            // qua station s
    }
    T_exact = prefix_time[num_active-1];
    T_lower = T_upper = T_exact;
    prefixDirty = false; earliestDirty = MAX_CITIES;
}
```
**Bắt buộc materialize** `if (prefixDirty) rebuildExactPrefixState();` trước:
1. mọi exact sweep fallback ở trên;
2. **mọi insertion mới** — code cũ đọc `prefix_time[insert_pos-1]`/`prefix_weight[insert_pos]` ở :372-380; đọc stale ⇒ feasibility decision sai;
3. rollback của insertion (để prefix khớp geometry đã khôi phục — nếu đã materialize trước insert thì sau rollback state vẫn nhất quán, không rebuild thêm);
4. **kết thúc attempt** (xem `finalizePackingAttempt()` ngay dưới).

Lý do stale `prefix_weight` vẫn cho LB đúng xem §2; nhưng `prefix_time` stale thì không dùng được cho exact.

**(g2) Finalization — BẮT BUỘC (lỗi review 2, ưu tiên cao):**
```cpp
void finalizePackingAttempt() {
    if (prefixDirty) rebuildExactPrefixState();
    assert(!prefixDirty);
}
```
Đặt **sau vòng item (:440) và trước snapshot best (:442)** — tức trước vòng reset `weight_accumulated` (:457-463), vì rebuild cần `weight_accumulated` + `active_indices` còn hợp lệ. Điều kiện: mọi consumer (best snapshot, log, `PACK_END`, independent evaluator, attempt sau) chỉ đọc exact state đã materialize. Nếu sau này chứng minh được không có consumer nào đọc `T_exact`/`prefix_*` giữa bound-accept cuối và reset đầu attempt thì mới được bỏ — mặc định **giữ finalize**. Reset `prefixDirty=false; geometryDirty=false` ở đầu mỗi attempt (:285-295) nhưng chỉ sau khi finalize đã chạy ở attempt trước.

**(g3) reason code & counters:** `BOUND_REJECT=5`, `BOUND_ACCEPT=6` trong `packTraceDecision` + `harness_A.cpp`/`analyze_traces.py`; ghi `bound_accepts/bound_rejects/exact_evaluations/skipped_new_station/suffix_rebuilds`.

**(h) Closed-form `exactMarginalTimeBySegments`:** cài riêng differential-test với sweep, chỉ thay nếu 0 lệch + nhanh hơn.

---

## 4. Invariant (assert `PACK_DEBUG`)

1. Capacity: `w > capacity - total_weight ⇒ continue`.
2. RNG đúng 3 lần/attempt, trước sort (:237-239), kiểu `long`.
3. Item order/score/sparse/edgecache/csr không đổi.
4. `is_new_station` insert/rollback byte-for-byte như cũ; bound không đụng path này.
5. `active_gap` assert (:59-68) sau mỗi insert/rollback/accept.
6. `suffixActive[s] == Σ_{i=s}^{num_active-2} active_gap[i]` **khi `!geometryDirty`**; lazy mode chỉ đánh dấu dirty, không assert ngay sau insertion; eager mode rebuild ngay sau accepted insertion.
7. **Mapping:** `u = station_active_pos[node]`, `0 ≤ u < num_active`, `tour[active_indices[u]] == node` — assert trước mọi LB/UB; sai mapping có thể cho số "hợp lệ" nhưng không còn là cận.
8. Bound domain: `!is_new_station`, `Q=total_weight`, `Q+w<=capacity`, `D>=0`, `u<=num_active-1`, geometry active hiện tại. `D=0 ⇒ ΔT=0` **nhưng không accept tự động**; decision vẫn do exact path baseline quyết định (item dest có thể được accept dù `T>T_max` — phải giữ nguyên để bit-exact).
9. Mọi **accepted exact move** (existing **và** new station) gọi `commitExactTime(t_time)` ⇒ `T_lower=T_exact=T_upper`, kể cả khi geometry đổi làm thời gian giảm. A2: `prefixDirty ⇒ prefix_*` có thể stale; materialize trước exact/insert/rollback/**finalize**; `T_lower ≤ T_actual ≤ T_upper`; **không** cộng bound vào `T_exact`; `!prefixDirty` tại mọi điểm kết thúc attempt; `if (!prefixDirty) assert(T_lower ≈ T_exact ≈ T_upper)`.
10. Terminal: dest luôn cuối, `suffixActive[num_active-1]=0`, `T_exact=prefix_time[num_active-1]`; `head_gap` được phục hồi đầu attempt (:290) và sau rollback (:429).
11. Sparse/best reset (:230, :453-464) như cũ; `finalizePackingAttempt()` chạy **trước** reset; không gọi lồng `pack()` chung workspace.

---

## 5. Test plan (bổ sung theo review)

| # | Test | Tiêu chí |
|---|---|---|
| 1 | Build `-Wall -Wextra` + `-DPACK_DEBUG` + `-ftrapv` | sạch, 0 assert |
| 2 | Bit-A/B bước (c)-(e) `--bounds 0` | 0 decision đổi, RNG identical |
| 3 | 576 fixed-tour decision (`pack_harness.cpp`, `harness_A.cpp`, `analyze_traces.py`) | **A1: 0 decision đổi, cùng profit** (A1 là tối ưu bảo toàn greedy, không phải "≥") |
| 4 | Bound oracle: replay item bị bound-reject bằng `--bounds 0` cùng RNG | 0 violation; kể cả `maxTime=8`, tour collinear |
| 5 | **Randomized suffix invariant**: với lazy mode, mọi `suffixActive[u]` khớp tổng `active_gap` thực tế ngay sau khi `geometryDirty` được xóa (và với eager mode sau mỗi accepted insertion) | 0 lệch |
| 6 | **Multiple bound-accepts** (2-10 accept liên tiếp), rồi so state/interval với independent evaluator | khớp; interval chứa `T_actual` |
| 7 | **Bound-accept rồi new-station**: exact sweep không đọc prefix stale | 0 lệch; `prefixDirty` được xử lý |
| 8 | **Bound-accept rồi bound-reject**: packing không đổi do reject | 0 lệch |
| 9 | **Large-distance overflow / NaN / Inf** | `int64_t` suffix, `w > capacity - total_weight`, không NaN |
| 10 | **Near-boundary** | không false accept/reject do tolerance |
| 11 | **Destination / zero-distance** (`D=0`), cả item ở city dest lẫn station giữa có `active_gap=0` | Không assert hỏng; `LB=UB=0`; **quyết định accept/reject vẫn tôn trọng exact path baseline** (không accept vô điều kiện) |
| 11e | **Zero-distance infeasible** (review 3/4): `D=0`, `T_exact > maxTime + epsBound` (instance thoái hóa `d(0,dest)/vmax > maxTime`) | A1 **không bound-reject**; A2 **không bound-reject cũng không bound-accept**; cả hai đi exact path và decision khớp baseline (baseline accept item dest) |
| 11f | **Zero-distance non-terminal** (review 3): `u < num_active-1`, mọi `active_gap` sau = 0 | Không tự sửa `prefix_weight[u]`; mọi prefix sau vẫn đúng; insertion kế tiếp khớp baseline |
| 11g | **A2 exact new-station accept**: geometry đổi, `T_exact` đổi (tăng **hoặc giảm**) | `commitExactTime()` chạy: `T_lower=T_upper=T_exact`; interval không còn `[10,10]` cũ |
| 11h | **A2 bound-accept → new-station → bound-reject** (3 trạng thái liên tiếp) | Decision khớp greedy gốc; `prefixDirty` được materialize đúng chỗ; `!prefixDirty` khi kết thúc attempt |
| 11b | **A2 finalize**: item cuối cùng là bound-accept | `finalizePackingAttempt()` chạy, `!prefixDirty`, `T_exact`/`prefix_*` khớp evaluator trước khi snapshot/reset; log và `PACK_END` đúng |
| 11c | **Mapping invariant**: `tour[active_indices[u]] == node` ngay trước LB | 0 vi phạm; oracle bắt buộc kiểm tra, không chỉ tin assertion |
| 11d | **Lazy vs eager suffix**: cùng seed, `--lazy-suffix 0` vs `1` | 0 decision đổi; đếm `suffix_rebuilds` của lazy ≤ eager |
| 12 | New-station stress (detours giảm thời gian) | mọi item station mới exact; objective khớp baseline |
| 13 | Independent evaluator packing cuối | 0 mismatch profit/weight, `capOK=1`, `timeOK=1` |
| 14 | Quality A/B 30 seed fixed-work | A1 **giống hệt** decisions/profit; A2 tương đương toán học, sai khác FP được kiểm soát |
| 15 | Degenerate `maxTime=8` | profit vẫn 1402 (không tụt về 1392 như thời còn prune) |

**Random differential test**: mọi quyết định khớp baseline khi yêu cầu bảo toàn greedy. Chạy A/B từng bước, không gộp thay đổi.

**Tách hai nhóm kiểm thử (review 4) — tiêu chí `timeOK=1` ở test 13 chỉ áp dụng cho nhóm FEASIBILITY:**
- **REGRESSION (bảo toàn hành vi)**: A1/A2 phải cho **cùng decision/profit với baseline** trên mọi instance, kể cả instance thoái hóa `d(0,dest)/vmax > maxTime` (baseline có thể accept item dest dù đang vượt time — đây là hành vi cần giữ chỉ để differential, **không** khẳng định là đúng bài toán). Gồm test 3, 4, 11, 11c, 11e, 11f, 11h, 12, 14, 15.
- **FEASIBILITY**: chỉ với instance mà **empty route ban đầu khả thi** (`d(0,dest)/vmax ≤ maxTime`), mọi packing plan trả về phải thỏa `time ≤ maxTime` **và** `weight ≤ capacity` — kiểm tra bằng independent evaluator (test 13). Không dùng tiêu chí này để phủ định test 11e.

> Nếu sau này muốn sửa lỗi feasibility của baseline (dest item accept khi đang vượt time), phải làm thành **thay đổi heuristic có cờ riêng + quality A/B**, không trộn vào A1/A2 vốn đặt mục tiêu bit-exact.

---

## 6. Đo lường & ngưỡng dừng

CSV tối thiểu (`packopt.md` §8): `packing_time_ms`, `score_time_ms`, `sort_time_ms`, `feasibility_time_ms`, `bound_accepts`, `bound_rejects`, `exact_evaluations`, `skipped_new_station`, `suffix_rebuilds` (eager vs lazy), `prefix_materializations` (A2), `selected_city_count`, items, profit, weight, exact travel time, peak memory, tỷ lệ packing/tổng ACO. Cùng seed, cùng thứ tự item, cùng instance (pr107, dsj1000).

**Đo riêng chi phí rebuild suffix O(s) (và `Σ O(s)` worst-case) so với số exact sweep mà A1 tiết kiệm được; đo cả lazy vs eager (test 11d).** Nếu đa số item là station mới (bound gần như không áp dụng) hoặc rebuild ăn mất lợi ích → tắt flag, ghi kết quả tiêu cực. **Không mặc định rằng A2 sẽ hiệu quả chỉ vì A1 có hit rate** — đo tiềm năng UB-accept riêng trước khi làm A2; A2 chỉ đáng nếu có nhiều bound-accept liên tiếp giữa hai lần materialization.

---

## 7. Rủi ro

| Rủi ro | Xử lý |
|---|---|
| Suffix đổi sai phía (lỗi review 1) | Rebuild ngược cuối→đầu chỉ sau accepted insertion; test 5 |
| A2 state stale (review 1/2) | Dirty + materialization trước exact/insert/rollback/**finalize**; test 6-8, 11b |
| A2 kết thúc attempt chưa materialize (review 2) | `finalizePackingAttempt()` sau vòng item, trước snapshot/reset; assert `!prefixDirty` |
| `lround(sqrt)` phi metric | Không dùng full-tour suffix; dùng active geometry; không hồi sinh prune |
| `D=0` accept nhầm / đổi decision (review 3) | Bỏ shortcut; giữ exact path; test 11/11e/11f |
| `D=0` vẫn bị A1 **bound-reject** (review 4) | Bỏ **toàn bộ** bound logic khi `D=0` (LB=0 + `T_exact>T_max` vẫn reject); test 11e |
| `commitExactTime()` gọi trước khi copy `prefix_*` (review 4) | Thứ tự 1-2-3-4: canonical → copy prefix → mapping → commit; invariant `!prefixDirty` |
| Interval stale sau new-station accept (review 3) | `commitExactTime()` ở **mọi** exact accept; test 11g/11h; invariant §4.9 |
| FP near-boundary | `maxTime ± epsBound`, eps thống nhất; test 10 |
| Overflow int32 | `int64_t` suffix, phép trừ capacity; test 9 |
| Terminal/suffix thiếu cạnh | Invariant §4.10 + test 11 |
| Destination station / `u = num_active-1` | Bỏ assert `<`, dùng `<=`; `D=0 ⇒ ΔT=0`; test 11 |
| Mapping `station_active_pos` sai | Assert + oracle `tour[active_indices[u]] == node`; test 11c |
| top-L đổi heuristic | Giai đoạn B, flag riêng, quality A/B |

---

## 8. Checklist theo phase (thứ tự đã sửa theo review)

```
Giai đoạn 1 — CHUẨN HÓA EXACT STATE (chưa bật bound)
[x] 1a. --bounds/--interval/--lazy-suffix + counters + reason 5/6; mặc định 0.
[x] 1b. Đối chiếu prefix/time/suffix independent evaluator (§10).
[x] 1c. T_exact luôn; epsBound; int64_t suffix; commitExactTime(); nhánh gộp;
        KHÔNG shortcut D=0. A/B: 0/576 decision đổi.

Giai đoạn 2 — A1 REJECT-ONLY
[x] 2a. marginalLB + reject CHỈ khi D>0; D=0 bỏ cả accept lẫn reject.
[x] 2b. REGRESSION 0/576 decision đổi (normal + degenerate eager/lazy).
[x] 2c. Lazy suffix: 0 decision đổi so eager; đo ở Giai đoạn 3.

Giai đoạn 3 — KIỂM TRA HIỆU QUẢ
[x] 3a. Đo counters: A1 bound-reject = 0 trên instance thường (xem §10).
[x] 3b. Benchmark: A1 không nhanh hơn bounds0 → theo ngưỡng dừng, KHÔNG bật mặc định.

Giai đoạn 4 — A2 (triển khai dưới flag nhưng KHUYẾN NGHỊ TẮT)
[x] 4a. acceptByBound(...), dirty + rebuildExactPrefixState(tour, n).
[x] 4b. Materialize trước exact/insert/finalize; commitExactTime cuối; debug asserts.
[x] 4c. tolerance maxTime - epsBound; decision khớp baseline (chỉ khác reason/trace-time).

Giai đoạn 5 — QUYẾT ĐỊNH
[x] 5a. Benchmark + counters + quality A/B: objective giữ nguyên.
[x] 5b. DROP mặc định cho bounds/interval/lazySuffix; giữ flag để thử nghiệm.
[x] Giai đoạn B: top-L nth_element — đã làm dưới cờ --topl (mặc định 0 = tắt);
        quality A/B: không có lợi, KHÔNG bật mặc định (xem §10.4).
```

---

## 9. Kết luận

Công thức `LB/UB` đúng trên miền: active route cố định trong lần xét, trọng lượng không âm, capacity hợp lệ, `prefix_weight` chính xác. Giữ nguyên quyết định **không cần Fenwick cho A1** và **không bound cho station mới**.

Mười điểm đã sửa qua bốn lần review, là điều kiện trước khi triển khai:
1. `suffixActive` rebuild **ngược từ cuối**, chỉ sau accepted insertion (thêm lazy option).
2. A2 đồng bộ state qua **dirty + materialization** trước exact/insert/**finalize** (không sửa mỗi `prefix_weight[u]`).
3. Bound-accept dùng `maxTime - epsBound`; eps định nghĩa thống nhất.
4. Item ở dest hợp lệ: `u <= num_active-1` (bỏ assert `<`); `D=0 ⇒ ΔT=0` **nhưng KHÔNG accept tự động** — bỏ shortcut, giữ exact path baseline (review 3).
5. `acceptByBound()` có signature đầy đủ; A1/A2 gộp thành **một** nhánh; mapping `station_active_pos` có assert + oracle.
6. Ví dụ suffix array sửa thành `d'=[10,8,15]`, `D'=[33,23,15,0]`.
7. `commitExactTime()` sau **mọi** accepted exact move (existing + new station) ⇒ interval reset, kể cả khi thời gian giảm do geometry (review 3).
8. Invariant `!prefixDirty ⇒ T_lower ≈ T_exact ≈ T_upper`; `earliestDirty` chỉ để DEBUG/partial rebuild sau này (review 3).
9. `D=0` bỏ qua **toàn bộ** bound (review 4): LB=0 nhưng `T_exact > maxTime+epsBound` vẫn gây bound-reject trên nhánh A1 — baseline thì accept item dest.
10. `commitExactTime()` gọi **cuối cùng** sau copy `temp_prefix_*` (:409-412) và mapping (review 4); tách test REGRESSION (đồng decision với baseline, kể cả instance thoái hóa) khỏi FEASIBILITY (`timeOK=1` chỉ khi empty-route khả thi).

Khuyến nghị: **triển khai A1 trước, chưa triển khai A2** cho đến khi có benchmark Giai đoạn 3. Nếu A1/A2 không vượt ngưỡng, giữ nguyên `pack()` hiện tại — đòn bẩy tiếp theo nằm ở tour construction (~81% search).

---

## 10. Trạng thái triển khai & kết quả verify (2026-11-22)

### 10.1 Code đã đổi
- `problem/thopproblem.cpp`: `bounds`, `interval`, `lazySuffix` (mặc định `0`).
- `main.cpp`: parse `--bounds/--interval/--lazy-suffix`, copy vào `packParams`, log config + counters `[pack] ...`.
- `packing.cpp`: `suffixActive` (`int64_t`), `epsBound`, `T_lower/T_upper/T_exact`, `prefixDirty/geometryDirty`, 5 counters, `marginalLB/UB`, `rebuildSuffixActive`, `rebuildExactPrefixState(tour,n)`, `commitExactTime`, nhánh A1/A2 gộp với guard `D > 0`, materialization trước insert/finalize, debug asserts.
- Tooling verify mới: `verification/compare_verify.py`, `verification/bench_phase3.py`; `pack_harness.cpp` nhận 3 flag mới + ghi `*.bound.csv`.
- Build artifacts: `build/esaco_before.exe`, `build/esaco_after.exe`, `build/pack_harness_{A,C_before,C_after,dbg}.exe`.

### 10.2 Kết quả differential (fixed-tour harness, 6 tour × 3 attempt × 32 item = 576 decision)
| So sánh | Kết quả |
|---|---|
| C_before vs C_after (`--bounds 0`, default flags) | **0/576** decision đổi |
| A (baseline instrumented) vs C_after (legacy flags) | **0/576** decision đổi |
| C_deg_before vs C_deg_after (degenerate `maxTime=8`) | **0/576** decision đổi |
| C_before vs A1_eager / A1_lazy | **0/576** decision đổi |
| C_deg_before vs A1 (`maxTime=8`) | **0/576** (1 item đổi reason `3 → 5`, cùng accept=0 → bound-reject đúng) |
| A1_eager vs A1_lazy | **0/576** |
| C_before vs A2 eager/lazy | **0** đổi `item/accepted/stations/weight/profit`; chỉ đổi `reason` (0→6) và trace-time (interval, không có exact time) — đúng thiết kế |
| C_before vs A2 degenerate | Tương tự; final packing/summary khớp hệt |
| Debug `-DPACK_DEBUG -D_GLIBCXX_ASSERTIONS -ftrapv`, 12 tour × 5 attempt, 4 config | `exit=0`, 0 assertion |

Independent evaluator: `reportedProfit/Weight == evalProfit/Weight`, `capOK=1` mọi config; `timeOK=1` với instance thường. Với instance thoái hóa `d(0,dest)/vmax > maxTime`, baseline cũng `timeOK=0` — đây là hành vi có sẵn được giữ nguyên để bit-exact (xem §5 REGRESSION vs FEASIBILITY).

### 10.3 Benchmark & quyết định
| config | pr107 pack/gen | dsj1000 pack/gen | objective |
|---|---:|---:|---|
| `before` | 0.125 ms | 0.375 ms | 12049 / 134673 |
| `bounds 0` | 0.113 ms | 0.325 ms | 12049 / 134673 |
| `--bounds 1` (A1 eager) | 0.125 ms | 0.350 ms | 12049 / 134673 |
| `--bounds 1 --lazy-suffix 1` | 0.113 ms | 0.350 ms | 12049 / 134673 |

Counters A1 (harness, 2 item/city): `bound_rejects = 0` trên mọi tour thường; 1 reject/6 tour ở instance thoái hóa; `skipped_new_station` chiếm phần lớn. Trên pr107 thật: `bound_accepts = bound_rejects = 0`, `skipped_new_station = exact_evals = 3282` — **mọi item thử đều ở station mới**. Lý do: instance ThOP có ~1 item/city (`pr107`: 107 city / 105 item; `dsj1000`: 1000/998), nên sau khi city được chọn không còn item nào cùng city để áp dụng bound. Bound chỉ có tác vụ với dữ liệu nhiều item/city (như harness synthetic).

**Quyết định:** đúng ngưỡng dừng §6 — **giữ `bounds=0, interval=0, lazySuffix=0` làm mặc định**; không bật A1/A2 trong sản phẩm. Code A2 nằm sau flag và đã verify decision-level nên không gây rủi ro khi để mặc định tắt, nhưng không có lợi ích trên instance thực. Đòn bẩy tiếp theo vẫn là tour construction (~81% search), hoặc phải đổi heuristic (top-`L`, Giai đoạn B) — không phải bound filtering.

### 10.4 Giai đoạn B — top-`L` (2026-11-23)

**Code.** Cờ `--topl` (`Parameter::topL`, `PackParameter::topL`, kiểu `double`): `0` = sort toàn bộ (baseline, mặc định); `≥1` = giữ `L` item tốt nhất; `(0,1)` = tỷ lệ `ceil(topL·m)` trên số item thuộc tour. Khi `L < m`: `nth_element` + `sort` trên `L` phần tử đầu (`O(m + L log L)`), chỉ `L` item này được đưa vào vòng greedy; khi `L ≥ m` chạy đúng lời gọi `sort` cũ. Counter `[pack] topl_sorts / topl_truncated_items` trong `.log`. `pack_harness.cpp` nhận thêm `--topl`. Benchmark: `verification/bench_topl.py`.

**Verify.**
| Kiểm tra | Kết quả |
|---|---|
| `--topl 0`, `--topl 1e8`, `--topl 0.999999999` vs `build/esaco_after.exe` (pr107, dsj1000 × 2 seed) | objective trùng hệt |
| Harness `VER_C_before` vs `--topl 0` | **0/576** decision đổi |
| Harness `--topl 0.5` / `0.25` | chỉ `MISSING_ROW` (288/432) — `L` decision đầu khớp baseline, chỉ cắt đuôi; `capOK=timeOK=1`, reported==eval |
| Debug `-DPACK_DEBUG -D_GLIBCXX_ASSERTIONS -ftrapv`, dsj1000, `--topl` {0.5, 1, 10, 0.3+A1, 0.3+A2 lazy} | `exit=0`, 0 assertion |

**Benchmark** (`--ants 10 --ptries 1 --localsearch 0`, 5 seed; số liệu `verification/topl_bench_*.{txt,csv}`):

| instance | mode | topl=0 | 0.75 | 0.5 | 0.25 | 0.1 |
|---|---|---:|---:|---:|---:|---:|
| pr107 | fixed-time 5s, obj | 13112 | −0.19% | +0.30% | −1.46% | −10.65% |
| dsj1000 | fixed-time 10s, obj | 142791 | 0.00% | +0.05% | −3.83% | −21.84% |
| dsj1000 | fixed-work 20 gen, obj | 131355 | 0.00% | −0.47% | −8.38% | −21.21% |
| pla7397 | pack ms/gen (cons ≈ 200–250 ms/gen) | 3.47 | 2.91 | 2.40 | 1.89 | 1.57 |

- Pack chỉ chiếm ~1.5% (pla7397) đến ~15% (dsj1000) thời gian một generation; top-L cắt tối đa ~½ pack time ⇒ số generation trong cùng thời gian tăng ≤ ~5%, không đủ bù chất lượng mất khi `L ≤ 0.25`.
- `L ∈ [0.5, 0.75]` trung tính về chất lượng (chênh nằm trong nhiễu seed) nhưng cũng không nhanh hơn đáng kể.
- pla7397 với cấu hình này cho objective = 0 ở **mọi** config, kể cả binary cũ (`esaco_after.exe`) — hành vi có sẵn khi không bật local search, không liên quan top-L; chỉ dùng instance này để đo thời gian pack.

**Quyết định:** giữ `--topl 0` mặc định. Đòn bẩy vẫn là tour construction (~80–98% thời gian/generation).

---

## 11. Fenwick Tree cho active-route distance (`--fenwick-distance`, 2026-11-23)

### 11.1 Thiết kế & code
- Cờ `--fenwick-distance 0|1` (`Parameter::fenwickDistance`, `PackParameter::fenwickDistance`), mặc định `0`. Chỉ có hiệu lực khi `bounds && edgecache` (có consumer); `--bounds 0` không chạm BIT. Tương thích `--lazy-suffix` (bị bỏ qua khi Fenwick bật), `--interval`, `--topl`.
- **Ánh xạ:** chỉ số BIT = vị trí trên tour gốc. `incomingGap[active_indices[0]] = head_gap` (depot→A[0]); `incomingGap[active_indices[s+1]] = active_gap[s]`; vị trí không active = 0. Vì `active_indices` tăng nghiêm ngặt: `suffixActive[u] = totalActiveDistance − prefixSum(active_indices[u])` (prefix inclusive loại cạnh vào `u`).
- **Đầu attempt:** `fwResetForAttempt(tourLen)` (epoch++, O(1); wrap 2^32 → memset stamp), `fwAdd(tourLen−1, head_gap)`, `totalActiveDistance = head_gap`.
- **Accept station mới** (chỉ khi accept, không khi thử): `fwAdd(p, d_prev_node)`, `fwAdd(nextPos, d_node_next − d_prev_next)`, `totalActiveDistance += d_prev_node + d_node_next − d_prev_next` — tái dùng gap đã tính lúc insert, không gọi thêm `distance()`, không giả định tam giác (delta có thể âm). Reject/rollback và existing-station accept không chạm BIT.
- **Query:** nhánh bound existing-station lấy `D = fenwickSuffix(active_indices[u])` thay cho `suffixActive[u]` (không rebuild suffix trong Fenwick mode). Cùng `int64` ⇒ cùng `double` ⇒ cùng LB/UB ⇒ cùng decision.
- **Debug (`PACK_DEBUG`):** Inv.1–3 (`fenwickCheckAll`) sau init, mỗi accepted insertion, mỗi rollback, đầu mỗi item (khi `num_active ≤ 64`), cuối attempt; Inv.1/3 tại mỗi query (so `exactActiveSuffix`); Inv.4/5 (BIT + total không đổi khi reject/existing accept); `assert(!prefixDirty)` trước mọi exact sweep.
- **Timer:** `-DPACK_OPTIMER_TOTAL` (chỉ tổng `pack()`), `-DPACK_OPTIMER` (+ suffix rebuild / Fenwick update / query, rdtsc). Counters mới trong `.log`: `fenwick_updates, fenwick_queries, new_station_accepts, new_station_rejects, existing_station_attempts`.
- Bộ nhớ thêm: `fwBit` (int64) + `fwStamp` (uint32) × (MAX_CITIES+2) ≈ 420 KB tĩnh.

| Operation | Suffix eager | Suffix lazy | Fenwick |
|---|---|---|---|
| Accepted insertion — cập nhật distance index | O(s) | O(1) (đánh dấu) | O(log k) |
| Existing-station suffix query | O(1) | O(1) + rebuild O(s) nếu dirty | O(log k) |
| Existing-station accept | O(1) | O(1) | O(1) (không chạm) |
| Reset mỗi attempt | O(1) | O(1) | O(1) (epoch) |

Lưu ý: chèn station vẫn shift `active_indices`/`active_gap` O(s) — Fenwick chỉ giảm chi phí *duy trì distance index*, không giảm toàn bộ insertion.

### 11.2 LỖI A2 CÓ SẴN được phát hiện & sửa
Harness ngẫu nhiên phát hiện A2 (`--interval 1`) **bound-accept item mà baseline reject** (mọi biến thể E/L/F đều sai như nhau ⇒ không do Fenwick). Nguyên nhân: materialization `rebuildExactPrefixState()` nằm **trong** khối `if (D > 0.0)`; khi `D == 0` (item tại destination hoặc mọi cạnh phía sau dài 0) với `prefixDirty == true`, exact path đọc `prefix_time` stale (thấp hơn thực tế), rồi `commitExactTime()` gán `T_upper` = giá trị thấp ⇒ `T_upper` không còn là cận trên ⇒ bound-accept sai sau đó. Code đã lệch khỏi §3.3(f+g) (plan đặt rebuild **sau** khối `D > 0`). Sửa: dời `if (interval && prefixDirty) rebuildExactPrefixState()` ra sau khối `D > 0` + thêm `assert(!prefixDirty)` trước exact sweep. Harness 576-decision cũ không bắt được vì không có item dest sau bound-accept.

### 11.3 Verification
| Kiểm tra | Kết quả |
|---|---|
| `verification/fenwick_harness.cpp`, debug (`-DPACK_DEBUG -D_GLIBCXX_ASSERTIONS -ftrapv -fsanitize=undefined -fsanitize-undefined-trap-on-error`), 3 × 5000 case | **PASS**; ~70 M lần `fenwickCheckAll`/seed, 0 assert |
| Cùng harness, release `-O2`, 20000 case | **PASS** |
| Mỗi case: 3 tour × {topl 0, 0.5} × {base, A1, A2} × {E, L, F, F+lazy}; n ∈ [2,120], 1/3/5/10 item/city, item ở depot/dest, geometry uniform / collinear (lround phi-metric) / duplicate (cạnh 0) / huge (tổng > INT32_MAX, max 3.86e10) / tinygrid, 10% instance thoái hóa `d(0,dest)/vmax > maxTime`, ptries 1–5, 2% case đẩy epoch tới wrap | strict E=L=F=FL (bit-identical trace/packing/counters): **0 mismatch**; vs base: **0** decision / profit / weight mismatch, **0** bound violation, **0** feasibility diff, **0** feasibility/cap violation |
| Coverage (debug, mỗi seed) | ins head ≈ 2.2 M, mid ≈ 6.7 M, tail ≈ 0.3 M; delta âm ≈ 130 k; cạnh 0 ≈ 1 M; epoch wrap ≈ 300 |
| Harness 576-decision cũ: `VER_C_before` / `VER_C_deg_before` vs bản mới | **0/576** cả hai |
| ESACO thật, 4 instance × 2 seed × 15 gen: `esaco_after.exe` (cũ) vs mới mặc định vs mới `A2+Fenwick` | chuỗi best/iteration **giống hệt** |
| ASan | không có (`cannot find -lasan`, MinGW) |

### 11.4 Benchmark (`verification/bench_fenwick.py`, `--ants 10 --ptries 1 --localsearch 0`)
Fixed-work (`--max-generations`): mọi config cùng quyết định ⇒ cùng tour, cùng số lần pack; **objective trùng hệt mọi config/build/seed (0 mismatch)**. `pack_ms` từ build chỉ-đo-tổng; chi phí index từ build op-timer (op-timer cộng ~20–40 cycle/lần đo ⇒ **thổi phồng query Fenwick**, query suffix là đọc mảng không đo).

| instance (gens×seeds) | pack ms A1 E / L / F | pack ms A2 E / L / F | index ms E | index ms L | index ms F (upd+qry) | Fenwick queries |
|---|---|---|---:|---:|---:|---:|
| pr107_01 (100×3) | 9.29 / 9.21 / 9.57 | 9.23 / 9.32 / 9.49 | 0.34 | 0 | 0.54 | 0 |
| pr107_10 (100×3) | 86.4 / 83.9 / 82.5 | 80.1 / 80.9 / 81.5 | 0.49 | 0.24 | 4.29 | 181 k |
| dsj1000_05 (30×3) | 131.1 / 132.0 / 130.6 | 126.7 / 125.7 / 129.4 | 2.01 | 1.16 | 5.41 | 177 k |
| dsj1000_10 (30×3) | 189.7 / 189.8 / 197.0 | 167.9 / 165.8 / 170.5 | 3.61 | 2.68 | 11.97 | 433 k |
| d2103_10 (10×2) | 276.6 / 275.8 / 278.3 | 236.5 / 232.6 / 232.7 | 14.29 | 9.55 | 8.82 | 213 k |
| pla7397_10 (3×2) | 314.0 / 321.8 / 313.7 | 318.9 / 317.1 / 308.5 | 0.25 | 0.18 | 1.49 | 48 k |
| pla33810_10 (2×1) | 7047 / 6848 / 6970 | 6870 / 6880 / 7038 | 4.22 | 2.96 | 9.09 | 214 k |

(Đầy đủ pr107_03/05, dsj1000_01/03, d2103_01, pla7397_01 trong `verification/fenwick_bench.txt`.)

- Chi phí duy trì index (mọi biến thể) chỉ **0.1–5 %** packing time; chênh `pack_ms` giữa E/L/F nằm trong nhiễu đo (±3–4 %, không nhất quán chiều).
- Fenwick **update** rẻ hơn eager rebuild khi route dài (d2103_10: 3.1 vs 14.3 ms; pla33810_10: 1.2 vs 4.2 ms), nhưng **query O(log k)** thay cho đọc mảng O(1) ăn hết lợi ích; lazy suffix rẻ nhất trên đa số instance. Instance `_01` (≈1 item/city): 0 query, Fenwick chỉ thêm chi phí update.
- Peak working set: +0.0–0.3 MB.
- Fixed-time (release; pr107_10 10 s, dsj1000_10 20 s, d2103_10 30 s × 3 seed — d2103 chỉ có 2 seed vì benchmark bị dừng do máy thiếu RAM): objective khác nhau chỉ khi số generation khác nhau (nhiễu ±5–10 % gens); không config nào nhanh hơn một cách nhất quán. pr107_10: mọi config 121385; dsj1000_10: A1-E/L/F 1229112, A2-F 1229112, A2-E/L 1232454 (2/3 seed chạy thêm gen); d2103_10: trùng nhau trong từng nhóm A1/A2.

### 11.5 Quyết định
**DROP mặc định** — giữ `--fenwick-distance 0`. Fenwick đúng tuyệt đối (bit-identical với suffix eager/lazy) nhưng không cải thiện wall-clock: distance index chỉ chiếm vài % packing time, và query O(log k) làm mất lợi thế O(log k) update. Giữ cờ để thử nghiệm. Bản sửa lỗi A2 (§11.2) giữ lại vì là lỗi correctness (cờ A2 vẫn mặc định tắt).
