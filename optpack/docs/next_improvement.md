# Hướng cải tiến tiếp theo cho opt-ver-2 (large-scale ThOP)

- Cập nhật: 30/11/2026.
- Tài liệu này dựa trên `large_scale_ThOP_research_notebook.md`, kết quả A/B của All-items Fast Path và một lần phân tích lại dữ liệu per-ant của profiling đợt 2.
- Instance: `pla85900_10_bsc_10_03`, seed 10. Mọi kết luận ở đây đều là **pilot trên 1 instance và 1 seed**.

---

## 0. Trạng thái hiện tại

| Hạng mục | Kết quả |
|---|---|
| All-items Fast Path | Đã xong: branch `optv2-allitems-fastpath`, commit `7fa99be` |
| Tính tương đương | 298/298 lần hit khớp với `pack_full` (plan, profit, weight, seed, travel time); trên 60 gen và 900 s, quỹ đạo `best` và file `.sol` giống từng byte |
| 900 s, off → on | 553 → **664 gen (+20 %)**; pack mỗi gen 1.148 → 0.853 s (**−25.7 %**); loop mỗi gen −16.7 % |
| Hit rate | 60.3 % số lần gọi; mọi fallback đều do time, không lần nào do capacity |
| Best | 693 127 930 ở cả hai bản (gen 532). Bản on đạt mốc này ở 678.6 s, bản off ở 863.5 s |

Fast path chỉ làm nhanh hơn chứ không làm lời giải tốt hơn: 112 generation chạy thêm không cải thiện được best. Muốn tăng profit thì phải thay đổi **phân bố route** mà ACO sinh ra.

---

## 1. Thời gian còn lại nằm ở đâu

- Trong run `t900_on`, pack vẫn chiếm 566 s trên 900 s (63 %). Trong đó **559 s nằm ở 2 632 lần fallback**, trung bình khoảng 212 ms mỗi lần. Các lần hit chỉ tốn khoảng 1.1 ms mỗi lần.
- Nói cách khác, gần như toàn bộ chi phí còn lại là greedy trên các **route time-binding dài**.

### 1.1. Phân tích lại dữ liệu per-ant đợt 2 (7 372 ant)

Ký hiệu `t_all/T` là thời gian đi của phương án lấy toàn bộ items, sau 2-opt, chia cho T. Đây cũng chính là đại lượng mà fast path tính.

| t_all/T | Số ant | profit / best | pack ms / ant |
|---|---:|---:|---:|
| < 0.50 | 2 725 (37 %) | **0.217** | 19 |
| 0.50–0.80 | 951 | 0.767 | 76 |
| 0.80–0.95 | 521 | 0.924 | 93 |
| 0.95–1.00 | 151 | 0.979 | 98 |
| **1.00–1.05** | 140 | **0.986** | 112 |
| 1.05–1.10 | 157 | 0.972 | 112 |
| 1.10–1.30 | 820 (cộng dồn) | khoảng 0.94–0.95 | khoảng 115 |
| 1.30–1.60 | 586 | 0.886 | 132 |
| > 1.60 | 1 618 | 0.775 | 157 |

Ba phát hiện quan trọng:

1. **Elite nằm trong một cửa sổ hẹp.**
   - 66 ant đạt ≥ 99 % best đều có `t_all/T` ở p10/p50/p90 = 0.991 / 1.007 / 1.033.
   - 757 ant đạt ≥ 95 % best có `t_all/T` ở p50 = 1.043, p90 = 1.17.
   - Kích thước route trung vị của các ant này khoảng 61 000 thành phố.
   - Nói cách khác, **route tốt là route mà việc lấy toàn bộ items vừa chạm giới hạn thời gian**.
2. **Lãng phí ở cả hai phía.**
   - 37 % ant có `t_all/T < 0.5` và chỉ đạt 22 % best. Các ant này rẻ nhờ fast path, nhưng vẫn tốn construction, 2-opt và một slot ant.
   - 30 % ant có `t_all/T > 1.3` (2 204 ant) và **tiêu 331 s, tức 54 % tổng thời gian pack**, trong khi chỉ đạt khoảng 0.78–0.89 best.
