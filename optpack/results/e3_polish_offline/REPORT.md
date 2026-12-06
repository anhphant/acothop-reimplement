# E3: polish route station, offline (04/12/2026)

Thiết kế: `docs/E3.md`. Kế hoạch: `docs/experiment_plan.md` mục E3.

## Kết luận

**GO, vượt ngưỡng cao nhất của tiêu chí** (trung vị ≥ 1 % và ≥ 70 % số file tăng).

| | Kết quả |
|---|---|
| Gain trên 7 lời giải **best-known** | trung vị **+1.02 %**, tăng 7/7 |
| Gain trên 21 lời giải **thường** (kết quả cuối của run 900 s, config B, seed 1–3) | trung vị **+1.06 %**, tăng 21/21 |
| Bỏ nhóm capacity chặt (24 file) | trung vị **+1.07 %**, min +0.83 %, max +1.37 % |
| Nhóm capacity chặt (`p33cap`) | +0.004 %, đúng như dự đoán trong E3.md §5 |
| Tính đúng | 56/56 `.sol` đầu ra `feasible=1` theo `thop_check.py`. Profit khớp. \|T_tool − T_checker\| lớn nhất = 0.000000 |
| Chi phí | 2–40 s mỗi file. Trung vị 17 s, pla85900 khoảng 28–40 s |
| So với việc cho ACO chạy thêm | Trong **100 s cuối** của run 900 s, ACO tăng trung vị **0.000 %** ở cả 7 nhóm. Trong 450 s cuối, chỉ tăng 0.00–0.16 % |

**Ý nghĩa:** route station mà ACO tạo ra tốn dư khoảng **1.2–1.9 % thời gian** so với một thứ tự có tính đến tải.
- Nếu giữ nguyên tập item, chỉ Or-opt và 2-opt có tính tải đã giảm được 1.24–1.87 % thời gian.
- Nếu dùng lại phần thời gian đó để lấy thêm hàng, profit tăng khoảng 1 %.
- Mức tăng này lớn hơn nhiều so với những gì ACO đạt được khi chạy thêm cùng lượng thời gian, vì ở giai đoạn đó ACO gần như đã đứng yên.

---

**Kiểm tra tính đúng trên diện rộng:** `diverse/REPORT.md`.
- 83 instance gồm 8 họ TSP (51 đến 33 810 thành phố) × bsc/unc/usw × capacity 01/05/10/inf.
- 0 vi phạm bất biến trên 190 lượt chạy.
- 25 447 lần tự kiểm `-DSLS_VERIFY`, không lần nào sai.
- 24/24 instance nhỏ qua phép kiểm tối ưu cục bộ bằng vét cạn.

## Thiết lập

- **Tool:** `src/opt-ver-2/tools/polish_main.cpp` + `src/opt-ver-2/ls/station_ls.cpp`. Build: `g++ -std=c++17 -O2 -Wl,--stack,1073741824 -o build/polish.exe src/opt-ver-2/tools/polish_main.cpp`.
  - Tool này không đổi binary solver.
- **Thuật toán:** tối đa 3 vòng, mỗi vòng gồm:
  - **(A) route-LS:** Or-opt-1/2/3 (cả hai chiều) và 2-opt.
    - Ứng viên lấy từ 16-NN của thành phố. Cửa sổ vị trí ≤ 1000.
    - Đánh giá **chính xác** O(cửa sổ) có tính tải. First-improvement + don't-look bits.
  - **(B) refill (i):** thêm item chưa lấy tại các station, greedy theo `p / (w·G[k])`. Thêm theo lô, dùng G cũ, rồi rebuild chính xác. Nếu infeasible thì rollback bằng tìm kiếm nhị phân.
  - **(B) refill (ii):** chèn thành phố mới vào gap rẻ nhất, mang theo các item có `p ≥ λ·w·G`.
    - λ ban đầu là phân vị 5 % của `p/(w·G)` trên các item đã lấy.
    - Nếu còn slack mà hết ứng viên thì giảm λ một nửa, tối đa 8 lần.
  - Biên an toàn: T ≤ maxTime − 0.001.
- **Đầu vào** (`inputs/`):
  - `best/`: 7 lời giải best-known từ `results/rwt_generic/best_sol/`.
  - `typical/`: 21 lời giải cuối của các run round 3 với config B (mặc định hiện tại), seed 1–3, mỗi nhóm 3 file. Lấy từ server `optv2-verify/out3`.
