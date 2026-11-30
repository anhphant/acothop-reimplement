# opt-ver-2: walkthrough

`opt-ver-2` là solver ThOP (MMAS + 2-opt + heuristic pack) tốt nhất hiện tại của nhánh `optpack-packing`. Bản này là `teacher-esaco` với `--prepack 0`, cộng thêm hai tối ưu pack **không đổi lời giải**:

- cận Σ d/s²;
- radix sort ổn định.

Kết quả đo:

- **pla33810_10_{bsc,unc,usw}_10_03** (900 s, 2 seed): profit trung bình cao hơn ACO++ khoảng 9 %, chạy được 1 129–1 268 generation.
- **pla85900_10_bsc_10_03:** best 695 002 671, so với ESACO base là 647 204 912.

Chi tiết thuật toán và số liệu nằm trong `optpack/docs/paper_nckh.md`.

### Tình trạng branch `optv2-rwt` (2026-11-30)

| Commit | Nội dung | Đổi quỹ đạo? | Kết quả trên pla85900 bsc, seed 10 |
|---|---|---|---|
| `fe71014`, `4bbb445` | `-DSTAT_PROF`: phân rã runtime và counter cho từng ant (§4.6) | Không | Phát hiện elite có t_all/T ≈ 1.00–1.04, còn 67 % ant nằm ngoài vùng này |
| `7fa99be` | All-items fast path trong `pack()` (§4.7) | **Không** (giống từng byte) | pack −24 %, loop −16 %, +20 % generation |
| `dd50d66` | Shadow state lấy toàn bộ items, cập nhật O(1) trong construction (§4.8) | Không | 0 sai khác trên 213 063 lần kiểm tra |
| `ec2da90` | Chính sách kết thúc route RWT-L/U/LU (§4.9) | **Có** (khi bật) | 900 s, 10 seed ghép cặp, LU(1.00, 1.10): pla85900 thắng 8/10, **+0.215 %, Wilcoxon p = 0.014**; pla33810 thắng 8/10, +0.145 %, p = 0.084 (một phía 0.042) |

Khi không truyền flag `--rwt-*`, bản hiện tại cho kết quả giống hệt `7fa99be` (cùng md5 của `.sol` sau 60 generation). Báo cáo chi tiết nằm ở `optpack/results/optv2_fastpath_pla85900/`, `optv2_rwt_shadow/`, `optv2_rwt_pilot/` (file `REPORT.md`). Phần kiểm chứng trên server SSH (tương đương trên 3 bộ seed/instance mới; 10 seed × 2 instance cho RWT; 40/40 lời giải feasible theo `thop_check.py`) nằm ở `optpack/results/optv2_verify/REPORT.md`. Hướng tiếp theo xem trong `optpack/docs/next_improvement.md`.

---

## 1. Build

Cần g++ có `<bits/stdc++.h>` (GCC hoặc MinGW) và C++17. Toàn bộ chương trình là một translation unit: `main.cpp` `#include` các file `.cpp` còn lại.

**Linux:**

```bash
g++ -std=c++17 -O2 -o optv2 optpack/src/opt-ver-2/main.cpp
```

**Windows (MinGW).** Cần stack 1 GB vì có các mảng lớn trên stack:

```bash
g++ -std=c++17 -O2 -Wl,--stack,1073741824 -o optv2.exe optpack/src/opt-ver-2/main.cpp
```

Trên Linux, chạy `ulimit -s unlimited` (hoặc một giá trị đủ lớn) trước khi chạy, với các instance từ pla33810 trở lên.

**Cờ biên dịch tùy chọn**, dùng để đo hoặc kiểm chứng; khi chạy thật thì không cần:

| Cờ | Tác dụng |
|---|---|
| `-DPACK_PROF` | In bộ đếm chi tiết của pack (`[packprof] ...`) vào stderr khi kết thúc |
| `-DNO_SDS` | Tắt cận Σ d/s² (§3.4). Lời giải giống hệt, chỉ chậm hơn |
| `-DSTD_SORT_IDX` | Dùng `std::sort` với khóa phụ idx thay cho radix. Lời giải giống hệt |
| `-DOLD_SORT` | `std::sort` không có khóa phụ (hành vi cũ) |
| `-DNEXT_VERIFY` | So `choose_best_next` dùng lưới với cách quét O(n), để kiểm tra |
| `-DPACK_RANK` | Đường pack cũ (station theo thứ hạng), giữ lại để so sánh |
| `-DSTAT_PROF` | Phân rã runtime (construction, LS, pack) và counter cho từng ant: lý do kết thúc construction, đường chọn thành phố, nội bộ `pack()` |
| `-DNO_FASTPATH` | Tắt all-items fast path, chỉ dùng `pack_full()`. Lời giải giống hệt |
| `-DFP_VERIFY` | Mỗi lần fast path hit thì chạy lại `pack_full()` từ cùng seed và so plan, profit, weight, time |
| `-DSHADOW_VERIFY` | Kiểm tra shadow state bằng brute-force (mỗi 4 096 bước và cuối construction). In thêm dòng `[sh]` cho từng ant vào stderr để hiệu chỉnh r |

