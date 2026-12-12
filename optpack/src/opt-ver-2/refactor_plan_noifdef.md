# Kế hoạch bỏ `#ifdef` và macro điều kiện trong `opt-ver-2`

Ngày lập: 2026-12-12. Nối tiếp `refactor_plan.md` (P0–P7 đã xong). Đi kèm `conventional.md` R4, R6, C10.

**Mục tiêu:** cả cây `opt-ver-2/` (lõi, extensions, tools, tests) **không còn `#if/#ifdef/#ifndef/#define`**, chỉ còn `#include` (và có thể `#pragma once`). Mỗi tính năng có **đúng một bản build**; muốn đổi hành vi thì dùng tùy chọn dòng lệnh, muốn kiểm thì chạy chương trình test riêng. Thuật toán đọc liền một mạch, không bị cắt bởi `SP(...)`, `NGP(...)`, `PK_INC(...)`, `VERIFY_...(...)`.

## Tiến độ

| Bước | Trạng thái | Ghi chú |
|---|---|---|
| Q0 | **xong** 2026-12-12 | commit `55b06a5`, tag `optv2-last-ifdef`. Golden giống hệt với từng cờ `NO_SDS`, `NO_FASTPATH`, `STAT_PROF`, `FP_/NEXT_/PHE_VERIFY`, `NG_INIT_SCAN`; mọi verify 0 mismatch. `PACK_VERIFY`: 0 mismatch trên 6 cấu hình, 3 cấu hình pla33810 bị dừng vì bản tham chiếu quá chậm |
| Q1 | **xong** | D-A theo đề xuất: xóa mọi cờ `NG_*`; `BACKUP_K`, `GRID_DENSITY`, hằng RNG thành `constexpr` |
| Q2 | **xong** | D-E theo đề xuất: `tests/check_main.cpp` + `tests/check.sh` (13 run). Thử cài 10 lỗi (pack, fast path ×2, sds, best_next, pheromone, tour NN ×2, station LS ×2): test bắt được cả 10. Station LS nhận một callback tùy chọn `after_step` (con trỏ hàm, mặc định nullptr) thay cho `SLS_VERIFY` |
| Q3 | **xong** | D-B: `--sds 0|1`, `--fastpath 0|1`. Chỉ là nhánh `if` runtime, chưa cần dùng template |
| Q4 | **xong** | D-C, D-D theo đề xuất. `pack_stats`, `phase_times`, `ScopedTimer`; `Solver::update_pheromone()` gom bước 5–6 |
| Q5 | **xong** | README, walkthrough, MAP, CHANGELOG; ghi chú trong `results/ng_survey/run_survey.py` và `results/optv2_count_pla85900/analyze_ants.py` |

Kết quả: cả cây có **0** `#if/#ifdef/#define/#pragma` (trước: 48 khối `#if`), không còn macro nào có tham số. Một bản build duy nhất, 0 cảnh báo `-Wall -Wextra -Wshadow` (`main.cpp`, `tests/check_main.cpp`, hai tool). Golden 9/9 giống hệt mốc Q0 sau mỗi bước. Số dòng: `main.cpp` + `core/` 2 992 → 2 710, `diagnostics/` 315 → 91, `tests/` (code) 189 → 311, toàn bộ `.cpp/.h` 4 708 → 4 299.

Tốc độ: pla33810 bsc 120 s: 219/229 (cũ) so với 219/228 (mới) generation; pla85900 bsc 90 s: 43/56 so với 43/55; cùng best objective. Trong ngưỡng ±2 % và nhỏ hơn nhiễu giữa hai lượt.

---

## 1. Hiện trạng (đếm ngày 12/12)

### 1.1 Khối `#if` (không tính `#include`)

| File | Khối | Cờ |
|---|---:|---|
| `core/packing.cpp` | 10 | `NO_SDS` (8), `NO_FASTPATH` (2) |
| `core/nextgrid.cpp` | 8 | `NG_KDTREE` (4), `NG_PROF` (2), `NG_BACKUP_K`, `NG_DENSITY` |
| `core/ant.cpp` | 6 | `NG_COUNTGRID` (4), `NG_SCAN` (2) |
| `core/setup.cpp` | 2 | `NG_INIT_SCAN`, `NG_DUMP_INIT` |
| `core/common.cpp` | 5 `#define` | hằng số RNG `IA IM AM IQ IR` |
| `extensions/polish/station_ls.cpp` | 3 | `SLS_VERIFY` |
| `tools/polish_main.cpp` | 1 | `SLS_VERIFY` |
| `diagnostics/profiler.cpp`, `report.cpp` | 3 (+ 13 `#define`) | `STAT_PROF` |
| `tests/verify_hooks.h/.cpp` | 15 (+ 10 `#define`) | `PACK_/FP_/NEXT_/PHE_VERIFY` |
| **Lõi (`core/`)** | **26 khối + 5 define** | 7 cờ khảo sát NG mới thêm ở S1–S6 (P7 từng đưa lõi về 7 khối) |

