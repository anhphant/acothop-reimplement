# Cái gì đang tốt nhất (cập nhật 2026-12-09)

## 00. Bản chính hiện tại: `src/opt-ver-2` + RWT-B, bật mặc định (từ 2026-12-02)

`src/opt-ver-2` với RWT-B (`--rwt-adapt 0.05`) **bật mặc định**. Chạy `--rwt-adapt 0` để quay về hành vi cũ; khi đó `.sol` giống hệt bản cũ.

**Cơ chế:**
- Trong construction, kiến đóng route ngay khi `r ≥ b`. Ở đây `r` là thời gian đi hết prefix rồi về đích nếu lấy hết items, chia cho maxTime. Khi tải vượt capacity, `r` tính tiếp với vận tốc vmin.
- `b = r*·1.05`. `r*` là `r` lúc kiến tạo ra incumbent đóng route. `b` được cập nhật mỗi khi có best mới.
- Không có ngưỡng nào phụ thuộc loại instance. `b` tự hội tụ về khoảng 1.11 trên bsc, 1.19–1.38 trên unc/usw và khoảng 3.3 trên instance capacity chặt.
- Fast path và shadow state đi kèm (fast path giữ nguyên lời giải): xem `results/optv2_verify/REPORT.md`.

**Bằng chứng** (`results/rwt_generic/REPORT.md`; 7 nhóm pla85900/pla33810 gồm bsc/unc/usw/capacity chặt, 10 seed ghép cặp, 900 s):
- Gộp 70 cặp: +0.12 %, thắng 42/70, Wilcoxon p = 0.007. Không nhóm nào tệ hơn base có ý nghĩa.
- Riêng từng nhóm: p85 bsc +0.14 % (p = 0.049), p85 usw +0.17 % (p = 0.049); các nhóm còn lại không có ý nghĩa. p33 unc −0.13 % (n.s.) là nhóm yếu nhất.
- Các phương án đã thử và loại: `b` cố định (C: −1 đến −4 % trên unc/usw), lọc theo p/w (A), A+B, RWT-L và `--rwt-cap`.

Build: `g++ -std=c++17 -O2 -Wl,--stack,1073741824 -o build/optv2_B.exe src/opt-ver-2/main.cpp`. Lệnh chạy giống mục 1.

## 0. Bản chính trước đó: `src/opt-ver-2` không RWT (2026-11-28)

`src/opt-ver-2` = `src/teacher-esaco` (`--prepack 0`) cộng thêm hai tối ưu pack **không đổi lời giải**, xem `docs/opt-ver-2.md`:
- **§2 Cận Σ d/s²:** gạt các lượt exact sweep trước khi phải sweep. Pack nhanh hơn khoảng 2 lần trên pla85900 bsc.
- **§3 Khóa phụ idx và radix sort:** sort nhanh hơn 2.7–2.9 lần.

**Kiểm tra:** `.sol` và quỹ đạo giống hệt `teacher-esaco` trên 7 instance (30 gen). Trên pla33810 bsc và pla85900 bsc thì kiểm tra thêm ở 300 gen, cũng giống hệt.

**Benchmark 900 s, pla33810_10_*_10_03, 2 seed:**
- Số generation tăng +59 % (bsc), +10 % (unc), +21 % (usw).
- Profit bằng bản cũ trên bsc và unc. Trên usw tăng +0.12 %, best mới là 100 095 009.

Build: `g++ -std=c++17 -O2 -Wl,--stack,1073741824 -o build/optv2_radix.exe src/opt-ver-2/main.cpp`. Lệnh chạy giống mục 1. `src/teacher-esaco` được giữ nguyên làm mốc so sánh.

## 1. Solver tốt nhất trước đó: `src/teacher-esaco` với `--prepack 0`

Đây là bản ghép teacher + ESACO trên nhánh `optpack-packing`, kèm các tối ưu thời gian trong `docs/opt-time.md`. Tất cả **chưa commit**.

| Thành phần | Trạng thái | Tác dụng |
|---|---|---|
| Bản ghép teacher + ESACO (pack nhanh của teacher, construction/pheromone của ESACO) | đã cài | xem `teacher-analyse.md` §8 |
| Reverse-kNN có lưu sẵn chỉ số pheromone (§1.2) | đã cài, bit-identical | bỏ `nn_rank()` |
| Grid + backup list 128 city cho `choose_best_next` (§1.1) | đã cài, bit-identical | construction pla85900: 45–92 s/gen → 0.07–0.12 s/gen |
| Station trong pack đánh chỉ số theo vị trí tour (§2.2) | đã cài, `.sol` giống hệt | greedy pack: 58.8 s → 10.4 s |
| Bỏ pack trước LS (`--prepack 0`, mặc định) | đã cài | số lần pack giảm một nửa, ×1.75 generation |
| Cache pack theo tour (§2.1), sắp xếp/dừng sớm (§2.3), pack top-k tour | đã đo, **không làm** | không có lợi |

