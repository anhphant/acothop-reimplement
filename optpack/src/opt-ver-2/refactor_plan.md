# Kế hoạch rút gọn code `opt-ver-2`

Ngày lập: 2026-12-11. Đi kèm `conventional.md` (mục 6, 8 và 11).

## 0. Backup

Bản sao nguyên trạng, kể cả các thay đổi chưa commit (`main.cpp`, `problem/thopproblem.cpp`) và các file chưa track (`ls/ft.cpp`, `tools/gapcert_main.cpp`, `conventional.md`):

```
optpack/src/opt-ver-2-backup-20261211/     (19 file, 380 KB, đã kiểm bằng diff -r: giống hệt)
```

Cần khôi phục thì xóa `opt-ver-2/` rồi chép thư mục backup về đúng tên cũ.

---

## Tiến độ

| Giai đoạn | Trạng thái | Ghi chú |
|---|---|---|
| P0 golden | **xong** 2026-12-11 | `tests/golden.sh`, 10 cấu hình G1–G7 (G7 polish tất định). Mốc: bản gốc + 4 bản tham chiếu cũ (`PACK_RANK`, `NO_SDS`, `NO_FASTPATH`, `STD_SORT_IDX`) đều cho cùng golden |
| P1 code chết | **xong** | xóa `TOPK_PROBE`, `g_pack_approx`, `OLD_SORT`/`STD_SORT_IDX`, `#if 0`, lambda `sort2`, biến thừa, `tmp_packing` (chỉ ghi, không đọc); 0 cảnh báo `-Wall -Wextra -Wshadow` |
| P2 đo đạc | **xong** | `diagnostics/profiler.cpp` (bộ đếm + macro `SP`/`PP`), `diagnostics/report.cpp` (mọi thứ in ra). Dòng `[prof]` mặc định **giữ nguyên** vì script phân tích cũ còn đọc. Bỏ 2 counter `shift`/`unshift` của `[packprof]` (chỉ có nghĩa với `PACK_RANK`) |
| P3 reference/verify | **xong** | `PACK_RANK` xóa, thay bằng `reference/pack_reference.cpp` (99 dòng) + cờ mới `-DPACK_VERIFY`; `reference/best_next_scan.cpp`; mọi `*_VERIFY` thành hook trong `tests/verify_hooks.cpp`. `SLS_VERIFY` (trong `station_ls.cpp`) để lại cho P4 vì file đó sẽ chuyển sang `extensions/` |
| P4 thí nghiệm | **xong** | Áp dụng đề xuất D1–D9 ở mục 5: xóa ESACO, 2.5/3-opt, RWT-A/L/U/cap, `--logscore`, `--step-online`, `--delayed-online`, `--delta` (cờ cũ vẫn nhận giá trị mặc định cũ). Giữ RWT-B (+mono) trong `extensions/rwt/` (`RouteShadow`), polish trong `extensions/polish/`, ft trong `extensions/fixed_tour/`, `--prepack`, `--localsearch 0`. `SLS_VERIFY` để nguyên trong `extensions/polish/station_ls.cpp` (cục bộ, không ở lõi). Dòng `[rwt]` đổi định dạng; golden giờ chỉ lấy bộ đếm hành vi của dòng này |
| P5 đổi tên, mục lục | **xong** | `main.cpp` 64 dòng; `Solver`, `evaluate_ants` tách 4 hàm, `deposit_pheromone`, `restart_if_stagnant`, `pack_items`/`greedy_pack`/`fits_if_take_everything`; header 5 dòng ở mọi file lõi; `MAP.md`, `CHANGELOG.md`. **Chưa** tách `greedy_pack` (khoảng 410 dòng, đường nóng nhất; cần đo hiệu năng riêng) |
| P6 cấu trúc | **xong một phần** | Thư mục `core/`, `extensions/`, unity build giữ nguyên (`g++ main.cpp`, `tools/gapcert_main.cpp` vẫn build được). **Chưa làm:** `long` → `int64_t` và `Packing` dạng thưa (đổi kiểu trên MinGW cần kiểm cả Linux; Packing thưa đổi đường nóng, cần đo riêng) |
| P7 sửa lỗi | **xong** | found-at iteration/time thật (`best_found_iteration/time`); luật khả thi `t <= maxTime` như checker (trước: `!(t − 1e-9 > maxTime)`); sentinel `nCities+1` thành abort tường minh; `readData` đọc header theo khóa, kiểm giới hạn mảng và lỗi đọc; chỉ nhận CEIL_2D; tham số âm / thiếu giá trị / ngoài phạm vi báo lỗi; mặc định `--rwt-adapt` 0. Golden **vẫn giống hệt** (không cấu hình nào chạm biên 1e-9), chỉ dòng `try ... found at` đổi. Chưa sửa: §2.3 (hòa trong `grid_knn`), §2.4 (quicksort Lomuto) |
| Q0–Q5 bỏ `#ifdef` | **xong** 2026-12-12 | `refactor_plan_noifdef.md`: 0 chỉ thị tiền xử lý (trước: 48 khối `#if`, 83 lời gọi macro trong lõi); verify thành `tests/check.sh`, `--sds`/`--fastpath` thành tùy chọn chạy, đo đạc luôn bật không macro. Tag trước khi bỏ: `optv2-last-ifdef` |