3. **Bound pruning (P_all ≤ incumbent) hầu như không còn giá trị.**
   - Có 4 374 ant "hopeless", nhưng chỉ **29 ant** trong số đó không phải hit của fast path. Pack time của 29 ant này chỉ khoảng 3 s.
   - Fast path đã thu gần hết lợi ích mà mục 11.1 của notebook dự kiến. **Loại hướng này khỏi roadmap.**

> Lưu ý: `t_all` ở trên đo **sau 2-opt**. Construction chỉ thấy được giá trị **trước 2-opt**. Từ số liệu est1/est0, 2-opt rút ngắn route khoảng 5–10 %, nên ngưỡng trước 2-opt cần được hiệu chỉnh, chẳng hạn 1.05–1.12 thay vì 1.0.

---

## 2. Ưu tiên 1: Resource-Window Termination (RWT)

Đây là thay đổi thuật toán và có thay đổi quỹ đạo tìm kiếm. Đây là hướng nghiên cứu chính, nối tiếp mục 8 của notebook. Điểm mới là dữ liệu ở mục 1.1 đã cho thấy **nên chặn cả hai phía** và **đại lượng điều khiển chính là t_all**.

### 2.1. Shadow state cập nhật O(1) mỗi bước

Construction duy trì thêm bốn đại lượng cho prefix π = (s, …, i). Các đại lượng này dùng cùng mô hình station như `pack()`: thành phố có `cityW > 0`, cộng thêm thành phố đích.

```text
q  = Σ cityW[c]                       (tải nếu lấy hết items)
t  = Σ d(station trước, c) / (vmax - ν·q_trước)
P  = Σ cityP[c]
cap_ok = (q <= C)
```

Ước lượng thời gian nếu đóng route ngay tại i:

$$\widehat T_{\rm close}(i)=t+\frac{d(i,e)}{v_{\max}-\nu q},\qquad r=\widehat T_{\rm close}/T_{\max}.$$

- `cityW` và `cityP` đã có sẵn trong `packing.cpp` (commit `7fa99be`).
- Phép cập nhật chỉ là một lần gọi `distance()` và một phép chia mỗi bước, gần như miễn phí so với roulette.
- Nếu `cap_ok = false`, không tính tốc độ. Trên instance này capacity không bao giờ ràng buộc, nhưng vẫn phải có fallback, ví dụ dùng `r_empty = (L + d(i,e)) / vmax / T`.

### 2.2. Chính sách

| Biến thể | Chặn dưới | Chặn trên |
|---|---|---|
| RWT-0 | – | – (baseline; phải tái tạo đúng quỹ đạo) |
| RWT-L(a) | che đích khỏi roulette, tier2, argmax và global best_next khi r < a | – |
| RWT-U(b) | – | khi r ≥ b thì append đích ngay |
| RWT-LU(a,b) | cả hai | cả hai |
| RWT-S | khi r ∈ [a,b], dừng với xác suất p_stop(r) tăng tuyến tính (mục 8.4 notebook) | |

Grid pilot đề xuất (giá trị r tính trước 2-opt):
- a ∈ {0.5, 0.8, 0.95}
- b ∈ {1.05, 1.10, 1.20}

Dữ liệu ở mục 1.1 gợi ý nên bắt đầu với **RWT-LU(0.95, 1.10)**.

> **Cập nhật sau pilot** (`results/optv2_rwt_pilot/REPORT.md`, commit `ec2da90`): 0.95/1.10 là ngưỡng *sau* 2-opt; r trước 2-opt cao hơn khoảng 8 %. Khoảng 94 % ant dừng ở chặn trên, nên b chính là điểm mục tiêu. Trên 1 seed, 900 s: LU(1.00, 1.10) đạt +0.30 %, LU(1.00, 1.15) đạt +0.18 %. Chặn dưới phải đi kèm `--rwt-cap 1`, vì `r_empty` khiến đích bị che mãi.

### 2.3. Các điểm cần sửa trong code (`colony/ant.cpp`)

