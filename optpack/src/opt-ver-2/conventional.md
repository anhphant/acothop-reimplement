# Đánh giá code `opt-ver-2` (góc nhìn tính toán khoa học, khắt khe)

Ngày: 2026-12-11. Phạm vi: toàn bộ `optpack/src/opt-ver-2/` (≈ 5 600 dòng C++, 17 file) cùng README/walkthrough. Người đánh giá đóng vai một nhà tin học tính toán duyệt code trước khi kết quả được đưa vào bài báo. Mỗi nhận xét có vị trí `file:dòng`. Mục nào ghi **[đã xác nhận]** là đã chạy thật hoặc đã build để kiểm. Các mục còn lại là kết luận từ việc đọc code.

Build dùng để kiểm: `g++ 15.2 (MinGW) -std=c++17 -O2 -Wl,--stack,1073741824`.

---

## 0. Phán quyết

| Tiêu chí | Điểm /10 | Nhận xét ngắn |
|---|---:|---|
| Tính đúng của thuật toán lõi (pack, best_next) | 7 | Có lập luận cận và có cờ verify, nhưng một số giả thiết ngầm chưa được kiểm |
| Tính đúng của số liệu báo cáo | **3** | Có lỗi báo cáo "found at" và các script phân tích đang đọc nó |
| Số học dấu phẩy động, dung sai | 5 | Ba ngưỡng dung sai khác nhau, không khớp với checker |
| Hiệu năng | 8 | Tối ưu tốt ở hot path, còn lãng phí O(MAX_ITEMS) ở mỗi lần pack |
| Bộ nhớ, tính di động | 4 | BSS 537 MB cố định, cần stack 1 GB, `long` 32 bit trên Windows |
| Kiến trúc, khả năng bảo trì | 3 | Một translation unit, toàn biến toàn cục, 86 khối `#if` |
| Tái lập, phương pháp thực nghiệm | 5 | Kiểm bit-identical rất tốt, nhưng thống kê có dấu hiệu chọn sau |

**Kết luận:** thuật toán có giá trị và phần tối ưu hiệu năng làm cẩn thận hơn mức trung bình. Tuy vậy, **chưa đủ chuẩn để công bố số liệu**, chừng nào chưa sửa các lỗi ở mục 1 và chưa chốt quy ước ở mục 8.

---

## 1. Lỗi đã xác nhận: phải sửa trước khi dùng số liệu

> Cập nhật 2026-12-11: các mục đánh dấu "đã sửa" được sửa ở giai đoạn P7 (`refactor_plan.md`). Số dòng và tên file trong tài liệu này là của bản trước khi rút gọn; bảng chuyển chỗ ở `CHANGELOG.md`.

### 1.1 "found at time" thực chất là tổng thời gian chạy **[đã xác nhận, đã sửa 2026-12-11]**

`main.cpp:363` và `main.cpp:369` in `found at time %10.2f` bằng `elapsed_time()` tại lúc **kết thúc**, không phải lúc tìm được best.

Chạy `eil51_03_bsc_01_01`, seed 1, `--time 5`:

```
try 0, best 17921, found at iteration 3268, found at time 5.00
```

Theo quỹ đạo, best 17921 xuất hiện lần đầu ở **iteration 1848**. Như vậy cả hai trường đều sai.

### 1.2 "found at iteration" bị ghi đè bởi restart-best **[đã xác nhận, đã sửa 2026-12-11: phần báo cáo]**

`daemon_actions/optional.cpp:377` (global best) và `:400` (restart best) cùng gán vào `restart_found_best`. Sau mỗi lần MMAS restart (lần chạy trên có 5 lần), mỗi lần restart-best cải thiện lại đẩy giá trị này lên, dù global best không đổi. Kết quả: số in ra (3268) là iteration của restart-best cuối cùng.

Biến này còn được dùng ở logic `u_gb == 1 && iteration - restart_found_best > 50` (`optional.cpp:441`) và ở điều kiện stagnation (`:479`). Vì thế ngữ nghĩa của nó trong thuật toán cũng lẫn lộn, chứ không chỉ phần báo cáo bị sai.

**Tác động:** các script `results/optv2_count_pla85900/analyze.py`, `scripts/run_all_versions_pla33810.py`, `run_lag_pla85900.py`, `run_optpack_vs_esaco_pla85900.py`, `analyze_pla_fixed_vs_origin.py` đều parse chuỗi `found at`. Mọi bảng "time-to-best" hay "iteration-to-best" lấy từ dòng này đều sai.

**Sửa:** tách thành `gb_iter` và `gb_time`, gán **chỉ** ở nhánh `is_new_best`. Giữ `restart_found_best` cho logic MMAS.

### 1.3 Sentinel `nCities + 1` đọc phần tử chưa khởi tạo **[đã sửa 2026-12-11]**

`colony/ant.cpp:146`: khi `best_next` trả −1, code gán `next_city = nCities + 1` rồi `visit_component(componentList[next_city])`. Phần tử `componentList[nCities+1]` chưa bao giờ được gán, nên là global zero, có `id = 0`. Kiến sẽ "thăm" lại thành phố 0, và shadow state bị cập nhật bằng dữ liệu rác.

Trong cấu hình hiện tại nhánh này gần như không thể xảy ra, vì đích luôn còn là ứng viên. Nhưng chỉ cần một biến thể RWT mới che đích mà không đi qua nhánh `rwt_a` là lỗi lộ ra, và lỗi này im lặng. Nếu `nCities + 1 >= MAX_CITIES` thì còn là truy cập ngoài mảng.

