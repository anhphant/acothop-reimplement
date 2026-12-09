# E8: pilot 900 s của C1.6 (station-route polish trong ACO)

> **Trạng thái (09/12): XONG, đã chốt.** 120/120 run `rc=0` trên SSH server (run cuối `p85bsc03_s10_P2` bắt đầu 18:00:47 ngày 08/12). Đã fetch về `server/` (`out/`, `best_sol/`, `run.log`).

## Quyết định

- **C1.6 là GO.** Cả P1 lẫn P2 đều hơn B02 ở 40/40 cặp, mọi nhóm.
- **Cấu hình chính: P2** (`--polish 2 --polish-every 100`). P2 hơn P1 khi gộp (+0.125 %, p = 0.032). Hơn có ý nghĩa trên unc và usw; trên bsc thì ngang P1.
- **P1** (`--polish 1`) giữ trong ablation làm phương án rẻ: chỉ polish một lần ở cuối, tốn khoảng 15–42 s.
- Chưa đổi mặc định `--polish` trong code. Sẽ đổi cùng mặc định `--rwt-adapt` sau khi có E9, rồi chạy lại E0 và dời mốc hồi quy một lần.

## Thiết kế

- **Instance:** `pla33810_10_{bsc,unc,usw}_10_03` và `pla85900_10_bsc_10_03`, tương ứng các nhóm `p33bsc03`, `p33unc03`, `p33usw03`, `p85bsc03`.
- **Config** (base là RWT-B, δ = 0.02, theo quyết định E1c; truyền tường minh):
  - `B02`: `--rwt-adapt 0.02`
  - `P1`: B02 + `--polish 1`. ACO chạy tới 900 − 60 s, sau đó polish global best một lần.
  - `P2`: B02 + `--polish 2 --polish-every 100`. Như P1, thêm polish global best mỗi 100 gen nếu nó đã đổi; deposit pheromone trên route đã polish.
- **Cờ chung:** `--ants 10 --time 900 --localsearch 1 --prepack 0 --alpha 1 --beta 2 --rho 0.5 --nnants 20 --nnls 20`.
- Seed 1–10 ghép cặp, 3 config của cùng (instance, seed) chạy đồng thời. 4 × 3 × 10 = **120 run**, `NPROC = 12`.
- **Kiểm lời giải:** `thop_check.py` cho mọi `.sol` → `out/check.txt`.

**Tiêu chí (đặt trước, giống E1):** Δ gộp > 0, Wilcoxon p < 0.05, không nhóm nào âm có ý nghĩa.

## Kết quả

### P1, P2 so với B02

Δ% = trung bình (P − B02)/B02 theo cặp seed; (thắng/10, p Wilcoxon hai phía).

| Nhóm | B02 TB | gen B02 | P1 | gen P1 | P2 | gen P2 |
|---|---:|---:|---|---:|---|---:|
| p33bsc03 | 284 656 486 | 2142 | **+0.920 %** (10/10, 0.002) | 2000 | +0.776 % (10/10, 0.002) | 2262 |
| p33unc03 | 108 079 007 | 1481 | +1.008 % (10/10, 0.002) | 1373 | **+1.246 %** (10/10, 0.002) | 1150 |
| p33usw03 | 99 777 536 | 1662 | +0.860 % (10/10, 0.002) | 1513 | **+1.260 %** (10/10, 0.002) | 1233 |
| p85bsc03 | 694 429 008 | 659 | +1.111 % (10/10, 0.002) | 638 | **+1.121 %** (10/10, 0.002) | 674 |

- **Gộp P1:** +0.975 % (trung vị +0.952 %), thắng 40/40, p = 1.8e-12.
- **Gộp P2:** +1.101 % (trung vị +1.103 %), thắng 40/40, p = 1.8e-12.
- **Holm theo nhóm:** p = 0.008 cho mọi nhóm, ở cả P1 và P2. Với 10 seed, đây là giá trị nhỏ nhất có thể đạt được.

### P2 so với P1 (để chọn cấu hình)

