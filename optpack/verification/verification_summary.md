# Verification summary

## Bảng quyết định

| Optimization | Correctness | Behavioral Difference | Speedup (pack, dsj1000 fixed-work) | Recommendation |
|---|---|---|---|---|
| Log-score | PASS | YES (score values only; no decision change) | 1.503 → 0.587 ms = **2.56×** | KEEP |
| Sparse packing | PASS | NO | 1.503 → 1.293 ms = **1.16×** (noise-level) | KEEP |
| Active-edge cache | PASS (sau fix `head_gap` reset) | NO | 1.503 → 1.063 ms = **1.41×** | KEEP |
| CSR filtering | PASS (no decision change trên full tour) | NO | 1.503 → 1.197 ms = **1.26×** (noisy; full tour benchmark riêng trước đó cho thấy chậm hơn) | DISABLE by default (giữ cờ `--csr`) |
| Lower-bound pruning | **FAIL** — 8 false prune tái hiện được | YES | 0.357 → 0.350 ms = **1.02×** | **REMOVED** — code/cờ `--prune` đã xóa khỏi production (xem §"Re-test sau khi xóa") |

Combined C (log+sparse+edge, prune off): `1.503 → 0.357 ms = 4.21×` packing time trên dsj1000; pr107 `0.207 → 0.100 ms = 2.07×`.

## Evidence chính

1. **Decision-level**: 576 decision/tour-set; B/sparse/edge/CSR: 0 thay đổi; log-score: 0 thay đổi quyết định, 576 thay đổi giá trị score. RNG sequence identical trong mọi config. (`packing_decision_diff.csv`)
2. **Independent evaluator**: 138 packing rows, 0 mismatch profit/weight, hard constraints OK trên instance feasible.
3. **Pruning**: 8 false prune tại `maxTime=8`, tour 5, collinear cities; item 4 bị prune dù full evaluation chấp nhận (time 7.493 ≤ 8); final profit 1392 thay vì 1402 khi tắt prune. Reproduction:
   ```powershell
   pack_harness_C.exe --tours 6 --ptries 3 --seed 1910 --degenerate 1 --max-time 8 --prune 1 --logscore 0 --sparse 0 --edgecache 0 --csr 0 --out PRUNE_sweep
   pack_harness_C.exe --tours 6 --ptries 3 --seed 1910 --degenerate 1 --max-time 8 --prune 0 --logscore 0 --sparse 0 --edgecache 0 --csr 0 --out PRUNE_noprune
   ```
   Nguyên nhân: `lround(sqrt)` không thỏa tam giác; chèn station có thể **giảm** thời gian, nên lower bound không còn là cận dưới. Không có chứng minh toán học ⇒ không enable.
4. **Quality** (30 seed, fixed-work 30 gen pr107 / 15 gen dsj1000, `quality_comparison.csv`): A/B/C/D/ablation **giống hệt** mean/median/min/max — không suy giảm chất lượng.
5. **Fixed-time** (10 seed, 3s): C mean 13083 vs A 13039 (pr107), 141760 vs 140875 (dsj1000) — tăng do chạy được nhiều generation hơn, **không** phải thay đổi heuristic.
6. **Sanitizer**: ASan/UBSan **NOT TESTED** (thiếu libasan/libubsan trên MinGW). `-DPACK_DEBUG` assertions + `-ftrapv` PASS.
7. **Bug đã sửa nhờ verification**: `head_gap` stale giữa các attempt trong active-edge cache (đã fix + re-test 0 divergence).

## Deliverables

- `verification_plan.md`, `baseline_results.csv`, `optimized_results.csv`, `packing_decision_diff.csv`, `pruning_violations.csv`, `correctness_report.md`, `quality_comparison.csv`, `performance_comparison.csv`, `verification_summary.md`.
- Tooling: `pack_harness.cpp`, `harness_A.cpp`, `instrumented_baseline_packing.cpp`, `make_instrumented_baseline.py`, `analyze_traces.py`, `run_benchmarks.py`, `patch_baseline_maxgen.py`, `baseline_src/`, `baseline_src_maxgen/`.

## Re-test sau khi xóa prune (2026-11-22)

Theo yêu cầu, pruning đã bị **xóa hoàn toàn** khỏi `packing.cpp` (xóa `PackParameter::prune`, CLI `--prune`, 2 nhánh lower-bound, `dist_to_dest`, `inv_vmax_sq`, `slack`, hook oracle). Chạy lại:

| test | kết quả |
|---|---|
| Build `-Wall -Wextra` | sạch (không warning từ `packing.cpp`) |
| Fixed-tour 576 decision, legacy flags vs baseline A | **0 decision đổi**, RNG identical |
| Fixed-tour 576 decision, optimized C vs baseline A | 0 quyết định đổi, chỉ score log-space đổi |
| Degenerate `maxTime=8`, tour 5 attempt 0 | item 4 được **accept** (time 7.493 ≤ 8), profit **1402** (trước đó có prune: 1392) |
| Smoke 7 instance directory | tất cả `exit=0` |
| Legacy flags tái tạo baseline | bit-exact (pr107) |
| 30 seed fixed-work + 10 seed fixed-time, 7 config (bỏ D) | chất lượng giữ nguyên; dsj1000 pack B `1.107 ms` → C `0.300 ms` = **3.69×** |

CSV `baseline_results.csv`, `optimized_results.csv`, `performance_comparison.csv`, `quality_comparison.csv` và `packing_decision_diff.csv` đã được **tạo lại** sau khi xóa prune. `pruning_violations.csv` giữ nguyên làm bằng chứng lịch sử tại sao phải xóa.

## Giới hạn

- Không có instance `a280` trong repo; dùng pr107 + dsj1000 thay thế. pla85900 chỉ smoke (parser đọc 0 city), pla33810 **NOT TESTED** end-to-end do chi phí init rất lớn.
- Peak RSS **NOT MEASURED** (`Process.PeakWorkingSet64` trả 0 sau exit trên môi trường này). Ước tính tĩnh: log arrays ~6.4 MB, sparse index 1.6 MB, edge/stamp ~0.3 MB (MAX_ITEMS=400000, MAX_CITIES=35000).
- Empirical pruning tests không phải chứng minh; một false prune là đủ để FAIL.