**Sửa:** `assert(false)` hoặc đóng route tường minh. Không bao giờ dùng chỉ số sentinel để index vào mảng.

### 1.4 Đọc dữ liệu không kiểm giới hạn: tràn bộ đệm **[đã sửa 2026-12-11]**

`problem/thopproblem.cpp:218–230` ghi vào `nodes[i]` và `items[k]` trước khi kiểm `nCities <= MAX_CITIES`, `nItems <= MAX_ITEMS`. Các `assert` ở `aco.cpp:119–124` chạy **sau khi** bộ nhớ đã bị ghi đè, và biến mất nếu build có `-DNDEBUG`. Ngoài ra:

- không kiểm `fin.fail()` sau mỗi lần `>>`;
- `line.substr(17)` (`:214`) ném `out_of_range` nếu dòng header ngắn;
- header được parse bằng offset cố định (14, 19, 17), không phải bằng tìm dấu `:`.

### 1.5 Mô hình của solver và của checker không trùng nhau **[đã sửa 2026-12-11: dung sai `t <= T`, chỉ nhận CEIL_2D]**

Checker `results/*/verification/thop_check.py`:

- khả thi khi `t <= T` (nghiêm ngặt, **không** dung sai);
- tốc độ tính là `vmax - (vmax-vmin)*W/C`;
- với EUC_2D, khoảng cách **không làm tròn**.

Solver:

- chấp nhận khi `!(t - 1e-9 > maxTime)` (`packing.cpp:579`, `:923`), tức cho phép vượt 1e-9;
- tính tốc độ là `maxSpeed - nu*W` với `nu` tính trước (thứ tự phép toán khác);
- với EUC_2D, khoảng cách được `lround` (`thopproblem.cpp:90–99`).

Hệ quả:

- (a) Lời giải sát biên có thể khả thi với solver nhưng bất khả thi với checker.
- (b) Với instance EUC_2D, solver tối ưu **một bài toán khác**.

Hiện tại mọi instance đều là CEIL_2D nên chưa gây hậu quả. Dù vậy, code vẫn ngầm hỗ trợ EUC_2D mà không cảnh báo gì.

---

## 2. Rủi ro tính đúng đắn tiềm ẩn

### 2.1 Cận nhanh trong `pack_full` dựa vào bất đẳng thức tam giác mà không nói ra **[đã xử lý: chỉ nhận CEIL_2D]**

`packing.cpp:473` `dlb = geom_detour / s1 + …` và `:476` `dub = geom_detour / smin + …`. Khi `geom_detour < 0`:

- `dlb` **vượt** mức tăng thời gian thật (cận dưới sai);
- `dub` **thấp hơn** mức tăng thật (cận trên sai), nên fast-accept có thể nhận một vật phẩm làm vi phạm `maxTime`.

`geom_detour < 0` chỉ xảy ra khi khoảng cách làm tròn vi phạm bất đẳng thức tam giác. CEIL_2D thỏa bất đẳng thức này (⌈a⌉+⌈b⌉ ≥ a+b ≥ c, suy ra ≥ ⌈c⌉), còn EUC_2D làm tròn `lround` thì **không**. Điều đáng chú ý là nhánh SDS (`:493–497`) đã xử lý đúng trường hợp `geom_detour < 0`, nhưng cận rẻ ngay phía trên lại bỏ qua. Hai đoạn code đang dựa trên hai giả thiết khác nhau.

Fast path "all-items" (`:882–931`) cũng dựa trên cùng giả thiết ("mọi tập con của một tập khả thi đều khả thi"), vì bỏ một station chỉ làm route ngắn đi **khi** có bất đẳng thức tam giác.

**Yêu cầu:** `packInit()` phải từ chối hoặc cảnh báo khi `EDGE_WEIGHT_TYPE` khác CEIL_2D, hoặc dùng `min(0, geom_detour)` và `max(0, …)` cho đúng chiều của cận.

### 2.2 Lập luận "biên an toàn" chỉ đúng cho pla85900

README §7 viết rằng biên khoảng 0.18 đơn vị thời gian, lớn hơn nhiều sai số 1e-3. Con số 0.18 đến từ `maxTime·1e-9` với `maxTime ≈ 1.8·10⁸`. Với eil51 (`maxTime = 209`), biên chỉ còn 2·10⁻⁷. Có thể kết luận vẫn đúng vì sai số tuyệt đối cũng nhỏ theo, nhưng **lập luận phải viết dưới dạng sai số tương đối**, không dựa trên một instance. Riêng `errA = 1e-12 * A_total` (`:489`) là hằng số chọn tay, không có phân tích nào cho cây Fenwick double cập nhật tăng dần, có cả phép trừ (`:622`), giữa hai lần `rebuildA`.

### 2.3 `grid_knn` có thể sai ở trường hợp hòa

`thopproblem.cpp:178` dừng khi `cand[k-1].first <= r*cell`. Khoảng cách đã làm tròn, nên một điểm chưa xét có khoảng cách thật ≥ r·cell vẫn có thể làm tròn về **bằng** `cand[k-1].first` và có id nhỏ hơn. Như vậy thứ tự (d, id) không còn chính xác. `nextgrid.cpp:63` đã sửa đúng chỗ này bằng biên `+1.0`, nhưng `grid_knn` thì không. README mục 1 khẳng định kết quả "giống hệt việc sort toàn bộ", và với CEIL_2D (làm tròn lên) khẳng định đó **chưa được chứng minh** cho trường hợp hòa.

### 2.4 Quicksort Lomuto trong `compute_upper_bound`

