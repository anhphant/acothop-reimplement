# implement_lagrangian.md — cài Lagrangian penalty (Packing Potential $R_j$) vào `optpack/src/esaco`

Ngày: 2026-11-25. Trạng thái: **Bước 1–5 đã xong**; test R1–R4 và test detour pass, R5 **không đạt theo tiêu chí gốc** (xem Bước 4 — λ dịch theo chất lượng lời giải, không dao động); Bước 6 chưa code (tùy chọn, chỉ làm nếu thực nghiệm §8 cho thấy A2/A3 có lợi).
Nguồn lý thuyết: [`lagrangian_packing_potential_steps.md`](lagrangian_packing_potential_steps.md) (gọi tắt **LPS**), [`lagrangian_penalty_cho_nguoi_moi.md`](lagrangian_penalty_cho_nguoi_moi.md), [`lagrangian_penalty_ThOP_references.md`](lagrangian_penalty_ThOP_references.md).
Đối tượng: `src/esaco/` (`aco.cpp`, `pheromone/pheromone.cpp`, `daemon_actions/optional.cpp`, `main.cpp`, `problem/thopproblem.cpp`).

> $R_j$ là **heuristic dẫn hướng** cho tour construction, không phải cận đối ngẫu. `pack()` **không đổi**: lời giải vẫn được đánh giá bằng hàm mục tiêu và ràng buộc thật.

---

## 0. Đối chiếu LPS với code hiện tại

Đã đọc trực tiếp code. Có mấy chỗ LPS viết chưa khớp code, cần chỉnh trước khi cài:

| LPS nói | Code thực tế | Quyết định |
|---|---|---|
| Cờ `--alpha3` cho số mũ của $f_j$ | `--alpha3` **đã có**: số mũ của `1/(w_topk+eps2)` trong `city_factor` (`pheromone.cpp` `compute_heuristic`) | Dùng cờ mới **`--lag-alpha`**. Không động vào `alpha3/alpha4` |
| "$f_j$ thay `city_factor`" | `city_factor[j]` được nhân thẳng vào `heuristic_ij`, rồi cache trong `nn_heur[i][k]` và `total_nn[i][k]` | **Nhân thêm**: `city_factor[j] = base_factor[j] * f_j`. Đổi $f$ thì phải tính lại `nn_heur` và `total_nn` (§3.4) |
| Mẹo grid trong `choose_best_next` | `optpack` **không có grid**: `choose_best_next` quét toàn bộ và gọi `heuristic_ij` trực tiếp | Không cần sửa gì. Tier-2/3 đọc `city_factor` lúc chạy nên tự nhất quán |
| Bước 1.4: "ghi thứ tự nhận item từ `pack(π*)`" | `pack()` có `ptries` lần thử, mỗi lần gọi `ran01(&seed)` 3 lần. Gọi lại `pack()` sẽ **làm lệch dòng RNG** | **Không gọi lại `pack()`**. Dựng lại trạng thái từ `best_solution.sequence` và `best_solution.packing.picked` bằng một lần duyệt tất định (§2) |
| $\widehat{\Delta T}_k=\nu w_k\kappa d_{jt}/\bar s^2$ (ba đại lượng $\kappa,\bar W,\bar s$) | Từ $(\pi^\*,z^\*)$ tính được **gradient đúng** $G_j=\partial T/\partial w$ tại $z^\*$ | Gộp cả ba thành **một hệ số hiệu chỉnh** $\gamma=\operatorname{median}_j G_j/d_{jt}$ (§2.3). $\kappa,\bar W$ vẫn được tính, nhưng chỉ để log |
| "Item được nhận cuối cùng $A_q$" | Dựng lại từ `picked` thì không có thứ tự nhận | Lấy $A_q$ là $q$ item **đã chọn có $\rho^T$ nhỏ nhất**, tức kém hiệu quả nhất nhưng vẫn được nhận. Đây là định nghĩa "biên" không phụ thuộc thứ tự (§2.4) |
| Láng giềng $nn_1,nn_2$ từ `grid_knn` | `knn[j][*]` có chứa **dummy node** `nCities` tọa độ (0,0) | Bỏ qua `nCities` (dummy) và `nCities-1` (đích) khi lấy hai láng giềng |
| — | Kiến **dừng ngay khi thăm đích** `nCities-1` (`Ant::termination_condition`) | Ép $f_{\text{dest}}=1$ và $f_{\text{dummy}}=1$. Nếu không, $R_{\text{dest}}>0$ sẽ kéo kiến về đích sớm |

Mặc định baseline: `alpha3 = alpha4 = 0` nên `city_factor ≡ 1`. Khi đó $f_j$ là thông tin item duy nhất trong luật chuyển.

---

## 1. Tổng quan luồng dữ liệu

