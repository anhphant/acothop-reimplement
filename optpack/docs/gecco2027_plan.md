# Kế hoạch GECCO 2027: C1 / C2 / C3 cho `opt-ver-2`

- **Ngày lập:** 2026-11-30
- **Mốc nộp:** abstract **18/01/2027**, full paper **25/01/2027** (8 trang, không tính tài liệu tham khảo; double-blind). Track đề xuất: ACO-SI (dự phòng ECOM).
- **Mã gốc:** `optpack/src/opt-ver-2` (nhánh `optpack-packing`, commit `8b223f8`).
- **Câu chuyện của bài:** *Tour và packing trong ThOP tương tác hai chiều. Các cấu trúc đánh giá nhanh (Fenwick theo vị trí tour, cận Σd/s²) cho phép khai thác tương tác đó ở quy mô 10⁴–10⁵ thành phố.*
  - **C1:** tối ưu lại route trên tập station, rồi refill.
  - **C2:** giá thời gian λ_T, phản hồi từ packing về tour construction.
  - **C3:** core item pool và surrogate pack, để có nhiều generation hơn.

Mỗi bước dưới đây có: mục tiêu, file cần sửa, phác thảo mã, kiểm thử, **tiêu chí go/no-go** và ước lượng thời gian. Làm theo đúng thứ tự: bước nào rẻ và cho thông tin quyết định thì làm trước.

---

## 0. Chuẩn bị (0.5–1 ngày)

### 0.1 Ký hiệu và mô hình thời gian (khớp với `pack()`)

- Depot là node `0`, đích là `dest = nCities-1`, `dummy = nCities` (chỉ dùng cho pheromone).
- Route station: `0 → A[0] → … → A[a-1] = dest`. Station là thành phố có ít nhất 1 item được lấy. Đích luôn là station cuối.
- `wst[s]` = tổng trọng lượng lấy tại `A[s]`. `Wcum[s] = Σ_{r≤s} wst[r]`.
- Đoạn vào station s: `gap_in[s] = d(A[s-1], A[s])`, với `A[-1] = 0`. Tốc độ trên đoạn đó là `v_max − ν·Wcum[s-1]` (đoạn đầu đi với `v_max`).
- `T = Σ_s gap_in[s] / v_in[s] ≤ maxTime`, `Σ wst ≤ capacity`. Khoảng cách là `distance()` (CEIL_2D, số nguyên).
- **Mọi so sánh với `maxTime` dùng cùng biên như `pack()`:** `REJ = maxTime·(1+1e-9)+1e-9`, `SAFE = maxTime·(1−1e-9)`.

### 0.2 Hạ tầng chung

| Việc | File | Ghi chú |
|---|---|---|
| Cờ CLI mới: `--polish`, `--polish-rounds`, `--lag`, `--lag-alpha`, `--lag-period`, `--lag-omega`, `--budget-sigma`, `--core-kappa`, `--surrogate-topk` | `main.cpp` (struct `Parameter` trong `problem/thopproblem.cpp`) | Mặc định = tắt, để binary mặc định **bit-identical** với `opt-ver-2` |
| Bộ đếm thời gian `[prof]` cho polish, lag, surrogate | `daemon_actions/optional.cpp` | Cùng định dạng với dòng `[prof] it=...` hiện có |
| Script hồi quy | `optpack/scripts/regress_optv2.sh` | Build 2 binary (mới với mọi cờ tắt, và `opt-ver-2` gốc), chạy `--max-generations 30 --seed 10` trên `dsj1000_10_bsc_10_03`, `pla7397_*`, `pla33810_10_bsc_10_03`, rồi `cmp` file `.sol` và các dòng `best` |
| Kiểm khả thi | `optpack/verification/thop_check.py` | Gọi sau mỗi lời giải mới trong chế độ `-DPOLISH_DEBUG` |

**Tiêu chí xong bước 0:** script hồi quy chạy, mọi cờ tắt thì kết quả trùng byte.

### 0.3 Đo đạc nền (chạy nền trong khi code)

- Với `-DPACK_PROF`, đo trên `pla33810_10_{bsc,unc,usw}_10_03` và `pla85900_10_bsc_10_03`, 3 generation. Ghi tỉ lệ thời gian prep / score / sort / greedy. Đây là số liệu cho C3.
- Gom mọi `.sol` tốt nhất đang có (`results/allver_pla33810/`, `results/pla85900_*`, các run dsj1000/pla7397) vào `optpack/verification/best_sols/`. Đây là đầu vào cho C1 offline.