Kết quả sau P1–P3: lõi 4 474 → 3 623 dòng; khối `#if` trong lõi 82 → 7 (còn lại là công tắc ablation `NO_SDS`, `NO_FASTPATH`). Golden giống hệt với bản mặc định và với từng cờ `STAT_PROF`, `PACK_PROF`, `NO_SDS`, `NO_FASTPATH`, `NEXT_VERIFY`, `FP_VERIFY`, `SHADOW_VERIFY`, `PHE_VERIFY`; mọi verify báo 0 mismatch (cả `PACK_VERIFY` mới: eil51 5 001 lần gọi, pr107 2 001, pla7397 31, pla33810 unc 11). Hiệu năng (pla33810 bsc, 120 s, 2 lượt đảo thứ tự): bản gốc 264 / 262 gen, bản mới 260 / 258 gen, tức chậm hơn khoảng 1.5 %, trong ngưỡng 2 % nhưng lặp lại ở cả hai lượt; chưa tìm nguyên nhân. Chưa commit (đang trên `optv2-rwt`, có backup).

Kết quả sau P4–P7 (2026-12-11): lõi (`main.cpp` + `core/`) **4 474 → 2 760 dòng (−38 %)**; `main.cpp` 432 → 64; khối `#if` trong lõi 82 → 7 (chỉ `NO_SDS`, `NO_FASTPATH`); 0 cảnh báo `-Wall -Wextra -Wshadow` ở mọi biến thể build. Golden giống hệt sau P4, P5/P6 và P7 (bản mặc định, `STAT_PROF`, `PACK_PROF`, `FP_VERIFY`, `SHADOW_VERIFY`; `PACK_VERIFY` 0 mismatch). Hiệu năng (pla33810 bsc, 120 s, xen kẽ): bản gốc 373 / 408 gen, bản mới 388 / 413, tức không chậm đi (nhiễu máy ±5 %). Số dòng `file:dòng` trong README/walkthrough đã được bỏ (chỉ còn tên file + tên hàm). Chi tiết thay đổi: `CHANGELOG.md`.

---

## 1. Hiện trạng (số đo thật)

Toàn bộ: **5 646 dòng** trong 17 file `.cpp`. Phần lõi solver (bỏ `tools/`, polish, ft) có **4 474 dòng**.

