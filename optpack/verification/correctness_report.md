# Correctness report

## 1. Fixed-tour differential (6 tour × 3 attempt × 32 item = 576 decision/tour-set)

| cấu hình | decision thay đổi | score thay đổi | RNG sequence |
|---|---:|---:|---|
| B (legacy flags) vs A | **0 / 576** | 0 | identical |
| sparse only vs A | **0 / 576** | 0 | identical |
| CSR only vs A | **0 / 576** | 0 | identical |
| active-edge only vs A | **0 / 576** | 0 | identical |
| log-score only vs A | **0 / 576** | 576 (log-space) | identical |
| all optimized (C) vs A | **0 / 576** | 576 (log-space) | identical |
| C + prune (D) vs A | **0 / 576** | 576 (log-space) | identical |

Chi tiết từng dòng: `packing_decision_diff.csv`. Kết luận: sparse, CSR, active-edge, log-score **không đổi quyết định nhặt item** trên tập fixed-tour này; log-score chỉ đổi giá trị score (dạng log), không đổi thứ tự item.

### Bug correctness đã phát hiện và sửa trong quá trình verification

Ban đầu active-edge cache cho `time = 0` ở attempt 2+ (24/576 decision) vì `head_gap` bị mutate bởi attempt trước và **không được reset**. Baseline tính lại `distance(0, dest_node)` mỗi attempt nên không lỗi. Đã sửa: lưu `dest_head_gap` một lần/gọi pack và gán lại `head_gap = dest_head_gap` ở đầu **mỗi attempt**. Sau sửa: 0 decision khác. Đây là bằng chứng trực tiếp cho thấy differential test ở mức decision là cần thiết dù final objective bằng nhau.

## 2. Independent evaluator

 evaluator độc lập (`pack_harness.cpp::evaluate`) tính lại profit, weight, thời gian bằng `distance()` trực tiếp, không dùng cache/prefix/prune:

- `evaluator_mismatches = 0` trên **138** packing summary rows (profit và weight khớp `Packing`).
- `capOK = 1` và `timeOK = 1` cho mọi cấu hình trên instance正常. Ngoại lệ: instance degenerate với `maxTime=8` có empty packing đã không feasible (`d(0,dest)/vmax = 14 > 8`) — violations ở đây là do instance, không phải do packing trả lời sai.
- Dung sai thời gian: `1e-6` (tuyệt đối).

Chi tiết: `*_trace.summary.csv`, `ZERO_run.summary.csv`, `PRUNE_*.summary.csv`.

## 3. Zero-value / NaN

Instance synthetic với 1 item `profit=0`, 1 item `weight=0`, 1 item cả hai = 0:

| | baseline A | optimized C |
|---|---:|---:|
| score NaN | 18 | **0** |
| score ±inf | có | 36 (deterministic) |

`packInit()` tắt log-score khi có `profit<=0 || weight<=0`, dùng fallback `pow()`; item `p=0∧w=0` gán `+INF` để sort có strict weak ordering. First divergence giữa A và C là ở item `p=0∧w=0` (intended correctness fix) — không phải regression. Command: `pack_harness_{A,C}.exe --zero 1 ...`.

## 4. Integer overflow / city mapping

- Build `-ftrapv` (`pack_harness_TRAPV.exe`) chạy 6 tour × 3 attempt × cấu hình C: `exit=0`, không signed-overflow trap.
- `packInit()` validate id âm/trùng trong `nodes[]`; item trỏ city không tồn tại bị **bỏ qua** thay vì index ngoài miền. Đã test 7 thư mục instance: tất cả `exit=0`, kể cả `pla85900` bị parser đọc `cities=0` (baseline cũng chạy được; bản trước của plan từng throw — đã sửa).
- `distance()` uses `lround(sqrt)`; phép nhân `w × dist` đã ép `double` trước nhân.

## 5. Sanitizers

| tool | kết quả |
|---|---|
| ASan (`-fsanitize=address`) | **NOT TESTED** — MinGW g++ 15.2.0 thiếu `libasan`: `ld.exe: cannot find -lasan` |
| UBSan (`-fsanitize=undefined`) | **NOT TESTED** — thiếu `libubsan`: `ld.exe: cannot find -lubsan` |
| `-DPACK_DEBUG` assert active_gap | PASS — 12 tour × 5 attempt × 3 config, exit 0, 0 assertion |
| `-D_GLIBCXX_ASSERTIONS` | PASS (cùng build trên) |
| `-ftrapv` | PASS (xem §4) |

## 6. Pruning oracle

Xem `pruning_violations.csv` và `verification_summary.md`. Có **8 false prune tái hiện được** ⇒ pruning FAIL correctness test. **Code và cờ `--prune` đã bị xóa hoàn toàn**; re-test: 0 decision đổi trên fixed tour thường, và item bị prune nhầm trước đây nay được chấp nhận (profit 1402 thay vì 1392).

## 7. Kết luận correctness

- Các tối ưu **log-score / sparse / active-edge / CSR** giữ nguyên quyết định packing và qua independent evaluator ⇒ PASS.
- Zero/NaN handling là intended fix ⇒ PASS (có behavioral difference ở instance thoái hóa).
- Overflow fix ⇒ PASS trong phạm vi `-ftrapv`.
- Pruning ⇒ **FAIL** (false prune). Không bật mặc định.
- ASan/UBSan ⇒ NOT TESTED (công cụ không có sẵn), không được tính là PASS.