---

## C1. Station route polish + refill

### C1.1 Tool offline `polish` (2 ngày) — bước quyết định

**Mục tiêu:** trả lời "route station của lời giải tốt nhất hiện tại có dư địa không?" mà chưa cần động vào vòng ACO.

**File mới:** `optpack/src/opt-ver-2/tools/polish_main.cpp`. File này `#include` cùng helper, problem và packing như `main.cpp`, nhưng không chạy ACO.

```
usage: polish <instance.thop> <in.sol> <out.sol> [--rounds 3] [--k 10]
1. readData(instance); packInit();
2. đọc .sol: dòng 1 = city id (1-based, theo thứ tự), dòng 2 = item id (1-based)
   → A[] (đổi id sang node index qua cityIdToNodeIdx), picked[]
   → thêm dest vào cuối nếu chưa có
3. P0 = profit, T0 = time (eval_route)
4. station_polish(A, picked, rounds)
5. ghi out.sol; in "P0 P1 gain% T0 T1 a0 a1 ms"
```

### C1.2 `eval_route` và cấu trúc dữ liệu (một phần của C1.1)

**File mới:** `optpack/src/opt-ver-2/ls/station_ls.cpp`

```cpp
struct StationRoute {
    int a;                       // số station (kể cả dest)
    int A[MAX_CITIES];           // node index
    long wst[MAX_CITIES];        // trọng lượng lấy tại A[s]
    long long prof_st[MAX_CITIES];
    double T;                    // thời gian chính xác
    long W; long long P;
    // dẫn xuất, cập nhật bằng rebuild():
    double v_in[MAX_CITIES];     // tốc độ trên đoạn vào s
    double gap_in[MAX_CITIES];
    double G[MAX_CITIES];        // ∂T/∂w khi thêm w tại s = ν·Σ_{r>s} gap_in[r]/v_in[r]^2
};
void rebuild(StationRoute& R);   // O(a): forward tính v_in/T, backward tính G
```

Kiểm tra: `eval_route` trên mọi `.sol` trong `best_sols/` phải cho đúng `time` của `thop_check.py`, sai số < 1e-6.

### C1.3 Route-LS có tính tải (2–3 ngày)

Thứ tự move, từ rẻ đến đắt:

1. **Or-opt-1/2/3 (dời chuỗi station).** Dời chuỗi `[i..i+l-1]`, nặng `w_seg`, sang giữa `j` và `j+1`.
   - Phần hình học: `Δd = (−d(A[i-1],A[i]) − d(A[i+l-1],A[i+l]) + d(A[i-1],A[i+l]))` + `(−d(A[j],A[j+1]) + d(A[j],A[i]) + d(A[i+l-1],A[j+1]))`.
   - Phần tải: nếu `j > i`, mọi đoạn giữa i và j nhẹ đi `w_seg`, còn chuỗi đi chậm hơn ở vị trí mới. Nếu `j < i` thì ngược lại.
   - **Đánh giá hai pha:**
     - *Lọc:* ΔT ước lượng bằng `Δd / v_local + (thay đổi tải)·Σ gap/v²` trên đoạn bị ảnh hưởng. Σ gap/v² lấy từ prefix-sum `S2[s] = Σ_{r≤s} gap_in[r]/v_in[r]^2`, tính lại sau mỗi lần chấp nhận move.
     - *Chấp nhận:* tính chính xác trên đoạn `[min(i,j), max(i,j)+l]`, tốn O(|j−i|). Chỉ làm khi bước lọc cho ΔT < 0.
   - Ứng viên `j`: chỉ những `j` mà `A[j]` hoặc `A[j+1]` nằm trong k-NN (k = 10) của `A[i]` **trong tập station**.
2. **2-opt (đảo đoạn `[i..j]`).**
   - Trọng lượng ngoài đoạn không đổi. Bên trong đoạn, thứ tự lấy hàng bị đảo, nên `Wcum` thay đổi.
   - Tính chính xác O(j−i). Giới hạn `j − i ≤ 1000`, hoặc chỉ thử ứng viên k-NN.
3. **Không làm 3-opt** cho bài này.

**k-NN giữa các station:** dựng lưới riêng cho tập station mỗi lần polish. `grid_knn()` trong `problem/thopproblem.cpp` có thể tái dùng nếu truyền vào một danh sách điểm con. Tốn O(a·k).

