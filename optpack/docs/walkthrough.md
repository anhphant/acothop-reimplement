# Walkthrough — `experiments-esaco-opt/`

Ghi chép nguồn gốc, kết quả và trạng thái hiện tại của thư mục thí nghiệm ESACO tối ưu.
Cập nhật **2026-11-22**. (Bối cảnh toàn repo: xem `../../walkthrough.md`.)

> **Trạng thái git:** thư mục này chủ yếu **đã commit** tại `908f829` (2026-11-06, source +
> results ESACO vs origin). Working tree hiện modified ở 6 file source (tour construction +
> packing, mục 5 và 7), kèm `base.err`, `new.err`, `docs/`, `verification/` chưa track.
> Bản pre-optimization được giữ ở `../../experiments-esaco-opt-backup/`; baseline packing gốc
> được extract riêng ở `verification/baseline_src/` (từ HEAD `ea8bb14`, **không sửa**).

---

## 1. Mục đích

Ba việc, liên tiếp:

1. **So sánh ESACO vs ACO++ trên instance lớn nhất** `pla33810_10` (33.810 city + 338.080
   item) — trả lời câu "ESACO có thắng thật khi scale không?".
2. **Tối ưu tốc độ chính ESACO** sau khi profiling phát hiện tour construction chiếm ~81%
   thời gian search — trả lời câu "làm cho mỗi generation nhanh hơn mà không đổi chất lượng".
3. **Tối ưu + verify packing** (~18% search): giảm pow/sqrt/copy, đồng thời kiểm chứng bằng
   differential test ở mức quyết định packing, evaluator độc lập và pruning oracle (mục 7).

---

## 2. Cấu trúc

```
experiments-esaco-opt/
├── src/esaco/                     # 10 file C++: main, aco, ant, colony, ls, packing,
│                                  #   pheromone, problem, helper, daemon_actions
├── scripts/
│   ├── run_esaco_origin_all.py    # compile + 27 instance × 2 biến thể, 900s, NPROC=10
│   └── analyze.py                 # summary.csv → gap.csv + W/T/L, mean/median, theo class/cap
├── results/
│   ├── summary.csv                # 54 dòng (27 cặp)
│   └── gap.csv                    # 27 dòng, cột gap_pct
├── build/                         # esaco_orig.exe, esaco_base.exe, esaco_new.exe, esaco_prof.exe
├── docs/
│   ├── results.md                 # báo cáo thí nghiệm (1) — 2026-11-06
│   ├── touropt.md                 # phân tích + kế hoạch tối ưu tour (2) — 2026-11-15
│   └── packimple.md               # plan + trạng thái triển khai packing (3) — 2026-11-21
├── verification/                  # verify packing (4) — 2026-11-22
│   ├── verification_plan.md / verification_summary.md / correctness_report.md
│   ├── baseline_results.csv / optimized_results.csv / quality_comparison.csv
│   ├── performance_comparison.csv / packing_decision_diff.csv / pruning_violations.csv
│   ├── pack_harness.cpp           # fixed-tour differential + evaluator độc lập + oracle
│   ├── baseline_src/              # HEAD packing gốc (extract, không sửa)
│   └── run_benchmarks.py          # 30 seed fixed-work + 10 seed fixed-time
├── prof.log                       # profiling pla33810_10_bsc_01_01, 90s
├── base.err / new.err             # log A/B dsj1000_10_bsc_01_01, 15s (UTF-16)
```

---

## 3. Thí nghiệm (1): ESACO vs ACO++ trên `pla33810_10`

**Thiết lập** (`results.md`, `run_esaco_origin_all.py`): cùng một binary, cùng tham số; chỉ đổi
`--esaco 0` (origin = ACO++) / `--esaco 1` (ESACO = S1 kNN+pheromone injection, S2 sparse trail,
S3 tiered active list). 27 bộ test `pla33810_10_{bsc,unc,usw}_{01,05,10}_{01..03}`, seed 10,
time-limit 900s, 10 ants, α1=1/α2=2/α3=α4=0, ρ=0.5, LS on, nn=20/nnls=20. Tasks được xen kẽ
(esaco, origin) để giảm lệch tải. KNN init chạy ~5 phút **trước** đồng hồ time-limit → wall
~20 phút/task, 54 task/10 cores ~2h. 5/54 run bị SSH cắt ~1s; lấy lại best-so-far từ `.sol.log`
(đánh dấu `*`, danh sách hard-code trong `analyze.py:17-23`).

