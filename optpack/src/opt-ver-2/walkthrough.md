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

**Chỉ có một bản build.** Từ 12/12/2026 code không còn `#ifdef` hay cờ `-D...` nào (`refactor_plan_noifdef.md`; bản cũ ở tag `optv2-last-ifdef`). Thay vào đó:

| Muốn | Dùng |
|---|---|
| Ablation: tắt cận Σ d/s² (§4.4) | `--sds 0`. Lời giải giống hệt, chỉ chậm hơn |
| Ablation: tắt all-items fast path (§4.7) | `--fastpath 0`. Lời giải giống hệt |
| Kiểm "không đổi lời giải" sau khi sửa code | `tests/golden.sh <thư_mục_ra> [cờ g++]`: 9 cấu hình, so với lần chạy trước; tự kiểm `--sds 0` và `--fastpath 0` cho cùng dấu vân tay |
| Kiểm bản nhanh == bản định nghĩa | `tests/check.sh <thư_mục_ra>` (chương trình `tests/check_main.cpp`): pack so với `reference/pack_reference.cpp`, fast path so với `greedy_pack()`, có/không cận Σd/s², `best_next` so với quét O(n), đọc pheromone nhanh so với tra cứu thẳng, tour NN so với quét O(n²), trạng thái cập nhật dần của station LS. Thay các cờ `-D*_VERIFY` cũ |
| Đo | Luôn bật: dòng `[prof]` mỗi generation (stderr), `[fp]`, `[pack]`, `[stat]` cuối run (stdout); code ở `diagnostics/` |

Giới hạn cứng nằm trong `core/common.cpp`: `MAX_CITIES = 86000`, `MAX_ITEMS = 860000`, `MAX_KN = 100`, `MAX_ANTS = 500`. Các giá trị này đủ cho pla85900_10.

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
| `--localsearch` | 1 | 0 = tắt, 1 = 2-opt (2.5-opt và 3-opt đã xóa 2026-12-11) |
| `--nnants`, `--nnls` | 20, 20 | Số láng giềng cho construction và local search |
| `--time` | 100 | Giới hạn thời gian (giây). Đây là giới hạn mềm, chỉ kiểm tra giữa các generation |
| `--seed` | 1910 | Seed của bộ sinh số ngẫu nhiên |
| `--ptries` | 1 | Số bộ (θ, δ, γ) thử cho mỗi lần pack |
| `--prepack` | 0 | 1 = pack cả trước LS (hành vi cũ của teacher, cho phép hoàn tác LS) |
| `--max-generations` | 0 | Dừng sau N generation thay vì theo thời gian. Dùng cho kiểm chứng bit-identical |
| `--outputfile` | — | Ghi lời giải vào file. Kèm theo `<file>.log` theo định dạng ACO++ |
| `--polish`, `--polish-every`, `--polish-reserve`, `--polish-max` | **2**, 100, 60, 30 | Đánh bóng lộ trình theo trạm (`extensions/polish/`). Mặc định là cấu hình P2 (GO ở E8 và E10, từ 2026-12-12). ACO dừng sớm `polish-reserve` giây để polish lần cuối. `--polish 0` tắt |
| `--logfile` | — | Chuyển stderr vào file |

Một số cờ của ACO++ (`--mmas`, `--dlb`, `--q0`, ...) được chấp nhận rồi bỏ qua, để script cũ vẫn chạy được. `--alpha3` và `--alpha4` chỉ nhận giá trị 0. Các cờ đã xóa (`--esaco*`, `--rwt-*`, `--ft`, `--logscore`, `--step-online`, `--delayed-online`, `--delta`) chỉ còn nhận giá trị "tắt" cũ (xem `CHANGELOG.md`).

**Đầu ra:**

- **stdout:** dòng `best ... iteration ... time ...` mỗi khi best cải thiện. Khi kết thúc in `Generations: N`, `Packing calls: M` và `Best objective: ...`.
- **stdout, cuối run:**
  - `[fp] ...`: số lần fast path hit hoặc fallback, thời gian kiểm tra, thời gian `greedy_pack()`;
  - `[polish] it=... P a -> b ...` mỗi lần polish và `[polish] summary ...` (khi `--polish` khác 0).
