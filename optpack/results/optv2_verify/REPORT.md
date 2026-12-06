# Kiểm chứng fast path, shadow state và RWT-LU (server SSH)

- Code là `optv2-rwt` (HEAD `013fb64`; code solver ở `ec2da90`). Biên dịch trên server Linux bằng g++ 13.3, `-O2`.
- Server có 12 nhân. Chạy 8 run song song. Run baseline và run LU của cùng seed khởi động cùng lúc, nên hai bản chịu cùng mức tải.
- Kết quả thô nằm trong `ssh/out/`, phân tích bằng `python analyze.py` (chạy trong `ssh/out`).

## Phase A: fast path và shadow không đổi lời giải

Kiểm tra trên 3 bộ (instance, seed) chưa dùng khi phát triển, mỗi bộ chạy 60 generation. Mỗi bộ so ba bản: `fpoff` (`-DNO_FASTPATH`), `allv` (`-DFP_VERIFY -DSHADOW_VERIFY`) và `rwt` (bản thường).

| Bộ | md5 `.sol` (cả 3 bản) | Quỹ đạo khác `fpoff` | So fast path với `pack_full` | Shadow: kiểm tra giữa construction / sai khác |
|---|---|---:|---|---|
| pla85900 bsc_10_03, seed 1 | `437aa6633a7c` ×3 | 0 | 357 hit, 0 sai khác, max\|dt\| = 0 | 224 084 / 0 |
| pla33810 bsc_10_03, seed 2 | `31eb9d3c1bb0` ×3 | 0 | 308 hit, 0 sai khác | 82 434 / 0 |
| pla33810 bsc_10_01, seed 3 (capacity chặt) | `872212e0a2b1` ×3 | 0 | 254 hit, 0 sai khác | 74 874 / 0 |

- Ngoài các số trong bảng:
  - các kiểm tra cuối construction (W/P, t, r_end, so với `allitems_check`) đều 0 sai khác;
  - không có lần fallback nào mà greedy vẫn lấy hết items, tức fast path không bỏ sót hit nào.
- Trên server, fast path tiết kiệm 19.8 s pack trong 60 gen ở pla85900, 5.3 s ở pla33810 bsc_10_03 và 3.3 s ở bsc_10_01.

**Kết luận:** fast path và shadow giữ nguyên lời giải trên cả Linux (`long` 64-bit) lẫn Windows (`long` 32-bit), trên 2 instance và 4 seed, kể cả instance capacity chặt.

## Phase B: RWT-LU(1.00, 1.10, cap) so với baseline, 900 s, 10 seed ghép cặp

Delta là phần trăm chênh lệch best cuối của LU so với baseline cùng seed.

| | pla85900_10_bsc_10_03 | pla33810_10_bsc_10_03 |
|---|---|---|
| Số seed LU thắng | **8 / 10** | **8 / 10** |
| Delta trung bình | **+0.215 %** | **+0.145 %** |
| Delta trung vị | +0.269 % | +0.141 % |
| Delta nhỏ nhất / lớn nhất | −0.095 % / +0.518 % | −0.277 % / +0.512 % |
| Wilcoxon signed-rank, hai phía | **p = 0.014** | p = 0.084 |
| Wilcoxon, một phía (LU > base) | **p = 0.007** | **p = 0.042** |
| Effect size (trung bình / độ lệch chuẩn của d) | 1.16 (lớn) | 0.57 (trung bình) |
| Anytime ở mốc 100 s | LU cao hơn ở 10/10 seed | không đều |

**Kiểm tra lời giải độc lập:** cả 40 file `.sol` đều `feasible=1` theo `verification/thop_check.py`, và profit khớp với `Best objective` mà solver báo.

### Chi tiết theo seed

Mỗi ô ghi best cuối, trong ngoặc là số generation.

| Seed | p85 base | p85 LU | Δ | p33 base | p33 LU | Δ |
|---:|---:|---:|---:|---:|---:|---:|
| 1 | 695 007 648 (1064) | 695 196 421 (695) | +0.027 % | 284 015 259 (2493) | 284 666 418 (1679) | +0.229 % |
| 2 | 693 309 992 (733) | 695 039 479 (507) | +0.249 % | 285 162 827 (1849) | 284 780 850 (1501) | −0.134 % |
| 3 | 693 629 415 (802) | 695 812 193 (705) | +0.315 % | 283 977 307 (1421) | 285 430 640 (2248) | +0.512 % |
| 4 | 693 732 568 (497) | 693 702 040 (500) | −0.004 % | 284 498 129 (2050) | 284 540 862 (1685) | +0.015 % |
| 5 | 696 342 121 (549) | 695 682 397 (500) | −0.095 % | 283 950 398 (2009) | 285 253 603 (2038) | +0.459 % |
| 6 | 693 776 952 (579) | 695 785 286 (626) | +0.289 % | 285 381 841 (1965) | 284 590 581 (1628) | −0.277 % |
| 7 | 692 130 797 (774) | 694 334 158 (503) | +0.318 % | 283 906 298 (1842) | 284 754 204 (2109) | +0.299 % |
| 8 | 692 094 351 (552) | 695 679 054 (433) | +0.518 % | 283 688 341 (2291) | 284 487 023 (2137) | +0.282 % |
| 9 | 693 345 126 (508) | 694 929 969 (632) | +0.229 % | 285 203 463 (2545) | 285 241 299 (2010) | +0.013 % |
| 10 | 693 127 930 (783) | 695 227 313 (454) | +0.303 % | 284 281 967 (1833) | 284 434 250 (1569) | +0.054 % |

