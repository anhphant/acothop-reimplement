# pla85900_10_03: ESACO vs ACO++ trên **cùng source hiện tại** (2 seed, 900s/case)

Raw: `summary.csv` (local + remote). 12/12 case `rc=0`, `recovered=0`.

| instance | seed | ESACO (`--esaco 1/1/1`) | ACO++ (`--esaco 0/0/0`) | Δ | gen |
|---|---:|---:|---:|---:|---:|
| bsc | 10 | 648,686,833 | 648,686,833 | 0 | 2 / 2 |
| bsc | 11 | 598,782,454 | 598,782,454 | 0 | 2 / 2 |
| unc | 10 | 244,072,028 | 244,072,028 | 0 | 2 / 2 |
| unc | 11 | **257,591,852** | 257,581,855 | **+9,997 (+0.0039%)** | 2 / 2 |
| usw | 10 | 219,185,481 | 219,185,481 | 0 | 2 / 2 |
| usw | 11 | 216,824,818 | 216,824,818 | 0 | 2 / 2 |

**W/T/L = 1 / 5 / 0**. Mean ESACO 364,190,577.7 vs ACO++ 364,188,911.5 → chênh +1,666 (~0.00046%), do hoàn toàn từ 1 case `unc/seed11`.

## Kết luận

1. **ESACO gần như không đổi chất lượng** trên pla85900 với 2 seed này: 5/6 cặp bằng hệt, 1 cặp hơn 0.0039% (9.997/257 triệu — nằm trong nhiễu). Không có case nào thua.
2. Runtime/generation tương đương (ESACO 903–959s, ACO++ 902–959s; cùng 2 gen). Cơ chế S1/S2/S3 không tạo khác biệt đo được ở scale này với budget 900s — chỉ đủ 2 generation.
3. **Đối chiếu với thí nghiệm trước đó** (`fixed vs origin`, seed 10): bsc fixed/ESACO = 648,686,833, origin (HEAD `ea8bb14`) = 494,367,325 → +31.22%. Ở đây ESACO và ACO++ **cùng source** cho cùng 648,686,833. Vậy +31% hôm trước đến từ **các thay đổi source** (packing an toàn hơn + tour/pheromone), **không phải** cơ chế ESACO.
4. Điều này nhất quán với kết quả pla33810 trước đó (mean gap +0.22%, phân bố đối xứng, chưa có ý nghĩa thống kê). ESACO cần thêm seed/budget lớn hơn để kết luận; packing/tour optimization có tác động lớn hơn nhiều.