- **stderr:** log debug và các dòng `[prof] it=...` cho từng generation (thời gian construction, pack, LS và thống kê `choose_best_next`).
- **`.sol`:** hai dòng. Dòng 1 là danh sách thành phố có vật phẩm được lấy, theo thứ tự tour, đánh số từ 1. Dòng 2 là danh sách vật phẩm được lấy, đánh số từ 1. Đây là định dạng của bộ benchmark ThOP.

**Kiểm tra lời giải độc lập:**

```bash
python optpack/verification/thop_check.py <instance.thop> <solution.sol>
# profit=... weight=... cap=... time=... maxTime=... feasible=1
```

## 3. Cấu trúc mã nguồn

Bản đồ cho người không đọc code: `MAP.md`. `main.cpp` là mục lục: nó include các module theo đúng thứ tự dưới đây (một đơn vị biên dịch, lệnh build không đổi).

```
main.cpp                          mục lục + vòng lặp generation (khoảng 60 dòng)
core/common.cpp                   hằng số MAX_*, RNG ran01, đồng hồ, log
core/config.cpp                   Parameter, parse_arguments(), phần đầu <output>.log
core/instance.cpp                 đọc .thop, distance(), grid_knn(), cận trên UB
core/packing.cpp                  chọn đồ: fits_if_take_everything + fast path, greedy_pack  (§4.2, §4.4, §4.5, §4.7)
core/route.cpp                    Component, knn[], State (lộ trình + kế hoạch chọn đồ)
core/nextgrid.cpp                 lưới + danh sách 128 láng giềng dự phòng cho choose_best_next   (§3.1)
core/pheromone.cpp                pheromone thưa: kNN phẳng + bảng băm + chỉ mục kNN ngược (CSR)
core/ant.cpp                      một con kiến: luật chuyển, choose_best_next   (§4.8)
core/colony.cpp                   cả đàn: dựng tour cho mọi kiến
core/two_opt.cpp                  2-opt kèm don't-look bits
core/solver.cpp                   mỗi generation: 2-opt + pack từng kiến, cập nhật best, deposit, restart
core/setup.cpp                    ACOinit(): kNN, tour NN khởi tạo, τ0, đàn kiến; termination_criterion()
core/output.cpp                   tóm tắt cuối run, ghi .sol
extensions/polish/                station_ls.cpp (đánh bóng lộ trình theo trạm), polish_aco.cpp (--polish)
reference/                        bản chậm, dễ đọc: pack_reference.cpp, best_next_scan.cpp, nn_tour_scan.cpp (chỉ tests dùng)
diagnostics/                      profiler.cpp (pack_stats, phase_times, ScopedTimer), report.cpp (mọi thứ in ra để đo)
tests/                            golden.sh (không đổi lời giải), check.sh + check_main.cpp (bản nhanh == bản định nghĩa)
tools/                            gapcert_main.cpp (E12), polish_main.cpp (E3)
```

### Luồng một generation (`main.cpp`)

```
ACOinit():  grid kNN → nextGrid.build() → tour NN + LS + pack (khởi tạo best, τ0) → Pheromone.init
loop đến khi hết --time:
  solver.build_routes(it)                 # 10 kiến dựng tour (ant.cpp: move_next / choose_best_next)
  solver.evaluate_ants(it)                # mỗi kiến: 2-opt → pack (chỉ sau LS, vì --prepack 0) → cập nhật best
  Pheromone.pheromone_evaporation()
  solver.deposit_pheromone(it)            # MMAS: deposit theo best, giới hạn τmin/τmax
  solver.restart_if_stagnant(it)
  Pheromone.prepare_next_generation()
```

## 4. Các tối ưu và vị trí trong mã

Các tối ưu 4.1, 4.2, 4.4, 4.5, 4.7 và 4.8 **không đổi lời giải**. Đã kiểm bằng cách so file `.sol` và quỹ đạo best-so-far theo từng byte, trên dsj1000, pr107, pla7397 và pla33810 (bsc, unc, usw) ở 30 generation, cùng pla33810 bsc và pla85900 bsc ở 300 generation.