- Seed 10 trên server cho đúng các con số của run trên Windows (693 127 930 và 695 227 313), nên kết quả tái lập được giữa hai nền tảng.
- Số generation dao động mạnh giữa các seed, ví dụ 497–1064 với p85 base, vì 8 run chạy song song. Ghép cặp chạy đồng thời giảm được phần lớn ảnh hưởng này, nhưng không loại bỏ hết.

## Kết luận

1. **Fast path và shadow state đã được kiểm chứng chắc chắn:** đổi seed, đổi instance, đổi hệ điều hành đều không làm lời giải lệch.
2. **RWT-LU(1.00, 1.10) cải thiện thật trên pla85900:** thắng 8/10 seed, trung bình +0.215 %, p = 0.014 (hai phía) và effect size lớn. LU cũng tốt hơn ngay từ mốc 100 s ở 10/10 seed.
3. **Trên pla33810 có xu hướng tốt** (8/10, +0.145 %, p một phía = 0.042) **nhưng chưa có ý nghĩa ở mức hai phía 0.05.** Cửa sổ [a, b] chỉ được chỉnh trên pla85900, và phương sai trên pla33810 lớn hơn.
4. **Giới hạn:**
   - Mới có 2 instance, đều thuộc loại bsc và time-binding.
   - Chưa thử unc/usw, chưa thử instance capacity-binding ở 900 s, chưa thử b khác cho pla33810.
   - Mức cải thiện nhỏ về giá trị tuyệt đối (0.1–0.3 %). Tuy vậy, ở giai đoạn này các cải tiến trước đó cũng chỉ ở cỡ này, ví dụ `--prepack 0` đạt +0.12 % với p = 0.31.

---

# Round 2: unc/usw, capacity-binding và quét b (server SSH, 01/12)

- Cùng binary `rwt` và tham số chung như Phase B (`--ants 10 --time 900 --localsearch 1 --prepack 0`), 10 seed ghép cặp, 10 run song song. Script: `remote_run2.py`; phân tích: `python ../../analyze2.py` trong `ssh/out2`.
- 160/160 run có rc = 0. **160/160 file `.sol` đều `feasible=1`** theo `thop_check.py` (kiểm tra trên server), và profit khớp với `Best objective`.

| Nhóm (instance) | Config | Thắng | Δ trung bình | Δ min / max | Wilcoxon p hai phía | Kiểu dừng route chủ yếu |
|---|---|---:|---:|---|---:|---|
| p85 unc_10_03 | LU110 | 0/10 | **−2.49 %** | −2.77 / −2.19 | 0.002 | upper 96 % |
| p85 usw_10_03 | LU110 | 0/10 | **−0.48 %** | −1.12 / −0.14 | 0.002 | upper 97 % |
| p33 unc_10_03 | LU110 | 0/10 | **−1.66 %** | −2.68 / −1.00 | 0.002 | upper 94 % |
| p33 usw_10_03 | LU110 | 5/10 | +0.13 % | −0.75 / +0.93 | 0.49 | upper 81 % |
| p33 bsc_01_03 (capacity) | LU110 | 0/10 | **−4.01 %** | −4.30 / −3.72 | 0.002 | capacity 83 % |
| p33 bsc_01_03 (capacity) | **U110** | **9/10** | **+0.24 %** | −0.32 / +0.73 | **0.049** (một phía 0.024) | natural 75 % |
| p33 bsc_10_03 | **LU105** | **9/10** | **+0.44 %** | −0.13 / +1.06 | **0.004** (một phía 0.002) | upper 97 % |
| p33 bsc_10_03 | LU110 | 8/10 | +0.18 % | −0.35 / +0.51 | 0.084 | upper 95 % |
| p33 bsc_10_03 | LU115 | 4/10 | −0.03 % | −0.49 / +0.37 | 0.70 | upper 92 % |
| p33 bsc_10_03 | LU120 | 7/10 | +0.08 % | −0.70 / +0.68 | 0.43 | upper 90 % |