| Nhóm | Δ | thắng | p |
|---|---:|---:|---:|
| p33bsc03 | −0.143 % | 4/10 | 0.23 |
| p33unc03 | +0.236 % | 8/10 | 0.027 |
| p33usw03 | +0.397 % | 9/10 | 0.014 |
| p85bsc03 | +0.011 % | 5/10 | 0.77 |
| **gộp** | **+0.125 %** | 26/40 | **0.032** |

P2 đạt tiêu chí so với P1: gộp dương, p < 0.05, không nhóm nào âm có ý nghĩa.

### Chi tiết polish (trung vị theo run)

| | gain lần polish cuối | số lần polish định kỳ / run | thời gian polish / run | best ACO trước polish cuối so với B02 |
|---|---|---:|---:|---:|
| P1 p33bsc03 | +0.941 % (n = 10) | 0 | 20.6 s | +0.000 % |
| P1 p33unc03 | +0.949 % (n = 10) | 0 | 16.7 s | +0.000 % |
| P1 p33usw03 | +0.921 % (n = 10) | 0 | 15.5 s | +0.000 % |
| P1 p85bsc03 | +1.124 % (n = 10) | 0 | 41.7 s | +0.000 % |
| P2 p33bsc03 | +0.553 % (n = 1) | 5.4 | 104.7 s | +0.247 % |
| P2 p33unc03 | +0.023 % (n = 2) | 7.0 | 129.2 s | +1.052 % |
| P2 p33usw03 | +0.019 % (n = 5) | 8.6 | 124.0 s | +1.325 % |
| P2 p85bsc03 | +0.611 % (n = 1) | 3.6 | 97.7 s | +0.355 % |

**Đọc kết quả:**
- **P1:** quỹ đạo ACO trùng B02 (+0.000 %), nên toàn bộ lợi ích đến từ lần polish cuối, khoảng +0.9–1.1 %. Kết quả này khớp với E3 offline (+1.02 %).
- **P2 trên unc và usw:** best của ACO *trước* polish cuối đã hơn B02 khoảng 1.0–1.3 %. Deposit trên route đã polish thật sự kéo quá trình tìm kiếm sang vùng tốt hơn, không chỉ cộng thêm phần polish ở cuối.
- **P2 trên bsc:** hiệu ứng dẫn hướng yếu (+0.25 % và +0.36 %), nên P2 chỉ ngang P1. Polish định kỳ trên bsc tốn khoảng 100 s mà lợi ít. Có thể thử `--polish-every` lớn hơn cho bsc trong ablation.

## Hai điểm đã kiểm tra

1. **Polish cuối của P2 chỉ chạy ở 1–5/10 run.** Không phải lỗi. `polish_final()` (`src/opt-ver-2/ls/polish_aco.cpp:113`) bỏ qua khi global best không đổi từ lần polish định kỳ gần nhất. Ví dụ `p33usw03_s1_P2`: lần polish cuối là định kỳ, ở 535 s; sau đó ACO không tìm được best mới.
   - Hệ quả cho ablation: sau khoảng 500–600 s, P2 thường dừng cải thiện. Đây là chỗ có thể khai thác tiếp, ví dụ restart hoặc polish iteration-best.
2. **Thời gian wall vượt 900 s.** Không do polish. Wall gồm cả đọc instance và khởi tạo, và chính B02 cũng vượt: 910 s trên pla33810, tới 962 s trên pla85900, 10/10 run. P1 và P2 dừng **sớm hơn** B02: 866–873 s trên pla33810, 920–948 s trên pla85900. Như vậy so sánh không có lợi cho polish, kết luận càng chắc.

## Kiểm lời giải

`thop_check.py`: 120/120 `.sol` khả thi, profit khớp với solver (`out/check.txt`). `.sol` tốt nhất mỗi instance nằm ở `server/best_sol/`.

## Tái lập

```
.\deploy_e8_pilot.ps1            # E0 + deploy + build + chạy
.\deploy_e8_pilot.ps1 -Fetch     # lấy kết quả, chạy analyze.py
python results/e8_pilot/analyze.py results/e8_pilot/server/out
```
