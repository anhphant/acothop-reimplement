# packimple: implementation plan — tối ưu micro-kiến trúc `packing.cpp`

Áp dụng cho `../src/esaco/packing/packing.cpp` (bản baseline 276 dòng). Tham khảo chéo:
`../../packing-optimize/packing/packing.cpp` đã làm sẵn #1/#5/#8; `touropt.md` là bản plan tương đương cho tour.

> **Trạng thái:** bản này đã sửa các lỗi correctness trong phần `active_gap` (insert index, incoming-edge, rollback), reset `best_picked_cnt`, công thức log-score, và tiêu chí test LS. Mọi thay đổi hiệu năng đều phải benchmark riêng từng hạng mục (§3, §5).
>
> **Cập nhật 2026-11-22:** Lower-bound pruning (`--prune`) **đã bị xóa hoàn toàn khỏi code** sau khi verification tìm thấy 8 false prune tái hiện được (xem `../verification/`). Các mục §2.9/§4.11/§5.9 liên quan prune giữ lại làm **hồ sơ lịch sử**, không còn phản ánh implementation hiện tại.

## 0. Bối cảnh & đo lường

Từ `touropt.md` (pla33810_10, 33.810 city / 338.080 item, 10 kiến, 8 gen):

| giai đoạn | thời gian | % search |
|---|---:|---:|
| tour construction | 80.3s | ~81% |
| **pack (knapsack)** | **17.7s** | **~18%** |
| LS 2-opt | 0.85s | ~1% |

`pack()` được gọi **2×ants×gen = 2×10×8 = 160 lần cho toàn bộ 8 generation** (`optional.cpp:73` + `:100`), tức trung bình **20 lần/generation** (không phải 160 lần/gen). Mỗi lần gọi:

```
ptries attempt × [
   tourLen pow(d_end, gamma)              : :125-130
   + M_tour × 2 pow(profit,weight)        : :135-136
   + sort M_tour ItemScore                : :140
   + M_tour × (1~num_active) distance()   : :172, :221
   + memcpy nItems khi tìm best           : :256
]
```

`distance(int,int)` (`thopproblem.cpp:97-106`) là `lround(sqrt(dx²+dy²))`, không có memo.

**Đừng nhầm mục tiêu tốc độ:** packing chỉ chiếm ~18% search. Nếu giảm 50% thời gian pack:

```
T_old = 80.3 + 17.7 + 0.85 = 98.85s
T_new = 80.3 +  8.85 + 0.85 = 90.00s   → chỉ −8.9% tổng search
```

Mục tiêu "giảm 40–60% packing" là **giả thuyết**, chưa có profiling riêng chứng minh `sqrt()` đắt hơn `std::sort`, scoring hay kiểm tra feasibility. Cần đo riêng 4 phần đó trước khi khẳng định đòn bẩy (§3 bước 5). Tour construction vẫn là bottleneck chính.

> Cuối cùng: đây chủ yếu là tối ưu **overhead**. Độ phức tạp xấu nhất của suffix sweep vẫn là **O(q·k) mỗi attempt** (q item, k active station). Muốn cải thiện khả năng mở rộng thực sự của ThOP cần hướng **incremental feasibility evaluation**: tái sử dụng phần tour có tải trọng/chi phí không đổi, cập nhật đoạn chịu ảnh hưởng của cả tour **lẫn packing plan** (§7) — nghiên cứu tiếp sau khi các tối ưu overhead này được validate.

## 1. Trạng thái hiện tại (đọc trước để tránh làm lại)

| # | Hạng mục | Hiện trạng trong baseline | Việc cần làm |
|---|---|---|---|
| 1 | CSR Filtering | CSR **đã build** (`packInit():34-49`) nhưng filter `:102-109` vẫn quét `nItems` + 2 load gián tiếp/item | Dùng CSR trong filter + **dedup city trùng**; benchmark riêng full/partial tour |
| 2 | Log-score Caching | Chưa — `pow` ở `:128`, `:135-136` | Precompute log; đổi sort sang log-space; xử lý `0×inf` |
| 3 | Sparse Best Packing | Chưa — `memcpy(..., nItems)` ở `:256` | Lưu chỉ số item; **reset bộ đệm nghiệm mỗi lời gọi** |
| 4 | Cache Edge Distance | Chưa — `distance()` ở `:172`, `:221` | `active_gap` + incoming-edge; **sửa insert/sweep/rollback** |
| 5 | Sparse Reset | **Đã đúng** ở `:259-265` (`tmp_packing`, `weight_accumulated`) | **Giữ nguyên** — không thêm `dirty_prefix` |
| 6 | Memory Layout | Chưa — 12 mảng rời rạc | Thử nghiệm `ScoredItem` nhưng phải benchmark sort |
| 7 | Reuse Workspace | Mọi buffer đã là `static` | `pack(..., Packing&, PackWorkspace&)`; **chuyển toàn bộ mutable state + RNG** vào workspace, không trả static-by-value |
| 8 | Precompute Constants | Một phần — `nu`, `inv_vmax`, `inv_vmax_sq` (`:51`, `:113-114`) | Thêm `log*`, `head_gap`, hoisted constants |
| **9** | **Lower-bound pruning** | Đã từng có trong baseline; `dist_to_dest` giả định tam giác — sai với `lround(sqrt)` | **ĐÃ XÓA** sau khi verification tìm thấy 8 false prune; giữ disabled vĩnh viễn |
| **10** | **Integer overflow (MSVC)** | `long` = 32-bit trên Windows; `(w * dist_dest)` tràn trước khi ép `double` (§2.10) | **Ưu tiên cao nhất**: `static_cast<double>` + `int64_t`, test UBSan/ASan |

> Về CSR: baseline duyệt item theo `j` tăng dần → locality tốt. Với tour đi **toàn bộ** city, `M_tour ≈ nItems` nên CSR **không chắc nhanh hơn** (thứ tự theo city có thể kém liên tục hơn). Chỉ chắc lợi ở partial tour. Phải benchmark cả hai (§5.3).

> **Thứ tự ưu tiên thực tế:** sửa #9 và #10 (correctness) trước, rồi mới làm #1–#8 (chủ yếu là overhead). Các vấn đề #9/#10 có trong baseline, không phải do `active_gap` gây ra.

## 2. Chi tiết triển khai

### 2.1 CSR Filtering — truy cập item theo city

**Trước** (`packing.cpp:102-109`):