Giới hạn cứng nằm trong `helper/helper.cpp`: `MAX_CITIES = 86000`, `MAX_ITEMS = 860000`, `MAX_KN = 100`, `MAX_ANTS = 500`. Các giá trị này đủ cho pla85900_10.

## 2. Chạy

Cấu hình dùng trong mọi thí nghiệm:

```bash
./optv2 --inputfile instances/pla33810-thop/pla33810_10_bsc_10_03.thop \
  --ants 10 --alpha 1 --beta 2 --rho 0.5 --localsearch 1 \
  --nnants 20 --nnls 20 --seed 10 --time 900 \
  --outputfile bsc_s10.sol > bsc_s10.out 2> bsc_s10.err
```

| Tham số | Mặc định | Ý nghĩa |
|---|---:|---|
| `--inputfile` (hoặc tham số đầu) | — | File `.thop` |
| `--ants` | 500 | Số kiến. **Thí nghiệm dùng 10** |
| `--alpha`, `--beta` | 1, 1 | Số mũ của τ và η. **Thí nghiệm dùng β = 2** |
| `--rho` | 0.1 | Tốc độ bay hơi. **Thí nghiệm dùng 0.5** |
| `--localsearch` | 1 | 0 = tắt, 1 = 2-opt, 2 = 2.5-opt, 3 = 3-opt |
| `--nnants`, `--nnls` | 20, 20 | Số láng giềng cho construction và local search |
| `--time` | 100 | Giới hạn thời gian (giây). Đây là giới hạn mềm, chỉ kiểm tra giữa các generation |
| `--seed` | 1910 | Seed của bộ sinh số ngẫu nhiên |
| `--ptries` | 1 | Số bộ (θ, δ, γ) thử cho mỗi lần pack |
| `--prepack` | 0 | 1 = pack cả trước LS (hành vi cũ của teacher, cho phép hoàn tác LS) |
| `--max-generations` | 0 | Dừng sau N generation thay vì theo thời gian. Dùng cho kiểm chứng bit-identical |
| `--outputfile` | — | Ghi lời giải vào file. Kèm theo `<file>.log` theo định dạng ACO++ |
| `--rwt-a` | 0 | > 0: che thành phố đích khi r < a (RWT-L). r = thời gian lấy hết items nếu đóng route ngay / maxTime |
| `--rwt-b` | 0 | > 0: đóng route ngay khi r ≥ b (RWT-U) |
| `--rwt-cap` | 0 | 1: đóng route khi tải lấy hết items vượt capacity. **Bắt buộc khi dùng `--rwt-a`** |
| `--esaco`, `--esaco2`, `--esaco3` | 0 | Cơ chế ESACO S1/S2/S3. Mặc định tắt và không dùng trong bản tốt nhất |
| `--logfile` | — | Chuyển stderr vào file |

Một số cờ của ACO++ (`--mmas`, `--dlb`, `--q0`, ...) được chấp nhận rồi bỏ qua, để script cũ vẫn chạy được. `--alpha3` và `--alpha4` chỉ nhận giá trị 0.

**Đầu ra:**

- **stdout:** dòng `best ... iteration ... time ...` mỗi khi best cải thiện. Khi kết thúc in `Generations: N`, `Packing calls: M` và `Best objective: ...`.
- **stdout, cuối run:**
  - `[fp] ...`: số lần fast path hit hoặc fallback, thời gian kiểm tra, thời gian `pack_full()`;
  - `[rwt] ...`: tham số RWT, stop reason (natural / upper / capacity / mask-exhausted), histogram r lúc đóng route;
  - `[sh] verify: ...`: chỉ in khi build với `-DSHADOW_VERIFY`.