### 1.2 Lời gọi macro điều kiện trong lõi (mỗi dòng là một "chỉ thị ẩn")

| Macro | Số dòng | Ở đâu |
|---|---:|---|
| `SP(...)` | 25 | `ant`, `solver`, `packing`, `route`, `two_opt`, `output`, `main` |
| `NGP(...)` | 24 | `nextgrid`, `ant`, `pheromone`, `setup`, `main` |
| `PK_INC(...)` | 14 | `packing` (cả trong vòng lặp nóng `exact_check`, `refresh_times`) |
| `PK_TIMER(...)` | 8 | `packing` (rdtsc, cần `x86intrin.h`, không chạy trên ARM) |
| `VERIFY_*(...)` | 8 | `ant`, `common`, `packing`, `pheromone` |
| `SP_TIMED(...)` | 4 | `main` |
| **Tổng** | **83** | |

Ngoài ra có đo đạc **luôn bật** nằm thẳng trong lõi, không qua macro: bộ đếm `fp.*` và 3 lần gọi `fp_now()` (steady_clock) mỗi lần `pack_items()`; bộ đếm `nextGrid.calls/hit_backup/...` cho dòng `[prof]`.

### 1.3 Ai đang dùng các cờ

- Build: chỉ `tests/golden.sh` (truyền cờ bất kỳ). Không file `deploy_*.ps1` nào dùng `-D...`.
- Script phân tích: `results/ng_survey/{run_survey,analyze}.py` (NG_*, khảo sát **đã đóng**: S4 giữ K = 128, mật độ 2; S5 giữ NextGrid, bỏ countgrid/kd-tree), `results/optv2_count_pla85900/analyze_ants.py` (đọc output `STAT_PROF`, nghiên cứu đã xong).
- Tài liệu: bảng cờ trong `walkthrough.md` §2, `README.md` §4/§7, `MAP.md`.

---

## 2. Nguyên tắc (giữ như `refactor_plan.md` §3)

1. **Commit trạng thái hiện tại trước** (cây đang chưa commit phần lớn P0–P7 và S1–S6), rồi đặt **tag `optv2-last-ifdef`**. Mọi code bị xóa (kd-tree, countgrid, `[ng]`, `STAT_PROF` từng ant, verify trong lõi) lấy lại được từ tag này; `CHANGELOG.md` ghi tên tag.
2. **Golden 9/9 giống hệt sau mỗi bước** (`tests/golden.sh`). Chỉ stderr và các dòng đo đạc (`[fp]`, `[pack]`, `[ng]`) được phép đổi, và phải ghi vào CHANGELOG.
3. **Không chậm đi quá 2 %**: pla33810 bsc 120 s và pla85900 bsc 90 s, chạy xen kẽ hai bản, mỗi bản 2 lượt. Đặc biệt cẩn thận ở Q4, Q5 (nhánh `if` runtime và bộ đếm luôn bật trong vòng lặp nóng).
4. **Trước khi xóa một cờ verify**, chạy nó lần cuối và lưu log "0 mismatch"; sau khi chuyển sang chương trình test mới, **cố ý cài một lỗi** (ví dụ đổi `<=` thành `<` trong `exact_check`) để chắc test mới bắt được.
5. Mỗi bước một commit, message ghi "golden OK" hoặc dòng output nào đổi.

---

## 3. Các bước

### Q0. Mốc (0.25 ngày)

- Commit + tag `optv2-last-ifdef`.
- Chạy golden cho bản mặc định và cho `-DNO_SDS`, `-DNO_FASTPATH`, `-DSTAT_PROF`, cùng mọi `*_VERIFY` + `SLS_VERIFY` (polish tool). Lưu log vào `tests/baseline_last_ifdef/`.
- Ghi mốc hiệu năng (2 instance ở §2.3).