```cpp
int tour_items_count = 0;
for (int j = 0; j < nItems; ++j) {
    int node = cityIdToNodeIdx[items[j].city];   // load ngẫu nhiên
    if (in_tour[node]) tour_items[tour_items_count++] = j;
}
```

**Sau** — iterate theo city trong tour, đi CSR bucket, **chặn city trùng** (baseline `in_tour[]` là boolean nên mỗi item chỉ được lấy 1 lần; nếu tour lặp city thì CSR thu thập item nhiều lần):

```cpp
static int seen_stamp[MAX_CITIES], cur_stamp = 0;
++cur_stamp;
int tour_items_count = 0;
for (int i = 0; i < tourLen; ++i) {
    int u = tour[i];
    if (seen_stamp[u] == cur_stamp) continue;   // dedup
    seen_stamp[u] = cur_stamp;
    int b = cityItemStart[u], e = cityItemStart[u + 1];
    for (int t = b; t < e; ++t) tour_items[tour_items_count++] = itemsByCity[t];
}
#ifdef DEBUG
// đối chiếu 1 lần với số item unique theo in_tour[] của baseline
assert(tour_items_count == baseline_unique_count);
#endif
```

Hệ quả:
- `in_tour[]` chỉ còn dùng ở filter → có thể xóa 3 chỗ `:64`, `:90`, `:269`.
- `tour_pos[u]` / `dist_to_dest[u]` giữ nguyên (dùng ở `:159`, `:174`).
- CSR bucket được `packInit()` fill theo `k` tăng dần → item trong mỗi bucket đã tăng theo `j`.
- `seen_stamp` là mutable state → chuyển vào `PackWorkspace` (§2.7). Nếu chứng minh được invariant "mỗi city trong tour tối đa 1 lần", thay branch bằng `assert` và bỏ stamp.

**Tie-break.** Thứ tự thu thập đổi từ "j tăng toàn cục" sang "theo tour rồi theo j". Thêm tie-break deterministic:

```cpp
bool operator<(const ItemScore& o) const {
    if (score != o.score) return score < o.score;
    return idx < o.idx;
}
```

> `std::sort` **không stable** → tie-break này chỉ làm thứ tự **xác định giữa các build mới**, không đảm bảo trùng baseline khi score bằng nhau. Phải A/B bằng gap/UB (§5.4), không đòi bit-exact.

**Ba điểm baseline cần xử lý trước khi đụng CSR:**

1. **Miền city ID là 1-based.** Comment gốc ghi rõ `// 1-based city ID -> 0-based node index` (`packing.cpp:18`). ID chạy `1..nCities`, nên điều kiện `0 <= city && city < nCities` ở bản trước **sai**: nó loại city cuối (`city == nCities`). Thêm nữa `MAX_CITIES` là kích thước mảng **node**; nếu `nCities == MAX_CITIES` thì `cityIdToNodeIdx[nCities]` vượt biên. Phải cấp mảng theo **miền ID**, không theo số node:

```cpp
static vector<int> cityIdToNodeIdx;   // khai báo lại (thay int[MAX_CITIES])

// 1) Miền ID chỉ lấy từ nodes[] — KHÔNG lấy từ items[],
//    nếu không một item city=1'000'000'000 sẽ bắt cấp phát vector khổng lồ.
int maxCityId = 0;
for (long i = 0; i < nCities; ++i) {
    if (nodes[i].id < 0) throw runtime_error("Negative city ID in nodes[]");
    maxCityId = max(maxCityId, (int)nodes[i].id);
}
cityIdToNodeIdx.assign(maxCityId + 1, -1);

// 2) Map node, phát hiện ID trùng trong nodes[]
for (long i = 0; i < nCities; ++i) {
    int id = nodes[i].id;
    if (cityIdToNodeIdx[id] != -1)
        throw runtime_error("Duplicate city ID in nodes[]");
    cityIdToNodeIdx[id] = (int)i;
}

// 3) Xác minh MỌI item tham chiếu tới city có thật
for (long k = 0; k < nItems; ++k) {
    int id = items[k].city;
    if (id < 0 || id >= (int)cityIdToNodeIdx.size() || cityIdToNodeIdx[id] == -1)
        throw runtime_error("Invalid item city ID");
}

inline int cityNode(int city) {                 // mọi chỗ :106/:135/:158
    assert(city >= 0 && city < (int)cityIdToNodeIdx.size());
    int node = cityIdToNodeIdx[city];
    assert(node != -1);                          // đã validate ở packInit()
    return node;
}
```

Nếu ID không liên tục (`maxCityId ≫ nCities`) → thay vector bằng `unordered_map<int,int>` xây từ `nodes[]` rồi vẫn validate item như trên; chi phí nằm ở `packInit()`, không nằm trong vòng pack. Phải xác nhận format instance thực tế trước khi chọn.

2. **Station state** — khởi tạo/reset đầy đủ ở §2.4/§2.5 (`station_active`, không dùng `weight_accumulated == 0`).
3. **City trùng trong tour** — đã chặn bằng `seen_stamp` ở trên; test riêng ở §5.5.

### 2.2 Log-score Caching — bỏ ~2·M_tour pow mỗi attempt

`packInit()` — **quét validate trước, rồi mới quyết định dùng log hay fallback**:

```cpp
static double logProfit[MAX_ITEMS], logWeight[MAX_ITEMS];
static bool useLogScore = true;
for (long k = 0; k < nItems; ++k) {
    if (items[k].profit <= 0 || items[k].weight <= 0) {
        useLogScore = false;              // xem chính sách zero bên dưới
        break;
    }
}
if (useLogScore) {
    for (long k = 0; k < nItems; ++k) {
        logProfit[k] = log((double)items[k].profit);   // KHÔNG floor
        logWeight[k] = log((double)items[k].weight);
    }
}
```

`pack()` — thay vòng `pow_d_end[]` (`:124-130`) bằng log tính **1 lần/gọi pack**:

```cpp
static double log_d_end[MAX_CITIES];
for (int i = 0; i < tourLen; ++i) {
    int u = tour[i];
    double d_end = max(end_dist - distance_accumulated[u], 1e-12);
    log_d_end[u] = log(d_end);
}
```

Trong mỗi attempt, thay `:132-139`:

```cpp
for (int it = 0; it < tour_items_count; ++it) {
    int j = tour_items[it];
    int node = ...;
    if (useLogScore) {
        double key = 0.0;
        if (theta != 0.0) key -= theta * logProfit[j];
        if (delta != 0.0) key += delta * logWeight[j];
        if (gamma != 0.0) key += gamma * log_d_end[node];
        item_scores[it] = {key, j};
    } else {
        // fallback: đúng baseline :135-136 (vẫn cần pow_d_end[node])
        double s = -pow((double)items[j].profit, theta) /
                   (pow((double)items[j].weight, delta) * pow_d_end[node]);
        item_scores[it] = {s, j};
    }
}
```

> Khi fallback, vòng `pow_d_end[]` (`:125-130`) phải được giữ lại — mất lợi ích tốc độ, đổi lấy correctness.

**Công thức đúng dấu:** đặt

```
key = δ·log w + γ·log D − θ·log p
M   = p^θ / (w^δ · D^γ) = exp(−key)
s   = −M            = −exp(−key)      (baseline :135-136)
```

`s` càng âm (M càng lớn) càng đứng đầu → M lớn ⇔ `key` nhỏ → **sort `key` tăng dần là đúng**. (Không phải `s = -exp(key)`.)

**Chính sách zero-value — không coi floor là phép biến đổi tương đương:**

`log(max(x, 1e-300))` **không** tương đương baseline. Với `w=0, δ>0` baseline có `S=p^θ/(0^δ·D^γ)=+∞` ⇒ mọi item dạng này đều `s=-∞` và **tie**; sau floor chúng trở thành các giá trị hữu hạn, bị phân biệt theo `p, D` → thứ tự đổi. Tương tự `p=0` (baseline `s=-0`) bị tách thành nhiều giá trị khác nhau.

Hành vi zero còn **phụ thuộc hệ số rút ngẫu nhiên từng attempt**:
- `pow(0,0)=1` nhưng `pow(0,δ>0)=0` ⇒ `w=0` chỉ cho `s=-∞` khi `δ>0`;
- `pow(0,0)=1` nhưng `pow(0,θ>0)=0` ⇒ `p=0` chỉ cho `s=-0` khi `θ>0`;
- `p=0, w=0, θ>0, δ>0` ⇒ `0/0 = NaN` (baseline đã UB).

Vì hệ số đổi mỗi attempt, **không thể classify tĩnh trong `packInit()`**:

| điều kiện | hành động |
|---|---|
| `profit>0 && weight>0` mọi item | dùng `log()` trực tiếp (không floor); bỏ hẳn `pow` |
| có item zero | **fallback nguyên vẹn công thức `pow()` baseline** cho instance đó (đúng correctness, mất tốc độ) |
| muốn vẫn nhanh (future work) | bucket sort **theo attempt**: `w=0 ∧ δ>0` → đầu (tie `idx`), normal → sort `key`, `p=0 ∧ θ>0` → cuối; `NaN` → reject instance. Cần test riêng, không bật mặc định |

**Fallback chưa đủ để bảo đảm correctness.** Với `p=0, w=0, θ>0, δ>0`, biểu thức cũ cho `0/0 = NaN` → `ItemScore.score = NaN` → comparator của `std::sort` vi phạm strict weak ordering (UB). Phải định nghĩa rõ miền instance hợp lệ:

| trường hợp | xử lý |
|---|---|
| instance bảo đảm `p>0, w>0` | dùng log path; không cần fallback |
| có `p=0` XOR `w=0` | fallback `pow()` (có ý nghĩa toán học) |
| có item `p=0 ∧ w=0` | **reject instance ở `packInit()`** hoặc gán score = `+INF` deterministic (xếp cuối) rồi sort riêng — không để NaN lọt vào comparator |

Thêm guard cho phép chuẩn hóa (`:122`):

```cpp
double sum = theta + delta + gamma;
if (!(sum > 0.0)) { theta = delta = gamma = 1.0 / 3.0; }
else { theta /= sum; delta /= sum; gamma /= sum; }
```

Park–Miller (`ran01`, §2.7) với seed hợp lệ không sinh 3 số 0 cùng lúc, nhưng guard rẻ và tránh `0/0`. Lưu ý nhánhguard này **đổi RNG/attempt** so với baseline chỉ trong trường hợp thoái hóa (baseline đã chia cho 0).

`theta/delta/gamma` bằng 0 thì bỏ hẳn số hạng tương ứng (tránh `0 × -inf` nếu sau này bật bucket path). Giữ nguyên 3 lần gọi `ran01` mỗi attempt (`:118-120`) với **cùng kiểu state và công thức** (§2.7). Chỉ khác làm tròn FP → có thể đảo item gần tie.

### 2.3 Sparse Best Packing — lưu chỉ số, không memcpy nItems

Chỉ **buffer chỉ số** là static dùng lại; **bộ đếm và nghiệm tốt nhất là local, reset mỗi lời gọi**:

```cpp
static int best_picked_idx[MAX_ITEMS];   // buffer dùng lại

Packing pack(...) {
    int    best_picked_cnt   = 0;        // reset — BẮT BUỘC
    long   best_profit       = 0;
    long   best_total_weight = 0;
    ...
    if (total_profit > best_profit) {
        best_profit = total_profit;
        best_picked_cnt = num_picked;
        memcpy(best_picked_idx, picked_items, num_picked * sizeof(int));
        best_total_weight = total_weight;
    }
```

Nếu các biến này là `static` mà không reset: lần gọi không có attempt nào profit dương sẽ materialize lại 100 item của lần trước dù `best_profit = 0`.

Khi return, materialize 1 lần (giữ API `Packing.picked` mà `optional.cpp:80/106`, `main.cpp:243/265` dùng):

```cpp
memset(best.picked, 0, nItems);
for (int p = 0; p < best_picked_cnt; ++p) best.picked[best_picked_idx[p]] = true;
best.totalProfit = best_profit;
best.totalWeight = best_total_weight;   // bỏ vòng :272-275
```

**Hiệu ứng có điều kiện:** sparse tốn `4r` byte copy (`sizeof(int)`) thay vì `m` byte (`sizeof(bool)=1`) → chỉ thắng rõ khi `r < m/4`. Phải benchmark; nếu `r` lớn, giữ `memcpy` dense cũ.

**Cross-file (làm sau):** `optional.cpp:64` cấp phát `ants×nItems` bytes, `:80/:106` memcpy 2× nItems/kiến/gen → đổi sang `cnt[ants] + idx[ants][...]` với cùng nguyên tắc reset.

### 2.4 Cache Edge Distance — bản đã sửa correctness

Định nghĩa thống nhất:

```
active_gap[s] = d(A[s], A[s+1])     (s = 0..num_active-2)
head_gap      = d(0, A[0])
→ cạnh đi VÀO A[s] = (s == 0) ? head_gap : active_gap[s-1]
```