```
main():  readData → packInit → ACOinit (NN tour + LS + pack → Optional.best_solution)
         → compute_city_topk → Pheromone.compute_heuristic()        // lưu base_factor
         → Lagrange.init()                                           // tiền xử lý O(M + n·K)
         → Lagrange.update(0)  (nếu --lag 1)                         // λ, γ từ NN tour
loop g:  construction  (đọc city_factor = base·f qua nn_heur/total_nn/heuristic_ij)
         update_statistics → evaporation → daemon_actions → search_control
         compute_nn_list_total_information / compute_total_information
         Lagrange.update(g)  (nếu --lag 1 và g % lag_period == 0)    // MỚI, cuối thế hệ
```

`Lagrange.update()` được đặt **sau** `compute_*_total_information`. Lý do: hàm này gọi `Pheromone.refresh_heuristic()`, hàm đó ghi lại toàn bộ `total_nn` từ `phe_nn` (đã qua bước min-copy) với `nn_heur` mới. Thế hệ kế tiếp sẽ thấy pheromone cùng heuristic mới, nhất quán với nhau.

**Không có RNG nào bị tiêu thụ** trong `Lagrange::*`. Đây là điều kiện cho kiểm thử hồi quy ở §5.

---

## 2. Trích xuất thông tin từ lời giải tốt nhất (không gọi `pack()`)

### 2.1 Dựng lại route thời gian

`pack()` tính thời gian trên **route qua các station active** (thành phố có item được nhặt), cộng thêm đích, xuất phát từ depot `0`:

- cạnh đầu là `head_gap = distance(0, A[0])`, đi với tốc độ `maxSpeed`;
- cạnh ra khỏi station `s` dài `gap[s] = distance(A[s], A[s+1])`, đi với tốc độ `v_s = maxSpeed − ν·Wcum[s]`, trong đó `Wcum[s]` là tải lũy tích **qua** `s`;
- đích luôn là station cuối, kể cả khi đích không có item.

Thủ tục `extract(best)`, chi phí O(L + a) với L là độ dài tour và a là số station:

```cpp
// A[]: station theo thứ tự tour = các city có ít nhất 1 item picked, cộng đích ở cuối
// wst[s]: tổng weight picked tại A[s]
for (int i = 0; i < L; ++i) {
    int c = seq[i];
    int64_t ws = 0;
    for (int t = cityItemStart[c]; t < cityItemStart[c+1]; ++t)
        if (picked[itemsByCity[t]]) ws += items[itemsByCity[t]].weight;
    if (ws > 0 || c == dest) { A[a] = c; wst[a] = ws; ++a; }
}
// tiến:  Wcum[s] = Σ_{r≤s} wst[r]; T = head_gap/vmax + Σ_{s<a-1} gap[s]/v_s
// lùi:   D[a-1] = 0, G[a-1] = 0
//        D[s] = gap[s] + D[s+1]
//        G[s] = ν·gap[s]/v_s² + G[s+1]
```

**Sanity check bắt buộc** (bật dưới `PACK_DEBUG` và trong test): `T ≤ maxTime + epsBound`. `T` cũng phải khớp thời gian mà `pack()` đã chấp nhận. Nếu lệch thì phần dựng lại sai, hoặc `picked` không thuộc đúng `sequence` (lỗi đã gặp ở LS-revert, xem commit `2e62cb2`).

### 2.2 Ý nghĩa của $G_s$

$G_s=\sum_{t\ge s}\nu\,\text{gap}_t/v_t^2$ là **đạo hàm đúng** của $T$ theo trọng lượng thêm vào tại station $s$, tính tại $z^\*$. Vì $T$ lồi theo $z$ (LPS §2) nên $w\cdot G_s$ là **cận dưới** của thời gian tăng thêm khi nhặt thêm $w$ tại $s$. Giá trị này khớp với `marginalLB` trong `packing.cpp` ở giới hạn $w\to0$.

### 2.3 Hệ số hiệu chỉnh $\gamma$ (thay cho $\kappa,\bar W,\bar s$)

Lúc xây tour, ta chỉ biết khoảng cách chim bay $d_{jt}$ = `distance(j, dest)`. Cần ước lượng $G$ từ $d_{jt}$:

$$
\gamma=\operatorname{median}_{s<a-1,\ d_{A[s],t}>0}\ \frac{G_s}{d_{A[s],t}},\qquad
\widehat{\Delta T}_k=\gamma\,w_k\,d_{jt}
$$

$\gamma$ đã bao gồm cả hệ số đường vòng $\kappa$ lẫn $\nu/\bar s^2$, và dùng tốc độ thật trên từng cạnh. Để log và so sánh với LPS, vẫn tính thêm $\kappa=\operatorname{median} D_s/d_{A[s],t}$ và $\bar W=\operatorname{mean}_s \text{Wcum}[s]$.