- **stderr:** log debug và các dòng `[prof] it=...` cho từng generation (thời gian construction, pack, LS và thống kê `choose_best_next`).
- **`.sol`:** hai dòng. Dòng 1 là danh sách thành phố có vật phẩm được lấy, theo thứ tự tour, đánh số từ 1. Dòng 2 là danh sách vật phẩm được lấy, đánh số từ 1. Đây là định dạng của bộ benchmark ThOP.

**Kiểm tra lời giải độc lập:**

```bash
python optpack/verification/thop_check.py <instance.thop> <solution.sol>
# profit=... weight=... cap=... time=... maxTime=... feasible=1
```

## 3. Cấu trúc mã nguồn

```
main.cpp                 parse tham số, vòng lặp generation, ghi .sol
helper/helper.cpp        hằng số MAX_*, RNG ran01, timer, log
problem/thopproblem.cpp  đọc .thop, Parameter, distance(), grid_knn()
aco.cpp                  State/Component, tour NN khởi tạo, ACOinit()
pheromone/nextgrid.cpp   lưới + danh sách 128 láng giềng dự phòng cho choose_best_next   (§3.1)
pheromone/pheromone.cpp  pheromone thưa: kNN phẳng + bảng băm + chỉ mục kNN ngược (CSR)
colony/ant.cpp           một con kiến: luật chuyển, choose_best_next, shadow state, RWT   (§4.8, §4.9)
colony/colony.cpp        cả đàn: dựng tour cho mọi kiến
ls/ls.cpp                2-opt / 2.5-opt / 3-opt kèm don't-look bits
packing/packing.cpp      heuristic pack: allitems_check + fast path, pack_full  (§4.2, §4.4, §4.5, §4.7)
daemon_actions/optional.cpp  mỗi generation: LS + pack từng kiến, cập nhật best, deposit pheromone, thống kê
```

### Luồng một generation (`main.cpp`)

```
ACOinit():  grid kNN → nextGrid.build() → tour NN + LS + pack (khởi tạo best, τ0) → Pheromone.init
loop đến khi hết --time:
  Colony.ants_generation_and_activity()   # 10 kiến dựng tour (ant.cpp: move_next / choose_best_next)
  Optional.update_statistics(it)          # mỗi kiến: 2-opt → pack (chỉ sau LS, vì --prepack 0) → cập nhật best
  Pheromone.pheromone_evaporation()
  Optional.daemon_actions(it)             # MMAS: deposit theo best, giới hạn τmin/τmax
  Optional.search_control_and_statistics(it)
  Pheromone.compute_nn_list_total_information()
```

## 4. Các tối ưu và vị trí trong mã

Các tối ưu 4.1, 4.2, 4.4, 4.5, 4.7 và 4.8 **không đổi lời giải**. Đã kiểm bằng cách so file `.sol` và quỹ đạo best-so-far theo từng byte, trên dsj1000, pr107, pla7397 và pla33810 (bsc, unc, usw) ở 30 generation, cùng pla33810 bsc và pla85900 bsc ở 300 generation.

### 4.1 `choose_best_next` bằng lưới (`pheromone/nextgrid.cpp`, `colony/ant.cpp`)

Khi cả 20 láng giềng đều đã ghé, ta cần thành phố chưa ghé có τ^α·η^β lớn nhất.

- Các cung "đặc biệt" (kNN, kNN ngược, cung trong bảng băm) được duyệt trực tiếp.
- Mọi cung khác dùng chung pheromone nền. Vì vậy cung nền tốt nhất chính là thành phố chưa ghé gần nhất.
- Thành phố đó được tìm trước trong danh sách 128 láng giềng dự phòng. Nếu không có, tìm theo từng vành trên lưới, dừng khi `d + 1 <= r * cell`, nên kết quả là chính xác.

Kết quả trên pla85900: construction giảm từ 45–92 s xuống 0.07–0.12 s mỗi generation.

### 4.2 Station theo vị trí tour (`packing/packing.cpp`, phần `#ifndef PACK_RANK`)

Mọi đại lượng được lưu theo vị trí q trên tour. Các station nối với nhau bằng danh sách liên kết đôi. Ba cây Fenwick `fen`, `fwt`, `fcnt` dùng để tìm station liền trước/liền sau và cộng dồn hậu tố trong O(log L).

Kết quả trên pla85900: greedy giảm từ 58.8 s xuống 10.4 s.

### 4.3 `--prepack 0` (`daemon_actions/optional.cpp`, `do_prepack`)

