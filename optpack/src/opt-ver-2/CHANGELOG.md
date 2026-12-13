# CHANGELOG `opt-ver-2`

Lịch sử thay đổi lớn. Chú thích trong code chỉ giải thích **tại sao**; lịch sử nằm ở đây và trong git.

## 2026-12-11: rút gọn code (refactor_plan.md P1–P6)

Phần lớn **không đổi output**: `tests/golden.sh` (10 cấu hình, md5 của `.sol` + quỹ đạo best) giống hệt bản gốc sau mỗi giai đoạn, với bản mặc định và với mọi cờ đo/kiểm chứng. Thay đổi cố ý làm đổi output (P7) ghi ở mục riêng bên dưới.

### Đã xóa (không còn trong code; bản cũ ở commit `a4100f7`)

| Thứ đã xóa | Lý do |
|---|---|
| ESACO S1/S2/S3 (`--esaco`, `--esaco2`, `--esaco3`), danh sách cung "active" trong pheromone | Mặc định tắt, không dùng trong bản tốt nhất; baseline ESACO dùng cây nguồn khác (`experiments-esaco-opt`) |
| 2.5-opt và 3-opt (`--localsearch 2/3`) | Mọi thí nghiệm dùng `--localsearch 1` |
| RWT-L/U/cap (`--rwt-a`, `--rwt-b`, `--rwt-cap`), RWT-A (`--rwt-theta`) | Không biến thể nào GO (results/optv2_rwt_pilot, optv2_verify, rwt_generic) |
| `--logscore 0`, `--step-online`, `--delayed-online`, `--delta` | Không thí nghiệm nào dùng. Điểm bằng `pow` vẫn được dùng tự động khi có món với profit hoặc weight ≤ 0 |
| `-DPACK_RANK` (pack cũ theo thứ hạng trạm) | Thay bằng `reference/pack_reference.cpp` + `-DPACK_VERIFY` |
| `-DOLD_SORT`, `-DSTD_SORT_IDX`, `-DTOPK_PROBE`, `g_pack_approx`, `#if 0`, biến/lambda không dùng, `tmp_packing` | Code chết; radix sort đã chứng minh cho cùng thứ tự |

Các cờ dòng lệnh đã xóa vẫn được **chấp nhận nếu mang giá trị mặc định cũ** (`--esaco 0`, `--rwt-a 0`, `--logscore 1`, `--delta 1`, ...), để script chạy cũ không hỏng; giá trị khác thì báo lỗi.

### Đã chuyển chỗ

| Cũ | Mới |
|---|---|
| `helper/helper.cpp` | `core/common.cpp` |
| `problem/thopproblem.cpp` | `core/instance.cpp` (+ `Parameter` sang `core/config.cpp`) |
| `packing/packing.cpp` | `core/packing.cpp` |
| `pheromone/nextgrid.cpp`, `pheromone/pheromone.cpp` | `core/nextgrid.cpp`, `core/pheromone.cpp` |
| `colony/ant.cpp`, `colony/colony.cpp` | `core/ant.cpp`, `core/colony.cpp` |
| `ls/ls.cpp` | `core/two_opt.cpp` |
| `daemon_actions/optional.cpp` | `core/solver.cpp` |
| `aco.cpp` | `core/route.cpp` (State, kNN) + `core/setup.cpp` (ACOinit, điều kiện dừng) |
| phần parse tham số và ghi `.sol` của `main.cpp` | `core/config.cpp`, `core/output.cpp` |
| `ls/station_ls.cpp`, `ls/polish_aco.cpp` | `extensions/polish/` |
| `ls/ft.cpp` | `extensions/fixed_tour/ft.cpp` |
| trạng thái shadow `sh_*` trong `Ant`, `rwt_update_from_best` | `extensions/rwt/rwt.cpp` (`RouteShadow`) |
| code `STAT_PROF` / `PACK_PROF` rải trong 6 file | `diagnostics/profiler.cpp` (macro `SP`, `PP`, `SP_TIMED`), `diagnostics/report.cpp` |
| khối `*_VERIFY` rải trong 5 file | `tests/verify_hooks.h/.cpp` (macro `VERIFY_*`) |
| `choose_best_next_scan` | `reference/best_next_scan.cpp` |

### Đổi tên

| Cũ | Mới |
|---|---|
| `class Optional` / `Optional` | `class Solver` / `solver` |
| `update_statistics()` | `evaluate_ants()`, tách thành `pack_before_2opt()`, `shorten_and_pack_ant()`, `remember_best_solution()` |
| `daemon_actions()` | `deposit_pheromone()` |
| `search_control_and_statistics()` | `restart_if_stagnant()` |
| `ants_generation_and_activity()` | `ants_build_routes()`; thêm `Solver::build_routes()` (đo thời gian) |
| `pack()`, `pack_full()`, `allitems_check()` | `pack_items()`, `greedy_pack()`, `fits_if_take_everything()` |
| `ant.sh_q`, `sh_P`, `sh_t`, `sh_L`, `sh_prev`, `sh_cap_ok`, `sh_r_end` | `ant.sh.weight`, `.profit`, `.time`, `.length`, `.prev`, `.cap_ok`, `.r_end` |
| `ant.rwt_stop` (0..3), `rwt_mask_steps` | `ant.closed_by_rwt` |