- Có 4 nhánh chọn thành phố tiếp theo: 1 kNN roulette, 2 tier2, 3 kNN argmax, 4 global best_next. Khi che đích, **cả 4 nhánh** đều phải loại đích. Nếu không còn ứng viên nào khác, chuyển sang fallback và ghi log `cs_path = 5`.
- Đóng route khi đích **không nằm trong kNN** của thành phố hiện tại. Cần kiểm tra pheromone và `total_info` cho cạnh (i, e) nằm ngoài `nn_list`:
  - Nếu ma trận pheromone thưa, cạnh này không có τ. Deposit lên nó phải xử lý riêng, hoặc chấp nhận là không deposit, nhưng phải ghi rõ.
- `RWT-0` phải không đổi một bit nào của RNG. Khi tắt tính năng, không được rút thêm số ngẫu nhiên.
- Log mỗi ant gồm:
  - stop reason (roulette, chặn trên, hết ứng viên);
  - r lúc đóng route;
  - `t_all/T` sau 2-opt;
  - số lần đích bị che.

  Các log này dùng để hiệu chỉnh tỷ lệ r trước và sau 2-opt.

### 2.4. Kỳ vọng và rủi ro

| Tác động | Hướng |
|---|---|
| Ant có profit thấp (`t_all/T < 0.5`) | giảm mạnh |
| Ant quá dài (`t_all/T > 1.3`) | giảm mạnh, kéo theo pack mỗi ant giảm (đây là 54 % thời gian pack) |
| Hit rate của fast path | **giảm**, vì phần lớn hit hiện là route ngắn |
| Thời gian pack mỗi ant | có thể tăng hoặc giảm, cần đo. Route khoảng 61k thành phố có pack khoảng 110 ms, so với 157 ms ở nhóm > 1.6 |
| Đa dạng | có thể giảm vì mọi ant dồn vào một cửa sổ, nên cần giữ một phần ant baseline, ví dụ 1–2 trên 10 |
| Feedback của pheromone | thay đổi, vì các cạnh vào đích sẽ được deposit từ nhiều thành phố hơn |

**Tiêu chí thành công:** với cùng 900 s, nhiều seed, best cuối hoặc anytime profit phải tốt hơn baseline có fast path (`fp_on`). Tỷ lệ ant ≥ 95 % best tăng là một tín hiệu cơ chế tốt, nhưng chưa đủ để kết luận.

### 2.5. Bước tiếp theo nếu RWT có hiệu quả: target thích nghi

- Học cửa sổ [a, b] từ elite archive, dựa trên quantile của r tại các ant có profit cao, hoặc dùng bandit trên vài bin của r. Đây là mục 9 của notebook.
- Chỉ làm sau khi RWT cố định cho thấy rõ trade-off.

---

## 3. Ưu tiên 2: tăng tốc `pack_full` trên các route fallback, giữ nguyên hành vi

Mục tiêu là cùng plan, cùng RNG và cùng quỹ đạo; kiểm chứng bằng `FP_VERIFY`, mở rộng thành `PF_VERIFY`. Chi phí greedy trong `pack_full` theo profiling đợt 2:

| Loại item | % số item | % thời gian | ns/item |
|---|---:|---:|---:|
| lb_skip (bị loại theo cận thời gian) | 29 % | 27 % | 124 |
| accept nhanh, station mới | 9 % | 24 % | 340 |
| accept nhanh, station cũ | 61 % | 49 % | 107 |

Nếu ưu tiên 1 được áp dụng, các route time-binding sẽ chiếm phần lớn số lần gọi pack. Khi đó tỷ lệ item bị loại sẽ tăng, nên tối ưu **đường reject** đáng làm.

### 3.1. Loại sớm bằng cận tĩnh, trước khi truy vấn Fenwick

Trong vòng greedy (`packing.cpp`), `dlb = geom/s1 + ν·w·d_after/s1²`. Có ba bất đẳng thức:
- `geom_detour ≥ 0` và `d_after ≥ d(node, dest)` theo bất đẳng thức tam giác. Điều này đúng với CEIL_2D; với EUC_2D làm tròn `lround` có thể sai lệch 1 đơn vị nên cần trừ một margin.
- `s1 ≤ vmax`.