Bỏ lượt pack trước LS. Đây là thay đổi **duy nhất làm đổi quỹ đạo**: số lần pack giảm một nửa và số generation tăng khoảng ×1.75. Trên pla85900 bsc với 6 seed, profit +0.12 %, thắng 4/6 seed (Wilcoxon p = 0.31).

### 4.4 Cận Σ d/s² (`packing/packing.cpp`, phần `#ifndef NO_SDS`)

- Cây Fenwick `fA` giữ `A[q] = d_q / s_q²`, với s_q là tốc độ tại lần tính chính xác gần nhất.
- `dW` là khối lượng đã nhận kể từ lần đó.
- Lambda `sds` cho cận dưới và cận trên của mức tăng thời gian khi thêm vật phẩm khối lượng w:
  - cận dưới `ν·w·ΣA`;
  - cận trên `ν·w·ΣA·s_end² / ((s_end − ν·dW)(s_end − ν(dW+w)))`.
- Biên quyết định:
  - reject khi vượt `REJ = maxTime·(1+1e-9)+EPS`;
  - accept khi không vượt `SAFE = maxTime·(1−1e-9)`.
- Fenwick chỉ được truy vấn khi cận cũ không quyết được. `rebuildA` chỉ chạy khi A cũ vẫn chưa quyết được và `dW > 0`.
- Trong exact sweep, dừng sớm khi `current_total_time + (t_time - ptime_at[q]) > REJ`.

Số bước exact giảm: pla85900 bsc từ 7.8·10⁹ xuống 7.5·10⁶, pla33810 bsc từ 4.3·10⁹ xuống 3.2·10⁵. Pack nhanh hơn khoảng ×2 trên pla85900.

### 4.5 Radix sort (`packing/packing.cpp`, `radix_sort_scores()`)

Khóa double được đổi sang uint64 có giữ thứ tự, gộp −0.0 vào +0.0. Sau đó chạy LSD radix sort 11 bit, 6 lượt, bỏ qua các lượt mà mọi khóa có cùng chữ số.

`item_scores` vốn được tạo theo idx tăng dần, nên sort ổn định cho đúng thứ tự (score, idx). Thứ tự này trùng với `ItemScore::operator<` (có khóa phụ idx).

Sort nhanh hơn ×2.7–2.9. Trong 900 s trên pla33810, số generation tăng +59 % (bsc), +10 % (unc), +21 % (usw) so với bản chỉ có 4.3.

### 4.6 Instrumentation `-DSTAT_PROF`

- Đo runtime theo từng khâu và hiệu quả của từng ant, không đổi lựa chọn hay luồng RNG.
- Kết luận chính (đợt 2, 7 372 ant):
  - với ant có t_all/T > 1.3, `pack()` chiếm 54 % thời gian pack;
  - khoảng một nửa số route đủ ngắn để lấy hết items;
  - elite tập trung ở t_all/T ≈ 1.00–1.04.

  Đây là cơ sở cho §4.7 và §4.9.

### 4.7 All-items fast path (`packing/packing.cpp`, `allitems_check`, `pack()`)

- **Precompute:** `cityW[c]`, `cityP[c]` là tổng weight và profit của items tại thành phố c, tính trong `packInit`.
- **Kiểm tra feasibility, O(L):** trước khi scoring, `allitems_check` duyệt tour với cùng mô hình station và cùng phép tính số thực như `pack_full`:
  - station gồm các thành phố có `cityW > 0` và thành phố đích;
  - tốc độ = vmax − ν·W;
  - tiêu chí chấp nhận: `!(t − 1e-9 > maxTime)` và `W ≤ C`.
- **Nếu feasible:** trả plan lấy toàn bộ items và tiêu thụ đúng 3·ptries lần `ran01` như `pack_full`, nên luồng RNG không đổi.
- **Nếu không feasible:** gọi `pack_full()` nguyên vẹn.
- **Kiểm chứng:** với `-DFP_VERIFY`, 298/298 hit khớp plan, profit, weight và Δt = 0. Run 900 s cho cùng `.sol`.

### 4.8 Shadow state lấy toàn bộ items (`colony/ant.cpp`, `visit_component`, `r_close`)