## Nhận xét

1. **LU(1.00, 1.10) gây hại trên unc (−1.7 đến −2.5 %, 0/10 ở cả hai instance) và hơi hại trên usw.** Nhánh upper đóng 81–97 % route. Giả thuyết: r được tính với giả định lấy *hết* items. Trên unc (profit không tương quan weight), lời giải tốt chỉ lấy một phần items, nên r bị ước lượng quá cao và route bị đóng quá sớm.
2. **Instance capacity chặt: `--rwt-cap 1` là nguyên nhân gây hại** (−4 %, 83 % route bị cắt vì capacity; số gen tăng từ ~2 100 lên ~9 000 nhưng tour quá ngắn). Bỏ L và cap, chỉ giữ **U110** thì thắng 9/10, +0.24 %, p = 0.049, và tốt hơn từ mốc 100 s (+0.45 %).
3. **Quét b trên pla33810 bsc_10_03: b = 1.05 là tốt nhất rõ ràng** (9/10, +0.44 %, p = 0.004), tốt hơn hẳn b = 1.10 đã chỉnh trên pla85900. Hiệu ứng giảm đơn điệu khi b tăng. LU105 chạy gấp ~1.9 lần số gen của base (3 074 so với 1 640).
4. **Tái lập Round 1 → Round 2 (p33 bsc_10_03, cùng seed):** LU110 giống hệt ở 8/10 seed; base giống hệt ở 7/10 seed, lệch tối đa 0.53 % (seed 6) do tải máy và giới hạn thời gian. Nhiễu này cùng cỡ hiệu ứng cần đo, nên cần đủ 10 seed và không nên tin kết luận từ 1 run.

## Chẩn đoán cấu trúc lời giải (trung bình 10 seed, từ file `.sol`)

| Nhóm | Config | Số thành phố | Số items | Tải / capacity | Profit/weight |
|---|---|---:|---:|---:|---:|
| p85 unc | base | 58 972 | 472 639 | 55.5 % | 1.273 |
| p85 unc | LU110 | **54 214** | 506 449 | 63.4 % | **1.087** |
| p33 unc | base | 22 883 | 188 121 | 57.0 % | 1.237 |
| p33 unc | LU110 | **21 589** | 197 653 | 62.4 % | **1.111** |
| p85 usw | base / LU110 | 51 547 / 50 206 | 428 709 / 447 332 | 54.9 / 57.3 % | 0.578 / 0.551 |
| p33 usw | base / LU110 | 20 516 / 20 324 | 173 621 / 177 920 | 56.5 / 57.9 % | 0.572 / 0.559 |
| p33 cap | base | 5 618 | 40 397 | 99.9 % | 1.261 |
| p33 cap | LU110 | **3 322** | 32 303 | 100 % | 1.209 |
| p33 cap | U110 | 5 836 | 40 569 | 100 % | 1.263 |
| p33 bsc_10_03 | base / LU110 / LU105 | 24 960 / 25 065 / 25 040 | ~250 k | 81.1–81.5 % | 1.200 (cả ba) |

- **unc/usw:** LU đóng route sớm hơn (ít thành phố hơn 2–8 %), nên packer phải lấp đầy bằng nhiều items có tỉ lệ profit/weight thấp hơn. Điều này khớp với giả thuyết r bị ước lượng quá cao: base chỉ dùng khoảng 55 % capacity, tức lấy một phần nhỏ items, trong khi r giả định lấy hết. Ở p85 unc seed 1, 5 652/5 795 route có r lúc đóng nằm trong khoảng 1.05–1.2, tức route bị cắt ngay khi chạm b.
- **capacity chặt:** `--rwt-cap` cắt 78 % route (69 978/90 245 ant ở seed 1), tour chỉ còn 59 % số thành phố. U110 giữ nguyên cấu trúc, có thêm một ít thành phố và chạy gấp ~2.4 lần số gen.
- **bsc_10_03:** cấu trúc lời giải gần như không đổi giữa các config. Lợi ích của LU105 nhiều khả năng đến từ việc construction rẻ hơn, nên chạy được gấp ~1.9 lần số gen (3 074 so với 1 640) trong cùng 900 s, chứ không đến từ lời giải có hình dạng khác.

## Hệ quả cho thiết kế

- RWT hiện chỉ có lợi trên **bsc time-binding**. Cần một trong hai: (a) bật theo loại instance (LU cho bsc, U-only cho capacity-binding, tắt cho unc), hoặc (b) tính r theo lượng items thực sự được pack thay vì lấy hết.
- Việc tiếp theo: thử LU105 (và b < 1.05, ví dụ 1.02) trên pla85900 bsc_10_03; thử U-only trên các instance bsc_01 khác.