**Giới hạn an toàn:** nếu số station < 3 thì giữ $\gamma$ cũ. Thế hệ đầu dùng $\gamma_0=\nu/v_{\max}^2$ (ứng với $\kappa=1,\bar W=0$).

### 2.4 Multiplier theo giá biên

Với mỗi item đã chọn $k$ tại station $s(k)$:

$$
\rho^T_k=\frac{p_k}{w_k\,G_{s(k)}}\quad(\text{bỏ qua nếu }G=0\text{, tức item ở đích}),\qquad
\rho^W_k=\frac{p_k}{w_k}
$$

$A_q$ = $q$ item có $\rho^T$ nhỏ nhất (dùng `nth_element`, chi phí O(#picked)). Khi đó:

$$
\lambda_T^{\text{new}}=\operatorname{median}_{k\in A_q}\rho^T_k,\qquad
\lambda_W^{\text{new}}=\operatorname{median}_{k\in A^W_q}\rho^W_k
$$

($A^W_q$ định nghĩa tương tự nhưng theo $\rho^W$.)

Chọn ràng buộc nào đang chặt (LPS §5.1), với $u_T=T/T_{\max}$ và $u_W=W(z^\*)/W$:

| Điều kiện | $\lambda_T$ | $\lambda_W$ |
|---|---|---|
| $u_T\ge0.99,\ u_W<0.95$ | cập nhật | 0 |
| $u_W\ge0.99,\ u_T<0.95$ | 0 | cập nhật |
| cả hai $\ge0.99$ | cập nhật | cập nhật |
| còn lại | giữ nguyên giá trị cũ, chỉ log | giữ nguyên giá trị cũ, chỉ log |

(LPS cho trường hợp "cả hai < 0.95" về 0. Ở đây chọn **giữ nguyên** để $f_j$ không nhảy giữa các thế hệ. Có thể đổi bằng `--lag-slack-zero 1`.)

Làm mượt: $\lambda\leftarrow(1-\beta)\lambda+\beta\lambda^{\text{new}}$, với $\beta$ = `--lag-beta`. Lần cập nhật đầu tiên gán thẳng $\lambda=\lambda^{\text{new}}$.

**Chỉ cập nhật khi best-so-far thay đổi** (`Optional.best_cost` tăng, hoặc restart-best mới). Nếu best không đổi thì $\lambda$, $\gamma$ cũng không đổi, nên bỏ qua toàn bộ §3, trừ khi đang dùng `--lag-src restart` (§4).

---

## 3. Tính $R_j$, $f_j$ và làm mới heuristic

### 3.1 Tiền xử lý (`Lagrange.init()`, chạy một lần)

- `dT[j] = distance(j, nCities-1)`, chi phí O(n).
- `detour[j]`: lấy hai phần tử đầu tiên `a, b` trong `knn[j][*]` thỏa `≠ nCities` (dummy) và `≠ nCities-1`. Tính `detour[j] = max(0, d(a,j) + d(j,b) − d(a,b))`. Nếu `--lag-detour 0` thì gán 0.
- `base_factor[j] = city_factor[j]`, chép ngay sau `compute_heuristic()`.
- Item theo thành phố: dùng lại CSR `cityItemStart/itemsByCity` của `packing.cpp`, không tạo cấu trúc mới.

### 3.2 Item score và potential, O(M) mỗi lần update

```cpp
const double sbar = maxSpeed - nu * Wbar;           // > 0 vì Wbar ≤ capacity
for (int j = 0; j < nCities; ++j) {
    double sum = 0.0;
    for (int t = cityItemStart[j]; t < cityItemStart[j+1]; ++t) {
        int k = itemsByCity[t];
        double s = items[k].profit - lamW * items[k].weight
                 - lamT * gamma * items[k].weight * dT[j];
        if (s > 0) sum += s;
    }
    R[j] = max(0.0, sum - lamT * detour[j] / sbar);
}
R[nCities-1] = 0;                                     // đích
```

Công thức này dùng **dạng đóng** của LPS §4.2, giả định $B\ge w(I(j))$. Trong `init()` cần assert giả định này: `max_j w(I(j)) ≤ capacity`. Nếu sai thì log cảnh báo; nhánh greedy cục bộ để sau.

### 3.3 Hệ số thành phố

$$
\bar R=\operatorname{mean}\{R_j>0\},\qquad f_j=\Big(1+\frac{R_j}{\bar R}\Big)^{\alpha_{\text{lag}}},\qquad
\text{city\_factor}[j]=\text{base\_factor}[j]\cdot f_j
$$

Nếu không có $R_j>0$ thì đặt $f\equiv1$. Với dummy (`j = nCities`) và đích luôn dùng $f=1$. Kẹp thêm $f_j\le$ `--lag-fmax` (mặc định 1e6) để tránh `inf` khi $\alpha$ lớn.

### 3.4 `Pheromone.refresh_heuristic()` (hàm public mới)

```cpp
void refresh_heuristic() {
    for (int i = 0; i < n; ++i)
        for (int k = 0; k < NN_ANTS; ++k)
            nn_heur[i][k] = heuristic_ij(i, knn[i][k]);
    rebuild_total_nn();          // set_phe(i,k,phe_nn[i][k]) → total_nn mới
}
```

Chi phí O(n·K) lần `distance` + `pow`. Ước lượng cho pla85900: 1.7·10⁶ lần gọi, khoảng 20–50 ms. Con số này nhỏ so với một thế hệ (pack + LS cỡ giây), nhưng **phải đo** (§6). Nếu đắt thì có hai cách:

- (a) cache `nn_dist_pow[i][k] = pow(1/(d+eps1), alpha2)` một lần, khi đó `nn_heur = nn_dist_pow * city_factor[knn[i][k]]`;
- (b) tăng `--lag-period`.

Cách (a) là tối ưu thuần túy, phải cho kết quả bit-exact với cách tính trực tiếp. Lưu ý thứ tự phép nhân giống hệt `heuristic_ij`: `pow(...) * city_factor[j]`.

`compute_heuristic()` hiện tại sửa thành: tính `city_factor` → lưu `base_factor` → gọi `refresh_heuristic()`. Hai hàm dùng chung vòng lặp nên giữ được bit-exact.

---

## 4. Tham số dòng lệnh

Thêm vào `class Parameter` (`thopproblem.cpp`) và parser (`main.cpp`). **Mọi giá trị mặc định đều giữ baseline nguyên vẹn.**

| Cờ | Trường | Mặc định | Ý nghĩa |
|---|---|---|---|
| `--lag` | `lag` | 0 | 0 = tắt hoàn toàn (không gọi `init/update`), 1 = bật |
| `--lag-alpha` | `lag_alpha` | 1.0 | số mũ $\alpha_{\text{lag}}$ trong $f_j$; 0 thì $f\equiv1$ |
| `--lag-mode` | `lag_mode` | 1 | 0 = λ cố định (A1), 1 = giá biên + làm mượt (A2) |
| `--lag-q` | `lag_q` | 50 | kích thước $A_q$ |
| `--lag-beta` | `lag_beta` | 0.2 | hệ số làm mượt |
| `--lag-detour` | `lag_detour` | 0 | 1 = trừ chi phí detour cố định (A3) |
| `--lag-period` | `lag_period` | 1 | update mỗi N thế hệ |
| `--lag-src` | `lag_src` | 0 | 0 = best-so-far, 1 = restart-best |
| `--lag-slack-zero` | `lag_slack_zero` | 0 | 1 = về 0 khi không ràng buộc nào chặt (đúng như LPS) |
| `--lag-fmax` | `lag_fmax` | 1e6 | trần của $f_j$ |

**A1 (λ cố định):** $\lambda_T=p(z_{NN})/T_{\max}$ lấy từ NN tour lúc init, $\lambda_W=0$, $\gamma=\gamma_0$, không cập nhật thêm. Vì $\lambda$ không đổi nên chỉ cần tính $R$ và refresh **một lần**.

Kiểm tra trong `main.cpp`: `lag_q ≥ 1`, `0 < lag_beta ≤ 1`, `lag_period ≥ 1`, `lag_alpha ≥ 0`.

---

## 5. Các bước cài đặt (theo thứ tự, mỗi bước build + test xong mới sang bước tiếp)

### Bước 1: Tách `base_factor` + `refresh_heuristic()`
- `pheromone.cpp`: thêm `double base_factor[MAX_CITIES]`, tách `compute_heuristic()` như mô tả ở §3.4.
- **Test R1:** `--lag 0` cho kết quả bit-exact với binary trước khi sửa (cùng seed, `--max-generations 20`), so `best`/iteration/time-free log.
- **ĐÃ LÀM (2026-11-25):** `pheromone.cpp` thêm `base_factor[]` + `refresh_heuristic()` public; `compute_heuristic()` gọi lại nó. `main.cpp` thêm hook `#ifdef LAG_REFRESH_TEST` gọi `refresh_heuristic()` cuối mỗi thế hệ (đúng chỗ Bước 4 sẽ gọi).
  Kết quả R1: so 3 binary `before` (trước sửa) / `after` / `after -DLAG_REFRESH_TEST`, cùng seed 7, bỏ qua dòng thời gian và đường dẫn output → stdout, `.sol`, `.sol.log` **giống hệt** ở cả 5 cấu hình:
  dsj1000_01_bsc_01_01 (60 gen, mặc định; và `--alpha3 1 --alpha4 1`), pla7397_10_bsc_10_01 (8 gen: mặc định; `--alpha3 1 --alpha4 0.5`; `--local-search 0 --esaco3 1`).
  Tức là `refresh_heuristic()` gọi giữa chừng với `city_factor` không đổi là no-op bit-exact, kể cả khi `city_factor ≠ 1`.

### Bước 2: Module `lagrange/lagrange.cpp`
- File mới, `#include` trong `aco.cpp` **sau** `daemon_actions/optional.cpp`, vì cần `Optional.best_solution` và `Pheromone`.
- `class Lagrange { init(); update(int it); extract(const State&); ... } Lagrange;`
- Trạng thái: `lamT, lamW, gamma, kappa, Wbar, Rbar`, `last_src_cost` (để phát hiện best mới), các mảng `dT, detour, R` (cỡ `MAX_CITIES`), `A, wst, Wcum, G, D` (cỡ `MAX_CITIES`), `rho` (cỡ `MAX_ITEMS`).
- **Test R2:** `--lag 1 --lag-alpha 0` cho kết quả bit-exact với `--lag 0`, vì `pow(x, 0) = 1` và `base*1.0 = base`. Test này bắt mọi chỗ vô tình tiêu thụ RNG hoặc làm đổi `total_nn`.
- **ĐÃ LÀM (2026-11-25):** `lagrange/lagrange.cpp` (include sau `optional.cpp`) với `init()` (dT, detour bỏ dummy/đích, cảnh báo nếu `max_j w(I(j)) > capacity`, multiplier A1: $\lambda_T=p(z_{NN})/T_{\max}$, $\lambda_W=0$, $\gamma=\gamma_0$), `apply()` (§3.2–3.3: $R_j$, $f_j$ kẹp `lag_fmax`, $f_{\text{dest}}=f_{\text{dummy}}=1$, `city_factor = base·f`, `refresh_heuristic()`), `update(it)` (hiện chỉ chạy ở `it=0`; A2 thuộc Bước 3–4), log `[lag] ...` ra stderr + `.sol.log`. 10 cờ `--lag*` trong `Parameter` + parse + validate; khối `--lag*` trong header `.sol.log` chỉ in khi `--lag 1` để `--lag 0` giữ byte-identical. **Lệch kế hoạch:** §3 (vốn ở Bước 4) làm luôn ở đây, nếu không R2 không kiểm tra được gì.
  Kết quả (seed 7, mask thời gian, bỏ dòng `[lag]`/`--lag*`): 4 cấu hình (dsj1000_01_bsc_01_01 60 gen: mặc định, `--alpha3 1 --alpha4 1`; pla7397_10_bsc_10_01 8 gen: `--alpha3 1 --alpha4 0.5`, `--local-search 0 --esaco3 1`) × {binary Bước 1 vs `--lag 0`; `--lag 0` vs `--lag 1 --lag-alpha 0`; vs `--lag 1 --lag-alpha 0 --lag-detour 1`} → stdout/`.sol`/`.sol.log` **giống hệt** (36/36).
  Smoke A1 (`--lag-alpha 1`, 1 seed — **chưa có ý nghĩa thống kê**): dsj1000 mặc định 142896 → 143931 (+0.7%), `alpha3/4` 136525 → 141320 (+3.5%); pla7397 `alpha3/4` 11164069 → 12895544 (+15.5%), `--local-search 0` 26720250 → 26428665 (−1.1%). `thop_check.py`: mọi lời giải feasible, profit khớp. Chi phí `apply()`: 0.4 ms (dsj1000), 3–9 ms (pla7397).

### Bước 3: `extract()` + sanity check
- Cài §2.1–2.2. Viết unit test trên một instance nhỏ (dùng lại bộ test trong `verification/`): so `T` dựng lại với thời gian `pack()` trả về. Cần thêm `pack()` xuất `totalTime` dưới `#ifdef PACK_TRACE`, hoặc tính lại bằng oracle sẵn có trong `verification/`.
- **Test R3:** với mọi best mới trong 50 thế hệ, kiểm tra `T ≤ maxTime + epsBound` và `|T − T_oracle| ≤ 1e-6·maxTime`.
- **ĐÃ LÀM (2026-11-25):** `Lagrange::extract(State)` dựng station `A[]` (city có ≥1 item picked, kể cả weight 0, + đích luôn cuối), `wst/Wcum/gap/T` (cùng thứ tự phép tính với sweep của `pack()`: `head·(1/vmax)` rồi `gap/(vmax−ν·Wcum)`), lùi `D/G`, `uT/uW`, `gamma_obs = median G_s/d(A_s,dest)`, `kappa_obs`, `Wbar_obs` (chỉ log; Bước 4 mới dùng; `calib` = có ≥3 station với d>0). Chạy trong `update(it)` mỗi khi nguồn (`--lag-src`) đổi cost; log `[lag-x] ...`; cuối run in `[lag] extracts=… time_violations=…`. Sanity `T > maxTime + 1e-7·max(1,maxTime)` luôn bật (đếm + cảnh báo).
  **Oracle** chỉ khi build `-DLAG_CHECK`: `Packing.totalTime` = `prefix_time[num_active−1]` của attempt tốt nhất (rỗng: `distance(0,dest)/vmax`), `optional.cpp` lưu/khôi phục nó khi LS revert; `extract()` so `T` và `Wcum` cuối với oracle. Oracle chỉ đúng với cờ packing mặc định (`--interval 0`, prefix luôn exact).
  Kết quả (seed 7): 6 cấu hình — dsj1000_01_bsc_01_01 50 gen (mặc định; `alpha3/4=1`; chặt capacity, uW≈1), pr107_10_unc_10_01 100 gen và pr107_01_usw_05_01 100 gen `--local-search 0` (chặt time, uT≈1), pla7397_10_bsc_10_01 (8 gen `alpha3=1 alpha4=0.5`; 6 gen `--local-search 0 --esaco3 1`) × `--lag-src {0,1}` + 2 run debug (`-O1 -D_GLIBCXX_ASSERTIONS -ftrapv`): **106 lần check, 0 mismatch, `oracle_max_abs = 0`** (trùng bit), 0 time violation, debug exit bình thường. Hồi quy: so binary Bước 2 ở `--lag 0`, `--lag 1 --lag-alpha 0`, `--lag 1`, và `LAG_CHECK` vs release ở `--lag 1` → stdout/`.sol`/`.sol.log` giống hệt (bỏ dòng `[lag*]`), 30/30. Chi phí extract ≈ 0.02 ms (dsj1000).

### Bước 4: Multiplier + $R_j$ + $f_j$ (A1, A2)
- Cài §2.3–2.4, §3.2–3.3, gọi trong main loop như ở §1. Gọi thêm `Lagrange.init()` và `Lagrange.update(0)` trước vòng lặp.
- Log mỗi lần update: `[lag] it=… uT=… uW=… lamT=… lamW=… gamma=… kappa=… Wbar=… Rbar=… npos=… fmax=… ms=…`, ghi vào `stderr` và `log_report_file`.
- **Test R4 (feasibility):** chạy `--lag 1` trên dsj1000 (chặt về capacity) và pla7397 (chặt về thời gian), 3 seed, checker độc lập xác nhận mọi lời giải hợp lệ.
- **Test R5 (hợp lý):** trên pla7397, $\lambda_T$ ổn định, tức hệ số biến thiên < 20% sau 30 thế hệ; `npos` nằm trong (0, n); không có `nan/inf` trong `city_factor`.
- **ĐÃ LÀM (2026-11-25):** `marginal_update()` (§2.4: $\rho^T=p/(wG_s)$, $\rho^W=p/w$ trên item picked có $w>0$; $\lambda^{new}$ = median của $q$ giá trị nhỏ nhất; bảng tight T/W/B/− với ngưỡng 0.99/0.95; làm mượt β; chặn nan/inf). `update()` mode 1: khi nguồn đổi → `extract()` → $\gamma=\gamma_{obs}$, $\kappa=\kappa_{obs}$, $\bar W=\min(\bar W_{obs},B)$ nếu `calib` → `marginal_update()` → `apply()` nếu γ/λ/W̄ đổi. Mode 0 giữ nguyên hành vi Bước 2–3. Log `[lag] it=… tight=… uT uW lamT lamW lamT_new lamW_new nrhoT nrhoW gamma … ms`.
  **Hai chỉnh sửa so với §2.4, phát hiện khi chạy thử:**
  1. NN tour chỉ là **seed**: nó nhặt ít item (pr107: uW=0.06) nên $G$ nhỏ và $\rho^T$ bị thổi phồng ~150× (λ_T=301 so với ~2 ở lời giải đàn kiến). Sau `update(0)` reset cờ "đã gán" ⇒ lời giải đàn kiến đầu tiên được **gán thẳng**, làm mượt từ lần sau.
  2. Nếu λ mới chỉ mang giá trị seed và ràng buộc của nó **không chặt** ⇒ đặt 0 (complementary slackness). Trước khi sửa, pla7397 (`--alpha3 1 --alpha4 0.5`, lời giải không chặt gì: uT≈0.25–0.36, uW≈0.15–0.2) giữ λ_T=11.8 từ NN tour suốt run.
  **Kết quả (seed cố định, mask thời gian):**
  - Hồi quy: `--lag-mode 0` vs binary Bước 3 `--lag 1`; `--lag 0` vs Bước 3; `--lag 1 --lag-alpha 0` (± detour) vs `--lag 0` — dsj1000 50 gen, pr107_10_unc_10_01 100 gen, pla7397 8 gen → giống hệt (21/21 trên 2 lượt).
  - R4: 24 run `LAG_CHECK` (dsj1000_01_bsc_01_01 chặt W; pr107_10_unc_10_01 chặt T; pla7397_10_bsc_10_01 `alpha3/4` và `--local-search 0 --esaco3 1`) × {seed 1,2,3, `--lag-detour 1`, `--lag-src 1`, `--lag-slack-zero 1 --lag-alpha 2`}: **mọi lời giải feasible** (`thop_check.py`, profit khớp), 0 oracle mismatch, 0 time violation, 0 nan/inf trong log `[lag]`; 2 run debug (`-D_GLIBCXX_ASSERTIONS -ftrapv`) sạch. Bảng tight đúng kỳ vọng: dsj1000 → W, pr107 → T.
  - R5 (pr107_10_unc_10_01, 400 gen): `npos` = 105/107 ổn định, không nan/inf, nhưng CV(λ_T, it≥30) = **42% > 20%**. Nguyên nhân không phải dao động: `lamT_new` thô dịch từ ~2 (it 1–33, best ≈264k) lên ~8–11 (it ≥164, best 270k→277k, CV thô ≈8%); λ làm mượt (β=0.2, chỉ cập nhật khi best đổi) đuổi theo chậm (2.3 → 9.2). Đề xuất: đổi tiêu chí R5 thành CV của `lamT_new` sau khi best plateau, và quét `--lag-beta` trong thực nghiệm (§8). pla7397 `alpha3/4`: λ_T=0 từ it 1 (không ràng buộc nào chặt).
  - Chi phí mỗi update: 0.06 ms (pr107), 0.4–0.8 ms (dsj1000), ~3–9 ms (pla7397) — xa dưới ngân sách 2%/thế hệ.

### Bước 5: Detour (A3)
- Bật bằng `--lag-detour 1`. Test: `detour[j] ≥ 0`, không có láng giềng nào là dummy hoặc đích.
- **ĐÃ LÀM (2026-11-25):** cách tính detour có từ Bước 2; Bước 5 thêm thống kê + kiểm chứng. Khi `--lag-detour 1`, `init()` in `[lag] detour: cities pos zero none clamped_neg skipped_dummy skipped_dest mean max` (stderr + `.sol.log`). Dưới `-DLAG_CHECK` thêm `check_bad_nb` (láng giềng là dummy/đích/chính nó/trùng nhau), `check_neg_or_nan`, `check_brute_mismatch` (quét toàn bộ city: hai khoảng cách nhỏ nhất tới $j$, bỏ $j$ và đích, phải bằng $d(j,a)\le d(j,b)$ — so khoảng cách, không so id vì hòa có thể chọn id khác).
  Kết quả: 8 instance — pr107 ×3, dsj1000 ×2 (EUC_2D), d2103_10_unc_10_01, pla7397_10_bsc_10_01, pla33810_10_bsc_10_01 (CEIL_2D) — **0** bad neighbour, **0** âm/nan, **0** brute mismatch, `none=0`, `clamped_neg=0` (không gặp vi phạm tam giác). Dummy bị bỏ đúng 1 lần (láng giềng của depot), đích 2–3 lần. Tỷ lệ detour = 0: pr107 16/106, d2103 1001/2102, pla7397 2727/7396, pla33810 10787/33809 (điểm thẳng hàng trên lưới); dsj1000 mean 11104, max 116395.
  Hồi quy: binary Bước 4 vs mới, `--lag 1 --lag-detour 1` và `--lag 0` (pr107 100 gen, dsj1000 50 gen) → stdout/`.sol`/`.sol.log` giống hệt; dòng `[lag]` giống hệt ngoài dòng `detour:` và `ms=`. R4 với detour bật: pr107_10_unc_10_01 seed 1–3, pr107_05_usw_05_02 `--local-search 0`, pla7397 `--local-search 0 --esaco3 1` seed 1–2, 1 run debug (`-D_GLIBCXX_ASSERTIONS -ftrapv`, `--lag-alpha 2`) → mọi lời giải feasible (`thop_check.py`), 0 oracle mismatch, 0 nan/inf. Detour có tác dụng khi λ_T > 0 (pr107: R̄ 1279 → 1127 ở it=0, quỹ đạo khác) và không tác dụng khi λ_T = 0 (dsj1000, chặt W) — đúng thiết kế.

### Bước 6 (tùy chọn, chỉ làm nếu A2/A3 có lợi): biến thể phụ thuộc trạng thái (A4)
- Cần đổi `Ant::move_next`: nhân thêm hệ số theo `current` vào `prob_ptr[i]`. Việc này **phá cache `total_nn`** vì giá trị không còn chỉ phụ thuộc $(i,k)$. Chi phí thêm mỗi bước khoảng K lần nhân. Hiện chỉ ghi nhận ý tưởng, tách thành tài liệu riêng khi tới lúc làm.

---

## 6. Bảng file cần sửa

| File | Thay đổi |
|---|---|
| `problem/thopproblem.cpp` | `Parameter`: 10 trường `lag_*` (§4) |
| `main.cpp` | parse và validate cờ; gọi `Lagrange.init()`/`update(0)` sau `compute_heuristic()`; gọi `Lagrange.update(iteration)` cuối mỗi thế hệ; log tham số |
| `pheromone/pheromone.cpp` | `base_factor[]`; tách `compute_heuristic()`; thêm `refresh_heuristic()` public |
| `lagrange/lagrange.cpp` (mới) | toàn bộ §2–3 |
| `aco.cpp` | `#include "lagrange/lagrange.cpp"` sau `optional.cpp` |
| `helper/prof.cpp` | thêm `P_LAG_EXTRACT`, `P_LAG_POTENTIAL`, `P_LAG_REFRESH`, `C_LAG_UPDATES` |
| `packing/packing.cpp` | **không đổi** (chỉ đọc `cityItemStart`, `itemsByCity`, `nu`) |

---

## 7. Độ phức tạp mỗi lần update

| Phần | Chi phí | Ước lượng cho pla85900 (M ≈ 859k, n·K ≈ 1.7M) |
|---|---|---|
| `extract` | O(L + Σ items trên tour) | ≤ 1M phép tính |
| $\lambda$ (nth_element) | O(#picked) | nhỏ |
| $R_j$ | O(M) | khoảng 1M phép tính |
| `refresh_heuristic` | O(n·K) lần `distance` + `pow` | phần đắt nhất; có thể bỏ `pow` nhờ cache (a) ở §3.4 |

Ngân sách chấp nhận được: tổng `P_LAG_*` ≤ 2% thời gian mỗi thế hệ. Nếu vượt thì dùng cache (a) trước, rồi mới tăng `--lag-period`.

---

## 8. Kế hoạch thực nghiệm

Bám theo LPS §9, ánh xạ sang cờ:

| Mức | Cờ |
|---|---|
| A0 | `--lag 0` (baseline) |
| A1 | `--lag 1 --lag-mode 0` |
| A2 | `--lag 1 --lag-mode 1` |
| A3 | A2 + `--lag-detour 1` |

- Instance: nhóm chặt về thời gian (pla7397, pla33810_10, pla85900_10) và nhóm chặt về capacity (dsj1000 bsc_01).
- Quét: `--lag-alpha ∈ {0.5, 1, 2}`, `--lag-q ∈ {20, 50, 100}`, `--lag-beta ∈ {0.1, 0.3}`. Quét trước trên pla7397 để chọn cấu hình, rồi mới chạy instance lớn.
- 10 seed mỗi cấu hình, time limit cố định. Báo cáo median, IQR, Wilcoxon signed-rank và Vargha–Delaney A12 so với A0. Ghi thêm số thế hệ, `P_CONS`, `P_LAG_*`.
- Script: copy từ `scripts/run_fixed_vs_origin_pla85900.py` và `scripts/analyze_pla_fixed_vs_origin.py`, thêm cột cấu hình lag.
- Dự đoán (LPS): nhóm chặt về thời gian được lợi. Ở nhóm chặt về capacity, $R_j$ thu về $\sum(p-\lambda_W w)^+$ nên khác baseline ít.

---

## 9. Checklist bất biến

1. `--lag 0` cho kết quả bit-exact với binary hiện tại (R1).
2. `--lag 1 --lag-alpha 0` cho kết quả bit-exact với `--lag 0` (R2). Nghĩa là `Lagrange` không chạm RNG và không đổi `total_nn` khi $f\equiv1$.
3. `T` dựng lại khớp thời gian của `pack()` (R3).
4. $\lambda_T,\lambda_W,\gamma\ge0$ và hữu hạn; `city_factor[j] > 0` và hữu hạn với mọi $j$.
5. $f_{\text{dest}} = f_{\text{dummy}} = 1$.
6. `pack()` và `ls` không đổi. Mọi lời giải đều qua checker.
7. Không hai "lambda" nào bị nhầm: `nu` = độ dốc tốc độ, `Optional.lambda = 0.05` = λ-branching, `lamT/lamW` = giá phạt (xem mục 8 của tài liệu cho người mới).