| Loại code | Số dòng (xấp xỉ) | Ở đâu |
|---|---:|---|
| Đo đạc `STAT_PROF` | 316 | `optional.cpp` 112, `main.cpp` 88, `helper.cpp` 77, `ant.cpp` 23, `packing.cpp` 14 |
| Đo đạc `PACK_PROF` + macro `PP()` | khoảng 40 | `packing.cpp`, `main.cpp` |
| Bản pack cũ `PACK_RANK` (chỉ để so sánh) | khoảng 190 | `packing.cpp:675–863` |
| Cờ verify (`SHADOW_`, `FP_`, `PHE_`, `NEXT_`, `SLS_VERIFY`) | khoảng 170 | rải trong 5 file |
| Probe `TOPK_PROBE`, `#if 0`, `OLD_SORT`/`STD_SORT_IDX`, code chết | khoảng 70 | `optional.cpp`, `ant.cpp`, `packing.cpp`, `aco.cpp` |
| ESACO S1/S2/S3 (mặc định tắt) | khoảng 120 | `ant.cpp`, `pheromone.cpp`, `ls.cpp`, `optional.cpp` |
| 2.5-opt và 3-opt (thí nghiệm chỉ dùng 2-opt) | khoảng 480 | `ls/ls.cpp` |
| Cờ ablation ít dùng (`--prepack 1`, `--logscore 0`, `--step-online`, `--delayed-online`) | khoảng 80 | `optional.cpp`, `packing.cpp`, `colony.cpp` |

Trạng thái các nhánh thí nghiệm, theo `docs/experiment_plan.md`:

| Tính năng | Trạng thái | Ghi chú |
|---|---|---|
| RWT-B (`--rwt-adapt`) | **Tạm dừng** (E9, 10/12) | Plan ghi "đổi mặc định từ 0.05 sang 0", nhưng code **vẫn để 0.05** (`thopproblem.cpp`, `Parameter::rwt_adapt`) |
| RWT A/L/U/cap/mono | không cái nào GO | |
| Polish P2 (`--polish 2`) | **GO** (E10: +1.69 %, p = 4.8e-07) | sắp thành cấu hình chính |
| Fixed tour `--ft` | E11 **đang chạy** trên server | chưa được xóa |
| C3 core / surrogate | NO-GO | không có code trong opt-ver-2 |

---

## 2. Mục tiêu

| Chỉ số | Hiện tại | Mục tiêu |
|---|---:|---:|
| Dòng code lõi | 4 474 | **2 500–3 000** (−35 đến −45 %) |
| `main.cpp` | 432 | ≤ 60 |
| Hàm dài nhất | khoảng 310 (`update_statistics`) | ≤ 80 |
| Khối `#if` trong file thuật toán | 86 | 0 |
| Cảnh báo `-Wall -Wextra -Wshadow` | 10 | 0 |

**Rút gọn không có nghĩa là mất.** Phần đo đạc, verify và thí nghiệm được **chuyển ra khỏi lõi**, không bị xóa, trừ những thứ đã kết luận là bỏ. Git giữ toàn bộ lịch sử.

---

## 3. Nguyên tắc an toàn (bắt buộc trong suốt quá trình)

1. **Làm trên branch riêng** (ví dụ `optv2-refactor`). Lý do: các script deploy chép `src/opt-ver-2` lên server, và E11 đang chạy. Branch `optv2-rwt` giữ nguyên cho tới khi refactor xong.
2. **Bộ kết quả vàng (golden).** Trước khi sửa dòng nào, chạy và lưu md5 của `.sol` cùng các dòng `best ...` cho từng cấu hình ở mục 4.1. **Sau mỗi commit, md5 phải giống hệt.** Khác là đã vô tình đổi thuật toán, và phải sửa lại ngay ở commit đó.
3. **Không trộn dọn code với sửa lỗi.** Các lỗi ở `conventional.md` §1 (found-at, dung sai, sentinel, ...) sửa ở **giai đoạn riêng sau cùng** (P7), vì chúng cố ý làm đổi output.
4. **Lệnh build không đổi** cho tới P6: `g++ -std=c++17 -O2 main.cpp` vẫn phải chạy được, vì các file `deploy_*.ps1` đang dùng nó.
5. **Không chậm đi.** Sau mỗi giai đoạn, đo số generation trong 120 s trên pla33810 bsc với cùng seed. Giảm quá 2 % là phải tìm nguyên nhân (thường do mất inline).
6. **Mỗi bước một commit nhỏ**, message ghi rõ "không đổi output (golden OK)".

