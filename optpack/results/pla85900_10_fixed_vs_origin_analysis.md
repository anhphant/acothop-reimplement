# pla85900_10_03: fixed ESACO vs origin (SSH, seed 10, 900s)

Raw: `summary.csv` (remote + local copy), per-run logs in remote `results/pla85900_10_fixed_vs_origin_ssh/`.
Parsed metrics: `pla85900_10_fixed_vs_origin_analysis.csv`.

## 1. Kết quả objective

| instance | origin | esaco_fixed | Δ | Δ% | gen (origin→fixed) |
|---|---:|---:|---:|---:|---|
| bsc_10_03 | 494,367,325 | **648,686,833** | +154,319,508 | **+31.22%** | 2 → 3 |
| unc_10_03 | 244,072,028 | 244,072,028 | 0 | 0.00% | 2 → 3 |
| usw_10_03 | 235,001,902 | 235,001,902 | 0 | 0.00% | 2 → 3 |

Tất cả `rc=0`, `recovered=0` (có `Best objective:` thật trong log, không phải parse dự phòng).

## 2. Thời gian (Runtime = search, KHÔNG gồm init)

| instance | init origin→fixed | gen-1 found-at origin→fixed | tốc độ/gen | pack/gen (fixed) | construction/gen | LS |
|---|---:|---:|---:|---:|---:|---:|
| bsc | 1271 → 852 s | 975 → 423 s | **2.31×** | 475 s | 32.5 s | 0.36 s |
| unc | 903 → 856 s | 927 → 380 s | **2.44×** | 486 s | 41.4 s | 0.29 s |
| usw | 1027 → 865 s | 910 → 440 s | **2.07×** | 461 s | 42.0 s | 0.10 s |

- Generation 1 của fixed xong trong **380–440 s** (search time) so với **910–975 s** của origin → fixed ~**2.3× nhanh hơn mỗi generation**.
- Init fixed cũng nhanh hơn (bsc 1271→852 s; unc 903→856 s; usw 1027→865 s) — phần này đến từ các thay đổi tour/pheromone có sẵn trong working tree, **không** phải packing.
- Với pla85900, **packing chiếm ~93% thời gian search mỗi generation** (~460–486 s / 20 lần pack ≈ 23 s/lần), construction chỉ ~32–42 s, LS <0.5 s. Đây khác với profiling pla33810 trước đó (tour 81%, pack 18%) — ở scale 858.980 item, packing là bottleneck thực sự.

## 3. Giải thích bsc +31%

Fixed tìm được `648,686,833` ngay **generation 1** (t=423 s); origin dừng ở `494,367,325` sau 1 generation (t=975 s). Hai nguyên nhân có thể, **không tách rời được từ thiết kế thí nghiệm này**:

1. **Packing an toàn hơn**: origin dùng lower-bound prune đã bị chứng minh là không an toàn với `lround(sqrt)`/`ceil` (8 false prune tái hiện ở verification) → có thể bỏ item feasible, đặc biệt trên instance `bsc` (profit tỉ lệ weight, dễ bị prune sát容量). Fixed đã xóa prune.
2. **Nhiều generation hơn trong cùng budget**: fixed chạy 3 gen, origin 2 gen → nhiều cơ hội cải thiện.

Với `unc`/`usw`, cả hai bản đều đạt đúng best ở generation 1 và gen 2/3 không cải thiện → objective bằng nhau dù fixed chạy nhanh hơn. Nghĩa là lợi thế tốc độ **chưa** chuyển thành chất lượng trên 2 instance này (search plateau).

## 4. Caveat quan trọng

- `esaco_fixed` = working tree hiện tại (both tour + packing changes) với `--esaco 1/2/3`; `origin` = source HEAD `ea8bb14` với `--esaco 0/0/0`. **Hai binary khác nhau ở cả tour lẫn packing** → không thể quy +31% solely cho packing. Để isolate, chạy lại với `-IncludeCurrentOrigin` (thêm biến thể `origin_current_tree`: source hiện tại + `--esaco 0`).
- Chỉ **1 seed** (10). +31% trên bsc cần thêm seed trước khi khẳng định; unc/usw hòa nhau cho thấy không có degradation hệ thống.
- `time-limit=900s` là soft deadline giữa hai generation; Runtime (930–975 s) vượt 900 do generation cuối chạy quá hạn — bình thường theo thiết kế.

## 5. Kết luận ngắn

Fixed chạy nhanh hơn ~2.3× mỗi generation, init nhanh hơn, không có run nào fail. Chất lượng: bsc +31.22%, unc/usw bằng nhau. Packing là bottleneck trên pla85900; tối ưu packing vì thế có ý nghĩa thực tế ở scale này. Cần thêm seed + biến thể `origin_current_tree` để tách đóng góp của packing khỏi tour.