Kiểu tìm kiếm: first-improvement, có don't-look bit theo station, giống `ls.cpp`.

**Kiểm thử:**
- Sau mỗi move được chấp nhận, ở chế độ debug gọi `rebuild()` và so T với giá trị cập nhật, sai số < 1e-6.
- Tạo instance nhỏ (eil51, pr107), so với vét cạn mọi Or-opt-1.

### C1.4 Refill bằng slack (2 ngày)

Sau route-LS, `slack = maxTime − T > 0`. Chạy ba bộ refill theo thứ tự:

**(i) Thêm item tại station sẵn có.**
- Ứng viên: item chưa lấy tại các `A[s]`.
- Ước lượng `ΔT_k ≈ w_k·G[s]`. Thứ tự theo `p_k / ΔT_k` giảm dần (item tại `dest` có `G = 0`, nên chỉ bị chặn bởi sức chứa).
- Thêm tham lam. Mỗi lần thêm, cập nhật chính xác bằng cận kiểu `pack()`: `ν·w·Σ_{r>s} gap/v²` là cận dưới, cận trên tính với tốc độ sau khi thêm. Quét chính xác O(a−s) chỉ khi cận không quyết định được.
- **Cách triển khai nhanh nhất:** dùng lại chính `pack()`.
  - Gọi `pack(tour = A[] mới)` với **warm start**: các item đã chọn được nạp trước, sau đó greedy tiếp tục trên các item còn lại.
  - Cần thêm một tham số `const bool* preset` cho `pack()`, mặc định `nullptr`. Như vậy toàn bộ logic Fenwick và Σd/s² được tái dùng, không phải viết lại.
- **Lưu ý RNG:** `pack()` gọi `ran01` 3 lần cho mỗi attempt. Ở chế độ refill, dùng θ/δ/γ cố định (của attempt thắng gần nhất), không tiêu thụ RNG, để không làm lệch dòng RNG của ACO.

**(ii) Chèn thành phố mới.**
- Ứng viên: thành phố c không phải station, nằm trong k-NN gốc (`knn[][]`) của một station nào đó.
- Vị trí chèn: giữa `A[s]` và `A[s+1]` sao cho `detour = d(A[s],c) + d(c,A[s+1]) − d(A[s],A[s+1])` nhỏ nhất (thử các s mà `A[s] ∈ kNN(c)`).
- Lợi ích ước lượng: `gain(c) = max_{S ⊆ I(c)} [p(S) − λ·(detour/v_s + w(S)·G[s])]`. Lấy S tham lam theo `p/w`. λ là tỉ số `p/ΔT` của item biên hiện tại (giống C2).
- Duyệt c theo `gain` giảm dần. Chèn nếu sau khi thêm vẫn khả thi (kiểm bằng `eval_route`). Sau mỗi 50 lần chèn thì `rebuild()`.

**(iii) Swap 1-1.**
- Bỏ item có `p/ΔT` thấp nhất đang được lấy, thử thêm item ngoài có `p/ΔT` cao hơn. Lặp đến khi không còn cải thiện, tối đa `a` lần.
- Cũng có thể bỏ hẳn một station có tổng profit nhỏ hơn `λ·(thời gian tiết kiệm được)`.

### C1.5 Vòng lặp và tiêu chí go/no-go (0.5 ngày)

```
for r in 1..rounds:
    T_before = T; P_before = P
    route_ls(R)            // giảm T
    refill(R)              // tăng P, tiêu hết slack
    if P == P_before and T >= T_before - 1e-9: break
```

**Chạy C1.1 trên toàn bộ `best_sols/`** (pla33810 27 file, pla85900 3 file, cộng dsj1000/pla7397 nếu có).

| Kết quả | Quyết định |
|---|---|
| Gain trung vị ≥ 1 % và ≥ 70 % số file tăng | **GO**: đưa vào ACO (C1.6) |
| Gain 0.2–1 % | GO có điều kiện: C1 thành một thành phần phụ, trọng tâm bài chuyển sang C2/C3 |
| Gain < 0.2 % | NO-GO: route con đã gần tối ưu. Ghi lại làm kết quả phân tích (điều này cũng đáng báo cáo) |

Ghi bảng gain theo nhóm (bsc/unc/usw × cap 01/05/10), vì gain dự kiến lớn nhất ở cap 01.

### C1.6 Đưa vào vòng ACO (1–2 ngày)