Hai mảng có **số phần tử hợp lệ khác nhau**: `active_indices[0..num_active-1]` (K phần tử) nhưng `active_gap[0..num_active-2]` (K−1 phần tử). Đây là nguồn gốc lỗi off-by-one trước đây.

```cpp
static int active_gap[MAX_CITIES];
static int head_gap;
static int d_prev_node, d_node_next, d_prev_next;  // context prune/insert
static int oldK;   // num_active TRƯỚC insert; giữ tới lúc accept/reject
static bool station_active[MAX_CITIES];            // thay weight==0 (§2.1)
```

Mọi biến ở trên là mutable → nằm trong `PackWorkspace` nếu song song (§2.7).

`head_gap` tính **1 lần/gọi pack**, trước vòng attempt (thay `:148`):

```cpp
head_gap = distance(0, dest_node);
```

**Khởi tạo mỗi attempt** (thay `:145-150`):

```cpp
oldK = num_active = 1;
active_indices[0] = tourLen - 1;
station_active_pos[dest_node] = 0;
station_active[dest_node] = true;      // DEST luôn active ngay từ đầu
prefix_time[0] = head_gap * inv_vmax;
prefix_weight[0] = 0;
current_total_time = prefix_time[0];
```

**Xác định station mới** — thay điều kiện `weight_accumulated[node] == 0` (`:161`) bằng cờ, vì item zero-weight không làm `weight_accumulated` đổi:

```cpp
bool is_new_station = (node != dest_node) && !station_active[node];
```

Cờ được set ở lúc insert (§2.4), clear ở rollback và ở reset cuối attempt (§2.5).

**Trước insert — tính prune & lưu cạnh bị thay thế:**

```cpp
int prev_st = (insert_pos == 0) ? 0 : tour[active_indices[insert_pos - 1]];
int next_st = tour[active_indices[insert_pos]];
d_prev_node = distance(prev_st, node);
d_node_next = distance(node, next_st);
d_prev_next = (insert_pos == 0) ? head_gap : active_gap[insert_pos - 1];
int geom_detour = d_prev_node + d_node_next - d_prev_next;   // thay :172-173
if (geom_detour * inv_vmax + (w * dist_dest) * inv_vmax_sq > slack + EPSILON)
    continue;                                               // thay :174-176
```

**Insert station mới** — indices dịch từ `oldK`, gap dịch từ `oldK-1`:

```cpp
oldK = num_active;
for (int s = oldK; s > insert_pos; --s) {          // K phần tử
    active_indices[s] = active_indices[s - 1];
    station_active_pos[tour[active_indices[s]]] = s;
}
for (int s = oldK - 1; s > insert_pos; --s) {      // K−1 phần tử
    active_gap[s] = active_gap[s - 1];
}
active_indices[insert_pos] = p;
station_active_pos[node] = insert_pos;
station_active[node] = true;
active_gap[insert_pos] = d_node_next;
if (insert_pos == 0) head_gap = d_prev_node;
else                 active_gap[insert_pos - 1] = d_prev_node;
num_active = oldK + 1;
```

> Ví dụ `K=3`, `insert_pos=1`: indices dịch `2←1`, rồi `3←2` → `[A,X,B,DEST]`; gap dịch `2←1` → đủ 3 gap. Trường hợp `K=1`, `insert_pos=0`: vòng indices chạy `1←0`, vòng gap không chạy → `[X,DEST]`, `head_gap=d(0,X)`, `gap[0]=d(X,DEST)`. DEST không bị ghi đè.

**Station đã tồn tại** (`:185-190`): `insert_pos = station_active_pos[node]`; không đổi geometry/gap, chỉ cộng weight.

**Suffix sweep** — dùng cạnh đi vào, áp dụng cho **cả 2 nhánh**:

```cpp
for (int s = start_s; s < num_active; ++s) {
    int curr = tour[active_indices[s]];
    double speed = maxSpeed - nu * weight_so_far;
    int d = (s == 0) ? head_gap : active_gap[s - 1];
    t_time += d / speed;
    if (t_time - EPSILON > maxTime) { violate = true; break; }
    weight_so_far += weight_accumulated[curr];
    temp_prefix_time[s] = t_time;
    temp_prefix_weight[s] = weight_so_far;
}
```

(Khi `s = insert_pos` của station mới, `active_gap[s-1]` vừa được set thành `d_prev_node` — đúng cạnh `A[s-1]→node`. Khi `s = insert_pos+1` của station cũ, `active_gap[s-1] = active_gap[insert_pos]` — đúng cạnh `node→A[insert_pos+1]`.)

**Rollback** (nhánh `violate` `:243`, sau `weight_accumulated[node] -= w`): dịch ngược **toàn bộ** cả hai mảng, không chỉ 1–2 phần tử:

```cpp
if (is_new_station) {
    for (int s = insert_pos; s < oldK; ++s) {          // indices
        active_indices[s] = active_indices[s + 1];
        station_active_pos[tour[active_indices[s]]] = s;
    }
    for (int s = insert_pos; s < oldK - 1; ++s) {      // gap
        active_gap[s] = active_gap[s + 1];
    }
    if (insert_pos == 0) head_gap = d_prev_next;
    else                 active_gap[insert_pos - 1] = d_prev_next;
    station_active[node] = false;
    station_active_pos[node] = -1;
    num_active = oldK;
}
```

Lỗi rollback cũ chỉ phát sinh ở item **sau** item bị reject (gap lệch so với indices) — vì vậy bắt buộc có assert (§4.5) và test chuyên biệt (§5.5).

Prune `:173`: `d_prev_node = distance(prev_st, node)` và `d_node_next = distance(node, next_st)` **vẫn gọi `distance()`** (2 sqrt); chỉ `d_prev_next` lấy từ cache ⇒ tiết kiệm **1 sqrt** cho mỗi candidate station mới, không phải 3. Lợi ích lớn hơn nằm ở suffix sweep `:219-228`: mỗi item giờ đọc `active_gap[s-1]` thay vì gọi `distance()` cho từng cạnh (k cạnh/item). `dist_to_dest[u]` (`:91`) đã cache, giữ nguyên. Không dùng bảng all-pairs (`~4.6 GB`) hay `unordered_map<pair>` (hash nuốt lợi ích sqrt).

### 2.5 Sparse Reset — giữ nguyên baseline

