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

Chưa sửa: §2.3 (hòa trong `grid_knn`), §2.4 (quicksort Lomuto trong `compute_upper_bound`), §2.2 (`errA` chọn tay).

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