---

## 4. Các giai đoạn

### P0. Chuẩn bị bộ golden (khoảng 0.5 ngày)

4.1 Cấu hình golden, dùng `--max-generations` để quỹ đạo không phụ thuộc thời gian:

| Mã | Instance | Cờ | Gen |
|---|---|---|---:|
| G1 | eil51_03_bsc_01_01 | `--ants 10 --beta 2 --rho 0.5 --seed 1 --rwt-adapt 0` | 500 |
| G2 | pr107 (1 bản bsc) | như G1 | 200 |
| G3 | pla7397_10_bsc | như G1 | 30 |
| G4 | pla33810_10_{bsc,unc,usw} | như G1 | 30 |
| G5 | pla33810_10_bsc | `--rwt-adapt 0.02` (RWT-B) | 30 |
| G6 | G1 và G3 | `--localsearch 0` (đường không LS, có prepack) | 100 / 20 |
| G7 | G3 | `--polish 1` với `--polish-reserve` đủ lớn để polish chạy tới cực tiểu địa phương | 30 |

Lưu ý G7: polish dừng theo thời gian, nên chỉ tất định khi nó dừng vì hết bước cải thiện, chứ không phải vì hết giờ. Nếu không đạt được điều đó thì với G7 chỉ kiểm tính khả thi (`thop_check.py`) và profit không giảm.

4.2 Viết `tests/golden.sh`: build, chạy G1–G7, ghi `golden.md5`. Chạy thêm một lần với mỗi cờ verify (`NEXT_VERIFY`, `FP_VERIFY`, `SHADOW_VERIFY`, `PHE_VERIFY`) và lưu log "0 mismatch" làm mốc.

4.3 Ghi số generation/120 s trên pla33810 bsc làm mốc hiệu năng.

### P1. Xóa thứ chắc chắn chết (khoảng 0.5 ngày, −100 dòng)

- Lambda `swap2`/`sort2` không dùng (`aco.cpp:144–159`), `#if 0` (`ant.cpp`), các biến `phase`, `nn`, `p_c1`, `j` không dùng (`ls.cpp`).
- `TOPK_PROBE` (E5 đã NO-GO), `g_pack_approx` đi kèm.
- `OLD_SORT`, `STD_SORT_IDX`: radix sort đã được chứng minh cho cùng thứ tự, giữ đúng một đường.
- Sửa 3 cảnh báo `-Wshadow` ở `main.cpp`.
- Chú thích lỗi thời (`helper.cpp:4–8` "35000 covers pla33810", chú thích dán nhầm `packing.cpp:182`).

Golden: phải giống hệt.

### P2. Gom đo đạc ra khỏi lõi (khoảng 1 ngày, −360 dòng ở lõi)

- Tạo `diagnostics/profiler.h`: macro `PROF_SCOPE(name)`, `PROF_COUNT(name)` biến thành rỗng khi không bật cờ. Mọi `#ifdef STAT_PROF` / `PACK_PROF` / `PP()` / `PK_INC()` trong thuật toán đổi thành một dòng macro.
- Khối in thống kê 150 dòng ở `main.cpp:208–360` chuyển sang `diagnostics/report.cpp`, hàm `print_profile_report()`.
- Phần thống kê từng con kiến (`optional.cpp:262–355`) chuyển thành một hàm `record_ant_stats(...)` trong `diagnostics/`.
- Dòng `[prof]` in mỗi generation ra stderr và các `fp_now()` trong `pack()`: đặt sau cờ `--verbose`. Chỉ stderr thay đổi; `.sol` và stdout giữ nguyên.

Golden: stdout và `.sol` giống hệt. Kiểm cả build `-DSTAT_PROF`: số liệu ra cùng định dạng.

### P3. Tách bản tham chiếu và verify (khoảng 0.5 ngày, −360 dòng ở lõi)