**Không** thêm `dirty_prefix`. Sparse reset hiện tại (`:259-265`) đã đúng vì:
- `prefix_time[0]/prefix_weight[0]` được khởi tạo lại mỗi attempt (`:148-149`);
- các vị trí active khác được tính lại trước khi đọc sau mỗi thay đổi cấu trúc;
- vùng ngoài `num_active` không bao giờ bị đọc;
- một vị trí prefix có thể bị ghi nhiều lần trong cùng attempt → dirty-list phải xử lý trùng lặp / nguy cơ tràn buffer.

**Reset cuối attempt** — mở rộng vòng reset có sẵn (`:264-266`) để phản ánh đúng trạng thái active kể cả với item zero-weight:

```cpp
for (int p = 0; p < num_picked; ++p) tmp_packing[picked_items[p]] = false;
for (int s = 0; s < num_active; ++s) {
    int u = tour[active_indices[s]];
    weight_accumulated[u] = 0;
    station_active[u] = false;
    station_active_pos[u] = -1;
}
```

Việc lưu `best_total_weight` từ `total_weight` (`:232`) thuộc §2.3, không liên quan prefix.

### 2.6 Memory Layout — thử nghiệm, không mặc định nhanh hơn

Vòng greedy `:153` đọc ngẫu nhiên `items[j]`, `logProfit[j]`, `logWeight[j]`. Ghép payload vào record được sort:

```cpp
struct ScoredItem {
    double key;
    long   profit, weight;
    int    idx, node;
    bool operator<(const ScoredItem& o) const {
        return key != o.key ? key < o.key : idx < o.idx;
    }
};
static ScoredItem scored[MAX_ITEMS];
```

**Trade-off bắt buộc phải đo:** record 16 → 32/40 byte ⇒ sort di chuyển nhiều byte hơn, cache chứa ít phần tử hơn; đổi lại greedy đọc tuần tự. Nếu `std::sort` là bottleneck thì refactor này có thể **chậm đi**. Chỉ giữ nếu benchmark §3 bước 5 chứng minh. Gom `active_indices/prefix_time/prefix_weight` thành `ActiveStation[]` cũng cùng nguyên tắc.

### 2.7 Reuse Workspace — đổi API, không trả static theo giá trị

`static Packing g_pack_result; return g_pack_result;` **không** giảm copy (return-by-value vẫn copy struct lớn), lại mất NRVO của local và không an toàn đa luồng. Thiết kế:

```cpp
struct PackWorkspace {
    // MỌI buffer đều là std::vector trên HEAP, resize() 1 lần lúc init.
    // Không dựng struct chứa hàng chục mảng MAX_ITEMS/MAX_CITIES trên stack.
    vector<int>    tour_items, picked_items, best_picked_idx;   // MAX_ITEMS
    vector<ItemScore> item_scores;                              // MAX_ITEMS
    vector<char>   tmp_packing;                                 // MAX_ITEMS
    vector<int>    seen_stamp;  int cur_stamp = 0;              // MAX_CITIES, §2.1
    // hình học tour (ghi mỗi lời gọi pack)
    vector<int>    tour_pos, dist_to_dest;                      // MAX_CITIES
    vector<double> distance_accumulated, log_d_end, pow_d_end;  // MAX_CITIES
    // active station (§2.4)
    vector<int>    active_indices, station_active_pos, active_gap; // MAX_CITIES
    vector<char>   station_active;                              // MAX_CITIES
    vector<int64_t> weight_accumulated, prefix_weight, temp_prefix_weight;
    vector<double> prefix_time, temp_prefix_time;
    int head_gap = 0, d_prev_node = 0, d_node_next = 0,
        d_prev_next = 0, oldK = 0;
    // tuỳ chọn: vector<ScoredItem> scored;  (§2.6)
    long rngState = 1910;   // CÙNG KIỂU với ran01(long*) — xem bên dưới

    void init(long maxItems, long maxCities, long seed) {
        tour_items.resize(maxItems); picked_items.resize(maxItems);
        best_picked_idx.resize(maxItems); item_scores.resize(maxItems);
        tmp_packing.assign(maxItems, 0);
        seen_stamp.assign(maxCities, 0);
        tour_pos.resize(maxCities); dist_to_dest.resize(maxCities);
        distance_accumulated.resize(maxCities); log_d_end.resize(maxCities);
        pow_d_end.resize(maxCities);
        active_indices.resize(maxCities); station_active_pos.resize(maxCities);
        active_gap.resize(maxCities); station_active.assign(maxCities, 0);
        weight_accumulated.resize(maxCities); prefix_weight.resize(maxCities);
        temp_prefix_weight.resize(maxCities);
        prefix_time.resize(maxCities); temp_prefix_time.resize(maxCities);
        rngState = seed;
    }
};

void pack(const int* tour, int tourLen, Packing& result, PackWorkspace& ws);
```

**Bộ nhớ:** mỗi workspace chiếm nhiều MB với instance hàng trăm nghìn item. Chỉ cấp **theo số tác vụ chạy đồng thời**, không theo tổng số ant; các ant tuần tự dùng lại cùng workspace. Đo RAM thực tế (§5).

- **Chuyển toàn bộ mutable state vào `ws`**: mọi buffer từng là `static` ở `:64-79` cộng các buffer mới ở §2.1-§2.4. Nếu còn sót global/static mutable nào thì API mới **chưa thread-safe**.
- **RNG — đừng đổi kiểu vội** (`helper.cpp:24`): chữ ký là `double ran01(long *idum)`, Park–Miller với `long` (32-bit trên MSVC). Không đổi sang `uint64_t*`. Quy trình:
  1. Giữ nguyên `long seed` global và chuỗi `ran01(&seed)` trong bản single-thread để A/B bit-exact với baseline.
  2. Chỉ sau khi A/B đạt, chuyển sang `long rngState` trong workspace, khởi tạo từ `params.seed` (+ id nếu tách theo ant).
  3. Tách RNG theo ant/thread **làm đổi chuỗi số** so với baseline dù cùng seed tổng → đây là thay đổi hành vi, phải đo lại chất lượng.
- `result` truyền qua tham chiếu → tái sử dụng, không trả struct lớn, giữ NRVO không còn vấn đề.
- Cập nhật call site: `ant.cpp` (`solution_cost()`) và `optional.cpp:73/:100`; mỗi ant có một workspace riêng.
- `optional.cpp:62` `pre_seq.assign(ants*MAX_CITIES)` → workspace capacity cố định.
- `pack_soft()` (`../../packing-optimize/packing.cpp:282`) nếu merge sau này cần workspace riêng hoặc đảm bảo không gọi lồng.

