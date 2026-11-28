# opt-ver-2: walkthrough

`opt-ver-2` là solver ThOP (MMAS + 2-opt + heuristic pack) tốt nhất hiện tại của nhánh `optpack-packing`. Bản này là `teacher-esaco` với `--prepack 0`, cộng thêm hai tối ưu pack **không đổi lời giải**:

- cận Σ d/s²;
- radix sort ổn định.

Kết quả đo:

- **pla33810_10_{bsc,unc,usw}_10_03** (900 s, 2 seed): profit trung bình cao hơn ACO++ khoảng 9 %, chạy được 1 129–1 268 generation.
- **pla85900_10_bsc_10_03:** best 695 002 671, so với ESACO base là 647 204 912.

Chi tiết thuật toán và số liệu nằm trong `optpack/docs/paper_nckh.md`.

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
| `--esaco`, `--esaco2`, `--esaco3` | 0 | Cơ chế ESACO S1/S2/S3. Mặc định tắt và không dùng trong bản tốt nhất |
| `--logfile` | — | Chuyển stderr vào file |

Một số cờ của ACO++ (`--mmas`, `--dlb`, `--q0`, ...) được chấp nhận rồi bỏ qua, để script cũ vẫn chạy được. `--alpha3` và `--alpha4` chỉ nhận giá trị 0.

**Đầu ra:**

- **stdout:** dòng `best ... iteration ... time ...` mỗi khi best cải thiện. Khi kết thúc in `Generations: N`, `Packing calls: M` và `Best objective: ...`.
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
colony/ant.cpp           một con kiến: luật chuyển, choose_best_next
colony/colony.cpp        cả đàn: dựng tour cho mọi kiến
ls/ls.cpp                2-opt / 2.5-opt / 3-opt kèm don't-look bits
packing/packing.cpp      heuristic pack  (§3.2, §3.4, §3.5)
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

Các tối ưu 4.1, 4.2, 4.4 và 4.5 **không đổi lời giải**. Đã kiểm bằng cách so file `.sol` và quỹ đạo best-so-far theo từng byte, trên dsj1000, pr107, pla7397 và pla33810 (bsc, unc, usw) ở 30 generation, cùng pla33810 bsc và pla85900 bsc ở 300 generation.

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

## 5. Tái hiện kết quả

| Thí nghiệm | Script / thư mục kết quả |
|---|---|
| Chỉ opt-ver-2 trên pla33810, 2 seed, 900 s | `ONLY=optv2 NPROC=6 python optpack/scripts/run_all_versions_pla33810.py` → `results/allver_pla33810/` |
| 8 phiên bản + ACO++, cùng đợt | cùng script, không đặt `ONLY`. Cần thêm `src/teacher-esaco` và `src/teacher-esaco-orig`, hai thư mục này chưa có trong repo |
| Kiểm chứng bit-identical | chạy hai bản (ví dụ có và không có `-DNO_SDS`) với cùng `--seed` và `--max-generations 30`, rồi so `.sol` và các dòng `best` |

Lưu ý:

- Run dừng ở generation nào là tùy tải máy, nên profit 900 s dao động giữa các đợt chạy, kể cả với cùng seed. Chỉ nên so các phiên bản **trong cùng một đợt**.
- Mỗi run dùng một nhân; script chạy `NPROC` run song song.
- Trên pla85900, phần khởi tạo mất khoảng 43 s, trong đó tour NN chiếm 38.9 s.