`thopproblem.cpp:106–116` (và `ls/ls.cpp:37`) dùng pivot ở giữa, phân hoạch Lomuto với `<` nghiêm ngặt. Khi có nhiều khóa bằng nhau (nhiều vật phẩm cùng tỉ lệ p/w), thời gian thành O(n²) và **độ sâu đệ quy thành O(n)**, có thể tràn stack với 860 000 vật phẩm. Thêm nữa, phép chia `profit / weight` không chặn trường hợp `weight == 0`. Giữ thuật toán này để "khớp realbench" là chấp nhận được, nhưng phải ghi rõ và kiểm phân bố khóa.

### 2.5 Phân tích tham số dòng lệnh **[đã sửa 2026-12-11]**

`main.cpp:43`: mọi đối số bắt đầu bằng `-` đều bị coi là flag, nên `--rwt-a -0.1` cho `v = ""`, rồi `stod("")` ném `invalid_argument`, và chương trình `terminate` không có thông báo. Không có kiểm tra phạm vi cho `rwt_*`, `polish_*`, `ptries` lớn, v.v.

### 2.6 `static int is_ceil` trong `distance(Point, Point)` **[đã sửa 2026-12-11]**

`thopproblem.cpp:78`: giá trị được cache ở lần gọi đầu tiên. Có hai rủi ro: nếu `distance` bị gọi trước `readData` (chuỗi rỗng) thì cờ sai vĩnh viễn; và công cụ nào nạp hai instance trong cùng một tiến trình sẽ dùng cờ của instance đầu.

---

## 3. Số học dấu phẩy động

1. **Ba ngưỡng khả thi khác nhau:** `EPSILON = 1e-9` (pack, cho vượt), `SAFETY = 1e-3` (`ls/station_ls.cpp:21`, giữ lùi), và checker (0, nghiêm ngặt). Cùng một route có thể khả thi với pack, bất khả thi với checker, và bị polish từ chối. Cần **một** hằng số dung sai dùng chung, đặt ở một chỗ, và chọn theo hướng bảo thủ (chỉ chấp nhận khi `t <= maxTime*(1 - ε)`).
2. **Pheromone lưu bằng `float`, giới hạn trail lưu bằng `double`** (`pheromone.cpp:25–37`, `:251`, `:447`). Mỗi lần ghi bị làm tròn về 24 bit, còn mọi so sánh với `trail_min`/`trail_max` lại làm bằng double. Muốn dùng float để tiết kiệm bộ nhớ thì phải có một thí nghiệm chứng minh nó không đổi quỹ đạo so với double (hoặc chấp nhận và ghi rõ là có đổi).
3. **Fitness `UB + 1 − profit`** (`optional.cpp:69`): với UB ≈ 10⁹, lượng đặt `1/fitness` gần như không đổi giữa các lời giải chênh nhau 0.1 % profit. Tín hiệu học của MMAS rất yếu. Đây là lựa chọn thiết kế kế thừa từ ACO++, nhưng phải được thảo luận trong bài báo, vì nó giải thích một phần hiện tượng "best xuất hiện ở gen 50–150 rồi đứng yên".
4. So sánh bằng `!=` giữa các số double trong `SHADOW_VERIFY` (`ant.cpp`, `optional.cpp:193–195`) là cố ý, để kiểm giống từng bit. Cách làm này chấp nhận được nhưng phải ghi chú, vì nó phụ thuộc vào `-ffp-contract` và mức tối ưu: chỉ cần FMA bật trên một máy khác là kiểm tra báo lệch giả.

---

## 4. Bộ nhớ và tính di động

| Vấn đề | Bằng chứng |
|---|---|
| BSS cố định **537 MB** trên MinGW, kể cả với instance 51 thành phố | `size optv2.exe` → `bss 536952928` **[đã xác nhận]**. Trên Linux còn lớn hơn vì `long` 8 byte (`city_nn` trong `core/two_opt.cpp`, ...) |
| `sizeof(Packing)` = **860 008 byte** bất kể nItems | đo trực tiếp **[đã xác nhận]**. Mỗi `pack()` `memset` nItems, và mỗi phép gán `packing = pack(...)` copy 860 KB |
| Mỗi `Ant` khoảng 1.3 MB; mặc định `--ants 500` cho khoảng 650 MB heap | `main.cpp:21` mặc định 500, trong khi mọi thí nghiệm dùng 10 |
| `--prepack 1`: mỗi generation `assign` `ants × MAX_CITIES` int (172 MB với 500 kiến) | `optional.cpp:112` |
| Cần stack 1 GB vì mảng lớn trên stack | `main.cpp:383`, `:388`; `aco.cpp:67–68`; `State` cục bộ trong `init_from_nn_tour` |
| `long` 32 bit trên Windows, 64 bit trên Linux | `Packing::totalProfit`, `Item`, `weight_so_far` đều dùng `long`. Hiện tại chưa tràn (695·10⁶ < 2³¹), nhưng instance `_10` lớn hơn sẽ tràn **chỉ trên Windows**, và kết quả hai nền tảng sẽ khác nhau mà không có cảnh báo |
| Mảng cố định `MAX_KN = 100` trong khi chỉ dùng 20 | `phe_nn`, `total_nn`, `rev_phe`, `nn_heur`, `knn`: dùng khoảng 5 lần bộ nhớ cần thiết, stride hàng 800 byte làm giảm locality |
| `x86intrin.h` / `__rdtsc` | build `STAT_PROF` không chạy được trên ARM |