### 2.8 Precompute Constants — tính một lần

| Giá trị | Hiện tại | Sau |
|---|---|---|
| `nu` | `packInit():51` | giữ nguyên |
| `inv_vmax`, `inv_vmax_sq` | `pack():113-114` | `static` tính trong `packInit()` |
| `log(profit)`, `log(weight)` | — | `packInit()` (§2.2) |
| `log(d_end)` | `pow()` mỗi attempt `:128` | 1 lần/gọi pack (§2.2) |
| `distance(0, dest_node)` | `:148` | cache `head_gap` (§2.4) |
| `EPSILON = 1e-9` | local `:113` | `static constexpr double EPS = 1e-9;` |

### 2.9 Lower-bound pruning — có thể loại nhầm item (ƯU TIÊN CAO NHẤT)

Prune O(1) ở `:169-176` / `:187-189`:

```cpp
double min_dt = geom_detour * inv_vmax + (w * dist_dest) * inv_vmax_sq;
if (min_dt > slack + EPSILON) continue;
```

ngầm dùng **bất đẳng thức tam giác**: `dist_to_dest[u] <= (cạnh còn lại của tour)`. Nhưng `distance(int,int)` (`thopproblem.cpp:97-106`) là `lround(sqrt(...))` — **không còn là metric**. Phản ví dụ thẳng hàng `A=(-4,-4), B=(-3,-3), C=(-2,-2)`:

```
d(A,B)=1, d(B,C)=1, d(A,C)=3   →   d(A,C) > d(A,B)+d(B,C)
```

Hệ quả `dist_to_dest[node]` có thể **lớn hơn** tổng khoảng cách thực của suffix tour → lower bound bị đẩy quá cao → prune item thực ra feasible. Ngoài ra `geom_detour = d(prev,node)+d(node,next)-d(prev,next)` có thể **âm** do làm tròn (bound sai về phía lạc quan, không gây prune nhầm nhưng làm prune mất tác dụng).

Đây là lỗi **có trong baseline**, không phải do `active_gap`.

**Kế hoạch sửa:**
1. Thêm chế độ `--prune 0|1` (mặc định `0` cho A/B): `prune=0` bỏ hoàn toàn 2 nhánh `continue`, dùng kiểm tra thời gian đầy hạn trong suffix sweep làm oracle.
2. Với `prune=1`, chỉ bật sau khi có **chứng minh** bound đúng cho `lround(sqrt)` — hoặc thay lower bound bằng khoảng cách **suffix thực của chính đường active** (các `active_gap[s]` đã cache ở §2.4), không dùng `dist_to_dest`.
3. Khi tính `geom_detour`, clamp `max(0, geom_detour)` để tránh detour âm; ghi rõ đây là heuristic, không phải bound chặt.
4. Debug: với mọi item bị prune, log lại rồi chạy lại packing với `prune=0` cùng attempt (cùng `rngState`) để kiểm tra item đó có thực sự infeasible không (pruning oracle, §5).

### 2.10 Integer overflow trên MSVC (ƯU TIÊN CAO NHẤT)

MSVC trên Windows 64-bit vẫn dùng `long` **32-bit**. Baseline:

```cpp
long w = items[j].weight;          // :154
int  dist_dest = dist_to_dest[node];
double min_dt = (w * dist_dest) * inv_vmax_sq;   // :175/:188
```

Phép nhân `w * dist_dest` là **int 32-bit** trước khi ép sang `double`. Ví dụ `100000 × 33810 = 3.381e9 > INT32_MAX (2.147e9)` → tràn, `min_dt` sai → prune nhầm hoặc chấp nhận sai. Tương tự `total_weight + w`, `total_profit += profit`, cộng `distance` có thể tràn.

Sửa tối thiểu và hệ thống:

```cpp
double min_dt = static_cast<double>(w)
              * static_cast<double>(dist_dest) * inv_vmax_sq;
```

Đồng thời đổi kiểu dữ liệu: `totalProfit`, `totalWeight`, `weight_accumulated`, `prefix_weight`, `temp_prefix_weight` → `int64_t`; `Packing::totalProfit/totalWeight` → `int64_t`; mọi cộng dồn khoảng cách dùng `double`. Biên dịch với `/W4 /WX` (MSVC) và chạy UBSan/ASan trên Linux (§5).

## 3. Thứ tự triển khai + checklist

```
[x] 0. CORRECTNESS — Pruning safety (§2.9)
       Kết luận: FAIL (8 false prune) → ĐÃ XÓA cờ/code prune khỏi implementation.
[ ] 0b. CORRECTNESS — Overflow (§2.10)
       static_cast<double> trước phép nhân; int64_t cho profit/weight; UBSan/ASan.
[ ] 0c. CORRECTNESS — City mapping & zero-value (§2.1/§2.2)
       Validate nodes[] trùng/âm, item city tồn tại; reject p=0 ∧ w=0; guard sum=0.
[ ] 1. Log-score Caching
       Chỉ bật log path khi p>0,w>0; A/B RNG sequence single-thread TRƯỚC khi tách seed.
[ ] 2. Sparse Best Packing
       Reset best_picked_cnt/best_profit/best_total_weight mỗi lời gọi;
       benchmark sparse (4r) vs dense (m).
[ ] 3. Active Edge Distance Cache
       Dùng bản insert/sweep/rollback đã sửa ở §2.4; bật assert (§4.5).
[ ] 4. CSR Filtering
       Benchmark riêng full tour và partial tour; xử lý tie + city ID 1-based + dedup city trùng.
[ ] 5. Benchmark riêng từng tối ưu
       Đo sort / scoring / distance / feasibility riêng, không chỉ tổng pack().
[ ] 6. Memory Layout và Workspace
       Chỉ refactor sau khi có profile; workspace vector trên heap, cấp theo concurrency.
```

Mỗi bước chạy A/B cùng seed trước khi sang bước kế tiếp. Không gộp nhiều thay đổi vào cùng một lần đo.

## 4. Invariant phải giữ