### Q1. Bỏ cờ khảo sát NextGrid (0.5 ngày, lõi khoảng −180 dòng, −16 khối, −24 `NGP`)

Khảo sát S1–S6 đã có kết luận, nên:

| Cờ | Làm gì |
|---|---|
| `NG_KDTREE` | Xóa `KdTree` (67 dòng) và 4 khối |
| `NG_COUNTGRID` | Xóa `Memory::cell_free`, biến toàn cục `ng_cell_free` (chỉ dùng cho cờ này). **Giữ** tham số `free` của `nearest()` và `cell_total/cell_of` vì tour NN mặc định dùng |
| `NG_PROF` / `NGP` | Xóa `NgProf`, `ng_ns_since`, `ng_report`, 24 lời gọi |
| `NG_DUMP_INIT` | Xóa |
| `NG_SCAN` | Xóa nhánh trong `Ant::choose_best_next`; `reference/best_next_scan.cpp` vẫn giữ cho test (Q3) |
| `NG_INIT_SCAN` | Xóa nhánh trong `setup.cpp`; `reference/nn_tour_scan.cpp` giữ, kiểm bằng test (Q3) |
| `NG_BACKUP_K`, `NG_DENSITY` | Thành `constexpr int BACKUP_K = 128; constexpr double GRID_DENSITY = 2.0;` |

- Ghi chú vào đầu `results/ng_survey/run_survey.py`: "chỉ build được ở tag `optv2-last-ifdef`".
- Kèm theo (Q1b): 5 `#define` RNG trong `common.cpp` thành `constexpr long IA = 16807, ...` (golden phải giống hệt; `AM = 1.0/IM` giữ đúng kiểu `double`).

### Q2. Chuyển verify ra chương trình test riêng (1 ngày, lõi −8 dòng `VERIFY_*`, xóa `verify_hooks.h/.cpp` 189 dòng)

Theo R6 của `conventional.md`: bản nhanh ở lõi, bản chậm ở `reference/`, **một chương trình test so hai bản**. Lõi không còn biết đến việc kiểm tra.

- `tests/check_main.cpp` (unity build như `tools/`, include `core/` và `reference/`), chạy vài instance nhỏ/vừa (eil51, pr107, pla7397, cạnh biên từ `tools/gen_edge_instances.py`):
  1. **pack**: chạy solver N generation; sau mỗi generation lấy tour của từng con kiến, so `pack_items()` với `pack_reference()` (plan, profit, weight, time). Thay `PACK_VERIFY`.
  2. **fast path**: với các tour mà `fits_if_take_everything` đạt, so `take_everything()` với `greedy_pack()` từ cùng `seed`. Thay `FP_VERIFY` (và dòng `[[maybe_unused]] seed_in` trong `pack_items` biến mất).
  3. **best_next**: với mỗi tour kiến, lấy ngẫu nhiên các tiền tố k (visited = k thành phố đầu, current = `tour[k−1]`), so `Pheromone.best_next()` với `best_next_scan()`. Thay `NEXT_VERIFY`.
  4. **pheromone**: so đường đọc nhanh với đường đọc cũ trên các cặp (i, j) ngẫu nhiên sau mỗi lần cập nhật. Thay `PHE_VERIFY`.
  5. **tour NN**: `nearest_neighbor_tour()` so với `reference/nn_tour_scan.cpp`. Thay `NG_INIT_SCAN`.
  6. **station LS**: chạy `route_ls` trên tour tốt nhất, sau mỗi lượt kiểm T, tải, vị trí, hoán vị tính lại từ đầu. Thay `SLS_VERIFY` trong `station_ls.cpp` và `polish_main.cpp`. Hàm `verify_route()` chuyển sang test (cần cho phép test gọi `rebuild()` / đọc `Route`; đã có sẵn vì unity build).
- `tests/check.sh`: build + chạy, in "0 mismatch" hoặc dừng ở lỗi đầu tiên (instance, generation, kiến, bước).
- Kiểm: kết quả 0 mismatch; cài lỗi cố ý cho từng mục 1–6, test phải báo.

Đánh đổi: verify cũ kiểm **mọi** lời gọi trong run thật; test mới kiểm trên tour do chính solver sinh ra nên phân bố gần như nhau, nhưng ít run hơn. Muốn kiểm rộng thì tăng số generation/instance của `check.sh`, không cần sửa lõi.