Từ đó suy ra cận tĩnh:

$$\text{dlb}\ \ge\ c_j=\frac{\nu\,w_j\,d(\text{node}_j,e)}{v_{\max}^2}.$$

- `dist_to_dest[]` đã được tính sẵn trong `pack_full`.
- Nếu `t_lb + c_j > maxTime + EPS` thì `dlb` cũng sẽ loại item, nên quyết định **giữ nguyên**, mà không cần 3 truy vấn `fc_pre/fw_pre/fen_pre`.
- Có thể siết chặt hơn bằng cách thay `1/vmax²` bằng `1/s_max²`, với `s_max = vmax - ν·W_trước_tối_thiểu`. Cách này chỉ đúng khi có một cận dưới đúng cho tải trước p.
- **Cần đo trước:** tỷ lệ các lần `lb_skip` mà cận tĩnh bắt được, đo bằng counter STAT_PROF. Cận này lỏng khi tải lớn: ở W/C = 0.7, 1/s1² ≈ 7/vmax². Nếu bắt được dưới 30 % thì bỏ hướng này.

### 3.2. Dừng vòng greedy khi không còn item nào có thể được nhận

- Sau khi sort, tính suffix-min của `c_j` theo thứ tự đã sắp xếp, mất O(m) mỗi lần pack.
- Nếu `t_lb + ν/vmax² · sufmin_c[k] > maxTime + EPS` và mọi item còn lại đều sẽ bị `lb_skip`, có thể `break`.
- Cần xử lý riêng các item tại thành phố đích (d = 0, không bao giờ bị loại theo cách này) và item nằm gần đích.
- Đo xem điều kiện dừng kích hoạt ở vị trí k nào. Nếu chỉ kích hoạt ở cuối vòng thì không có lợi.

### 3.3. Không nên làm

- **Bỏ hoặc thay radix sort bằng partial sort:** làm đổi thứ tự xử lý item, nên đổi plan.
- **Lấy mẫu `ptries`:** đã là 1.
- **PackIterative / BitFlip:** không tồn tại trong opt-ver-2.
- **Tối ưu exact sweep:** chỉ chiếm 1.9 % thời gian pack.

---

## 4. Ưu tiên 3: các ablation thuật toán nhỏ

Mỗi ablation dùng một feature flag riêng và benchmark riêng.

| ID | Ý tưởng | Lý do | Rủi ro |
|---|---|---|---|
| LS-skip | Bỏ 2-opt khi route **trước** 2-opt đã all-items feasible. Kiểm tra mất O(n) bằng `allitems_check` | 2-opt trên các ant này tốn 42 s trên tổng 167 s của 2-opt, mà profit không thể tăng | Cạnh được deposit thay đổi, mất tác dụng "làm mượt" route. Nếu RWT làm giảm số route ngắn thì lợi ích cũng giảm |
| End-τ | Nếu RWT-U append đích ngoài kNN, thêm cạnh (i, e) vào pheromone thưa | Để ACO học được điểm đóng route tốt | Tốn bộ nhớ và phải sửa `total_info` |
| Restart | Reinit pheromone của MMAS khi không cải thiện sau G gen, hoặc khi branching factor thấp | Không có cải thiện nào trong 130 gen cuối của `t900_on` | Cần đo đa dạng trước; 1 seed chưa đủ để nói là stagnation |

---

## 5. Đã loại hoặc lùi lại

| Hướng | Lý do |
|---|---|
| Bound pruning P_all ≤ incumbent (mục 11.1 notebook) | Sau fast path chỉ còn 29 ant và khoảng 3 s |
| Lagrangian / 2D-knapsack bound để screening | Mục đích chính là pruning, mà pruning gần như không còn lợi |
| Tối ưu construction riêng | 6.8 % thời gian; tăng tốc 10 lần cũng chỉ được 1.07× |
| Focused ACO, multilevel | Dài hạn; chưa cần khi chưa giải xong vấn đề phân bố route |
| Tăng số ant | Không giải quyết lãng phí, vì 67 % ant nằm ngoài cửa sổ tốt |

