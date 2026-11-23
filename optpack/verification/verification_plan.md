# Verification plan — ESACO-ThOP packing optimizations

Mục tiêu: xác định bằng evidence có thể lặp lại liệu các tối ưu packing có làm thay đổi **hành vi**, **tính đúng đắn**, **chất lượng** hay **hiệu năng** so với baseline hay không. Không suy luận tương đương chỉ từ final objective.

## 1. Build metadata

| mục | giá trị |
|---|---|
| Baseline commit | `ea8bb146ff99ef7d9ade1bd07f705f3b23a64853` (HEAD) |
| Baseline source | `verification/baseline_src/` (extract từ `git show HEAD:...`, file gốc không bị sửa) |
| Optimized source | working tree chưa commit; `packing.cpp` SHA256 prefix `8BAF0541B170BB2D`, `main.cpp` `C143E06F00034B71`, `thopproblem.cpp` `C637CF6429FDF60A`, `optional.cpp` `01C6138CFD5036C1` |
| Compiler | `g++ (GCC) 15.2.0`, target `x86_64-w64-mingw32` (Windows, `long` = 32-bit) |
| Build flags | benchmark: `-std=c++17 -O2`; harness: `-std=c++17 -O1 -DPACK_TRACE`; debug: thêm `-DPACK_DEBUG -D_GLIBCXX_ASSERTIONS`; overflow: thêm `-ftrapv` |
| Instance pr107 | `pr107_01_bsc_01_01.thop`: DIMENSION=107, ITEMS=105, CAP=8627, MAXTIME=25238 |
| Instance dsj1000 | `dsj1000_01_bsc_01_01.thop`: DIMENSION=1000, ITEMS=998, CAP=87826, MAXTIME=211247166 |
| Synthetic fixed-tour | 16 city / 32 item, 2 item/city, seed gốc 1910, 6 tour (rotation), 3 attempt — tạo trong `pack_harness.cpp` |
| Ants / ptries / LS | 2 ants, 3 packing attempts, local search = 0 (để isolate packing) |
| Seeds | fixed-work: 1..30 (mỗi instance); fixed-time: 1..10 |

## 2. Bốn cấu hình

| ký hiệu | executable | cờ |
|---|---|---|
| A — Original baseline | `build/esaco_A_baseline.exe` (từ `baseline_src`, không sửa) | — |
| A′ — Baseline + max-gen | `build/esaco_A_maxgen.exe` (copy testing-only, **chỉ** thêm `--max-generations`, file gốc giữ nguyên) | `--max-generations N` |
| B — Legacy mode | `build/esaco_C.exe` | `--prune 1 --logscore 0 --sparse 0 --edgecache 0 --csr 0` |
| C — Optimized | `build/esaco_C.exe` | mặc định (`prune=0`, `logscore=1`, `sparse=1`, `edgecache=1`, `csr=0`) |
| ~~D — Optimized + prune~~ | — | **Bãi bỏ**: pruning FAIL + đã xóa code/cờ. Kết quả D trong CSV cũ chỉ có giá trị lịch sử |

Ablation: `ABL_log`, `ABL_sparse`, `ABL_edge`, `ABL_csr` — bật đúng 1 tối ưu, các cờ còn lại về 0.

## 3. Instrumentation

`PACK_TRACE_*` macro trong `packing.cpp` được thêm dưới `#ifdef PACK_TRACE`; khi không định nghĩa macro tất cả là no-op. Kiểm chứng:
`esaco_opt.exe` (trước hook) và `esaco_opt_tracebuild.exe` (sau hook, không `-DPACK_TRACE`) cho **cùng hash file solution** trên pr107.

`verification/instrumented_baseline_packing.cpp` được sinh tự động từ baseline bằng `make_instrumented_baseline.py` — chỉ chèn log, không đổi thuật toán.

Trace thu thập: θ/δ/γ mỗi attempt; item, score, rank; accepted/reason; total weight/profit/time; active-station sequence; final pack.

## 4. Lệnh tái hiện

```powershell
$v='.../experiments-esaco-opt/verification'; $b='.../build'
# harness
g++ -std=c++17 -O1 -DPACK_TRACE "$v/pack_harness.cpp" -o "$b/pack_harness_C.exe"
g++ -std=c++17 -O1 -DPACK_TRACE "$v/harness_A.cpp" -o "$b/pack_harness_A.exe"
& $b/pack_harness_A.exe --tours 6 --ptries 3 --seed 1910 --out "$v/A_trace"
& $b/pack_harness_C.exe --tours 6 --ptries 3 --seed 1910 --prune 1 --logscore 0 --sparse 0 --edgecache 0 --csr 0 --out "$v/B_trace"
python "$v/analyze_traces.py"

# pruning false-positive reproduction (degenerate collinear cities)
& $b/pack_harness_C.exe --tours 6 --ptries 3 --seed 1910 --degenerate 1 --max-time 8 --prune 1 --logscore 0 --sparse 0 --edgecache 0 --csr 0 --out "$v/PRUNE_sweep"

# end-to-end
python "$v/run_benchmarks.py"
```

## 5. Tiêu chí chấp nhận

Xem §10 của yêu cầu. Bổ sung: false prune **bất kỳ** ⇒ pruning FAIL; không dùng thành công empirical để thay chứng minh toán học.