### Q3. Cờ ablation `NO_SDS`, `NO_FASTPATH` (0.5–1 ngày, −10 khối)

Đây là công tắc cho ablation trong bài báo (README §1: pack ×2 nhờ SDS; fast path), nên **không xóa hẳn** mà chuyển thành tùy chọn chạy (xem D-B):

- `--fastpath 0|1` (mặc định 1): một `if` mỗi lần `pack_items()`, chi phí không đo được.
- `--sds 0|1` (mặc định 1): gom toàn bộ phần SDS (`seg_speed`, `seg_A`, `fen_A`, `A_total`, `slowest`, `load_since_A`, `rebuild_A`, `sds_bounds`, `tighten_with_sds`) vào **một** struct `SdsBound` thành viên của `StationRoute`. Bốn chỗ dùng trong `start`, `try_add`, `exact_check`, `commit` thành `if (sds_on) ...`.
  - Đo hiệu năng. Nếu chậm hơn 1 % (nhánh trong `exact_check` nằm trong vòng lặp từng đoạn), đổi thành `template <bool SDS> Packing greedy_pack(...)` với `if constexpr`, chọn một lần ở `pack_items()`. Vẫn không có tiền xử lý.
- `fp_report` không còn `#ifdef`: in `mode=ON/OFF` theo tham số.
- `golden.sh`: thay "build lại với `-DNO_SDS`" bằng chạy thêm `--sds 0` và `--fastpath 0` trên G1, G3, G4b; dấu vân tay phải giống bản mặc định (tức kiểm "không đổi lời giải" thành một phần của golden, không cần build thứ hai).

### Q4. Gọn đo đạc `STAT_PROF` (1 ngày, −51 lời gọi macro, `profiler.cpp` 113 → khoảng 40 dòng, `report.cpp` 202 → khoảng 70)

Chia đo đạc thành ba loại và xử lý khác nhau (xem D-C, D-D):

| Loại | Hiện tại | Đề xuất |
|---|---|---|
| (a) Thống kê từng con kiến: `AntTrace`, `stat_ant_before_ls/ls_start/after_ls`, `end_path`, `allfeas`, `sum_tT`, ... | `SP(...)` rải ở `ant.cpp`, `solver.cpp`, `two_opt.cpp`, `route.cpp` | **Xóa**. Nghiên cứu đã xong (walkthrough §4.6 ghi kết quả: elite có t_all/T ≈ 1.00–1.04, 67 % ant ngoài vùng). Lấy lại ở tag |
| (b) Bộ đếm quyết định của pack (`lb_skip`, `lb2_skip`, `exact_n/len/acc/rej`, `recomp_n/len`, `rebuild_n/len`, `sds_n`) và `fp.*` | `PK_INC` / `SP(pk...)` + `fp.*` luôn bật | **Luôn bật, viết như code thường**: struct `PackCounters` (gộp `pk` và `fp`), `++counters.lb_skip`. Phép cộng số nguyên trên một biến toàn cục, rẻ hơn nhiều so với một lần `distance()`. Phải đo (§2.3) |
| (c) Đồng hồ | `PK_TIMER` (rdtsc, 8 chỗ trong pack), `SP_TIMED` (4 pha ở `main`), `fp_now()` 3 lần mỗi lần pack, `sp_shift_clock`, `pk_calibrate` | Bỏ rdtsc và `x86intrin.h`. Giữ **đồng hồ theo pha ở mức generation** (construction, LS, pack, pheromone) bằng một lớp nhỏ `ScopedTimer t(prof.t_pack);` luôn bật: vài chục lần đọc đồng hồ mỗi generation, không đáng kể. Bỏ `fp_now()` trong mỗi lần pack (trên instance nhỏ đó là chi phí thật) |

Kết quả: `diagnostics/profiler.cpp` chỉ còn `PackCounters`, `PhaseTimes`, `ScopedTimer`, không macro. `diagnostics/report.cpp` in `[prof]` (định dạng giữ nguyên, script cũ vẫn đọc), `[fp]` và một dòng `[pack]` gọn. Hai dòng sau đổi định dạng: ghi CHANGELOG; `analyze_ants.py` ghi chú "chỉ cho tag".

`main.cpp`: 4 dòng `SP_TIMED(t_evap, Pheromone.pheromone_evaporation())` trở lại thành lời gọi thường; thời gian pha đo trong `Solver`.

### Q5. Dọn tài liệu và kiểm cuối (0.5 ngày)