**Yêu cầu:** dùng `int64_t` hoặc `int32_t` tường minh cho mọi đại lượng profit, weight. Cấp phát theo kích thước instance (`vector` với `reserve`). Lưu `Packing` dạng thưa (danh sách chỉ số), vì code đã làm như vậy cho `best_picked_idx`.

---

## 5. Hiệu năng

Phần làm tốt: grid kNN, CSR ngược, `best_next` dùng backup + vành lưới, Fenwick theo vị trí, cận Σd/s², radix sort ổn định, all-items fast path. Mỗi tối ưu đều có cờ tắt và cờ verify. Phần còn lại:

1. **Chi phí O(MAX_ITEMS) mỗi lần pack**: `memset(best.picked, 0, nItems)` (`packing.cpp:226`, `:974`) cộng copy `Packing` 860 KB. Trên instance nhỏ, đây là chi phí trội. Chính `STAT_PROF` cũng đo nó (`c_copy`), nên đã biết mà chưa sửa.
2. `pack()` gọi `fp_now()` (steady_clock) 2–3 lần mỗi lần, **trong bản build chạy thật** (`packing.cpp:961`, `:969`, `:988`). Bộ đếm `fp.*` nên nằm sau một cờ.
3. `fprintf(stderr, "[prof] ...")` chạy ở mỗi generation trong bản thật (`main.cpp:229–232`, `optional.cpp:365`), cộng `log_debug` có `ostringstream` cho mọi generation. Trên eil51 có khoảng 700 gen/s, và log I/O đáng kể.
4. `init_from_nn_tour` O(n²) (`aco.cpp:77`). README đã ghi nhận: 39 s trên pla85900. Có thể dùng lại `nextGrid`.
5. LS `malloc` và `free` 4–6 mảng cỡ n trong **mỗi** lần gọi (`ls/ls.cpp:194`, `:213`, `:226–227`, ...), 10 lần mỗi generation.

---

## 6. Kiến trúc và khả năng bảo trì

1. **Một translation unit bằng `#include "*.cpp"`**, cộng `#include <bits/stdc++.h>` và `using namespace std` lặp lại trong mọi file. Không có header, không có ranh giới module, không biên dịch tăng dần. Thứ tự include quyết định tên nào nhìn thấy được (xem forward-declaration lẻ ở `aco.cpp:48`, `:54`).
2. **Trạng thái toàn cục khắp nơi:** `seed`, `params`, `nCities`, `Pheromone`, `Colony`, `Optional`, `nextGrid`, `g_rwt_*`, `pk`, `fp`, ... Không thể chạy hai solver trong cùng một tiến trình, không thể viết unit test, không thể song song hóa theo kiến (chính README "Còn có thể làm" mục 1 đề xuất việc này).
3. **RNG toàn cục dùng chung** (`helper.cpp:24`, Park–Miller minimal standard, chu kỳ 2³¹−2). Các tối ưu phải "tiêu hao đúng số lần rút" để giữ quỹ đạo (`packing.cpp:983`). Như vậy tính đúng của một tối ưu hiệu năng bị buộc vào luồng RNG, và đó là khớp nối nguy hiểm. Nên dùng một luồng RNG riêng cho mỗi thành phần (construction, pack, LS), hoặc PCG/xoshiro với seed dẫn xuất.
4. **86 khối `#if`, 12 macro** (`STAT_PROF` 44, `PACK_PROF` 11, `SHADOW_VERIFY` 6, `NO_SDS` 5, `FP_VERIFY` 5, ...). Số tổ hợp build khoảng 2¹², và không có CI nào build cả ma trận này. `update_statistics` (`optional.cpp:93–406`) dài khoảng 310 dòng, trong đó hơn 60 % là thiết bị đo. Logic thuật toán bị chôn dưới lớp profiling.
5. **Code chết:** lambda `swap2`/`sort2` (`aco.cpp:144–159`, compiler cảnh báo), `#if 0` (`ant.cpp`), biến `phase`, `nn`, `p_c1`, `j` không dùng (5 cảnh báo `-Wunused`). Ngoài ra có `-Wshadow` ở `main.cpp:385`, `:390`, `:405` và 31 cảnh báo `-Wconversion`.
6. **Chú thích lẫn ngôn ngữ và lỗi thời:** header file `helper.cpp:4–8` nói "35000 covers pla33810" trong khi hằng số là 86000. Chú thích ở `packing.cpp:182` dán nhầm vào dòng `fwt`. Có chú thích tiếng Việt không dấu xen tiếng Anh.
7. **Nhiều bản sao checker** (`results/*/verification/thop_check.py`). Không có một nguồn chuẩn duy nhất, nên các bản có thể lệch nhau.
8. **Không có test tự động.** Toàn bộ việc kiểm chứng là chạy tay rồi so md5. Không có thư mục `tests/`, không có CI.

---

## 7. Tái lập và phương pháp thực nghiệm

**Làm tốt.** Nguyên tắc "không đổi lời giải" được kiểm bằng md5 của `.sol` và quỹ đạo `best`, trên nhiều instance, có cờ đối chứng (`NO_SDS`, `NO_FASTPATH`, `STD_SORT_IDX`, `PACK_RANK`, `NEXT_VERIFY`, `FP_VERIFY`). Đây là chuẩn mực mà nhiều code nghiên cứu không đạt được.

**Chưa đạt:**