- **Config:**
  - `full`: đầy đủ (A)+(B).
  - `noLS`: chỉ (B). Dùng làm ablation, để xem gain đến từ route-LS hay chỉ từ phần slack sẵn có.
- **Chạy:** `python results/e3_polish_offline/run_polish.py 4` (local, 4 tiến trình song song). Phân tích: `python results/e3_polish_offline/analyze.py`.
- **Đầu ra:**
  - `gain.csv`: 56 dòng;
  - `out/*.log`: log từng lượt chạy;
  - `best_sol/`: các lời giải best-known sau khi polish.

## Kết quả theo nhóm

Gain % theo trung vị, kèm [min, max] cho 3 file typical.

| Nhóm | best: full | best: noLS | typical: full | typical: noLS | Phần gain do route-LS (typical) |
|---|---:|---:|---:|---:|---:|
| p33 bsc_10_03 | +1.251 | +0.122 | +1.094 [+0.86, +1.20] | +0.004 | +1.09 |
| p33 unc_10_03 | +0.933 | +0.000 | +0.945 [+0.92, +0.98] | +0.000 | +0.95 |
| p33 usw_10_03 | +1.010 | +0.008 | +0.898 [+0.83, +1.08] | +0.000 | +0.90 |
| p33 bsc_01_03 (cap) | +0.004 | +0.004 | +0.004 [+0.00, +0.00] | +0.003 | +0.00 |
| p85 bsc_10_03 | +1.051 | +0.050 | +1.071 [+1.06, +1.19] | +0.050 | +1.02 |
| p85 unc_10_03 | +1.105 | +0.000 | +1.111 [+1.01, +1.30] | +0.000 | +1.11 |
| p85 usw_10_03 | +1.020 | +0.000 | +1.243 [+1.11, +1.37] | +0.000 | +1.24 |

### Chi tiết từng file (config full)