**Sửa `daemon_actions/optional.cpp`, trong `update_statistics()`, sau `phase2_done`:**

```cpp
if (params.polish && iter_best_ant) {
    auto t0 = now();
    StationRoute R; from_state(iter_best_ant->state, R);   // lấy station từ picked[]
    station_polish(R, params.polish_rounds);
    if (R.P > iter_best_cost) {
        to_state(R, iter_best_ant->state);                 // sequence = A[], picked
        iter_best_cost = R.P;
    }
    polish_time += now() - t0;
}
```

- **Mỗi K = 10 generation**, polish thêm `best_solution` (global best) với số vòng lớn hơn.
- **Pheromone:** `deposit_solution` hiện deposit trên `sequence` và các cạnh `dest→dummy→start`. Với `sequence = A[]` ngắn, deposit rơi vào các cạnh station→station. Cạnh không thuộc kNN được bảng băm thưa xử lý.
  - **Thí nghiệm phụ:** (a) deposit trên route station; (b) giữ `sequence` đầy đủ của kiến, chỉ thay thứ tự các station và chèn các thành phố không phải station vào vị trí cũ. Bắt đầu với (a) vì đơn giản hơn.
- **`termination_criterion()`** phải được kiểm tra bên trong `station_polish` sau mỗi vòng.

**Kiểm thử:** chạy `thop_check.py` trên `.sol` cuối của 10 run. Với `--polish 0` thì hồi quy phải bit-identical.

**Thí nghiệm nhanh:** `pla7397` + `pla33810` cap 01/05/10 × bsc/unc/usw, 5 seed, 900 s, so `--polish 0` với `--polish 1`. Wilcoxon theo từng nhóm.

---

## C3. Core item pool + surrogate (làm song song với C1.6, khoảng 4–5 ngày)

> C3 đứng trước C2 vì rẻ hơn, và vì nó quyết định số generation. Ở quy mô lớn, có đủ generation thì C2 mới có tác dụng.

### C3.1 Đo lại (0.5 ngày)

Từ kết quả `PACK_PROF` ở bước 0.3, xác định ba con số:
- `m_tour`: số item trên tour trong mỗi lần pack;
- tỉ lệ prep/score/sort/greedy;
- `m_picked / m_tour`.

Nếu greedy (phần dùng Fenwick) chiếm phần lớn thời gian thì core pool ít giúp. Khi đó ưu tiên C3.3 (surrogate) và C2b (tour ngắn hơn).

### C3.2 Core item pool (2 ngày)

**Ý tưởng:** giống "core problem" trong knapsack (Martello–Pisinger–Toth, tài liệu [9] của bài TTP 2014). Item có hiệu quả quá thấp so với item biên thì gần như không bao giờ được chọn.

**File sửa:** `packing/packing.cpp`

```cpp
static int  core_items[MAX_ITEMS]; static int core_cnt = 0;
static bool use_core = false;
static double core_rho = 0;             // ngưỡng p/w

void core_rebuild(const Packing& best, double kappa) {
    double rho_min = +INF;
    for (k picked in best) rho_min = min(rho_min, p_k / w_k);
    core_rho = kappa * rho_min;
    core_cnt = 0;
    for (j in 0..nItems-1, theo thứ tự j tăng) if (p_j / w_j >= core_rho) core_items[core_cnt++] = j;
    use_core = true;
}
```

- Trong `pack()`, vòng lọc `tour_items` (dòng ~216) duyệt `core_items` thay cho `0..nItems-1` khi `use_core`. Giữ thứ tự j tăng để radix sort ổn định vẫn đúng.
- `core_rebuild` được gọi trong `Optional` mỗi khi `best_solution` đổi.
- Lưu ý: score có thành phần D (khoảng cách tới đích), nên một item có p/w thấp vẫn có thể được chọn nếu nằm sát đích. **Ngoại lệ:** luôn đưa vào core các item tại những thành phố trong top-x % gần đích nhất (x = 2), hoặc dùng ngưỡng theo `p/(w·D^γ)`.

**Kiểm thử chất lượng (offline, rẻ):** với mỗi tour của 10 kiến × 5 generation, so `pack(full)` với `pack(core)`.
- Đo: tỉ lệ profit `core/full`, tỉ lệ thời gian.
- **Go:** profit ≥ 99.9 % trên ≥ 95 % số tour, và nhanh hơn ≥ 2×. Chỉnh κ ∈ {0.5, 0.7, 0.8, 0.9}.