### Thay đổi định dạng output (chỉ phần thống kê, không phải lời giải)

- `[rwt]`: bỏ `a=`, `b=`, `cap=`, các bộ đếm `capacity=`, `mask-exhausted=`, `masked kNN steps=`; thêm `adapt=`, `mono=`. Giữ nguyên `stop: natural=N upper=N` và `r_end bins ...`.
- `[rwt-gen]`: bỏ `theta=`, `theta*=`; giữ `b_eff=... updates=...`. `[rwt-upd]`: bỏ `theta*=`.
- `<output>.log`: bỏ các dòng `--rwt-a`, `--rwt-b`, `--rwt-cap`, `--rwt-theta`.
- `[packprof]`: bỏ `shift=`, `unshift=` (chỉ có nghĩa với `PACK_RANK`). `[fp] mode=ON+VERIFY` thành `[fp] mode=ON` cùng dòng `[verify]`/`[fp] verify:` riêng.
- `[sh] it=...` (`-DSHADOW_VERIFY`): `stop=` giờ là 0/1, bỏ `mk=`.

### Lịch sử trước đó (chú thích cũ trong code)

- **Từ `experiments-esaco-opt/src/esaco` (ACO++/ESACO), large-scale speedup:** khoảng cách tính lại từ tọa độ (có cache CEIL_2D) thay cho ma trận n × n; `grid_knn()` thay cho sort O(n² log n), dùng cả cho danh sách láng giềng của 2-opt; dummy node ở đầu danh sách kNN của thành phố 0 và đích.
- **Pack:** `segd_at[]` cache khoảng cách giữa các trạm liên tiếp; Fenwick theo vị trí tour cho D_after và tải trước vị trí p (O(log L)); cận UB/LB cho Δt để nhận/loại nhanh; ghép từ baseline esaco-opt (2026-11-27): điểm trong không gian log, lưu best dạng thưa.
- **2026-12-02:** RWT-B thành mặc định (`--rwt-adapt 0.05`). **2026-12-08:** `--rwt-mono` (chẩn đoán E2). **E8/E10:** polish (`--polish 2`) GO. **E11:** fixed tour (`--ft`).

## 2026-12-11: sửa lỗi (refactor_plan.md P7, cố ý có thể đổi output)

| Lỗi (`conventional.md`) | Sửa | Ảnh hưởng output |
|---|---|---|
| §1.1–1.2 "found at iteration/time" sai (in thời gian kết thúc, iteration của restart-best) | `Solver::best_found_iteration`, `best_found_time`, gán chỉ khi best toàn cục cải thiện (và trong `--ft`). `restart_found_best` giữ nguyên cho lịch MMAS | Chỉ dòng `try 0, best ..., found at ...` (stdout và `<output>.log`). Các bảng time-to-best cũ lấy từ dòng này cần tính lại |
| §1.5 dung sai khả thi khác checker | Chấp nhận khi `t <= maxTime` (như `thop_check.py`), thay cho `!(t − 1e-9 > maxTime)`, ở `greedy_pack`, `fits_if_take_everything`, `pack_reference` và các verify hook | Golden 10 cấu hình **không đổi** (không lời giải nào nằm trong (T, T + 1e-9]) |
| §1.5b, §2.1, §2.6 EUC_2D làm tròn `lround` phá bất đẳng thức tam giác mà cận của pack dựa vào; cờ `is_ceil` cache tĩnh | `readData` chỉ nhận `EDGE_WEIGHT_TYPE: CEIL_2D`; `distance()` luôn `ceil` | Instance không phải CEIL_2D bị từ chối (trước: chạy âm thầm trên bài toán khác) |
| §1.3 sentinel `nCities + 1` index vào `componentList` | báo lỗi rồi `abort()` (nhánh không thể xảy ra) | không |
| §1.4 đọc file không kiểm giới hạn | header đọc theo khóa `KEY: value`; kiểm `DIMENSION`, `NUMBER OF ITEMS` với `MAX_*` **trước** khi ghi mảng; kiểm lỗi đọc, id thành phố, tốc độ | file hỏng báo lỗi rõ thay vì tràn bộ đệm |
| §2.5 tham số dòng lệnh | giá trị âm được đọc (chỉ `--...` mới là option); thiếu hoặc sai giá trị báo lỗi thay vì `terminate`; kiểm phạm vi `rwt-*`, `polish-*`, `prepack`, `ft`, `max-generations`, `alpha/beta` | không |
| D6 mặc định `--rwt-adapt 0.05` mâu thuẫn quyết định tạm dừng RWT-B (E9) | mặc định 0 | chạy **không** truyền `--rwt-adapt` giờ tắt RWT-B (các deploy E9–E11 đều truyền tường minh) |

Chưa sửa: §2.3 (hòa trong `grid_knn`; hết lỗi từ lần rút gọn thứ 2, xem mục cuối), §2.4 (quicksort Lomuto trong `compute_upper_bound`), §2.2 (`errA` chọn tay).

## 2026-12-11: code dễ đọc, bước 1 `core/packing.cpp` (không đổi thuật toán)

Mục tiêu: người giỏi toán nhưng không quen code đọc từ trên xuống mà vẫn hiểu. `greedy_pack` (khoảng 410 dòng, 10 lambda) được tách thành các bước có tên. Mỗi bước mở đầu bằng công thức nó tính:

| Bước | Hàm |
|---|---|
| 1. thông tin lộ trình (vị trí, quãng còn lại D, món trên lộ trình) | `prepare_route()` |
| 2. điểm `p^θ / (w^δ D^γ)` và sắp xếp | `score_and_sort_items()` |
| 3. "thêm món j có còn kịp giờ không": cận rẻ → cận Σd/s² → tính chính xác | `struct StationRoute`: `locate`, `cheap_lower/upper`, `sds_bounds`, `tighten_with_sds`, `refresh_times`, `exact_check`, `link/unlink/commit`, `try_add` |
| 4. một lần thử tham lam; vòng ptries giữ kế hoạch tốt nhất | `greedy_fill()`, `greedy_pack()` |
| lối tắt lấy hết | `fits_if_take_everything()`, `take_everything()`, `pack_items()` |

- File mới `core/data_structures.cpp`: `Fenwick<T>`, `fenwick_kth`, `ItemScore`, `radix_sort_scores` (hộp đen kỹ thuật).
- Đổi tên: `st_prev/st_next` → `station_prev/station_next`, `segd_at` → `seg_len`, `ptime_at/pweight_at` → `time_after/load_after`, `weight_accumulated` → `load_at`, `distance_accumulated` → `dist_along`, `fen/fwt/fcnt/fA` → `fen_len/fen_load/fen_count/fen_A`, `spd_at/aval_at` → `seg_speed/seg_A`, `t_lb/t_ub` → `time_lo/time_hi`, `current_total_time` → `time_exact`, `dirty` → `first_stale`, `dW` → `load_since_A`, `s_end` → `slowest`, `recompute` → `refresh_times`, `rebuildA` → `rebuild_A`, `sds` → `sds_bounds`, `EPSILON` → `TIME_EPS`, `wsf` → `load`.
- **Xóa `-DPACK_PROF`** (`[packprof]`, macro `PP`, `PP_T`, `PP_DECL`): `-DSTAT_PROF` đã đo đủ. Đo trong pack giờ dùng `PK_TIMER(f)` (đo đến hết khối) và `PK_INC(f)`.
- `-DSTAT_PROF`: dòng `[pack]` bỏ `memset`, `log d_end`, `RNG`, `cleanup`, `finalize` (gộp vào các dòng khác); "item collection" thành "route prep + item collection"; bỏ bảng lấy mẫu `[item]`.
- Kiểm: golden giống hệt (mặc định, `-DNO_SDS`, `-DSTAT_PROF`); `-DPACK_VERIFY` 0 sai lệch (G1 5001, G2 2001, G6a 1001, pla7397 31 lần gọi); `-DFP_VERIFY` 0 sai lệch; mọi biến thể build 0 cảnh báo với `-Wall -Wextra -Wshadow`. Tốc độ (pla33810 bsc, 120 s, chạy song song với bản cũ): pack 20.3 / 20.1 ms mỗi lần gọi, bản cũ 21.1 / 19.8.

## 2026-12-12: code dễ đọc, bước 2 `core/two_opt.cpp` (không đổi thuật toán)