- **Đại lượng duy trì:** construction cập nhật O(1) mỗi bước `sh_q` (tải), `sh_P` (profit), `sh_t` (thời gian), `sh_prev` (station gần nhất), `sh_cap_ok` và `sh_L` (độ dài prefix).
- **`r_close()`:** bằng (sh_t + d(sh_prev, e)/(vmax − ν·sh_q)) / maxTime, tức đúng thời gian lấy hết items của route (prefix, e).
  - Khi vượt capacity, hàm trả về `r_empty`. Giá trị này **không dùng làm tín hiệu được**, vì với route dài nó chỉ khoảng 0.86–1.08.
- **Hiệu chỉnh:** 2-opt làm r giảm khoảng 8 % (trung vị r1/r0 = 0.918). Ant ≥ 99 % best có r0 ≈ 1.08–1.14.

### 4.9 Resource-Window Termination (`colony/ant.cpp`, `move_next`)

- **Khi tắt** (mọi `--rwt-*` = 0): không thêm phép tính nào, giống hệt bản cũ.
- **r < a:** đặt `visited[e] = true`. Đích bị loại khỏi cả 4 nhánh chọn: kNN roulette, tier-2, argmax, `best_next`.
  - Nếu `best_next` không còn ứng viên nào thì bỏ che và đóng route (stop = 3).
- **r ≥ b, hoặc vượt capacity khi `--rwt-cap 1`:** append đích ngay, không rút số ngẫu nhiên.
- Cạnh (i, e) nằm ngoài kNN vẫn được deposit qua map arc của pheromone.
- **Kết quả pilot (pla85900 bsc, seed 10):**

  | Cấu hình | Số generation trong 900 s | Best 900 s | Ant ≥ 99 % ref (60 gen) |
  |---|---:|---:|---:|
  | baseline | 712 | 693 127 930 | 14 |
  | LU(1.00, 1.15) + cap | 389 | 694 370 888 (+0.18 %) | 86 |
  | LU(1.00, 1.10) + cap | 458 | **695 227 313 (+0.30 %)** | – |
  | L(1.05) không có cap | – | hỏng: 284/600 ant đi hết các thành phố | 11 |

- **Nhận xét:**
  - Khoảng 94 % ant dừng ở chặn trên, nên **b là tham số quyết định**.
  - Số generation giảm 36–45 %, vì fast path chỉ còn hit 22–27 %. `pack_full` giờ là bottleneck.
- **Kiểm chứng 10 seed** (`results/optv2_verify/`): pla85900 +0.215 % (8/10, p = 0.014); pla33810 +0.145 % (8/10, p = 0.084).
- **Chưa làm:**
  - instance unc/usw và instance capacity-binding;
  - thử b = 1.05;
  - tăng tốc `pack_full` (next_improvement.md §3).

## 5. Tái hiện kết quả

| Thí nghiệm | Script / thư mục kết quả |
|---|---|
| Chỉ opt-ver-2 trên pla33810, 2 seed, 900 s | `ONLY=optv2 NPROC=6 python optpack/scripts/run_all_versions_pla33810.py` → `results/allver_pla33810/` |
| 8 phiên bản + ACO++, cùng đợt | cùng script, không đặt `ONLY`. Cần thêm `src/teacher-esaco` và `src/teacher-esaco-orig`, hai thư mục này chưa có trong repo |
| Fast path A/B (60 gen, 900 s) | `optpack/results/optv2_fastpath_pla85900/run_ab.ps1`, `compare.py` |
| Shadow verify và hiệu chỉnh r | build `-DSHADOW_VERIFY`, rồi chạy `optpack/results/optv2_rwt_shadow/analyze_shadow.py <tag>` |
| Pilot RWT | `optpack/results/optv2_rwt_pilot/run_ab.ps1 -gens 60 -summary s.txt -runs @('rwt.exe:tag:--rwt-a 1.00 --rwt-b 1.10 --rwt-cap 1')`, sau đó `pilot_stats.py` |
| Kiểm chứng bit-identical | chạy hai bản (ví dụ có và không có `-DNO_SDS`) với cùng `--seed` và `--max-generations 30`, rồi so `.sol` và các dòng `best` |

Lưu ý:

- Run dừng ở generation nào là tùy tải máy, nên profit 900 s dao động giữa các đợt chạy, kể cả với cùng seed. Chỉ nên so các phiên bản **trong cùng một đợt**.
- Mỗi run dùng một nhân; script chạy `NPROC` run song song. Các A/B trên máy local thì **chạy tuần tự**, không chạy hai solver cùng lúc.
- Trên pla85900, phần khởi tạo mất khoảng 43 s, trong đó tour NN chiếm 38.9 s.