### C3.3 Surrogate lọc kiến (2 ngày)

- `pack_surrogate(tour)`: một lượt greedy trên core, θ/δ/γ cố định.
  - Thời gian ước lượng bằng **tốc độ đông cứng**: v của mỗi đoạn lấy theo `Wcum` của best ở vị trí tương ứng, và chỉ dùng cận Σd/s², không quét chính xác.
  - Bỏ sweep chính xác thì kết quả có thể vi phạm `maxTime` một chút. Không sao, vì surrogate chỉ dùng để xếp hạng.
- **Trong `update_statistics()`:**
  1. LS cho cả 10 kiến (rẻ, khoảng 0.3 s trên pla85900).
  2. `pack_surrogate` cho cả 10 kiến, xếp hạng.
  3. `pack()` đầy đủ chỉ cho top-k (`--surrogate-topk`, mặc định 2).
  4. Kiến không được pack đầy đủ có `cost = -INF`. Chúng không thể thành iteration-best, nhưng vẫn được tính vào branching factor (giữ nguyên logic MMAS).
- **Kiểm độ tin cậy** bằng đường `TOPK_PROBE`/`g_pack_approx` có sẵn: log `surrogate_rank` và `full_rank` của mọi kiến trong 20 generation.
  - **Go:** top-1 thật nằm trong top-2 surrogate ở ≥ 95 % số generation, và Spearman ≥ 0.8.

### C3.4 Thí nghiệm C3

- pla33810 (9 instance `_10_*`) + pla85900 (3 instance), 5 seed, 900 s.
- Báo cáo: số generation, profit, đường anytime.
- Biến thể: base, +core, +core+surrogate.
- **Mục tiêu:** pla85900 ≥ 20 generation trong 900 s (hiện là 3).

---

## C2. Giá thời gian λ_T và tiềm năng thành phố R_j (5–6 ngày)

### C2.1 Chuyển module Lagrange sang `opt-ver-2` (2 ngày)

- Copy `optpack/src/esaco/lagrange/lagrange.cpp` → `opt-ver-2/lagrange/`. Thứ tự gọi theo `implement_lagrangian.md` §1:
  - `Lagrange.init()` sau `Pheromone.compute_heuristic()` trong `ACOinit`;
  - `Lagrange.update(g)` ở cuối mỗi generation, **sau** `compute_nn_list_total_information()`.
- **Khác biệt cần chỉnh:**
  - `opt-ver-2` có `nextGrid` cho `choose_best_next`. Lưới này giả định "cung nền tốt nhất = thành phố chưa ghé gần nhất". Khi `city_factor[j]` khác 1, giả định đó **sai**.
  - Hai cách sửa:
    - (a) Khi `--lag 1`, cho `choose_best_next` dùng danh sách 128 láng giềng dự phòng, mỗi ứng viên chấm bằng `τ_nền·η·f_j`. Duyệt vành lưới đến khi `d + 1 ≤ r·cell` **và** `(1/d)^β·f_max < best_score`. `f_max` đã có (`fmax_seen`), và đây là cận dừng chính xác.
    - (b) Chấp nhận xấp xỉ. Không nên, vì reviewer sẽ hỏi.
  - Chọn (a). Kiểm bằng `-DNEXT_VERIFY`.
- **Hồi quy:** `--lag 0` phải bit-identical (Lagrange không tiêu thụ RNG).

### C2.2 Cập nhật λ có làm trơn (1 ngày)

Thay tiêu chí R5 (đòi λ dao động) bằng cập nhật hội tụ:

```
λ̂_T = median_{k ∈ biên} p_k / (w_k · G[s(k)])    // biên = q item được chọn có p/ΔT thấp nhất, q = 50
λ̂_W = (W ≥ 0.99·C) ? median p_k/w_k của biên trọng lượng : 0
λ_T ← (1−ω)·λ_T + ω·λ̂_T          // ω = --lag-omega, mặc định 0.3
γ   = median_s G[s] / d(A[s], dest)
R_j = Σ_{k∈I(j)} max(0, p_k − λ_T·w_k·γ·d(j,dest) − λ_W·w_k) − λ_T·detour_j / v_max
f_j = (1 + max(R_j,0)/R̄)^{α_lag},  f_dest = f_dummy = 1
```