Build và lệnh chạy:

```
g++ -std=c++17 -O2 -Wl,--stack,1073741824 -o build/teacher_prepack.exe src/teacher-esaco/main.cpp
build/teacher_prepack.exe --inputfile ../instances/pla85900-thop/pla85900_10_bsc_10_03.thop \
  --ants 10 --alpha 1 --beta 2 --rho 0.5 --localsearch 1 --nnants 20 --nnls 20 \
  --seed 10 --time 900            # --prepack 0 là mặc định; --prepack 1 = hành vi cũ
```

## 2. Lời giải tốt nhất đang có

> 09/12: 6 dòng lấy từ polish offline E3 (`results/e3_polish_offline/REPORT.md`, post-processing trên `.sol` tốt nhất, không phải một run 900 s). pla85900_10_bsc_10_03 là kết quả của một run 900 s duy nhất với polish trong ACO (E8, `results/e8_pilot/REPORT.md`). Mọi file đều đạt `thop_check.py`.

| Instance | Best | Solver / cấu hình | File |
|---|---:|---|---|
| pla85900_10_bsc_10_03 | **704 491 858** | opt-ver-2 B02 + `--polish 1`, seed 6, 900 s (E8, server). Polish offline E3: 703 743 008; trước đó 696 421 304 (RWT-A s9) | `results/e8_pilot/server/best_sol/pla85900_10_bsc_10_03__p85bsc03_s6_P1.sol` |
| pla85900_10_bsc_10_01 | 374 875 580 | optpack / esaco cũ (bằng nhau), seed 20 | `results/pla85900_10_optpack_vs_esaco_ssh/` |
| pla85900_10_bsc_10_02 | 550 186 066 | optpack / esaco cũ, seed 10 | như trên |
| pla85900_10_unc_10_01 | 140 778 262 | optpack / esaco cũ, seed 10 | như trên |
| pla85900_10_unc_10_02 | 209 606 529 | optpack / esaco cũ, seed 20 | như trên |
| pla85900_10_unc_10_03 | **280 299 089** | polish offline (E3) trên `p85unc_s7_B.sol`. Trước polish: 277 234 938 | `results/e3_polish_offline/best_sol/p85unc_s7_B__full.sol` |
| pla85900_10_usw_10_01 | 133 681 056 | optpack / esaco cũ, seed 10 | `results/pla85900_10_optpack_vs_esaco_ssh/` |
| pla85900_10_usw_10_02 | 184 473 017 | optpack / esaco cũ, seed 20 | như trên |
| pla85900_10_usw_10_03 | **252 862 150** | polish offline (E3) trên `p85usw_s8_AB.sol`. Trước polish: 250 308 278 | `results/e3_polish_offline/best_sol/p85usw_s8_AB__full.sol` |
| pla33810_10_bsc_10_03 | **289 772 839** | polish offline (E3) trên `p33b_s8_C.sol`. Trước polish: 286 193 625. Best của E8 (P1 s1): 288 523 310 | `results/e3_polish_offline/best_sol/p33b_s8_C__full.sol` |
| pla33810_10_unc_10_03 | **109 938 859** | polish offline (E3) trên `p33unc_s5_base.sol`. Trước polish: 108 922 259. Best của E8 (P2 s10): 109 860 602 | `results/e3_polish_offline/best_sol/p33unc_s5_base__full.sol` |
| pla33810_10_usw_10_03 | **101 691 058** | polish offline (E3) trên `p33usw_s5_A.sol`. Trước polish: 100 674 588. Best của E8 (P2 s8): 101 495 794 | `results/e3_polish_offline/best_sol/p33usw_s5_A__full.sol` |
| pla33810_10_bsc_01_03 | **37 097 359** | polish offline (E3) trên `p33cap_s10_C.sol`. Trước polish: 37 095 996 | `results/e3_polish_offline/best_sol/p33cap_s10_C__full.sol` |

**teacher-esaco mới chỉ được chạy trên bsc_10_03.** Các instance còn lại là kết quả của các solver cũ, vốn chỉ đạt 1–2 generation trong 900 s. Đây là chỗ dễ có cải thiện nhất.

## 3. Tiến triển trên pla85900_10_bsc_10_03 (900 s)

| Phiên bản | Best | Gen trong 900 s | Nguồn |
|---|---:|---:|---|
| ESACO base | 647 204 912 | 2 | `results/prof_pla85900/` |
| ESACO + A2 (bounds/interval) | 655 922 434 | 3 | `results/a2_pla85900/` |
| optpack Lagrangian, tốt nhất trong 5 seed × A0–A3 | 665 377 002 (A1, s50) | 1–2 | `results/lag_pla85900_ssh/` |
| teacher gốc | 660 147 424 | 3 | `results/teacher_bsc/` |
| teacher-esaco + grid | 690 387 486 | ~30 | `results/teacher_grid_bsc/` |
| + pack theo vị trí tour, `--prepack 1` | 693 161 407 (s10), median 693 181 678 trên 6 seed | 150–246* | `results/teacher_list_bsc/`, `results/prepack_pla85900/` |
| **+ `--prepack 0`** | **695 002 671** (s60), median 693 865 605 trên 6 seed | 256–405* | `results/prepack_pla85900/` |
| opt-ver-2 (§2 + §3) | chưa chạy 900 s | — | Pack trong 300 gen: 602 → 304 s; `.sol` giống hệt bản cũ |