**Kết quả:**

| Chỉ số | Giá trị |
|---|---:|
| W/T/L | 13 / 1 / 13 |
| Mean gap | **+0.22%** |
| Median | 0.00% |
| Best / Worst | +6.29% / −6.70% |
| Generation trung bình | esaco 29.4 vs origin 28.0 |

| Nhóm | n | mean | W/T/L |
|---|---:|---:|---|
| bsc / unc / usw | 9 / 9 / 9 | +0.32% / −0.15% / +0.50% | 5-1-3 / 4-0-5 / 4-0-5 |
| cap 01 / 05 / 10 | 9 / 9 / 9 | +1.18% / −0.44% / −0.08% | 4-0-5 / 4-0-5 / 5-1-3 |

**Kết luận trung thực:** phân bố gap đối xứng quanh 0 → với 1 seed, **"ngang ngửa, nghiêng nhẹ
về ESACO"**. ESACO nhanh hơn chút mỗi generation (lợi thế tích lũy khi tăng budget) và xu hướng
có lợi hơn khi instance lớn — đúng thiết kế S2/S3. **Chưa có ý nghĩa thống kê**: cần thêm seed +
Wilcoxon/fixed-gen trước khi khẳng định +0.22% khác 0.

---

## 4. Profiling — bottle-neck là tour construction

Từ `touropt.md` + `prof.log` (`pla33810_10_bsc_01_01`, `--time-limit 90`, 10 kiến, 8 gen):

| Giai đoạn | Thời gian | % search |
|---|---:|---:|
| init (kNN + build_city_nn + UB sort) | 157.4s | trước đồng hồ |
| **tour construction** | **80.3s** | **~81%** |
| pack (knapsack) | 17.7s | ~18% |
| LS (2-opt) | 0.85s | ~1% |

`prof.log` ghi rõ generation 1→7 construction: 3.854 → 7.619 → 7.637 → 16.435 → 15.012 →
15.237 → 14.519s — **phình dần theo gen**, nghi do `unordered_map nn` materialize thêm cung.

Đường nóng: mỗi bước đi quét 20 NN, mỗi candidate gọi `transition_score` → `Pheromone::getTotal`
(`pheromone.cpp:181`) = `pow(read_dir(i,j), α1) × heuristic_ij(i,j)`. `read_dir` là hash `long long`;
`heuristic_ij` là 1 `sqrt` + `lround` + 1 `pow`. Tổng **6,8 triệu lần `getTotal`/gen**.
Với α1=1, α2=2 đang chạy, cả 2 `pow` thực chất là phép đồng nhất / `x*x` → **vô ích**.

LS rẻ vì `build_city_nn` chạy một lần duy nhất trong init (`init_from_nn_tour` gọi `ls_run` đầu),
các lần sau ~20ms/kiến/gen.

---

## 5. Tối ưu đã áp dụng (working tree, chưa commit)

Diff: **46 thêm / 5 xóa** trên 4 file.

1. **Bỏ `pow` trên đường nóng** — thêm `Pheromone::getTotal_nn(i,k)`
   (`pheromone.cpp:183-187`): đọc `nn_phe[i][k]`, chỉ gọi `pow` nếu `alpha1 != 1.0`, nhân với
   heuristic đã cache. α2=2 được gấp thành `base *= base` lúc precompute. `getTotal()` tổng quát
   vẫn giữ `pow` nhưng ra khỏi vòng nóng.
2. **Cache heuristic NN** — `double nn_heur[MAX_CITIES][MAX_KN]` (`pheromone.cpp:7`), điền một
   lần trong `compute_heuristic()` (`pheromone.cpp:80`) từ `heuristic_ij(i, knn[i][k])`. Loại hẳn
   `sqrt`/`lround`/`pow` khỏi mỗi bước đi.