- Nguồn của λ là `best_solution` sau polish (C1). Nếu không bật C1 thì dùng best thường.
- **Log mỗi lần cập nhật:** λ_T, γ, R̄, số thành phố có `R_j > 0`, `f_max`.

### C2.3 Chẩn đoán tác dụng (1 ngày) — go/no-go cho C2

Kiến ACO++ đi gần hết các thành phố, nên f_j chỉ đổi **thứ tự**. Cần đo xem thứ tự có đổi theo hướng mong muốn không:

- **M1:** độ dài route station của iteration-best. Mong đợi giảm.
- **M2:** tương quan Spearman giữa R_j và vị trí của j trên tour (đã chuẩn hóa). Thành phố có R cao nên tụ thành đoạn liền, gần đích.
- **M3:** số station của best.

Thí nghiệm: pla7397 + pla33810 cap 01/05, 5 seed, `--lag 0` với `--lag 1`, α_lag ∈ {0.5, 1, 2}.

| Kết quả | Quyết định |
|---|---|
| Profit tăng có ý nghĩa (Wilcoxon p < 0.05 trên ≥ 1 nhóm) | Giữ C2, chuyển sang thí nghiệm lớn |
| M1/M2 đổi nhưng profit không đổi | Thử C2b |
| M1/M2 không đổi | Thử C2b. Nếu C2b cũng thất bại thì bỏ C2 khỏi bài, chỉ nhắc trong phần thảo luận |

### C2.4 C2b: construction có ngân sách (2 ngày, chỉ khi cần)

- Trong `Ant`, giữ ước lượng thời gian `t_est += d(i,j) / v̂(pos)`. Trong đó `v̂(pos) = v_max − ν·W̄(pos)`, với `W̄(pos)` là tải lũy tích của best tại vị trí tương đương. Lấy từ `Lagrange.extract()` bằng nội suy theo tỉ lệ khoảng cách đã đi.
- **`termination_condition()`:** thêm điều kiện `t_est + d(j, dest)/v̂ > (1+σ)·maxTime`. Khi đúng, đi thẳng về `dest`.
- σ = `--budget-sigma`, thử {0.2, 0.5, 1.0}. Có thể giảm dần σ theo generation.
- **Hệ quả:** tour ngắn hơn, nên `pack()` chỉ duyệt item trên tour. Pack nhanh hơn theo tỉ lệ thuận, construction và LS cũng nhanh hơn. Đây là cộng hưởng trực tiếp với C3.
- **Rủi ro:** σ quá nhỏ làm mất các thành phố cần thiết. Kiểm bằng M3 và so profit.
- LS 2-opt trên tour ngắn vẫn chạy bình thường. Cần kiểm `ls.cpp` với `sequenceSize` nhỏ (đã có `dummy_pos` padding).

---

## 4. Thí nghiệm chính cho bài (tuần 4–5)

### 4.1 Bộ instance

| Bộ | Số instance | Seed | Budget | Ghi chú |
|---|---:|---:|---|---|
| ThOP chuẩn (eil51, pr107, a280, dsj1000) | 432 | 30 | Như ACO++ (theo bài Chagas & Wagner) | Bắt buộc: so với ACO++ (`reference/aco++`) chạy **trên cùng máy** |
| Bộ lớn: pla7397, d15112, pla33810, pla85900 | Chọn 3 KP type × cap {01,05,10} × item factor {01,10} | 10 | 900 s (+ báo cáo init riêng) | Sinh bằng `instances/create_op_instances.py`. Công bố cùng bài |

**Ước lượng CPU:**
- Bộ chuẩn 432 × 30 × 2 thuật toán × budget. Nếu budget là 600 s thì khoảng 4 300 giờ CPU. Với 64 nhân là khoảng 3 ngày. **Đặt máy ngay từ tuần 1.**
- Nếu không đủ máy:
  - giảm xuống 10 seed cho bộ chuẩn; hoặc
  - dùng tập con có phân tầng (mỗi tổ hợp TSP × KP type × item factor lấy 1 capacity/time) và nói rõ trong bài.

### 4.2 Ablation

`base(opt-ver-2)`, `+C1`, `+C3`, `+C1+C3`, `+C1+C3+C2` (hoặc C2b), `full`. Chạy ablation trên bộ lớn và trên dsj1000 của bộ chuẩn.

### 4.3 Thống kê và hình