---

## 6. Phương pháp benchmark (bắt buộc từ bây giờ)

1. **Máy:**
   - Hiện máy còn 1.8–3.6 GB RAM trống, chạy chung Chrome và Spotify, và đã sleep giữa một run (wall 3 207 s).
   - Cần tắt ứng dụng nền, giữ máy không sleep (`run_ab.ps1` đã có `SetThreadExecutionState`), hoặc tốt nhất là chạy trên server hay Docker như các script `deploy_*.ps1` đã có.
2. **Chạy tuần tự, xen kẽ ABBA.** Không chạy hai solver cùng lúc.
3. **Seed:** pilot với 5 seed ghép cặp. Báo cáo cuối dùng 10–20 seed, kiểm định Wilcoxon signed-rank cùng effect size.
4. **Instance:**
   - `pla85900_10_bsc_10_03` (time-binding);
   - `pla33810` (quy mô trung gian);
   - ít nhất một instance **capacity-binding**, để kiểm tra RWT khi `cap_ok = false` xảy ra thật.
5. **Baseline mới là `fp_on`** (commit `7fa99be`), không dùng `optv2_rel.exe` cũ nữa. Hai bản có cùng quỹ đạo, nhưng `fp_on` nhanh hơn.
6. **Metric:**
   - best cuối;
   - anytime profit ở các mốc 30/100/300/600/900 s;
   - time-to-target;
   - số gen;
   - pack mỗi ant;
   - hit rate;
   - phân bố `t_all/T`;
   - stop reason;
   - tỷ lệ ant ≥ 95 % best.

---

## 7. Roadmap

| Bước | Branch (đề xuất) | Nội dung | Điều kiện để qua bước tiếp |
|---|---|---|---|
| 1 | `optv2-rwt` | Shadow state, RWT-0/L/U/LU, log stop reason. Trước hết kiểm tra RWT-0 khớp với `fp_on` (cùng `.sol`) | RWT-0 giống từng byte |
| 2 | – | Pilot 60 gen và 900 s cho grid (a, b), 1 seed. Hiệu chỉnh tỷ lệ r trước và sau 2-opt | Có cấu hình tốt hơn `fp_on` về best hoặc anytime |
| 3 | – | 5 seed × 2 instance cho 2–3 cấu hình tốt nhất | Cải thiện ổn định, p < 0.05 hoặc effect rõ |
| 4 | `optv2-packfast` | Counter catch-rate cho 3.1/3.2; nếu ≥ 30 % thì implement và verify | Cùng plan, pack giảm ≥ 10 % trên route fallback |
| 5 | – | Re-profile workload sau RWT, vì phân bố route đã khác và bottleneck có thể đổi | – |
| 6 | – | Ablation LS-skip, End-τ, Restart; target thích nghi | Từng cái một |
| 7 | – | Nhiều instance, nhiều seed, viết paper | – |

**Câu hỏi nghiên cứu chính cho paper:** *trong large-scale ThOP, điều khiển kết thúc route theo shadow time của phương án lấy toàn bộ items có tập trung được search vào vùng resource utilization chứa elite, và cải thiện profit dưới cùng ngân sách thời gian hay không?* Mục 1.1 cho thấy có cơ sở để đặt câu hỏi này: elite nằm ở t_all/T ≈ 1.00–1.04, trong khi 67 % ant nằm ngoài vùng đó.

---

## Phụ lục: nguồn số liệu

- Fast path: `results/optv2_fastpath_pla85900/REPORT.md`, các file `t900_*.out`, `g60_*.out`.
- Per-ant: `results/optv2_prof2_pla85900/stat2_pp0.err` (dòng `[ant]`, 7 372 ant, có STAT_PROF).
  - `t_all/T` là trường `tfull`; profit / best là `kept / max(kept)`.
  - Bảng ở mục 1.1 được tính lại từ file này ngày 30/11/2026.
- Phân rã chi phí bên trong pack: `results/optv2_prof2_pla85900/REPORT.md`, mục 3.