1. **Khẳng định "giống hệt" là thực nghiệm, không phải chứng minh.** Kiểm 30 generation trên khoảng 7 instance, 300 generation trên 2 instance. Bài báo phải viết "không quan sát thấy sai khác trên N lần gọi", không được viết "tương đương".
2. **Ngân sách thời gian không công bằng giữa các bản:** `start_time` được đặt lại **sau** `ACOinit` (`main.cpp:213`), nên init 42.9 s trên pla85900 không bị tính. Với `STAT_PROF`, đồng hồ còn bị dịch thêm (`sp_shift_clock`). Khi so với ESACO hay ACO++, phải xác nhận các baseline được đo theo cùng quy ước, nếu không thì so sánh bị lệch.
3. **Điều kiện dừng "mềm":** construction không kiểm thời gian, chỉ LS kiểm (`optional.cpp:359`). Một generation trên pla85900 có thể vượt hạn đáng kể. Cần báo cáo runtime thật, không phải `--time`.
4. **Thống kê:**
   - README §6: "thắng 4/6 seed, Wilcoxon p = 0.31" được trình bày như một cải thiện. Với p = 0.31 thì chỉ được nói là **không phát hiện khác biệt**.
   - walkthrough: "p = 0.084 (một phía 0.042)". Chuyển sang kiểm định một phía **sau khi** đã thấy dữ liệu là p-hacking.
   - Các biến thể RWT (L/U/LU, A/B/C, mono, tham số a, b, adapt) được chỉnh **trên chính** pla33810 và pla85900 cùng bộ seed rồi báo cáo trên đó. Cần một bộ instance và seed **giữ lại** (held-out), và hiệu chỉnh đa so sánh (Holm hoặc Bonferroni).
   - 2 seed (README, bảng cộng dồn) và 6 seed là quá ít cho metaheuristic. Tối thiểu 10–30 seed, báo cáo median, IQR và effect size (Vargha–Delaney Â₁₂), không chỉ trung bình.
5. **Nền tảng:** chạy trên cả MinGW (Windows) lẫn Linux (server SSH) với `long` khác kích thước và libm khác nhau (`log`, `pow`). Phải chứng minh quỹ đạo giống nhau giữa hai nền tảng, hoặc chỉ dùng số liệu của một nền tảng.

---

## 8. Quy ước bắt buộc từ nay (conventions)

### 8.1 Đúng đắn

- **C1.** Một hằng số dung sai khả thi duy nhất `FEAS_EPS`, đặt trong `helper`, dùng ở pack, allitems_check, polish, ft, gapcert. Checker Python dùng đúng cùng công thức tốc độ và cùng dung sai.
- **C2.** Kiểm `EDGE_WEIGHT_TYPE` ngay khi đọc. Mọi cận dựa vào bất đẳng thức tam giác phải `assert` điều kiện đó, hoặc dùng dạng không cần nó.
- **C3.** Kiểm giới hạn mảng **trước khi** ghi. Lỗi đầu vào phải báo rõ và `return 1`, không dùng `assert`.
- **C4.** Không index mảng bằng sentinel. Mọi nhánh "không thể xảy ra" phải `abort()` kèm thông báo.
- **C5.** Mọi số liệu báo cáo (iteration-to-best, time-to-best) có biến riêng, gán tại đúng một chỗ, và có test.

### 8.2 Kiểu dữ liệu, bộ nhớ

- **C6.** Cấm `long` trần. Dùng `int32_t`/`int64_t` tường minh. Profit và weight luôn `int64_t`.
- **C7.** Kích thước mảng theo instance (`vector`), không dùng `MAX_*` cố định. Không đặt mảng lớn trên stack.
- **C8.** `Packing` lưu thưa. Cấm copy struct cỡ O(MAX_ITEMS) trong hot path.

### 8.3 Cấu trúc

- **C9.** Tách header/source, mỗi module một `.h` + `.cpp`. Bỏ `bits/stdc++.h` và `using namespace std` ở phạm vi file.
- **C10.** Thiết bị đo (STAT_PROF, PACK_PROF, ...) gom vào **một** lớp `Profiler` có API `scope("pack")`. Thuật toán không chứa `#ifdef` đo đạc nội tuyến. Mỗi macro verify chỉ được bọc một hàm, không bọc mảnh vụn trong thân hàm.
- **C11.** Mỗi thành phần có RNG riêng (PCG32 hoặc xoshiro256**), seed dẫn xuất từ `--seed`. Không có tối ưu nào được phụ thuộc vào "số lần rút RNG".
- **C12.** Build mặc định với `-Wall -Wextra -Wshadow -Werror` (cho phép tắt `-Wconversion` có chọn lọc). Không còn code chết hay `#if 0`.

### 8.4 Kiểm thử

- **C13.** Có `tests/` gồm:
  - (a) instance nhỏ (eil51, pr107) với `.sol` vàng và md5 quỹ đạo;
  - (b) kiểm khả thi bằng checker cho mọi `.sol` sinh ra;
  - (c) chạy mọi cờ verify (`NEXT_VERIFY`, `FP_VERIFY`, `SHADOW_VERIFY`, `PHE_VERIFY`, `SLS_VERIFY`) trên (a);
  - (d) ma trận build tối thiểu: mặc định, `NO_SDS`, `NO_FASTPATH`, `PACK_RANK`, `STAT_PROF`.
- **C14.** Một checker chuẩn duy nhất (`optpack/tools/thop_check.py`). Các thư mục `results/` chỉ được trỏ tới nó, không được chép.

### 8.5 Thực nghiệm