`two_opt_first` (97 dòng, `goto exchange2opt`, biến `h1..h4`, `c1/c2/s_c1/p_c1`) được tách thành các phần có tên trong `struct TwoOpt`. Đầu file có công thức `gain = d(a, c) + d(b, e) − d(a, b) − d(c, e)` và lý do hai mẹo tăng tốc (láng giềng gần, don't-look bit) không bỏ sót bước cải thiện.

| Phần | Hàm |
|---|---|
| đổi thành phố thành nút (vị trí ban đầu), danh sách láng giềng theo nút | `TwoOpt::TwoOpt`, `build_neighbor_lists()` (thay `compute_local_nn_lists`) |
| tìm một bước cải thiện quanh nút a, phía sau rồi phía trước | `find_move()` |
| đảo đoạn ngắn hơn trong hai đoạn | `apply_move()`, `swap_positions()` |
| thứ tự thử các nút (cùng số lần rút RNG) | `random_order()` (thay `generate_random_permutation`) |
| vòng lặp đến khi không còn bước nào | `run()` |

- Xóa: `ls_swap2`/`ls_sort2` (không còn ai gọi), macro `LS_TRUE/FALSE/MAX/MIN/TRACE/DEBUG`, cờ `dlb_flag` (luôn bật), biến đếm `n_improves` (không ai đọc). `rotate_tour` dùng `std::reverse`/`std::rotate`, cùng kết quả.
- Đổi tên: `ls_nn_city/ls_city_k/ls_city_nn_ready` → `city_nn/city_nn_k/city_nn_ready`, `ls_city_map`/`original_tour` → `TwoOpt::city_of`, `reverse_pos` → `node_of`, `dlb` → `dont_look`, `n_exchanges` → `exchanges`.
- `malloc`/`free` thay bằng `std::vector`. Danh sách láng giềng chỉ dựng `K = min(n − 1, nn_ls)` cột mà 2-opt thật sự đọc (trước dựng `max(nn_ls, nn_ants)` cột).
- Biểu thức `gain` giữ đúng thứ tự cộng cũ (`long` 32 bit trên MinGW, khoảng cách tới dummy là 1e9).
- Kiểm: golden giống hệt bản trước bước này; 0 cảnh báo `-Wall -Wextra -Wshadow` với bản mặc định, `-DSTAT_PROF`, `-DFP_VERIFY`, `-DSHADOW_VERIFY`, `-DNO_SDS`, `tools/gapcert_main.cpp`, `tools/polish_main.cpp`. Tốc độ (pla33810 bsc, 120 s, chạy song song với bản cũ): 370 so với 361 generation. `core/two_opt.cpp` 274 → 209 dòng (header dài hơn, thân hàm ngắn hơn).

## 2026-12-12: xóa nhánh NO-GO, polish P2 thành mặc định (cố ý đổi output mặc định)

Quy tắc: thí nghiệm NO-GO thì không giữ code, GO thì thành mặc định.

| Thay đổi | Căn cứ | Ảnh hưởng |
|---|---|---|
| Xóa RWT-B và `--rwt-mono` (`extensions/rwt/`, `RouteShadow`, `ant.sh`, `closed_by_rwt`, `-DSHADOW_VERIFY`, dòng `[rwt]`, `[rwt-gen]`, `[rwt-upd]`) | E9: tạm dừng, không GO; E2 thua | `--rwt-adapt 0`, `--rwt-mono 0` vẫn được nhận; giá trị khác báo lỗi. `.sol.log` bỏ dòng `--rwt-adapt` |
| Xóa fixed tour (`extensions/fixed_tour/ft.cpp`, `--ft`, `--ft-p0`) | E11 NO-GO (FT thua P2 −3.35 %, p = 0.0047 trên pla33810 + pla85900) | `--ft 0` vẫn được nhận. Code cũ chỉ còn ở `optpack/src/opt-ver-2-backup-20261212/` (chưa từng được commit) |
| `--polish` mặc định 0 → **2**, `--polish-every` 50 → **100** | E8 GO (P2), E10 GO (+1.69 %, p = 4.8e-07, trên nền rwt0) | Chạy không truyền `--polish` giờ dừng ACO sớm 60 s (`--polish-reserve`) và polish best mỗi 100 generation + lần cuối. `--polish 0` cho lại hành vi cũ |

- `tests/golden.sh`: bỏ G5 (RWT-B) và phần `[rwt]` của dấu vân tay; thêm `--polish 0` vào cờ chung (polish dừng theo thời gian nên không tất định), G7 vẫn kiểm polish với `--polish 1 --polish-reserve 0`. 9 cấu hình còn lại giống hệt bản trước bước này.
- 0 cảnh báo `-Wall -Wextra -Wshadow` với bản mặc định, `-DSTAT_PROF`, `-DFP_VERIFY`, `-DNO_SDS`, `-DPACK_VERIFY`, `-DNEXT_VERIFY`, `-DPHE_VERIFY`, `-DNO_FASTPATH`, cả hai tool.
- Chạy thử mặc định mới (pla7397 bsc, 90 s): polish ở it 100 (+5.4 %) và 200 (+1.5 %), `thop_check` feasible, profit khớp.

## 2026-12-12: code dễ đọc, bước 3 `extensions/polish/` (không đổi thuật toán)

Polish giờ là đường mặc định, nên được làm gọn theo cùng cách với bước 1–2. Đầu `station_ls.cpp` có mô hình thời gian `T = Σ d / v(W)` và đạo hàm `G[k] = ∂T/∂w` (cận dưới của thời gian tăng); mỗi phần (A)/(B)/(C) mở đầu bằng mô tả bằng lời.

| Cũ | Mới |
|---|---|
| `route_ls` 83 dòng, 4 vòng lồng với cờ `improved` | `struct RouteLS`: `try_two_opt()`, `try_or_opt()`, `accept_if_faster()`, `run()` |
| `refill_items` 70 dòng | `item_candidates()`, `item_batch()`, `add_first_item_that_fits()`, `set_picked()` |
| `refill_cities` 118 dòng | `initial_lambda()`, `city_candidates()`, `city_batch()`, `insert_cities()`; `struct Ins` → `CityInsert` |
| hai vòng tìm nhị phân chép tay | `largest_fitting_prefix()` |
| header `polish_aco.cpp` ("mặc định tắt") | header 5 dòng, mặc định `--polish 2` |

- API cho `polish_aco.cpp` và hai tool giữ nguyên (`Route`, `rebuild`, `route_ls`, `refill_items`, `refill_cities`, `LSStats`, `RefillStats`, `SAFETY`, `g_verify`).
- Kiểm: golden giống hệt (G7 chạy polish); `tools/polish_main.cpp` bản cũ và bản mới trên 24 lời giải E10 (d2103, d15112, pla33810; có cả trường hợp thêm 33 thành phố, thêm 1 493 / 4 020 món): `.sol` và mọi dòng `[polish]`, `RESULT` giống hệt; `-DSLS_VERIFY` 0 sai lệch; tổng thời gian 32.3 s so với 34.0 s. 0 cảnh báo.
- `station_ls.cpp` 398 → 476 dòng: dài hơn vì thêm giải thích và tách hàm, không còn hàm nào quá 60 dòng.

## 2026-12-12: code dễ đọc, bước 4 `core/config.cpp`, `core/setup.cpp` (không đổi thuật toán)

| Cũ | Mới |
|---|---|
| `parse_arguments` 121 dòng: một chuỗi `if/else` + kiểm miền + in log | `set_option()` (một tùy chọn), `check_ranges()`, `log_parameters()`; `parse_arguments` còn 30 dòng |
| cờ aco++ bị bỏ qua viết thành một biểu thức `||` dài; `--alpha3/--alpha4` có nhánh riêng | bảng `ignored_options`; `--alpha3/--alpha4` vào bảng `removed_options` (chỉ nhận 0, như trước) |
| `open_run_logs` 53 dòng, `if` lồng | trả về sớm; `FILE* f` |
| `ACOinit` 69 dòng | `build_components()`, `build_knn()`, `build_next_grid()`, `create_colony()`; đầu file liệt kê 6 bước theo thứ tự |
| `init_from_nn_tour` 45 dòng, tour chép qua mảng tạm | `nearest_neighbor_tour(State&)` ghi thẳng vào `State` |

- Chỉ đổi một thông báo lỗi: `--alpha3 1` giờ in "was removed; only its old default 0 is accepted." như các cờ đã xóa khác.
- Kiểm: golden 9/9 giống hệt; `.sol.log` giống hệt; `.err` chỉ khác số ms. Dòng lệnh: `--alpha3 0`, `--eps2 5`, `--rwt-adapt 0`, `--q0 0.9`, `--inputfile x` chạy được; `--alpha3 1`, `--ft 1`, `--ants`, `--ants x`, `--foo 1`, `--polish-every -1` báo lỗi như trước. 0 cảnh báo với mọi cờ build và hai tool.

## 2026-12-12: code dễ đọc, bước 5 `core/data_structures.cpp` (không đổi thuật toán)

| Cũ | Mới |
|---|---|
| Fenwick: 3 dòng một hàm, không giải thích vì sao đúng | chú thích có bảng `f[j]` theo `low(j) = j & -j` và ví dụ `prefix(6) = f[7] + f[6] + f[4]` |
| hàm rời `fenwick_kth(fen, k)` | phương thức `Fenwick::kth_one(k)`, có mô tả phép tìm nhị phân trên cây |
| `radix_key` / `radix_unkey` | `score_to_key` / `key_to_score`, chú thích vì sao thứ tự được giữ |
| `radix_sort_scores` một khối, tên `B/R/P`, `rk_a`, `ri_a`, `cnt`, `trivial` | 3 bước đánh số; `RADIX_BITS/BUCKETS/PASSES`, `radix_digit()`, `src_key/dst_key`, `start`, `all_same`; chú thích counting sort và luật hòa |

- `core/packing.cpp` gọi `fen_count.kth_one(...)`; README §5 đổi tên theo.
- Kiểm: golden 9/9 giống hệt; 0 cảnh báo với mọi cờ build và hai tool; pla33810 bsc 90 s chạy song song: 1921 generation (mới) so với 1860 (cũ), cùng objective.

## 2026-12-12: khảo sát NextGrid S1–S6 (`docs/nextgridsurvey.md`, kết quả `docs/1212report.md`)

Không thay đổi nào làm đổi lời giải: golden 9/9 giống hệt sau mỗi bước.

| Thay đổi | Ghi chú |
|---|---|
| Tour láng giềng gần nhất ban đầu dùng `nextGrid.nearest()` (mặc định) | tour giống hệt bản quét trên 18 instance × 3 biến thể; pla85900 khởi tạo 16.8 s → 2.9 s. Bản cũ: `reference/nn_tour_scan.cpp`, `-DNG_INIT_SCAN` |
| Sửa lỗi hiệu năng `NextGrid::for_ring` và `grid_knn`: chỉ duyệt hàng/cột trong lưới; chặn số ô khi bao hình chữ nhật dẹt | 1 000 thành phố thẳng hàng: treo (> 120 s) → 0.26 s. Cùng tập ô, cùng thứ tự |
| Cờ khảo sát: `-DNG_BACKUP_K`, `-DNG_DENSITY`, `-DNG_COUNTGRID`, `-DNG_KDTREE`, `-DNG_SCAN`, `-DNG_PROF`, `-DNG_DUMP_INIT` | mặc định tắt |
| `nearest()` thêm tham số tùy chọn `free` (số thành phố chưa đi mỗi ô) | |
| `tools/gen_edge_instances.py` | 9 instance biên |

- Quyết định: giữ K = 128, mật độ 2 (S4); giữ NextGrid thay vì countgrid / kd-tree (S5).
- 0 cảnh báo `-Wall -Wextra -Wshadow` với 14 tổ hợp cờ và hai tool. Tốc độ, pla85900 bsc 90 s chạy lần lượt: 163/160 generation (mới) so với 157/162 (sáng 12/12).

## 2026-12-12: bỏ toàn bộ `#ifdef` và macro điều kiện (`refactor_plan_noifdef.md` Q0–Q5)

Không đổi lời giải: golden 9/9 giống hệt sau mỗi bước. Bản trước khi bỏ: git tag **`optv2-last-ifdef`**. Cả cây không còn `#if/#ifdef/#define/#pragma` (trước: 48 khối `#if`, 83 lời gọi `SP/NGP/PK_*/VERIFY_*` trong lõi), chỉ còn một bản build.

| Cũ | Mới |
|---|---|
| `-DNG_KDTREE`, `-DNG_COUNTGRID`, `-DNG_PROF` (dòng `[ng]`), `-DNG_DUMP_INIT`, `-DNG_SCAN` | xóa (khảo sát S1–S6 đã có kết luận) |
| `-DNG_BACKUP_K`, `-DNG_DENSITY` | `constexpr BACKUP_K = 128`, `GRID_DENSITY = 2.0` |
| `#define IA IM AM IQ IR` (RNG) | `constexpr` cục bộ trong `ran01` |
| `-DPACK_VERIFY`, `-DFP_VERIFY`, `-DNEXT_VERIFY`, `-DPHE_VERIFY`, `-DNG_INIT_SCAN`, `-DSLS_VERIFY`; `tests/verify_hooks.h/.cpp` | `tests/check_main.cpp` + `tests/check.sh`: so bản nhanh với `reference/` trên tour do solver sinh ra (13 run; 10 lỗi cài thử đều bị bắt). Lõi không còn hook; `sls::route_ls` có tham số tùy chọn `after_step` |
| `-DNO_SDS`, `-DNO_FASTPATH` | tùy chọn `--sds 0|1`, `--fastpath 0|1` (mặc định 1; `<output>.log` chỉ ghi khi là 0). `golden.sh` tự kiểm hai tùy chọn cho cùng dấu vân tay |
| `-DSTAT_PROF`: dòng `[ant]` mỗi kiến, `[stat2]`, `AntTrace`, đồng hồ rdtsc trong pack (`x86intrin.h`), dịch đồng hồ ngân sách | xóa |
| `-DSTAT_PROF`: bộ đếm quyết định của pack; `fp.*` và 3 lần đọc đồng hồ mỗi lần `pack_items()` | `pack_stats` luôn bật (cộng số nguyên), không đọc đồng hồ trong pack |
| `SP_TIMED` ở `main.cpp`, bảng `[stat]` | `phase_times` (construction, 2-opt, pack lấy từ đồng hồ sẵn có của dòng `[prof]`; pheromone đo bằng `ScopedTimer` trong `Solver::update_pheromone()`), in `[stat]` mỗi run |

- Output đổi (chỉ phần đo): `[fp]` bỏ các trường thời gian; `[pack]` và `[stat]` nay in ở mọi run (stdout, sau `[fp]`), định dạng mới; `[prof]` (stderr) giữ nguyên. `.sol`, dòng `best`, `.sol.log` không đổi.
- `main.cpp`: bước 5–6 là một lời gọi `solver.update_pheromone(iteration)`.
- Số dòng: `main.cpp` + `core/` 2 992 → 2 710; `diagnostics/` 315 → 91; `tests/` 189 → 311; toàn bộ 4 708 → 4 299.
- Kiểm: 0 cảnh báo `-Wall -Wextra -Wshadow` (`main.cpp`, `tests/check_main.cpp`, `tools/polish_main.cpp`, `tools/gapcert_main.cpp`).
- Tốc độ (tag `optv2-last-ifdef` so với bản mới, chạy song song từng cặp, `--polish 0`, seed 1): pla33810 bsc 120 s: 219/229 so với 219/228 generation; pla85900 bsc 90 s: 43/56 so với 43/55. Cùng best objective. Chênh tối đa 1 generation, nhỏ hơn nhiễu giữa hai lượt (43 so với 56).

## 2026-12-12: rút gọn code lần 2 (không đổi thuật toán)

Không đổi lời giải: golden 9/9 (+ 6 cấu hình `--sds 0` / `--fastpath 0`) giống hệt bản trước (commit `0b31fe4`); `tests/check.sh` 13/13 run, 0 mismatch; `.sol.log` chỉ khác cột thời gian. 0 cảnh báo `-Wall -Wextra -Wshadow` (`main.cpp`, `tests/check_main.cpp`, `tools/polish_main.cpp`; cảnh báo `-Wuninitialized` ở `tools/gapcert_main.cpp:136` có từ trước).

| Cũ | Mới |
|---|---|
| `grid_knn()` trong `core/instance.cpp`: lưới riêng, tìm theo vành, luật dừng `d_k ≤ r·cell` (hòa có thể sai, `conventional.md` §2.3) | lấy k phần tử đầu danh sách dự phòng 128 láng giềng của `NextGrid` (đã chính xác theo (d, id), luật dừng `d + 1 ≤ r·cell`); hàm chuyển sang `core/nextgrid.cpp`. So trực tiếp bản cũ với bản mới trên 14 instance (9 instance biên, eil51, pr107, pla7397, pla33810, pla85900), k = 16, 20, 100: 0 khác biệt. `ACOinit` dựng `nextGrid` trước kNN |
| bảng tĩnh `g[MAX_CITIES][MAX_KN]` trong `build_knn`, `city_nn[][]` + `build_city_nn()` trong `core/two_opt.cpp` | đọc thẳng `nextGrid.backup` (bớt khoảng 69 MB BSS) |
| `Component`, `componentList[]`, `build_components()`; `Ant::Memory`, `transition_score`; `State::restart()` | xóa (`componentList[i].id == i`, tọa độ không dùng) |
| `Colony` 53 dòng (`initialize_ants`, `move_one_step`, `step`) | một hàm `ants_build_routes()` |
| `Solver`: đồng hồ `high_resolution_clock` lặp 3 chỗ; 6 vector `pre_*` của `--prepack 1` | `ScopedTimer`; struct `Snapshot` (save/restore); `ls_run(State&)` bỏ tham số `ls_flag`; `init_upper_bound()` bỏ (UB tính một lần, tour NN dùng `solver.fitness`) |
| `Pheromone::compute_total_information()` (rỗng), `deposit_pheromone_on_the_visited_arc` + `deposit_impl` | xóa; `Pheromone.deposit(i, j, val)`. Bay hơi và kẹp trail dùng hai lambda `evap`, `clamp` |
| `g_pack_calls` | `pack_stats.calls` (luôn bằng nhau trong solver) |
| `city_profit[]`, `city_weight[]` (instance.cpp, không ai đọc); `ub_swap2`; `LS_N`, `ls_init()` | xóa / `std::swap` / `nCities + 1` |
| phần đầu `<output>.log`: 37 lời gọi `fprintf` | bảng (tên, giá trị), in `%-21s%s`; nội dung giống hệt từng byte |
| `nextGrid.calls/hit_backup/...` (5 biến, lưu/khôi phục từng biến) | `nextGrid.st` (struct `Stats`) |

- Số dòng: `main.cpp` + `core/` + `diagnostics/` 2 801 → 2 454; toàn bộ `.cpp` 4 299 → 3 953.
- Tốc độ (bản trước so với bản mới, chạy xen kẽ, `--polish 0`, seed 10, cố định số generation, `loop_wall`): pla33810 bsc 30 gen: 19.79 / 9.57 s so với 13.95 / 11.74 s; pla85900 bsc 10 gen: 22.07 / 13.49 s so với 19.33 / 14.83 s. Máy bị nhiễu mạnh (cùng bản chênh tới 2 lần giữa hai lượt), nên chỉ kết luận được là không thấy chậm đi; muốn có số chắc chắn thì cần đo lại trên máy rảnh.

## 2026-12-12: rút gọn cực đoan (lần 3; bỏ tùy chọn ablation, xóa gần hết chú thích)

Lời giải không đổi: golden 9/9 giống hệt commit `0b31fe4`; `.sol` của G7 (polish) giống hệt; `tests/check.sh` 13/13 run, 0 mismatch; `tools/polish_main` cho `.sol` giống hệt bản cũ. 0 cảnh báo `-Wall -Wextra -Wshadow` (`main.cpp`, `tests/check_main.cpp`, hai tool).

**Đã xóa (cố ý, theo yêu cầu):**

| Thứ | Hệ quả |
|---|---|
| `--prepack` (và revert sau LS) | truyền `--prepack` giờ báo lỗi. Không LS (`--localsearch 0`) vẫn pack mỗi kiến một lần như trước |
| `--sds 0`, `--fastpath 0` | cận Σd/s² và lối tắt "lấy hết" luôn bật. `golden.sh` bỏ 6 cấu hình kiểm hai công tắc này; `check_main` bỏ mục `sds` |
| tùy chọn cũ được chấp nhận để script cũ chạy được (`--esaco 0`, `--rwt-* 0`, `--ft 0`, `--alpha3/4`, ...) và tùy chọn aco++ bị bỏ qua (`--tries`, `--q0`, `--mmas`, ...) | báo "Unknown option". Hỏng các script thí nghiệm cũ: `results/e2_std_pilot/remote_run.py`, `e5_surrogate/run_e5.py`, `e8_pilot/remote_run.py`, `e11_fixed_tour/remote_run.py`, `scripts/run_all_versions_pla33810.py`, `scripts/regress_optv2.sh` |
| khối "LÀM GÌ / GỌI TỪ / ..." và chú thích giải thích trong code | mỗi file còn 1–3 dòng đầu; giải thích nằm ở `README.md`, `walkthrough.md`, `MAP.md` và commit `0b31fe4` |

**Output đổi (chỉ phần đo / log):** `<output>.log` bỏ dòng `--prepack 0`; stdout bỏ dòng `[fp] mode=ON` và trường `sds=` của `[pack]`; stderr: `log_debug` gọn hơn, bỏ "Log started".

**Gộp file:** `core/route.cpp`, `core/colony.cpp` → `core/ant.cpp`; `diagnostics/profiler.cpp` → `core/common.cpp`; `diagnostics/report.cpp` → `core/solver.cpp` (dòng `[prof]`) và `core/output.cpp` (báo cáo cuối run). Bỏ biến không dùng `name`, `knapsackType`, `edgeWeightType` (gapcert: `ceil2d = true`), `g_pol.last_dpct`, `trail_0`.

- Số dòng: `main.cpp` + `core/` + `extensions/polish/` 3 025 → 1 722; toàn bộ `.cpp` 3 953 → 2 579.
- Bản test cũ làm lệch dãy RNG của solver thêm một lần `greedy_pack` cho mỗi kiến (mục `sds` không trả `seed` về), nên số lần so sánh in ra của `check.sh` khác trước một chút; không phải solver đổi.

## 2026-12-12: rút gọn lần 4 (không đổi thuật toán)

Golden 9/9 và `.sol` của G7 giống hệt; `tests/check.sh` 13/13, 0 mismatch; `tools/polish_main` cho cùng `.sol` và cùng dòng RESULT với bản trước trên 7 lời giải (eil51 ×2, pr107, pla7397 ×2, pla33810 bsc/unc; có cả nhánh nhặt thêm đồ và ghé thêm thành phố). 0 cảnh báo cho cả 4 chương trình.

- `extensions/polish/station_ls.cpp` viết lại gọn (397 → 289 dòng): bỏ bộ đếm không ai đọc (`rollbacks`, `rebuilds`, `lambda_relax`, `gain_T`); gộp `window_time`/`apply_window` vào `accept_if_faster`, `item_candidates`/`item_batch`/`add_first_item_that_fits`/`initial_lambda`/`city_batch` vào hai hàm refill; thêm `feasible_with()`.
- `core/data_structures.cpp` gộp vào đầu `core/packing.cpp`; `cheap_lower`/`cheap_upper` → `cheap(c, load)`; `Pheromone::getPheromone` → `read_dir` (public).
- Bỏ chú thích bên trong `tools/*.cpp`, `tests/check_main.cpp` (giữ khối đầu file: cách dùng, chứng minh cận của gapcert).
- Số dòng: `main.cpp` + `core/` + `extensions/polish/` 1 722 → 1 611; toàn bộ `.cpp` 2 579 → 2 445.

## 2026-12-13: bốn việc "mức 1" của `docs/newidea.md` (không đổi lời giải; báo cáo: `docs/1312report.md`)

| Thay đổi | Ghi chú |
|---|---|
| `NextGrid::nearest(..., skip)`: `best_next` bắt đầu quét danh sách dự phòng từ `knn_backup_prefix[i]` (`core/setup.cpp`, `core/pheromone.cpp`) | Các phần tử bị bỏ qua là ô kNN của i, đã bị `mark` trước khi gọi, nên không bao giờ trúng. Không bớt được bộ nhớ: danh sách dự phòng còn là nguồn của kNN, 2-opt và polish |
| `tests/check_main.cpp`: thêm `check_knn_prefix` (phần bị bỏ qua nằm trong kNN), `check_backup_list` (danh sách dự phòng == quét toàn bộ theo (d, id)) và tùy chọn `--nnants` | 4 lỗi cài thử đều bị bắt |
| `tools/packbound_main.cpp` (mới): đo catch-rate của cận tĩnh c_j (`docs/next_improvement.md` §3.1) và điểm break suffix-min (§3.2), bằng cách phát lại vòng greedy; tự kiểm plan và RNG phát lại == `greedy_pack` | Không sửa lõi |
| `GRID_DENSITY` 8 | Đã thử (golden, check giống hệt), **không đổi**: không nhanh hơn ngoài nhiễu |

- Kiểm: golden 9/9 giống hệt bản trước; `tests/check.sh` (FULL) 16/16 và 27 run thêm (nnants 1/5/40/100, d2103, d15112, pla85900) 0 mismatch; 0 cảnh báo `-Wall -Wextra -Wshadow`.

## 2026-12-13: tám việc "mức 2" của `docs/newidea.md` (báo cáo: `docs/1312report.md` phần II)

| Thay đổi | Mặc định | Ghi chú |
|---|---|---|
| Cận tĩnh c_j = ν·w·d(city, dest)/vmax² đầu `try_add` (`core/packing.cpp`); `[pack]` in `lb=... (static N)` | luôn bật | Mọi quyết định giống hệt (c_j ≤ `lo`). Pack nhanh hơn 33–71 % trên unc/usw/cap01, bsc không đổi |
| Lọc S2 trong `RouteLS` (`extensions/polish/station_ls.cpp`): cận dưới thời gian cửa sổ từ Fenwick độ dài chặng | **bật** (`--polish-ls-filter 1`) | Dãy move giống hệt bản chính xác; polish nhanh hơn 2.17 lần (28/28 `.sol` E3 cùng md5) |
| Refill (iii): `swap_items`, `drop_stations` | tắt (`--polish-swap 1`) | Offline +0.10–0.23 % trên polish E3; chờ server |
| `--hard-deadline 1`: kiểm đồng hồ trong construction và trước mỗi kiến | tắt | Overshoot vốn ≤ 0.28 s |
| `--restart-every/-stag/-lambda/-bf`, `--mmas-time G` | = ngưỡng cũ / tắt | Cho E7b |
| `tools/polish_main`: `--swap`, `--drop-trials`, `--ls-filter`/`--no-ls-filter`; RESULT thêm 8 cột | | |
| `tests/check_main`: kiểm swap/drop, kiểm S2 (có lọc == không lọc) | | mutation m5, m6, m7 đều bị bắt |

- Kiểm: golden 9/9 giống hệt bản trước (`build/r1312/g_l2b`); `tests/check.sh` FULL 16/16, 0 mismatch; 0 cảnh báo `-Wall -Wextra -Wshadow`.
- Script mới: `results/l2_swap_offline/`, `results/l2_s2_offline/`, `results/l2_server/` (`remote_run.py`, `analyze.py`), `deploy_l2_server.ps1`.