1. **RNG**: đúng 3 lần gọi `ran01` mỗi attempt, trước khi sort, **cùng kiểu `long` và công thức Park–Miller** (`helper.cpp:18-34`). Không rút thêm. Bản A/B single-thread giữ nguyên `seed` global; chỉ tách `ws.rngState` sau khi đã khớp baseline.
2. **Capacity hard**: `total_weight + w > capacity ⇒ continue` (`:155`) giữ nguyên.
3. **Time feasibility**: `t_time - EPSILON <= maxTime` trước khi accept (`:223`).
4. **Sparse ↔ dense**: `sum(picked[j] ? w_j : 0) == best.totalWeight`; `best_picked_cnt == 0` khi `best_profit == 0`.
5. **Active gap** (cạnh đi vào!):
   ```cpp
   #ifdef DEBUG
   assert(head_gap == distance(0, tour[active_indices[0]]));
   for (int s = 0; s < num_active - 1; ++s)
       assert(active_gap[s] == distance(tour[active_indices[s]],
                                        tour[active_indices[s + 1]]));
   #endif
   ```
   assert sau **mỗi** insert, mỗi rollback, và mỗi accept item.
6. **Station state**: DEST được set active ở đầu attempt; `is_new_station = (node != dest_node) && !station_active[node]`; cờ set lúc insert, clear lúc rollback và cuối attempt cùng `weight_accumulated`/`station_active_pos = -1`. Không suy từ `weight == 0`.
7. **City map**: mảng map kích thước `maxCityId+1` (ID **1-based**), khởi tạo `-1`; assert `0 <= city <= maxCityId` tại mọi truy cập; city cuối `== nCities` phải map được; ID không liên tục → hash map.
8. **CSR dedup**: mỗi city trong tour góp item **đúng 1 lần** kể cả khi tour lặp city (`seen_stamp`), khớp `in_tour[]` boolean của baseline.
9. **Không gọi lồng** `pack()`/`pack_soft()` nếu dùng chung workspace.
10. **Log-score**: `useLogScore == true` chỉ khi mọi `profit>0 && weight>0`; ngược lại đi fallback `pow()`; item `p=0∧w=0` bị reject hoặc xếp cuối deterministic — **không bao giờ để NaN vào comparator**.
11. **Pruning**: **không còn tồn tại trong code** — mọi item đều đi qua kiểm tra thời gian đầy hạn trong suffix sweep. Không đưa lower-bound prune trở lại khi chưa có bound đúng cho `lround(sqrt)` (§2.9).
12. **Số học**: mọi phép nhân `w × dist`, cộng profit/weight/khoảng cách trước khi ép `double` đều dùng `int64_t` hoặc `double`; không còn phép nhân `int×int` có thể vượt `2^31-1`.

## 5. Test plan

