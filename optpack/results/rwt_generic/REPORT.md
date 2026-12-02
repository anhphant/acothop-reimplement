# Round 3: RWT tổng quát (không bật theo loại instance), 02/12

- **Code:** `src/opt-ver-2`, chưa commit. Thêm hai cờ `--rwt-theta` và `--rwt-adapt`.
- **Chạy trên server:** binary `build/rwtgen` (g++ 13.3, -O2). Script: `remote_run3.py`. Phân tích: `python ../analyze3.py` (chạy trong `out3/`); kết quả đầy đủ ở `out3/analysis.txt`.
- **Tham số chung:** `--ants 10 --time 900 --localsearch 1 --prepack 0`. Mỗi nhóm 10 seed ghép cặp, 10 run song song. Các config của cùng một (nhóm, seed) chạy đồng thời.
- **Kiểm tra lời giải:** 350/350 file `.sol` đều `feasible=1` theo `thop_check.py`, và profit khớp với `Best objective`.
- **Hồi quy:** khi tắt A/B, cả base và C (`--rwt-b 1.05`) cho `.sol` giống hệt bản `rwt` cũ, trên cả Windows lẫn Linux.

## Các config

| Config | Cờ | Ý nghĩa |
|---|---|---|
| C | `--rwt-b 1.05` | Chỉ dùng U. `r` tính với giả định lấy hết items. `b` cố định. |
| A | `--rwt-theta 1 --rwt-b 1.05` | Shadow chỉ cộng các item có p/w ≥ θ*. θ* được hiệu chỉnh trên incumbent sao cho trên tour của nó, tổng weight lọc bằng weight thật đã pack. `b` cố định. |
| B | `--rwt-adapt 0.05` | `b = r*·1.05`. `r*` là `r` lúc kiến tạo ra incumbent đóng route trong construction. Khi tải vượt capacity, `r` tính tiếp với tải bị chặn ở capacity (vận tốc vmin). |
| AB | `--rwt-theta 1 --rwt-adapt 0.05` | A và B cùng lúc. |

## Kết quả: Δ trung bình so với base (thắng / 10, Wilcoxon p hai phía)

| Nhóm | C | A | **B** | AB | `b_eff` của B (trung vị) |
|---|---|---|---|---|---:|
| p85 bsc_10_03 | +0.31 % (9, .006) | +0.31 % (9, .004) | **+0.14 % (8, .049)** | +0.11 % (8, .16) | 1.116 |
| p85 unc_10_03 | −4.10 % (0, .002) | −1.32 % (0, .002) | **+0.14 % (6, .16)** | +0.12 % (7, .16) | 1.375 |
| p85 usw_10_03 | −1.91 % (0, .002) | −0.04 % (5, .70) | **+0.17 % (7, .049)** | +0.13 % (7, .23) | 1.241 |
| p33 bsc_10_03 | +0.37 % (8, .010) | +0.28 % (8, .065) | **+0.11 % (6, .19)** | +0.03 % (5, .70) | 1.112 |
| p33 unc_10_03 | −3.21 % (0, .002) | −0.48 % (1, .010) | **−0.13 % (4, .43)** | −0.60 % (2, .014) | 1.297 |
| p33 usw_10_03 | −0.79 % (0, .002) | +0.18 % (8, .16) | **+0.17 % (5, .77)** | +0.25 % (5, .77) | 1.186 |
| p33 bsc_01_03 (cap) | +0.28 % (9, .014) | −1.66 % (0, .002) | **+0.23 % (6, .11)** | −1.14 % (3, .027) | 3.262 |
| **Gộp 70 cặp** | −1.29 %, thắng 26/70, p < 1e-4 | −0.39 %, 31/70, p = .009 | **+0.12 %, 42/70, p = .007** | −0.16 %, 37/70, p = .74 | |
| Nhóm tệ hơn có ý nghĩa | 4 | 3 | **0** | 2 | |

## Kết luận

1. **B là hướng duy nhất dùng được cho mọi loại instance.**
   - Không nhóm nào tệ hơn base một cách có ý nghĩa.
   - Gộp 70 cặp: +0.12 %, thắng 42/70, p = 0.007.
   - `b` tự hiệu chỉnh theo loại instance: khoảng 1.11 trên bsc, 1.19–1.38 trên unc/usw, khoảng 3.3 trên instance capacity chặt. Không thấy `b` co dần qua các lần cập nhật.
2. **Mức cải thiện của B nhỏ.**
   - Chỉ 2/7 nhóm có ý nghĩa riêng lẻ, đều ở p = 0.049. Nếu hiệu chỉnh Holm cho 7 phép so sánh thì không nhóm nào còn ý nghĩa; chỉ kiểm định gộp là có ý nghĩa.
   - p33 unc hơi âm (−0.13 %, 4/10, không có ý nghĩa). Cần theo dõi.
3. **C và A bị loại.**
   - C: `b` cố định cắt khoảng 75 % route trên unc/usw, gây −1 đến −4 %.
   - A: bộ lọc p/w không tính tới khoảng cách tới đích, nên vẫn hại trên unc. Trên instance capacity chặt, A gây −1.7 %.
   - AB tệ hơn B: phần lọc của A kéo `b` xuống quá thấp, ví dụ 1.33 thay vì 3.26 trên instance capacity chặt.
4. **Đánh đổi của B:** trên bsc, C cho +0.31 % và +0.37 %, còn B chỉ +0.14 % và +0.11 %. Lý do là `b` của B mềm hơn (khoảng 1.11 so với 1.05), nên chạy ít generation hơn.

## Hướng tiếp

- Quét δ của B, ví dụ 0.02 và 0.03, để lấy lại phần lợi trên bsc. Cần kiểm tra lại trên unc, vì δ nhỏ hơn có thể bắt đầu gây hại ở đó.
- Thử B trên các instance chưa dùng khi phát triển, ví dụ `_01`, `_02` của pla85900, để kiểm tra tính tổng quát.