3. **Mảng pheromone phẳng, bỏ hash khi đọc** — `float nn_phe[MAX_CITIES][MAX_KN]`
   (`pheromone.cpp:30`), khởi tạo :64, làm mới sau evaporation/clamp/reset (:115, :125, :164,
   :173), đồng bộ mỗi lần ghi qua `sync_nn_slot()` (:256-261) — tìm tuyến tính 20 slot — được gọi
   từ `deposit_impl()` (:275-276), evaporation chiều ngược (:97) và active-list eviction
   (:228-229). `unordered_map nn` vẫn giữ cho cung hiếm ngoài kNN.
4. **Chuyển hot path** — `ant.cpp:119`: `transition_score(current, componentList[help_city])` →
   `Pheromone.getTotal_nn(current.id, i)`.
5. **Đo lường** — timer `[prof]` trong `main.cpp:196` (construction) và `optional.cpp:110`
   (pack/ls); thay dòng `cout` đã comment cũ.

**Chưa làm** (theo `touropt.md`): bỏ repack thừa (mỗi kiến pack 2 lần/gen; bỏ khi LS không đổi
tour), gộp 2 khối sort kNN trùng lặp (`aco.cpp:149-158` + `ls.cpp:111-131`) để cắt ~½ init 157s,
fallback `choose_best_next` quét full city khi NN cạn.

---

## 6. Đo A/B: base vs new

Lệnh (trích từ đầu `base.err` / `new.err`): `esaco_base.exe` (dựng từ backup pre-opt) và
`esaco_new.exe` (working tree hiện tại), cùng instance `dsj1000-thop/dsj1000_10_bsc_01_01.thop`,
`--ants 10 --time-limit 15 --local-search 1 --alpha1 1 --alpha2 2 --rho 0.5 --seed 10
--nnants 20 --nnls 20`. Log là UTF-16 nên đọc bằng PowerShell sẽ kèm vài dòng NativeCommandError
vô hại.

| Metric (trung bình/giá trị cuối) | base | new | Δ |
|---|---:|---:|---|
| construction | **5.56 ms** (3.4–21.9) | **2.45 ms** (1.1–5.0) | **~2.3× nhanh hơn, −56%**; hết phình theo gen |
| pack | 78.34 ms | 78.57 ms | không đổi |
| LS | 2.20 ms | 2.15 ms | không đổi |
| generation / 15s | 173 | 180 | **+4%** |
| final `best_so_far` | 1.261.139 | 1.261.139 | **giữ nguyên chất lượng** |

**Kết luận:** đòn bẩy đúng chỗ (81% thời gian), tăng ~4% số generation trong cùng budget mà
không đổi profit. Cần đo lại trên `pla33810` (nơi construction phình tới 14–16s/gen) để thấy mức
lợi thực tế, và đo serial/fixed-gen để loại nhiễu.

---

## 7. Tối ưu packing + verification (mới)

`packimple.md` §8 ghi chi tiết triển khai. Tóm tắt:

**Cờ CLI** (mặc định: `logscore=1`, `sparse=1`, `edgecache=1`, `csr=0`; prune đã xóa;
RNG/seed global giữ nguyên):

| cờ | ý nghĩa |
|---|---|
| `--logscore`, `--sparse`, `--edgecache`, `--csr` | bật/tắt từng tối ưu để ablation |
| ~~`--prune`~~ | **đã xóa** sau verification (8 false prune, xem dòng dưới) |
| `--max-generations N` | testing-only: dừng sau N gen (mặc định 0 = dùng time-limit) |

**Evidence (xem `verification/`):**

| hạng mục | kết quả |
|---|---|
| Decision-level diff (6 fixed tour × 3 attempt × 32 item = 576 decision) | B/sparse/edge/CSR/log-score: **0 decision đổi**; RNG sequence identical |
| Independent evaluator | 138/138 packing khớp profit & weight; hard constraints OK |
| Pack time dsj1000 (fixed-work) | legacy 1.503 ms → optimized **0.357 ms (4.2×)**; pr107 0.207 → 0.100 ms |
| Quality 30 seed (fixed-work) | A/B/C/D/ablation **giống hệt** mean/median/min/max |
| Bug phát hiện nhờ differential | `head_gap` stale giữa attempt trong edge-cache (24/576 decision sai) — **đã sửa**, re-test 0 sai |
| Pruning | **FAIL**: 8 false prune (`--degenerate 1 --max-time 8`, item 4/tour 5), profit 1392 thay vì 1402 → **đã xóa hoàn toàn code/cờ `--prune`**; re-test: 0 decision đổi, profit 1402, smoke 7 instance OK, pack dsj1000 1.107 → 0.300 ms (3.69×) |
| ASan/UBSan | **NOT TESTED** (MinGW thiếu `libasan`/`libubsan`); `-DPACK_DEBUG` + `-ftrapv` PASS |