- **`PACK_RANK`**: xóa khỏi `packing.cpp`. Thay bằng `reference/pack_reference.cpp` khoảng 60 dòng: greedy cùng thứ tự, **không có cận**, chỉ có sweep chính xác. Đây là "định nghĩa" dễ đọc của bước chọn đồ (quy tắc R6 trong `conventional.md`).
- `choose_best_next_scan` chuyển sang `reference/`.
- Các khối `*_VERIFY` đổi thành lời gọi hook (`verify::after_pack(...)`, `verify::after_step(...)`) định nghĩa trong `tests/verify_hooks.cpp`. Lõi chỉ còn một dòng mỗi chỗ, và dòng đó biến mất khi không bật cờ.
- Thêm test: `pack_reference` và `pack` cho cùng plan trên các tour của G1–G4.

Golden: giống hệt. Các cờ verify vẫn báo 0 mismatch.

### P4. Tách các nhánh thí nghiệm (khoảng 1 ngày, −300 đến −800 dòng ở lõi, tùy quyết định ở mục 5)

- Tạo `extensions/`:
  - `extensions/polish/` gồm `station_ls.cpp` và `polish_aco.cpp` (đã GO, nên giữ và làm gọn);
  - `extensions/fixed_tour/` gồm `ft.cpp` (giữ cho tới khi E11 có kết luận);
  - `extensions/rwt/`: RWT-B (+ mono). Các biến thể A/L/U/cap xóa nếu chốt bỏ.
- Lõi gọi extension qua **một** điểm móc rõ ràng, ví dụ `RouteStopPolicy` (RWT) và `after_generation()` / `before_finish()` (polish, ft), thay vì `if (params.xxx)` rải rác.
- Xóa những gì được chốt bỏ ở mục 5 (ESACO, 2.5/3-opt, cờ ablation).

Golden: G1–G7 giống hệt (với những cờ còn tồn tại). Golden của tính năng đã xóa thì bỏ khỏi danh sách và ghi vào CHANGELOG.

### P5. Đổi tên, `main.cpp` thành mục lục (khoảng 1 ngày)

- Đổi tên theo bảng §11.4 của `conventional.md` (`Optional` thành `Solver`, `daemon_actions` thành `update_pheromone`, `update_statistics` thành `evaluate_ants`, ...).
- Tách `update_statistics` (310 dòng) thành `shorten_routes_with_2opt()`, `pack_items_on_each_route()`, `remember_best_solution()`.
- `main.cpp` còn khoảng 40 dòng: `parse_arguments` (chuyển sang `core/config.cpp`), vòng lặp chính, `write_solution`, `print_summary`.
- Mỗi file có header 5 dòng (LÀM GÌ / ĐẦU VÀO / ĐẦU RA / GỌI TỪ / TÀI LIỆU).
- Chú thích lịch sử ("§2.2", "E8", "C1.6", "branch optv2-…") chuyển sang `CHANGELOG.md`.
- Viết `MAP.md` từ bản nháp ở `conventional.md` §11.3.

Golden: giống hệt.

### P6. Cấu trúc file và kiểu dữ liệu (khoảng 1–2 ngày, tùy chọn)

- Sắp lại thư mục:
  ```
  opt-ver-2/
    main.cpp            mục lục (unity build: include các module bên dưới)
    MAP.md  CHANGELOG.md
    core/               config, instance, rng, solution, ants, pheromone, nextgrid, two_opt, packing, solver, output
    extensions/         polish/, fixed_tour/, rwt/
    reference/          pack_reference, choose_best_next_scan
    diagnostics/        profiler, report
    tests/              golden.sh, golden.md5, verify_hooks
    tools/              gapcert, polish_main
  ```
- Vẫn giữ **unity build** (`main.cpp` include các module) để lệnh `g++ main.cpp` của deploy không đổi. Tách header/source thật sự chỉ làm khi đã cập nhật mọi `deploy_*.ps1`.
- `long` đổi thành `int64_t`/`int32_t` tường minh (trên Linux không đổi output; trên Windows không đổi nếu chưa tràn số).
- `Packing` lưu thưa (danh sách chỉ số món đã chọn). Không đổi output, chỉ nhanh hơn và bớt khoảng 860 KB copy mỗi lần pack.

