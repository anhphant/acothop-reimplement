# E1c: RWT-B trên instance pla33810 chưa dùng khi phát triển

> **Trạng thái (04/12, 23:52): XONG.** 240/240 run `rc=0` (bắt đầu 14:47, run cuối bắt đầu 19:35). Đã fetch về `out/`, `best_sol/`, `run.log`.

## Vì sao chạy

E1 chứng minh RWT-B có lợi nhỏ nhưng thật trên pla85900 chưa dùng khi phát triển (B05 +0.144 %, CI95 [+0.015, +0.259]; B02 +0.218 %, 6/6 instance dương). Nhưng ở pla33810, bằng chứng duy nhất là `p33unc03` — một instance dùng khi phát triển — và nó **âm ở cả hai đợt** (−0.13 %, −0.12 %). Câu hỏi:

**RWT-B có lợi, trung tính hay có hại trên pla33810 nói chung?** Tức `p33unc03` là quy luật (RWT chỉ tốt trên instance rất lớn) hay ngoại lệ.

## Thiết kế

- **Instance:** `pla33810_10_{bsc,unc,usw}_10_{01,02}` → nhóm `p33bsc01 … p33usw02`. Chưa từng dùng khi phát triển RWT.
- **Config:** `base` (`--rwt-adapt 0`), `B02`, `B03`, `B05` (`--rwt-adapt 0.02/0.03/0.05`), giống E1.
- **Cờ chung:** `--ants 10 --time 900 --localsearch 1 --prepack 0 --alpha 1 --beta 2 --rho 0.5 --nnants 20 --nnls 20`.
- Seed 1–10 ghép cặp; 4 config của cùng (instance, seed) chạy đồng thời. 6 × 4 × 10 = **240 run**, `NPROC = 12`, khoảng 5–6 h.
- **Binary:** chép nguyên `build/e1bin` của E1 (HEAD `046345c`), không build lại → so sánh 1:1 với E1.
- **Kiểm lời giải:** `thop_check.py` cho mọi `.sol` → `out/check.txt`; `.sol` tốt nhất mỗi instance → `best_sol/`.

## Tiêu chí (đặt trước khi có kết quả)

Kiểm định chính: B05 so với base, gộp 60 cặp, Wilcoxon hai phía; kèm bootstrap theo instance như E1.

| Kết quả gộp B05 trên pla33810 | Kết luận cho bài |
|---|---|
| Δ > 0, p < 0.05, không nhóm âm có ý nghĩa | RWT-B có lợi trên cả hai kích thước → giữ mặc định, viết là cải tiến tổng quát |
| p ≥ 0.05 (trung tính) | RWT-B có lợi trên instance rất lớn, trung tính trên pla33810 → giữ mặc định, viết rõ phạm vi |
| Δ < 0, p < 0.05 | RWT-B có hại trên pla33810 → cần cơ chế tắt theo kích thước/số generation; không viết là cải tiến tổng quát |

**δ:** chỉ đổi khỏi 0.05 nếu δ đó tốt hơn B05 trên gộp **cả** E1a (pla85900) **và** E1c (pla33810).

## Kết quả

Δ% = trung bình (B − base)/base theo cặp seed; (thắng/10, p Wilcoxon hai phía, chưa Holm).

| Nhóm | base TB | gen base p50 | base CV | B02 | B03 | B05 | gen B05/base |
|---|---:|---:|---:|---|---|---|---:|
| p33bsc01 | 189 033 698 | 1942 | 0.46 % | +0.587 % (6, 0.084) | +0.546 % (8, 0.064) | +0.450 % (7, 0.131) | 1.93× |
| p33unc01 | 63 786 260 | 1634 | 1.06 % | +1.469 % (9, 0.010) | +0.669 % (8, 0.160) | +1.105 % (7, 0.105) | 1.44× |
| p33usw01 | 59 155 513 | 1711 | 1.44 % | +0.895 % (7, 0.322) | +0.820 % (6, 0.375) | −0.252 % (4, 0.770) | 2.04× |
| p33bsc02 | 244 233 505 | 1316 | 0.32 % | +0.323 % (8, 0.064) | +0.304 % (9, 0.064) | +0.384 % (9, 0.006) | 1.97× |
| p33unc02 | 88 189 125 | 1138 | 0.71 % | +0.263 % (7, 0.275) | +0.298 % (7, 0.275) | +0.041 % (5, 0.770) | 1.31× |
| p33usw02 | 81 247 143 | 1316 | 0.97 % | +0.853 % (8, 0.027) | +0.760 % (7, 0.131) | +0.587 % (8, 0.160) | 1.41× |

**Gộp 60 cặp (so với base):**

| Config | Δ TB | Thắng | p Wilcoxon | CI95 bootstrap theo instance | Instance Δ > 0 | Nhóm kém có ý nghĩa |
|---|---:|---:|---:|---|---:|---|
| B02 | **+0.731 %** | 45/60 | < 1e-4 | [+0.306, +1.211] | 6/6 | không |
| B03 | +0.566 % | 45/60 | 0.0001 | [+0.230, +0.956] | 6/6 | không |
| B05 | +0.386 % | 40/60 | 0.0039 | [−0.126, +0.872] | 5/6 | không |

- **Anytime (gộp, B02):** +1.29 % @30 s → +0.40 % @300 s → +0.73 % @900 s. Lợi thế **tăng lại** sau 300 s, giống E1.
- **Time-to-target:** B02 đạt mức base@900 s ở 6–9/10 seed, trung vị 123–557 s.
- **Kiểm lời giải:** 240/240 feasible, profit checker trùng `Best objective`.

**So δ (gộp, ghép cặp theo seed):**

| | B02 − B05 | B03 − B05 |
|---|---|---|
| E1a pla85900 (60) | +0.074 % (36/60, p = 0.147) | +0.059 % (33/60, p = 0.188) |
| E1c pla33810 (60) | +0.346 % (40/60, p = 0.035) | +0.180 % (32/60, p = 0.427) |
| Gộp 120 | **+0.210 % (76/120, p = 0.009)** | +0.120 % (65/120, p = 0.261) |

B05 so với base gộp cả 120 cặp E1a + E1c: +0.265 %, thắng 83/120, p = 1e-4.

## Quyết định

1. **RWT-B có lợi trên cả hai kích thước** → rơi vào dòng đầu của tiêu chí: B05 gộp +0.386 %, p = 0.0039, không nhóm âm có ý nghĩa. Viết trong bài là cải tiến tổng quát.
   - Lưu ý trung thực: với B05, CI bootstrap theo instance chạm 0 ([−0.126, +0.872]) vì nhiễu giữa seed trên pla33810 lớn (CV 0.3–1.4 %). Với B02 và B03, CI nằm hẳn bên dương.
   - `p33unc03` (âm ở cả hai đợt trước) là **ngoại lệ**, không phải quy luật: cả 6 instance pla33810 chưa dùng khi phát triển đều dương với B02/B03.
2. **δ: theo luật đặt trước → đổi mặc định sang 0.02.** B02 tốt hơn B05 trên gộp cả E1a (+0.074 %) và E1c (+0.346 %, p = 0.035); gộp 120 cặp p = 0.009. B03 không tốt hơn B05 có ý nghĩa.
   - Việc đổi mặc định trong code (`--rwt-adapt` 0.05 → 0.02) chưa làm; cần chạy lại E0 sau khi đổi.