- **C15.** Ngân sách thời gian tính từ `main()` vào, gồm cả init, hoặc ghi rõ quy ước và áp dụng **giống nhau** cho mọi baseline. Báo cáo cả runtime thật.
- **C16.** Tách bộ instance và seed để **chỉnh tham số** khỏi bộ để **báo cáo**. Kiểm định (một phía hay hai phía, α, phương pháp hiệu chỉnh) được khai báo **trước** khi chạy.
- **C17.** Tối thiểu 10 seed cho mỗi cấu hình. Báo cáo median, IQR, Â₁₂ và p đã hiệu chỉnh. p > 0.05 thì viết "không có khác biệt có ý nghĩa".
- **C18.** Mỗi kết quả trong bài gắn với commit hash, cờ build, nền tảng và md5 của binary.

---

## 9. Thứ tự ưu tiên sửa

| # | Việc | Mức | Công sức |
|---|---|---|---|
| 1 | Sửa 1.1–1.2 (found-at), chạy lại các script phân tích time-to-best | **Chặn công bố** | nhỏ |
| 2 | Thống nhất dung sai và công thức tốc độ với checker (1.5, C1) | **Chặn công bố** | nhỏ |
| 3 | Kiểm `EDGE_WEIGHT_TYPE` và tính hợp lệ của cận khi `geom_detour < 0` (2.1) | cao | nhỏ |
| 4 | Kiểm giới hạn khi đọc dữ liệu, sửa sentinel (1.3, 1.4) | cao | nhỏ |
| 5 | Viết lại phần thống kê: held-out, nhiều seed hơn, bỏ chuyển một phía sau khi thấy dữ liệu (mục 7) | cao | trung bình |
| 6 | `int64_t` thay `long` (C6), kiểm quỹ đạo Windows và Linux | trung bình | nhỏ |
| 7 | `Packing` thưa, bỏ timer khỏi hot path (5.1–5.2) | trung bình | trung bình |
| 8 | `tests/` + CI ma trận build (C13) | trung bình | trung bình |
| 9 | Tách module, gom profiler, RNG theo thành phần (C9–C11) | thấp (dài hạn) | lớn |

---

## 10. Ghi nhận công bằng

Để không chỉ chê: so với code nghiên cứu ACO/TTP thông thường, `opt-ver-2` hơn hẳn ở các điểm sau.

- Mỗi tối ưu có **cờ đối chứng và cờ tự kiểm**, kèm số đo trước/sau.
- README chỉ ra tối ưu nằm ở đâu, và **phân biệt rõ tối ưu nào đổi quỹ đạo**.
- Lập luận toán học cho cận Σd/s² và cận LP trong `gapcert` (tính lồi của `d/(v − νW)` cộng đối ngẫu yếu) là đúng hướng và được viết ra ngay trong code.
- Chú thích ghi rõ nguồn gốc ("faithful port of realbench ants.c:302"), nên truy vết được.

Những điểm trên là nền móng tốt. Các vấn đề ở trên chủ yếu là **kỷ luật kỹ thuật và thống kê**, chưa phải ý tưởng thuật toán sai.

---

## 11. Làm sao để người không biết code vẫn hiểu mình đang làm gì

### 11.1 Vì sao code hiện tại trông dài và rối

Thuật toán không phức tạp đến mức đó. Cái làm code rối là **bốn thứ khác nhau bị trộn chung một chỗ**:

| Thứ bị trộn | Ví dụ cụ thể |
|---|---|
| **Thuật toán** (cái cần hiểu) | chọn thành phố, 2-opt, chọn đồ, cập nhật pheromone |
| **Đo đạc** (chỉ để viết báo cáo) | `main.cpp` có 432 dòng, nhưng khoảng 150 dòng (`:208–360`) chỉ để in thống kê. `update_statistics` (`optional.cpp:93–406`) dài khoảng 310 dòng, trong đó hơn 60 % là đo đạc |
| **Thí nghiệm dở dang** | ESACO S1/S2/S3, RWT A/B/C/L/U/mono, polish, ft. Phần lớn mặc định **tắt**, nhưng vẫn nằm giữa luồng chính |
| **Lịch sử** | 41 chú thích nhắc tới "§2.2", "E8", "C1.6", "branch optv2-…", "opt-time.md". Người đọc mới không biết những ký hiệu này là gì |

Thêm vào đó là **tên gọi không nói lên việc mình làm**: `Optional`, `daemon_actions`, `search_control_and_statistics`, `esaco3`, `sh_q`, `g_rwt_b_eff`. Những tên này kế thừa từ ACO++ hoặc đặt theo tên thí nghiệm, không theo ý nghĩa.

Muốn người ngoài đọc hiểu thì không cần viết thêm chú thích. Cần **tách bốn thứ đó ra** và **đặt tên theo ngôn ngữ của bài toán**.

### 11.2 Ý tưởng chính: đọc theo ba tầng

Thiết kế để mỗi người dừng ở tầng mình cần:

```
Tầng 1  MAP.md (1 trang, lời thường + sơ đồ)        ← thầy, người phản biện, người không biết code
   │
Tầng 2  main.cpp (~40 dòng, đọc như mục lục)        ← người biết chút code, muốn thấy luồng
   │
Tầng 3  từng module (pack, ants, pheromone, ls)     ← người cần sửa hoặc kiểm chứng chi tiết
```

Quy tắc: **tầng trên không bao giờ bắt người đọc xuống tầng dưới mới hiểu được.**

### 11.3 Tầng 1: bản nháp `MAP.md` cho chính dự án này

Dưới đây là nội dung đề xuất, viết cho người không biết lập trình. Có thể chép nguyên thành file `MAP.md`.