Golden: giống hệt, chạy trên **cả** Windows và Linux.

### P7. Sửa lỗi (giai đoạn riêng, cố ý đổi output)

Theo `conventional.md` §1 và §2: found-at iteration/time, dung sai khả thi thống nhất với checker, sentinel, kiểm giới hạn khi đọc file, kiểm `EDGE_WEIGHT_TYPE`, phân tích tham số âm. Mỗi lỗi một commit. **Sinh lại golden có chủ đích** và ghi rõ dòng nào đổi, vì sao. Sau đó chạy lại các script phân tích time-to-best.

---

## 5. Quyết định cần chốt trước P4

| # | Câu hỏi | Đề xuất | Lý do |
|---|---|---|---|
| D1 | Giữ ESACO S1/S2/S3 trong opt-ver-2? | **Xóa** | Mặc định tắt. Các script baseline ESACO dùng cây nguồn khác (`esaco_head`, `experiments-esaco-opt`) |
| D2 | Giữ 2.5-opt và 3-opt (`--localsearch 2/3`)? | **Xóa** (khoảng −480 dòng) | Mọi thí nghiệm dùng `--localsearch 1` |
| D3 | Giữ đường không LS (`--localsearch 0`)? | Giữ | Nhỏ, cần cho ablation "có/không LS" |
| D4 | Giữ `--prepack 1`? | Giữ nếu bài báo có ablation ×1.75; nếu không thì xóa | README §6 có dùng số này |
| D5 | Giữ `--logscore 0`, `--step-online`, `--delayed-online`? | **Xóa** | Không thí nghiệm nào dùng |
| D6 | RWT: giữ những biến thể nào? Mặc định `rwt_adapt` bao nhiêu? | Giữ B (+ mono) trong `extensions/rwt`, xóa A/L/U/cap. **Đổi mặc định về 0** cho khớp E9 | Plan đã quyết "tạm dừng", nhưng code chưa đổi |
| D7 | Polish: thành mặc định? | Giữ trong `extensions/polish`, việc bật mặc định quyết sau E10 | E10 đã GO |
| D8 | `--ft`: giữ hay xóa? | Giữ cho tới khi E11 có kết luận | Đang chạy |
| D9 | `PACK_RANK`: xóa hay giữ? | Xóa, thay bằng `pack_reference` 60 dòng | Bản reference đơn giản dễ đọc hơn; git vẫn giữ bản cũ |
| D10 | Commit trạng thái hiện tại trước khi tạo branch refactor? | **Có**: commit `main.cpp`, `thopproblem.cpp`, `ft.cpp`, `gapcert_main.cpp`, `conventional.md` | Để branch refactor có điểm xuất phát rõ ràng |

---

## 6. Ước lượng

| Giai đoạn | Công sức | Dòng lõi sau giai đoạn (ước) | Đổi output? |
|---|---|---:|---|
| P0 golden | 0.5 ngày | 4 474 | không |
| P1 code chết | 0.5 ngày | khoảng 4 370 | không |
| P2 đo đạc | 1 ngày | khoảng 4 000 | không (chỉ stderr) |
| P3 reference/verify | 0.5 ngày | khoảng 3 650 | không |
| P4 thí nghiệm | 1 ngày | khoảng 2 600–3 300 (tùy D1–D9) | không với cờ còn giữ |
| P5 đổi tên, mục lục | 1 ngày | không đổi nhiều, dễ đọc hơn | không |
| P6 cấu trúc, kiểu | 1–2 ngày | như trên | không |
| P7 sửa lỗi | 0.5–1 ngày | như trên | **có, cố ý** |
| **Tổng** | **khoảng 6–7 ngày làm việc** | | |

P0–P3 không cần quyết định gì và gần như không có rủi ro, nên có thể bắt đầu ngay. P4 chỉ bắt đầu khi đã chốt bảng ở mục 5.