### 4.1 `choose_best_next` bằng lưới (`core/nextgrid.cpp`, `core/ant.cpp`)

Khi cả 20 láng giềng đều đã ghé, ta cần thành phố chưa ghé có τ^α·η^β lớn nhất.

- Các cung "đặc biệt" (kNN, kNN ngược, cung trong bảng băm) được duyệt trực tiếp.
- Mọi cung khác dùng chung pheromone nền. Vì vậy cung nền tốt nhất chính là thành phố chưa ghé gần nhất.
- Thành phố đó được tìm trước trong danh sách 128 láng giềng dự phòng. Nếu không có, tìm theo từng vành trên lưới, dừng khi `d + 1 <= r * cell`, nên kết quả là chính xác.

Kết quả trên pla85900: construction giảm từ 45–92 s xuống 0.07–0.12 s mỗi generation.

### 4.2 Station theo vị trí tour (`core/packing.cpp`, `greedy_pack()`)

Mọi đại lượng được lưu theo vị trí q trên tour. Các station nối với nhau bằng danh sách liên kết đôi. Ba cây Fenwick `fen_len`, `fen_load`, `fen_count` (trong `struct StationRoute`) dùng để tìm station liền trước/liền sau và cộng dồn hậu tố trong O(log L).

Kết quả trên pla85900: greedy giảm từ 58.8 s xuống 10.4 s.

### 4.3 `--prepack 0` (`core/solver.cpp`, `do_prepack`)

Bỏ lượt pack trước LS. Đây là thay đổi **duy nhất làm đổi quỹ đạo**: số lần pack giảm một nửa và số generation tăng khoảng ×1.75. Trên pla85900 bsc với 6 seed, profit +0.12 %, thắng 4/6 seed (Wilcoxon p = 0.31).

### 4.4 Cận Σ d/s² (`core/packing.cpp`, phần `sds` của `StationRoute`; tắt bằng `--sds 0`)

- Cây Fenwick `fen_A` giữ `A[q] = d_q / s_q²`, với s_q là tốc độ tại lần tính chính xác gần nhất.
- `dW` (`load_since_A`) là khối lượng đã nhận kể từ lần đó.
- Hàm `sds_bounds` cho cận dưới và cận trên của mức tăng thời gian khi thêm vật phẩm khối lượng w:
  - cận dưới `ν·w·ΣA`;
  - cận trên `ν·w·ΣA·s_end² / ((s_end − ν·dW)(s_end − ν(dW+w)))`.
- Biên quyết định:
  - reject khi vượt `REJ = maxTime·(1+1e-9)+EPS`;
  - accept khi không vượt `SAFE = maxTime·(1−1e-9)`.
- Fenwick chỉ được truy vấn khi cận cũ không quyết được. `rebuild_A` chỉ chạy khi A cũ vẫn chưa quyết được và `dW > 0`.
- Trong exact sweep, dừng sớm khi `time_exact + (t - time_after[q]) > REJ`.

Số bước exact giảm: pla85900 bsc từ 7.8·10⁹ xuống 7.5·10⁶, pla33810 bsc từ 4.3·10⁹ xuống 3.2·10⁵. Pack nhanh hơn khoảng ×2 trên pla85900.

### 4.5 Radix sort (`core/packing.cpp`, `radix_sort_scores()`)

Khóa double được đổi sang uint64 có giữ thứ tự, gộp −0.0 vào +0.0. Sau đó chạy LSD radix sort 11 bit, 6 lượt, bỏ qua các lượt mà mọi khóa có cùng chữ số.

`item_scores` vốn được tạo theo idx tăng dần, nên sort ổn định cho đúng thứ tự (score, idx). Thứ tự này trùng với `ItemScore::operator<` (có khóa phụ idx).

Sort nhanh hơn ×2.7–2.9. Trong 900 s trên pla33810, số generation tăng +59 % (bsc), +10 % (unc), +21 % (usw) so với bản chỉ có 4.3.

### 4.6 Instrumentation (cờ `-DSTAT_PROF` cũ, đã bỏ 12/12/2026)