- Wilcoxon rank-sum cho từng instance, hiệu chỉnh Holm. Báo cáo W/T/L.
- Friedman + Nemenyi, kèm critical-difference plot trên toàn bộ.
- Đường anytime (best theo thời gian, trung vị và IQR) cho 3 instance tiêu biểu.
- Profiling: thời gian mỗi generation tách construction / LS / pack / polish. Hình cột chồng, base so với full.
- Bảng gain của C1 offline (C1.5), làm động lực cho C1.

### 4.4 Công bằng

- `--time` là giới hạn mềm. Báo cáo thời gian thực đã dùng, và đảm bảo mọi phiên bản kiểm `termination_criterion()` với cùng tần suất.
- Mỗi run dùng 1 nhân, cùng `NPROC`, cùng máy. Không so các run khác đợt (xem lưu ý trong walkthrough §5).

---

## 5. Lịch 8 tuần

| Tuần | Từ – đến | Việc | Đầu ra |
|---|---|---|---|
| 1 | 01–07/12 | Bước 0; C1.1–C1.2; đặt máy chạy bộ chuẩn cho ACO++ và `opt-ver-2` base | Script hồi quy; `eval_route` khớp `thop_check` |
| 2 | 08–14/12 | C1.3–C1.5 (**go/no-go C1**); C3.1 | Bảng gain offline |
| 3 | 15–21/12 | C1.6; C3.2–C3.3 (**go/no-go C3**) | Binary có `--polish`, `--core-kappa`, `--surrogate-topk` |
| 4 | 22–28/12 | C2.1–C2.3 (**go/no-go C2**); C2b nếu cần | Binary đầy đủ |
| 5 | 29/12–04/01 | **Chốt cấu hình.** Chạy ablation + bộ lớn | Dữ liệu thô |
| 6 | 05–11/01 | Chạy bộ chuẩn với bản full; phân tích thống kê; vẽ hình | Bảng, hình |
| 7 | 12–18/01 | Viết bài; **nộp abstract 18/01** | Bản nháp đầy đủ |
| 8 | 19–25/01 | Chỉnh sửa, ẩn danh repo (anonymous.4open.science), **nộp 25/01** | Bài nộp |

**Phương án dự phòng:** đến 28/12 mà C1 và C2 đều no-go thì chuyển sang poster 4 trang (cùng hạn 25/01). Nội dung poster: phần tăng tốc của `opt-ver-2`, C3, bộ instance lớn, và phân tích "ACO đóng góp gì ở quy mô 10⁵".

---

## 6. Cấu trúc bài 8 trang (dự kiến)

1. **Introduction:** ThOP, tương tác giữa các thành phần. Lấy động lực từ benchmark TTP (Polyakovskiy et al., GECCO 2014). Khoảng trống: chưa có lời giải heuristic ThOP nào ở quy mô > 10⁴ thành phố.
2. **ThOP và ACO++:** công thức, cơ chế pack (dẫn bài Faulkner et al. 2015 vì `pack()` dựa trên đó).
3. **Đánh giá nhanh:** Fenwick theo vị trí, cận Σd/s², choose_best_next bằng lưới. Viết gọn trong khoảng 1 trang và nhấn mạnh rằng các kỹ thuật này **giữ nguyên lời giải**.
4. **Phương pháp:** C1 (polish + refill), C2 (λ_T, R_j, C2b), C3 (core + surrogate).
5. **Bộ instance lớn.**
6. **Thực nghiệm:** bộ chuẩn, bộ lớn, ablation, anytime, profiling.
7. **Kết luận.**

---

## 7. Danh sách kiểm tra trước khi nộp

- [ ] `--polish 0 --lag 0 --core-kappa 0 --surrogate-topk 0` cho kết quả bit-identical với `opt-ver-2` (script hồi quy).
- [ ] Mọi `.sol` trong bảng kết quả đều qua `thop_check.py` với `feasible=1`.
- [ ] ACO++ và bản đề xuất chạy trên cùng máy, cùng đợt.
- [ ] Mỗi con số trong abstract có ít nhất 10 seed và kiểm định thống kê.
- [ ] Sửa `README.md`: Team Orienteering → Thief Orienteering.
- [ ] Bổ sung hoặc bỏ tham chiếu `optpack/docs/paper_nckh.md` trong walkthrough.
- [ ] Repo ẩn danh: bỏ tên tác giả, đường dẫn `D:\PhD\...` và các comment có tên người.
- [ ] Bộ instance lớn + lời giải tốt nhất được đóng gói kèm (supplementary).