> **Bài toán (ThOP).** Một người đi từ thành phố xuất phát đến thành phố đích, có giới hạn thời gian. Ở các thành phố có đồ vật, mỗi món có giá trị và cân nặng. Ba lô có sức chứa giới hạn, và **ba lô càng nặng thì đi càng chậm**. Câu hỏi: nên đi qua những thành phố nào, theo thứ tự nào, và nhặt những món nào, để tổng giá trị lớn nhất mà vẫn đến đích kịp giờ?
>
> **Cách giải bằng lời.** Lặp đi lặp lại cho đến khi hết giờ:
>
> 1. **Đàn kiến vẽ đường.** 10 "con kiến" mỗi con vẽ một lộ trình. Con kiến thích đi tới thành phố gần, và thích những đoạn đường từng nằm trong các lộ trình tốt (đánh dấu bằng "pheromone", giống mùi kiến để lại).
> 2. **Sửa đường cho ngắn.** Mỗi lộ trình được làm gọn bằng 2-opt: gỡ những chỗ đường đi bắt chéo nhau.
> 3. **Chọn đồ.** Với mỗi lộ trình, chọn đồ theo kiểu tham lam: món nào "đáng giá so với cân nặng và quãng đường còn phải mang" thì lấy trước, miễn là vẫn kịp giờ và không quá tải.
> 4. **Ghi nhớ.** Giữ lại lời giải tốt nhất từ trước đến giờ.
> 5. **Để lại dấu.** Tăng pheromone trên các đoạn của lời giải tốt, cho các dấu cũ phai dần. Nếu cả đàn cứ đi mãi một kiểu (bị kẹt) thì xóa dấu, làm lại từ đầu.
>
> ```
>  đọc instance ─► tạo đường ban đầu ─► ┌──────────────────────────────┐
>                                       │ kiến vẽ đường                │
>                                       │   ▼                          │
>                                       │ 2-opt sửa đường              │
>                                       │   ▼                          │
>                                       │ chọn đồ (pack)               │  lặp đến hết giờ
>                                       │   ▼                          │
>                                       │ ghi nhớ lời giải tốt nhất    │
>                                       │   ▼                          │
>                                       │ cập nhật pheromone / restart │
>                                       └──────────────┬───────────────┘
>                                                      ▼
>                                              ghi lời giải ra file
> ```
>
> **Cái mới của mình so với bản gốc** (mỗi dòng một câu, chi tiết ở README):
>
> - Làm cho bước 1 và bước 3 nhanh hơn hàng chục lần **mà không đổi kết quả**. Trong cùng thời gian, thuật toán chạy được nhiều vòng hơn.
> - Bỏ lượt chọn đồ trước 2-opt (thay đổi kết quả: nhanh gấp 1.75 lần).
> - RWT: dạy con kiến **biết lúc nào nên dừng đi** để về đích, dựa vào thời gian ước lượng nếu lấy hết đồ.
>
> **Muốn biết… thì xem file nào**
>
> | Câu hỏi | File |
> |---|---|
> | Con kiến chọn thành phố tiếp theo thế nào? | `colony/ant.cpp` |
> | Chọn đồ thế nào? | `packing/packing.cpp` |
> | Pheromone lưu và cập nhật ra sao? | `pheromone/pheromone.cpp` |
> | 2-opt ở đâu? | `ls/ls.cpp` |
> | Vòng lặp chính? | `main.cpp` |
>
> **Từ điển**
>
> | Từ | Nghĩa |
> |---|---|
> | generation | một vòng lặp: cả đàn vẽ đường, sửa đường, chọn đồ |
> | pheromone | điểm "đường này từng tốt", tăng khi được dùng, phai dần theo thời gian |
> | kNN | danh sách k thành phố gần nhất của mỗi thành phố |
> | station | thành phố có nhặt ít nhất một món đồ |
> | MMAS | biến thể của thuật toán đàn kiến, có giới hạn trên và dưới cho pheromone |
> | seed | con số khởi tạo cho bộ sinh số ngẫu nhiên. Cùng seed thì cùng kết quả |
> | "không đổi lời giải" | bản nhanh cho ra file kết quả giống hệt từng byte bản chậm |

### 11.4 Tầng 2: `main.cpp` nên đọc như mục lục

Mục tiêu là người chỉ biết đọc tiếng Anh cũng hiểu được, vì mỗi dòng là một bước trong sơ đồ ở trên:

```cpp
int main(int argc, char** argv) {
    Config   cfg = parse_arguments(argc, argv);
    Instance ins = load_instance(cfg.input_file);
    Solver   solver(ins, cfg);

    solver.build_initial_solution();            // đường tham lam + 2-opt + chọn đồ
    while (!solver.out_of_time()) {
        solver.ants_build_routes();             // bước 1
        solver.shorten_routes_with_2opt();      // bước 2
        solver.pack_items_on_each_route();      // bước 3
        solver.remember_best_solution();        // bước 4
        solver.update_pheromone();              // bước 5
        solver.restart_if_stagnant();
    }

    write_solution(cfg.output_file, solver.best());
    print_summary(solver.statistics());         // mọi thứ in ra nằm ở đây, không rải trong vòng lặp
}
```

Hiện tại các bước này đều đã có, nhưng nằm rải rác và mang tên khác. Bảng đổi tên đề xuất:

| Tên hiện tại | Tên đề xuất | Lý do |
|---|---|---|
| `Optional` (class) | `Solver` hoặc `BestTracker` | "Optional" không nói gì về nhiệm vụ |
| `Colony.ants_generation_and_activity()` | `ants_build_routes()` | nói đúng việc nó làm |
| `Optional.update_statistics()` | `evaluate_ants()` (2-opt + chọn đồ + tìm best của vòng) | hàm này **không** chỉ làm thống kê |
| `Optional.daemon_actions()` | `update_pheromone()` | "daemon actions" là thuật ngữ trong sách, người ngoài không biết |
| `search_control_and_statistics()` | `restart_if_stagnant()` | |
| `pack()` / `pack_full()` | `pack_items()` / `greedy_pack()` | |
| `allitems_check()` | `fits_if_take_everything()` | |
| `sh_q`, `sh_t`, `sh_P` | `shadow_weight`, `shadow_time`, `shadow_profit` | |
| `g_rwt_b_eff` | `route_close_threshold` | |
| `esaco`, `esaco2`, `esaco3` | xóa nếu không dùng, nếu dùng thì đặt theo ý nghĩa (`candidate_injection`, …) | tên theo bài báo khác, không theo ý nghĩa |

### 11.5 Tầng 3: quy tắc viết từng module

- **R1. Một hàm làm một việc, tên là động từ của bài toán.** Hàm không quá khoảng 60 dòng. Hàm cấp cao (Tầng 2) không chứa phép tính số học.
- **R2. Đầu mỗi file có 5 dòng cố định:**
  ```
  // LÀM GÌ:     chọn đồ cho một lộ trình cố định (tham lam theo điểm số)
  // ĐẦU VÀO:    lộ trình (danh sách thành phố)
  // ĐẦU RA:     danh sách món được chọn, tổng giá trị, tổng cân nặng
  // GỌI TỪ:     Solver::pack_items_on_each_route()
  // TÀI LIỆU:   docs/packing.md (giả mã + chứng minh các cận)
  ```
- **R3. Chú thích giải thích *tại sao*, không kể *đã đổi gì*.** Câu "opt-ver-2 §2.2: tighter bounds…" thuộc về git log. Câu "Dùng cận này để bỏ qua phép tính đầy đủ, vì 99 % trường hợp đã biết chắc từ chối" mới thuộc về code. Lịch sử gom vào `CHANGELOG.md`.
- **R4. Đo đạc tách hẳn khỏi thuật toán.** Mọi bộ đếm và timer gom vào một file `profiler.cpp` với API kiểu `PROFILE_SCOPE("pack")`. Trong lõi thuật toán không còn `#ifdef STAT_PROF` hay `#ifdef PACK_PROF`. Mục tiêu: **0 khối `#if` trong file thuật toán** (hiện có 86).
- **R5. Thí nghiệm tách khỏi lõi.** Lõi chỉ chứa cấu hình đang dùng để báo cáo. RWT, polish, ft, ESACO nằm trong `experimental/`, gắn vào lõi qua một điểm móc rõ ràng (ví dụ `RouteStopPolicy`). Thí nghiệm nào đã kết luận "không dùng" thì **xóa**; git vẫn giữ lịch sử.
- **R6. Bản "định nghĩa" và bản "nhanh".** Với mỗi tối ưu không đổi lời giải, giữ một bản chậm, ngắn, dễ đọc (ví dụ quét O(n) cho `choose_best_next`, sweep chính xác cho pack) trong `reference/`. Bản nhanh nằm trong lõi. Một test so sánh hai bản. Người đọc chỉ cần hiểu bản chậm là biết thuật toán làm gì; bản nhanh chỉ cần tin vào test. Đây là cách làm chuẩn trong tính toán khoa học, và dự án đã làm gần đúng như vậy với `NEXT_VERIFY` và `PACK_RANK`, chỉ là đang để chung trong cùng một file bằng `#ifdef`.
- **R7. Mỗi thuật toán có một trang giả mã** trong `docs/`, dùng **đúng tên hàm** như trong code, để người đọc đối chiếu được từng dòng.

### 11.6 Làm từ từ mà không đổi kết quả

Dự án đã có sẵn công cụ quý nhất cho việc này: **kiểm md5 của `.sol` và quỹ đạo `best`**. Vì vậy có thể dọn code từng bước nhỏ, an toàn:

1. Chốt một bộ "kết quả vàng": eil51, pr107, pla7397, pla33810 bsc, 30 generation, seed cố định. Lưu md5.
2. Mỗi bước dọn dẹp (đổi tên, tách hàm, chuyển đo đạc ra ngoài, chuyển thí nghiệm sang `experimental/`) là một commit. Sau mỗi commit chạy lại bộ vàng: **md5 phải giống hệt**. Nếu khác thì bước đó đã vô tình đổi thuật toán.
3. Thứ tự đề xuất, từ rẻ đến đắt:
   - viết `MAP.md` (không đụng code);
   - đổi tên theo bảng ở 11.4;
   - rút gọn `main.cpp` thành mục lục;
   - tách profiler;
   - tách thí nghiệm;
   - tách header/source.

### 11.7 Cách biết là đã đạt

- **Bài kiểm tra người thật:** đưa `MAP.md` cho một người không biết code (thầy hướng dẫn, bạn khác ngành). Sau 10 phút, họ trả lời được: bài toán là gì, thuật toán lặp những bước nào, cái mới của em là gì, và muốn xem phần chọn đồ thì mở file nào.
- **Chỉ số đo được:**

| Chỉ số | Hiện tại | Mục tiêu |
|---|---:|---:|
| Số dòng `main.cpp` | 432 | ≤ 60 |
| Hàm dài nhất | khoảng 310 (`update_statistics`) | ≤ 80 |
| Khối `#if` trong file thuật toán | 86 | 0 (chỉ còn trong `profiler` và `reference/`) |
| Chú thích nhắc mã thí nghiệm hoặc lịch sử (§, E8, branch…) | 41 | 0 (chuyển sang `CHANGELOG.md`) |
| File có header 5 dòng (R2) | 0 / 17 | 17 / 17 |