- Đo runtime theo từng khâu và hiệu quả của từng ant, không đổi lựa chọn hay luồng RNG. Phần thống kê từng ant đã xong việc và đã bỏ (tag `optv2-last-ifdef`); bộ đếm của pack và thời gian từng pha nay luôn bật (`diagnostics/`).
- Kết luận chính (đợt 2, 7 372 ant):
  - với ant có t_all/T > 1.3, `pack()` chiếm 54 % thời gian pack;
  - khoảng một nửa số route đủ ngắn để lấy hết items;
  - elite tập trung ở t_all/T ≈ 1.00–1.04.

  Đây là cơ sở cho §4.7 và §4.9.

### 4.7 All-items fast path (`core/packing.cpp`, `fits_if_take_everything`, `pack_items()`)

- **Precompute:** `cityW[c]`, `cityP[c]` là tổng weight và profit của items tại thành phố c, tính trong `packInit`.
- **Kiểm tra feasibility, O(L):** trước khi scoring, `fits_if_take_everything` duyệt tour với cùng mô hình station và cùng phép tính số thực như `greedy_pack`:
  - station gồm các thành phố có `cityW > 0` và thành phố đích;
  - tốc độ = vmax − ν·W;
  - tiêu chí chấp nhận: `t ≤ maxTime` và `W ≤ C`, đúng như `thop_check.py` (trước 2026-12-11 là `!(t − 1e-9 > maxTime)`).
- **Nếu feasible:** trả plan lấy toàn bộ items và tiêu thụ đúng 3·ptries lần `ran01` như `greedy_pack`, nên luồng RNG không đổi.
- **Nếu không feasible:** gọi `greedy_pack()` nguyên vẹn.
- **Kiểm chứng:** `tests/check.sh` so mọi hit với `greedy_pack()` từ cùng seed (trước đây cờ `-DFP_VERIFY`: 298/298 hit khớp plan, profit, weight và Δt = 0; run 900 s cho cùng `.sol`). Tắt để so sánh: `--fastpath 0`.

### 4.8 Đã xóa: RWT và fixed tour

- **RWT** (shadow state lấy hết đồ, RWT-A/B/L/U/cap): không biến thể nào GO; RWT-B tạm dừng sau E9 rồi bị xóa ngày 2026-12-12. Số liệu ở `results/optv2_rwt_pilot/`, `results/optv2_verify/`, `results/rwt_generic/`, `results/e9_rwt_large/`.
- **Fixed tour** (`--ft`): E11 NO-GO, xóa ngày 2026-12-12. Số liệu ở `results/e11_fixed_tour/`.
- Code cũ còn trong lịch sử git (commit `a4100f7`) và thư mục `optpack/src/opt-ver-2-backup-20261212/`.

## 5. Tái hiện kết quả

| Thí nghiệm | Script / thư mục kết quả |
|---|---|
| Chỉ opt-ver-2 trên pla33810, 2 seed, 900 s | `ONLY=optv2 NPROC=6 python optpack/scripts/run_all_versions_pla33810.py` → `results/allver_pla33810/` |
| 8 phiên bản + ACO++, cùng đợt | cùng script, không đặt `ONLY`. Cần thêm `src/teacher-esaco` và `src/teacher-esaco-orig`, hai thư mục này chưa có trong repo |
| Fast path A/B (60 gen, 900 s) | `optpack/results/optv2_fastpath_pla85900/run_ab.ps1`, `compare.py` |
| Pilot RWT, shadow verify (đã xóa) | cần binary build từ commit `a4100f7`; script: `optpack/results/optv2_rwt_pilot/run_ab.ps1`, `pilot_stats.py` |
| Kiểm chứng bit-identical | `tests/golden.sh <thư_mục> [cờ g++]` (9 cấu hình), so `golden.txt` của hai bản |

Lưu ý:

- Run dừng ở generation nào là tùy tải máy, nên profit 900 s dao động giữa các đợt chạy, kể cả với cùng seed. Chỉ nên so các phiên bản **trong cùng một đợt**.
- Mỗi run dùng một nhân; script chạy `NPROC` run song song. Các A/B trên máy local thì **chạy tuần tự**, không chạy hai solver cùng lúc.
- Trên pla85900, phần khởi tạo mất khoảng 43 s, trong đó tour NN chiếm 38.9 s.