\* Batch prepack chạy 6 run song song nên số generation thấp hơn khi chạy riêng. Chạy riêng, s10 `--prepack 1` đạt 332 gen.

So với ESACO base, best tăng **+7.4 %** (647.2 M → 695.0 M).

## 3b. Mọi phiên bản trên pla33810_10_*_10_03 (2 seed, 900 s, SSH 12 core)

Nguồn: `results/allver_pla33810/analysis.md` (script `scripts/run_all_versions_pla33810.py`, deploy `deploy_pla33810_allver.ps1`). Trung bình 2 seed; 48/48 lời giải feasible.

| Phiên bản | bsc | unc | usw | Δ TB so với ACO++ |
|---|---:|---:|---:|---:|
| ACO++ | 269 173 637 | 96 994 238 | 90 707 110 | — |
| ESACO base | 274 341 875 | 100 368 886 | 92 156 028 | +2.33 % |
| ESACO + A2 | 278 868 746 | 102 826 487 | 93 556 512 | +4.25 % |
| Lagrangian (A1) | 276 945 069 | 104 545 648 | 93 489 875 | +4.58 % |
| teacher gốc | 280 973 522 | 106 800 128 | 99 221 207 | +7.96 % |
| teacher-esaco + grid | 282 475 220 | 107 267 953 | 99 445 077 | +8.39 % |
| + pack theo vị trí tour | 283 002 468 | 107 757 926 | 99 575 130 | +8.67 % |
| + `--prepack 0` | 283 995 248 | 107 923 644 | 100 003 966 | +9.01 % |
| **opt-ver-2** (§2 + §3)† | **283 995 248** | **107 923 644** | 99 949 896 | +8.99 % |

† Lấy từ một batch riêng (`results/optv2b_pla33810/`), chạy cùng đợt với `--prepack 0`.
- Trong batch đó opt-ver-2 chạy được nhiều generation hơn (bsc 1268 so với 798, unc 1129 so với 1023, usw 1224 so với 1012).
- Trên bsc và unc, opt-ver-2 cho đúng profit của `--prepack 0`, vì lời giải giống hệt. Trên usw nó hơn: 99 949 896 so với 99 831 220.
- Ô usw của dòng `--prepack 0` ở trên lấy từ batch đầu, nơi seed 20 tình cờ đạt 100 203 148. Trong hai batch sau, cùng bản đó với cùng seed chỉ đạt 100 000 623 và 99 857 657. Lý do: lúc hết giờ, run dừng ở generation nào là tùy tải máy.
- Vì vậy chỉ nên so opt-ver-2 với các dòng khác **trong cùng một batch**.

Best từng instance: bsc 284 281 967, unc 108 350 322, usw 100 203 148. Cả ba đều do `--prepack 0` tìm ra. opt-ver-2 tìm lại đúng hai giá trị bsc và unc, vì quỹ đạo của hai bản giống hệt nhau.

## 4. Lưu ý khi đọc

- `--prepack 0` hơn `--prepack 1` trung bình +0.12 %, thắng 4/6 seed. Wilcoxon p = 0.31, nên **chưa có ý nghĩa thống kê**. Lợi thế chắc chắn là số generation.
- Các run Lagrangian và optpack-vs-esaco chạy trên máy SSH; các run teacher chạy trên máy local. Phần cứng khác nhau.
- Tất cả lời giải của teacher-esaco đều qua `verification/thop_check.py` (feasible).
- Thuật toán ngừng cải thiện sớm (best thường tìm thấy ở khoảng gen 50–150 trong 300+ gen). Muốn tăng chất lượng tiếp thì nên xem lại lịch MMAS/restart, không còn phải chủ yếu tăng tốc.

- Bộ cờ của ESACO base và ESACO + A2 trên pla33810 lấy theo script Lagrangian (`alpha3 = alpha4 = 0`), có thể khác với lần chạy gốc trên pla85900.

## 5. Việc nên làm tiếp

1. Chạy teacher-esaco `--prepack 0` trên 8 instance pla85900 còn lại, so với các con số ở §2.
2. Chạy thêm seed trên bsc_10_03 để xác nhận lợi ích của `--prepack 0`.
3. Xem lại cơ chế MMAS stagnation/restart.
4. Tăng tốc còn lại: NN tour bằng grid (init 38.9 s), pack song song theo kiến, hard deadline.