| Loại | File | P0 | P1 | gain % | Route-LS vòng 1 giảm T | T / maxTime sau polish | Station a0 → a1 | ΔP từ (i) | ΔP từ (ii) | Thời gian (s) |
|---|---|---:|---:|---:|---:|---:|---|---:|---:|---:|
| best | p33b_s8_C | 286,193,625 | 289,772,839 | **+1.251** | 1.75 % | 99.999 % | 25076 → 25371 | 40,254 | 3,538,960 | 17 |
| best | p33unc_s5_base | 108,922,259 | 109,938,859 | **+0.933** | 1.44 % | 100.000 % | 22820 → 22820 | 1,016,600 | 0 | 14 |
| best | p33usw_s5_A | 100,674,588 | 101,691,058 | **+1.010** | 1.45 % | 100.000 % | 20850 → 20852 | 1,008,159 | 8,311 | 9 |
| best | p33cap_s10_C | 37,095,996 | 37,097,359 | **+0.004** | 1.87 % | 97.353 % | 6039 → 6047 | 0 | 1,363 | 2 |
| best | p85b_s9_A | 696,421,304 | 703,743,008 | **+1.051** | 1.36 % | 99.994 % | 61166 → 61755 | 35,072 | 7,286,632 | 37 |
| best | p85unc_s7_B | 277,234,938 | 280,299,089 | **+1.105** | 1.58 % | 100.000 % | 58612 → 58614 | 3,055,561 | 8,590 | 36 |
| best | p85usw_s8_AB | 250,308,278 | 252,862,150 | **+1.020** | 1.42 % | 100.000 % | 51910 → 51910 | 2,553,872 | 0 | 28 |
| typical | p33b_s1_B | 284,476,725 | 287,588,093 | **+1.094** | 1.65 % | 99.993 % | 24918 → 25162 | 112,140 | 2,999,228 | 19 |
| typical | p33b_s2_B | 285,446,977 | 288,880,269 | **+1.203** | 1.75 % | 99.996 % | 25068 → 25317 | 471,536 | 2,961,756 | 14 |
| typical | p33b_s3_B | 284,266,522 | 286,722,903 | **+0.864** | 1.24 % | 100.000 % | 25009 → 25198 | 12,257 | 2,444,124 | 17 |
| typical | p33unc_s1_B | 108,434,405 | 109,430,182 | **+0.918** | 1.53 % | 100.000 % | 22735 → 22735 | 995,777 | 0 | 14 |
| typical | p33unc_s2_B | 108,613,439 | 109,639,613 | **+0.945** | 1.50 % | 100.000 % | 22820 → 22820 | 1,026,174 | 0 | 14 |
| typical | p33unc_s3_B | 108,561,431 | 109,623,729 | **+0.979** | 1.27 % | 100.000 % | 23062 → 23063 | 1,058,688 | 3,610 | 13 |
| typical | p33usw_s1_B | 99,764,003 | 100,660,352 | **+0.898** | 1.43 % | 100.000 % | 20560 → 20560 | 896,349 | 0 | 12 |
| typical | p33usw_s2_B | 99,507,165 | 100,579,861 | **+1.078** | 1.54 % | 100.000 % | 20528 → 20528 | 1,072,696 | 0 | 14 |
| typical | p33usw_s3_B | 100,502,505 | 101,340,125 | **+0.833** | 1.30 % | 100.000 % | 20743 → 20744 | 834,067 | 3,553 | 13 |
| typical | p33cap_s1_B | 36,972,938 | 36,974,559 | **+0.004** | 1.80 % | 97.231 % | 5736 → 5742 | 0 | 1,621 | 3 |
| typical | p33cap_s2_B | 36,816,848 | 36,818,159 | **+0.004** | 1.17 % | 97.164 % | 5835 → 5839 | 0 | 1,311 | 3 |
| typical | p33cap_s3_B | 36,940,695 | 36,941,859 | **+0.003** | 1.62 % | 97.882 % | 5837 → 5842 | 0 | 1,164 | 2 |
| typical | p85b_s1_B | 693,596,949 | 700,962,949 | **+1.062** | 1.54 % | 100.000 % | 60923 → 61504 | 5,756 | 7,360,244 | 35 |
| typical | p85b_s2_B | 693,647,140 | 701,909,538 | **+1.191** | 1.59 % | 100.000 % | 60881 → 61537 | 0 | 8,262,398 | 40 |
| typical | p85b_s3_B | 693,652,855 | 701,081,043 | **+1.071** | 1.49 % | 99.996 % | 60797 → 61389 | 81,556 | 7,346,632 | 37 |
| typical | p85unc_s1_B | 276,492,739 | 279,274,745 | **+1.006** | 1.41 % | 100.000 % | 58264 → 58264 | 2,782,006 | 0 | 34 |
| typical | p85unc_s2_B | 276,581,228 | 279,653,876 | **+1.111** | 1.37 % | 100.000 % | 58539 → 58539 | 3,072,648 | 0 | 36 |
| typical | p85unc_s3_B | 275,197,723 | 278,762,015 | **+1.295** | 1.44 % | 100.000 % | 59533 → 59533 | 3,564,292 | 0 | 36 |
| typical | p85usw_s1_B | 249,037,068 | 252,446,880 | **+1.369** | 1.64 % | 100.000 % | 52338 → 52338 | 3,409,812 | 0 | 30 |
| typical | p85usw_s2_B | 249,208,208 | 251,969,142 | **+1.108** | 1.47 % | 100.000 % | 51951 → 51951 | 2,760,934 | 0 | 30 |
| typical | p85usw_s3_B | 249,186,511 | 252,283,568 | **+1.243** | 1.52 % | 100.000 % | 52204 → 52206 | 3,086,615 | 10,442 | 28 |

## Đối chiếu với dự đoán trong E3.md §5

| Dự đoán (viết trước khi chạy) | Thực tế |
|---|---|
| bsc: gain chủ yếu đến từ (ii), mức thấp đến trung bình | Đúng nguồn: ΔP gần như hoàn toàn từ (ii), khoảng 200–600 thành phố mới mỗi file. **Nhưng mức gain cao hơn dự đoán** (+0.9 đến +1.3 %) |
| unc/usw: (A) + (i) cho gain rõ nhất | Đúng: ΔP gần như toàn bộ từ (i), số station không đổi. Gain +0.8 đến +1.4 % |
| capacity chặt: khoảng 0 % | Đúng: +0.004 %. Route-LS vẫn giảm T 1.2–1.9 %, nhưng túi đã đầy nên không dùng được thời gian dư |