0. **Kiểm tra correctness trước mọi benchmark** (bảng cuối §5).
1. **Smoke**: build + chạy `--ptries 1/20` trên `a280`, output parse được.
2. **Bit-A/B cho phần không đổi FP**: cùng seed, so `Best objective` baseline vs bản vá constants/reset → phải bằng nhau; thêm so sánh **chuỗi RNG** (`ran01` trực tiếp, cùng `long seed`) để chứng minh không lệch chuỗi số.
3. **Benchmark full vs partial tour** cho CSR (§1): nếu full tour không nhanh hơn → bỏ CSR hoặc giữ chỉ cho partial.
4. **Tie-stress**: nhiều item cùng city/profit/weight → thứ tự ổn định giữa các build mới; so gap `best_cost / compute_upper_bound()` thay vì so bit.
5. **Unit test `active_gap`** (tour nhỏ, đối chiếu trực tiếp):

   | test | điều cần xác nhận |
   |---|---|
   | chèn đầu (`q=0`, K=1) | `head_gap`, `gap[0]`, DEST không mất |
   | chèn giữa | thứ tự `active_indices`, toàn bộ gap (assert §4.5) |
   | chèn ngay trước DEST | không mất DEST, gap cuối đúng |
   | reject sau chèn | rollback hoàn toàn indices + gap + `station_active` |
   | nhiều item cùng city | không tạo station trùng |
   | không item khả thi | packing rỗng, cnt = 0, weight = 0 |
   | 2 lần gọi `pack()` liên tiếp | không giữ nghiệm cũ (lỗi #4) |
   | item zero-weight/zero-profit | không NaN, station state đúng, đi fallback `pow()` |
   | city ID cuối (`id == nCities`) | map không OOB, item của city đó được lấy |
   | tour có city lặp | mỗi item chỉ thu thập 1 lần (so count với baseline) |
   | mọi tổ hợp `p=0/w=0` × `θ,δ ∈ {0, >0}` | fallback đúng ordering/NaN baseline |
   | 2 `PackWorkspace` chạy xen kẽ | không chia sẻ buffer mutable hay RNG state |

   Ngoài assert cấu trúc, chạy một hàm đánh giá **độc lập gọi trực tiếp `distance()`** sau mỗi accept/reject rồi so với thời gian từ `active_gap` — phát hiện lỗi mà assert cấu trúc bỏ sót. Chạy 100 seed trên dsj1000.

   Đã có kiểm tra **mô phỏng** 36.750 + 5.930 trường hợp insert/rollback ngẫu nhiên trên danh sách active 1–49 phần tử (Python/độc lập, chỉ mô phỏng thao tác mảng, chưa build C++) → thứ tự station và khoảng cách cạnh được giữ. Điều này **không thay thế** unit test C++ và kiểm tra feasibility đầy đủ.
6. **Profile từng phần** trên pla33810_10: đo riêng `sort`, `scoring`, `distance/sweep`, `feasibility`, `copy`. Mục tiêu 40–60% **của pack()** chỉ được xác nhận sau khi có số đo này; tổng search kỳ vọng ~9% nếu pack giảm 50%.
7. **Checker**: `best_solution.packing` feasible.
8. **So sánh LS đúng cách** (sửa lỗi #5): so sánh **cùng chế độ LS**, baseline vs optimized:

   | baseline | optimized | tiêu chí |
   |---|---|---|
   | `LS=0` | `LS=0` | tương đương theo chính sách test (cùng seed) |
   | `LS=1` | `LS=1` | tương đương theo chính sách test (cùng seed) |

   Không yêu cầu `LS=0` và `LS=1` cho cùng một nghiệm — LS thay đổi tour, packing và objective.

9. **Bộ kiểm tra correctness bổ sung** (chạy trước khi benchmark hiệu năng):

   | kiểm tra | mục đích |
   |---|---|
   | **Pruning oracle** (`--prune 0` vs `1`, cùng RNG) | phát hiện item feasible bị lower bound loại nhầm; log mọi item bị prune rồi đánh giá lại bằng full time check |
   | **UBSan / ASan** (build Linux) | phát hiện overflow `w×dist`, OOB city map, lỗi bộ nhớ workspace |
   | **City mapping validation** | ID âm/trùng trong `nodes[]`, item trỏ city không tồn tại, city cuối `== nCities` |
   | **RNG sequence A/B** | so sánh từng giá trị `ran01` giữa baseline và bản single-thread; chỉ tách seed sau khi khớp |
   | **Independent evaluator** | tính lại `totalTime`, `totalProfit`, `totalWeight` của packing bằng hàm độc lập, so với `Packing` trả về |
   | **Workspace memory benchmark** | đo RAM thực tế với 1/2/4/10 workspace đồng thời trên pla33810 |

## 6. Rủi ro

- **Pruning sai (đã xử lý)**: `lround(sqrt)` không thỏa tam giác → 8 false prune tái hiện được → **xóa hoàn toàn code/cờ prune**; chỉ đưa lại khi có chứng minh toán học (§2.9).
- **Overflow MSVC (cao nhất)**: `long` 32-bit, `w × dist_dest` tràn trước khi ép `double` → sai `min_dt`, prune sai (§2.10).
- **active_gap rollback**: đã sửa theo §2.4, nhưng vẫn là đoạn dễ sai nhất → assert + unit test bắt buộc trước khi tin kết quả.
- **Zero-value log-score**: floor `1e-300` làm đổi thứ tự, không dùng; validate trong `packInit()`, fallback `pow()` khi `p=0` XOR `w=0`, reject/xếp cuối deterministic khi cả hai bằng 0 — nếu không, NaN phá strict weak ordering của `std::sort` (§2.2).
- **RNG**: `ran01(long*)` là Park–Miller 32-bit; đổi sang `uint64_t` hoặc tách seed theo ant làm lệch chuỗi so với baseline → A/B single-thread trước, tách sau (§2.7).
- **Workspace RAM**: mỗi workspace chứa nhiều MB buffer; cấp theo số tác vụ đồng thời, không theo tổng số ant (§2.7).
- **CSR full tour**: có thể chậm hơn baseline do mất locality theo `j` → benchmark, đừng bật mặc định; nhớ dedup city trùng.
- **City ID 1-based**: condition biên phải là `city <= maxCityId`, mảng `maxCityId+1`; kiểm tra city cuối trước khi benchmark.
- **std::sort không stable**: tie-break `idx` chỉ deterministic, không khớp baseline.
- **ScoredItem lớn hơn**: sort có thể chậm đi; benchmark trước khi giữ.
- **Sparse copy**: chỉ thắng khi `r < m/4` (với `sizeof(bool)=1`).
- **Song song**: nếu bật OpenMP, **mọi** mutable state (kể cả `seen_stamp`, `head_gap`, `oldK`, RNG) phải nằm trong `PackWorkspace` riêng; global/static sót lại làm API mất thread-safe.
- **Phạm vi cải thiện**: packing ~18% search; dù tối ưu hoàn hảo cũng không thay thế được việc tối ưu tour construction (~81%). Suffix sweep vẫn O(q·k)/attempt — cần incremental feasibility evaluation để scale thực sự, nhưng **không chỉ tính lại cạnh 2-opt đổi**: thứ tự lấy item đổi làm trọng lượng tích lũy trên toàn đoạn đảo ngược thay đổi, nên thời gian các cạnh bên trong cũng đổi.

## 7. Kết luận triển khai

Giữ nguyên phần `active_gap` (insert/sweep/rollback đã sửa và đã qua mô phỏng) và bộ test hiện tại. **Ưu tiên 0 (correctness): pruning safety + overflow + city mapping + zero-value/RNG.** Sau đó ba tối ưu overhead đầu tiên: **Log-score Caching → Active Edge Distance Cache → Sparse Best Packing**. Chưa refactor Memory Layout trước khi có profiling (record lớn có thể làm `std::sort` chậm đi). Chạy đủ bộ kiểm tra §5.9 (pruning oracle, UBSan/ASan, RNG A/B, independent evaluator, workspace RAM) trước khi benchmark.

Hướng nghiên cứu tiếp theo (định nghĩa lại cho đúng): **incremental feasibility evaluation — tái sử dụng những phần của tour có trạng thái tải trọng và chi phí di chuyển không đổi, đồng thời cập nhật những đoạn chịu ảnh hưởng bởi thay đổi tour hoặc packing plan.** Đây không bảo đảm giảm xuống O(log n).

## 8. Trạng thái triển khai (2026-11-21)

Đã sửa trực tiếp `src/esaco/packing/packing.cpp`, `problem/thopproblem.cpp`, `main.cpp`, `daemon_actions/optional.cpp`.

**Cờ CLI mới** (giữ nguyên RNG/seed global, chưa tách theo ant):

| cờ | mặc định | ý nghĩa |
|---|---|---|
| ~~`--prune 0\|1`~~ | — | **ĐÃ XÓA** (false prune, xét nghiệm verification) |
| `--logscore 0\|1` | `1` | log-space score; tự tắt nếu có `profit<=0` hoặc `weight<=0` |
| `--sparse 0\|1` | `1` | lưu chỉ số item thay vì memcpy nItems |
| `--edgecache 0\|1` | `1` | cache cạnh active station (incoming-edge + rollback đầy đủ) |
| `--csr 0\|1` | `0` | đi CSR bucket; tắt mặc định vì full tour không nhanh hơn |

**Đã validate:**
- `--logscore 0 --sparse 0 --edgecache 0 --csr 0` (sau khi xóa prune) vẫn tái tạo **bit-exact** output baseline trên pr107/dsj1000 (instance có prune không kích hoạt). Trên instance degenerate `maxTime=8`, bản mới lấy lại profit 1402 thay vì 1392 của bản có prune — đúng như oracle dự báo.
- Từng bước logscore / sparse / edgecache A/B cùng seed: sparse và edgecache bit-exact tại cùng iteration; logscore không giảm objective (2 cải thiện, 2 bằng nhau).
- Build `-DPACK_DEBUG` chèn/rollback `active_gap`: 0 assertion failure.
- Smoke 7 thư mục instance: không còn crash (instance `pla85900` có header parse ra 0 city → item city không hợp lệ được **bỏ qua**, không throw).
- dsj1000, `it=300`: pack/gen `3.2ms → 0.5ms` (legacy flags → optimized defaults).

**Chưa làm (đúng §3/§5):** PackWorkspace đầy đủ + RNG tách theo thread, Memory Layout `ScoredItem`, UBSan/ASan, pruning oracle tự động, independent evaluator, benchmark RAM.