- `walkthrough.md` §2: bảng "cờ build" thay bằng bảng "tùy chọn dòng lệnh" (`--sds`, `--fastpath`) + "chương trình test" (`tests/check.sh`). `README.md` §4, §7 (bỏ "Tắt bằng `-DNO_SDS`", bỏ `-DSTAT_PROF`), `MAP.md`, header 5 dòng của các file bị đổi, chú thích trong `golden.sh`.
- `CHANGELOG.md`: mục "2026-12-xx: bỏ toàn bộ `#ifdef`", bảng cờ cũ → cách thay thế, tên tag.
- Tiêu chí xong:
  - `grep -rnE '^\s*#\s*(if|ifdef|ifndef|elif|define|undef)' opt-ver-2` trả về **0 dòng**.
  - Không còn macro viết hoa có tham số (`SP`, `NGP`, `PK_*`, `VERIFY_*`) trong cây.
  - Golden 9/9 (+ các dòng `--sds 0`, `--fastpath 0`) giống hệt mốc Q0.
  - `tests/check.sh` 0 mismatch; mỗi lỗi cài cố ý đều bị bắt.
  - 0 cảnh báo `-Wall -Wextra -Wshadow` cho `main.cpp`, `tools/*`, `tests/check_main.cpp`. **Ma trận build chỉ còn 1 bản** (trước: 14 tổ hợp).
  - Hiệu năng trong ±2 % mốc Q0 trên cả hai instance.

---

## 4. Quyết định cần chốt (đề xuất in đậm)

| # | Câu hỏi | Lựa chọn | Đề xuất | Lý do |
|---|---|---|---|---|
| D-A | Code khảo sát NG (kd-tree, countgrid, `[ng]`) | xóa / chuyển sang `extensions/` | **Xóa**, giữ ở tag | S4/S5 đã quyết; không có tùy chọn chạy nào cần nó |
| D-B | `NO_SDS`, `NO_FASTPATH` | xóa hẳn / tùy chọn runtime / template | **Tùy chọn runtime** (`--sds`, `--fastpath`), template nếu chậm > 1 % | Cần cho ablation trong bài báo; golden kiểm được bằng một bản build |
| D-C | Thống kê từng con kiến (`STAT_PROF` loại a) | xóa / giữ sau `--profile` | **Xóa** | Nghiên cứu xong, chiếm phần lớn `SP(...)` |
| D-D | Bộ đếm pack + đồng hồ | xóa hết / luôn bật / sau tùy chọn `--profile` | **Bộ đếm luôn bật, đồng hồ chỉ ở mức pha** | Không macro, không nhánh; chi phí đo được và nhỏ |
| D-E | Verify | chương trình test riêng / tùy chọn `--verify` trong solver | **Chương trình test riêng** | Lõi không còn dòng nào về kiểm tra; `--verify` vẫn để lại `if` trong lõi |
| D-F | `#pragma once` (2 file) | giữ / bỏ | Bỏ khi xóa `verify_hooks.h`; `profiler.cpp` chỉ được include một lần trong unity build nên cũng bỏ | Mục tiêu "chỉ còn `#include`" |

---

## 5. Ước lượng

| Bước | Công sức | Khối `#if` lõi sau bước | Macro trong lõi sau bước | Đổi output? |
|---|---|---:|---:|---|
| Q0 mốc | 0.25 ngày | 26 | 83 | không |
| Q1 cờ NG + hằng RNG | 0.5 ngày | 10 | 59 | không (bỏ dòng `[ng]` chỉ có khi bật cờ) |
| Q2 verify → test | 1 ngày | 10 | 51 | không |
| Q3 ablation → tùy chọn | 0.5–1 ngày | 0 | 51 | không (thêm 2 tùy chọn) |
| Q4 đo đạc | 1 ngày | 0 | 0 | chỉ dòng `[fp]`/`[pack]` |
| Q5 tài liệu, kiểm cuối | 0.5 ngày | 0 | 0 | không |
| **Tổng** | **khoảng 4 ngày** | | | |

Lõi dự kiến giảm thêm khoảng 350–450 dòng (chủ yếu Q1 và Q4); phần verify chuyển sang `tests/` chứ không mất. Q0–Q2 không cần chốt gì ngoài D-A, D-E và rủi ro thấp, có thể bắt đầu ngay. Q3, Q4 cần đo hiệu năng cẩn thận vì chạm đường nóng của pack.