---

## 8. Việc tiếp theo

1. **Commit** 6 file source + `docs/` + `verification/` (quyết định giữ/xóa `base.err`, `new.err`, backup).
2. Làm 2 hướng còn lại của `touropt.md`: bỏ repack, gộp kNN init (cắt ~½ của 157s).
3. Chạy lại A/B trên `pla33810_10_bsc_01_01` 90s, so sánh `prof.log` cũ với bản mới.
4. Chạy thêm seed cho phép đo (1) để kiểm định mean +0.22%.
5. **Không đưa prune trở lại** khi chưa có lower bound đúng cho `lround(sqrt)`; nếu cần, dùng
   suffix-distance thực của active tour rồi chứng minh lại. Code/cờ cũ đã xóa.
6. Chuyển `PackWorkspace` (vector trên heap) + RNG riêng theo thread nếu song song hóa; chạy
   ASan/UBSan trên máy/toolchain có libasan/libubsan.
7. Phối hợp `../../esaco-2lvltree/` — cấu trúc cây 2 tầng đã đúng nhưng LS hiện vẫn chạy trên
   `tour[] + pos[]`, chưa dùng `TwoLevelTree`.

---

## 9. Cách chạy lại

```powershell
# Thí nghiệm (1) — 27 cặp, 900s/run
$env:NPROC=10; $env:MAX_TIME=900; $env:SEED=10
python scripts/run_esaco_origin_all.py
python scripts/analyze.py                    # → results/gap.csv + in W/T/L, mean, median

# Thí nghiệm (2) — A/B nhanh 15s
.\build\esaco_base.exe <instance> --ants 10 --time-limit 15 --local-search 1 `
  --alpha1 1 --alpha2 2 --rho 0.5 --seed 10 --nnants 20 --nnls 20 2> base.err
.\build\esaco_new.exe  <instance> --ants 10 --time-limit 15 --local-search 1 `
  --alpha1 1 --alpha2 2 --rho 0.5 --seed 10 --nnants 20 --nnls 20 2> new.err

# Packing: differential + evaluator + pruning oracle
python verification/make_instrumented_baseline.py
g++ -std=c++17 -O1 -DPACK_TRACE verification/harness_A.cpp -o build/pack_harness_A.exe
g++ -std=c++17 -O1 -DPACK_TRACE verification/pack_harness.cpp -o build/pack_harness_C.exe
& .\build\pack_harness_A.exe --tours 6 --ptries 3 --seed 1910 --out verification/A_trace
& .\build\pack_harness_C.exe --tours 6 --ptries 3 --seed 1910 --logscore 0 --sparse 0 --edgecache 0 --csr 0 --out verification/B_trace2
python verification/analyze_traces.py

# Degenerate case: bản cũ (có prune) từng sai; bản hiện tại chấp nhận đúng item
& .\build\pack_harness_C.exe --tours 6 --ptries 3 --seed 1910 --degenerate 1 --max-time 8 `
  --logscore 0 --sparse 0 --edgecache 0 --csr 0 --out verification/DEG_noprune2

# End-to-end 30 seed fixed-work + 10 seed fixed-time
python verification/run_benchmarks.py

# pla85900_10_{bsc,unc,usw}_10_03: fixed ESACO vs origin, song song trên SSH (6 task)
.\deploy_pla85900_fixed_vs_origin.ps1
.\deploy_pla85900_fixed_vs_origin.ps1 -Status
.\deploy_pla85900_fixed_vs_origin.ps1 -Fetch
```

Biến môi trường runner: `INSTANCES_DIR`, `OUT_DIR`, `ESACO_BIN`, `NPROC`, `MAX_TIME`, `SEED`.
Khi benchmark, tắt các `[dbg]` trong `colony.cpp`/`ls.cpp` — I/O stderr làm nhiễu số đo.