## Ghi chú và giới hạn

1. **Gain đến từ route-LS, không đến từ slack sẵn có.** Khi bỏ route-LS (`noLS`), gain trung vị chỉ là +0.000 % (best +0.004 %). Nói cách khác, chính phần thời gian mà route-LS giải phóng mới tạo ra profit.
   - Ngoại lệ nhỏ: p33b và p85b có sẵn 0.04–0.15 % slack, nên `noLS` cho được +0.05 đến +0.12 %.
2. **Đây là gain offline, trên lời giải cuối.** Khi gắn vào vòng ACO (C1.6, thí nghiệm E8), gain có thể khác:
   - có thể nhỏ hơn, vì pheromone sẽ "học" theo route đã polish, hoặc vì phải trả thời gian polish trong mỗi generation;
   - hoặc lớn hơn, vì ACO có thể khai thác các lời giải đã polish.
   - Vì polish mất 17–40 s, trong khi một generation trên pla85900 chỉ khoảng 1.4 s, phương án hợp lý là **polish global best mỗi K generation, cộng thêm một lần cuối run**.
   - Riêng việc chỉ polish một lần lúc kết thúc run đã đảm bảo được khoảng +1 %, với chi phí khoảng 40 s trên 900 s.
3. **Kiểm tra đúng đắn:**
   - Mọi lời giải đầu ra đều được `thop_check.py` (độc lập với tool) xác nhận feasible, với profit và thời gian khớp.
   - Round-trip (`--rounds 0`) trả lại đúng route và item của đầu vào.
   - **Đã làm** phép so với vét cạn trên eil51/pr107 (E3.md §7) trong `diverse/`: 24/24 PASS, sau route-LS không còn bước Or-opt-1/2/3 hay 2-opt nào giảm được T. Cũng trong `diverse/`: 83 instance, 190 lượt chạy, 0 vi phạm bất biến, 25 447 lần tự kiểm `SLS_VERIFY` đều khớp.
4. **Bug gặp khi viết tool:** id item trong file `.thop` **không liên tục**. Ví dụ pla33810_usw_10_03 có 338 080 item nhưng id chạy tới 338 089. Vì vậy tool tra item theo trường `id`, không theo `id − 1`. Solver đúng, vì nó ghi `items[j].id + 1`.
5. **Còn dư địa:**
   - Trên bsc, sau polish vẫn còn khoảng 0.001–0.006 % thời gian chưa dùng.
   - Refill (iii) (đổi item, bỏ station kém) chưa làm. Đây là cách duy nhất để có gain trên instance capacity chặt.

## Lời giải best-known mới

Tất cả đều `feasible=1`. File nằm trong `best_sol/`.

| Instance | Best cũ | Best mới (sau polish) | Δ |
|---|---:|---:|---:|
| pla33810_10_bsc_10_03 | 286 193 625 | **289 772 839** | +1.25 % |
| pla33810_10_unc_10_03 | 108 922 259 | **109 938 859** | +0.93 % |
| pla33810_10_usw_10_03 | 100 674 588 | **101 691 058** | +1.01 % |
| pla33810_10_bsc_01_03 | 37 095 996 | **37 097 359** | +0.004 % |
| pla85900_10_bsc_10_03 | 696 421 304 | **703 743 008** | +1.05 % |
| pla85900_10_unc_10_03 | 277 234 938 | **280 299 089** | +1.11 % |
| pla85900_10_usw_10_03 | 250 308 278 | **252 862 150** | +1.02 % |

## Việc tiếp theo

1. **E8 / C1.6:** gắn polish vào ACO với cờ `--polish`, mặc định tắt để E0 vẫn đạt. Thử hai biến thể:
   - (a) chỉ polish best ở cuối run;
   - (b) polish global best mỗi K generation và deposit pheromone theo route đã polish.
   - Chạy 900 s, 10 seed, trên các nhóm của E1/round 3.
2. **Tăng tốc polish:** lọc hai pha bằng prefix `S2` (E3.md §6). Hiện có khoảng 20 triệu lần đánh giá chính xác cho mỗi file p33.
3. **Polish các lời giải tốt nhất của E1** (pla85900 `_01`/`_02`) khi E1 xong, để cập nhật bảng best-known.
