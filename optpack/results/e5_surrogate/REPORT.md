# E5: surrogate xếp hạng kiến (C3, 06/12/2026)

Thuộc kế hoạch `docs/experiment_plan.md`, mục E5.

## Kết luận

**NO-GO.** Surrogate trong plan xếp hạng kiến **hoàn hảo**, nhưng **tốn thời gian bằng `pack()` đầy đủ**. Vì vậy dùng nó không tiết kiệm được gì, mà còn làm pack chậm hơn khoảng 1.34×.

| Câu hỏi | Kết quả (360 generation, 2 instance × 3 seed × 60 gen) |
|---|---|
| Top-1 thật nằm trong top-2 của surrogate? (GO: ≥ 95 %) | **100 %** số gen. Top-1 của surrogate trùng top-1 thật ở 100 % số gen |
| Spearman(surrogate, profit thật)? (GO: ≥ 0.8) | **1.000** (trung vị và trung bình) |
| Thời gian surrogate / pack đầy đủ | **0.995** (p33unc03: 0.994; p85bsc03: 0.996) |
| Pack time nếu dùng surrogate cho cả 10 kiến + full cho top-2 | **1.34×** so với hiện tại, tức chậm hơn |

Tiêu chí xếp hạng của plan đạt, nhưng giả định ngầm của E5 thì sai: surrogate phải **rẻ** hơn nhiều so với pack đầy đủ. Lý do surrogate không rẻ hơn:
- Surrogate chỉ bỏ các item cần quét chính xác (suffix sweep).
- Với fast path + cận SDS, nhánh quét chính xác gần như không bao giờ chạy. Surrogate cho **đúng bằng** profit của pack đầy đủ ở 87.6 % số kiến, và lệch rất nhỏ ở phần còn lại.
- Chi phí của `pack()` nằm ở phần duyệt từng item (score, sort, cận, Fenwick), đúng như E4 §2.3 đã chỉ ra. Phần này surrogate vẫn phải làm.

## Có surrogate "miễn phí" nào dùng được không?

Đã thử thêm hai đặc trưng có sẵn, chi phí bằng 0:

| Surrogate | Best trong top-2 | Spearman TB | Profit mất nếu chỉ pack top-2 (TB / max) |
|---|---:|---:|---:|
| `-len`: tour sau LS ngắn hơn thì tốt hơn | 2.2 % | **−0.70** (ngược chiều) | 63 % / 99.9 % |
| `n`: tour nhiều thành phố hơn thì tốt hơn | 46.1 % | 0.77 | 1.5 % / 77 % |

- Cả hai đều xa ngưỡng 95 %. Tour dài hơn (đi qua nhiều thành phố hơn) thường lại có profit **cao hơn**, nên `-len` ngược chiều.
- **Cận trên của lợi ích, kể cả khi có một surrogate miễn phí và hoàn hảo:**
  - pack chỉ còn 0.34× thời gian hiện tại;
  - pack chiếm khoảng 64–68 % thời gian một gen;
  - vậy được khoảng +75 % generation.
- Nhưng theo E4 §5.2, fast path đã cho thêm +20 % generation mà best không đổi. Không có bằng chứng rằng thêm generation sẽ biến thành profit.

## Thiết lập

- **Binary:** `opt-ver-2` (working tree = `a1ae6c2`), build với `-DTOPK_PROBE`:
  `g++ -std=c++17 -O2 -DTOPK_PROBE -Wl,--stack,1073741824 -o build/optv2_topk.exe src/opt-ver-2/main.cpp`.
- **Probe** (`daemon_actions/optional.cpp`, trong `#ifdef TOPK_PROBE`): sau `pack()` đầy đủ của mỗi kiến (tour sau LS), chạy lại `pack()` với `g_pack_approx = true`.
  - Surrogate dùng **cùng một lượt rút RNG** với lần pack đầy đủ: lấy lại `seed` từ trước lần pack, nên θ/δ/γ giống hệt. Trạng thái RNG được khôi phục sau đó, nên run không bị ảnh hưởng.
  - Như vậy surrogate đúng như mô tả trong plan: một lượt greedy, θ/δ/γ cố định, chỉ dùng cận, không quét chính xác. Lưu ý `--ptries` mặc định là 1, nên pack đầy đủ cũng chỉ có một lượt.
  - **Sửa probe cũ:** probe cũ đọc `pre_seq` (chỉ có khi `--prepack 1`), nên chạy với `--prepack 0` thì sai. Probe cũ cũng dùng θ/δ/γ khác lần pack đầy đủ.
  - Code ngoài `#ifdef` không đổi: E0 vẫn trùng 6/6 sau khi sửa.
- **Instance:** `pla85900_10_bsc_10_03` (`p85bsc03`) và `pla33810_10_unc_10_03` (`p33unc03`), đúng như plan.
- **Cờ chung:** `--ants 10 --alpha 1 --beta 2 --rho 0.5 --localsearch 1 --nnants 20 --nnls 20 --prepack 0`, RWT-B mặc định.
- **Chạy:** seed 1–3, `--max-generations 60` (plan ghi 20 gen; chạy 60 gen để xem cả giai đoạn đầu lẫn giai đoạn sau). Local, 6 run song song, mất 3 phút 18 giây.
- **Lưu ý về thời gian đo:** `apx_ms` đo ngay sau lần pack đầy đủ, trên cùng tour, lúc cache đang nóng. Vì vậy con số 0.995 còn **lạc quan** cho surrogate.

## Chi tiết theo nhóm

| Nhóm | Thời gian gen (trung vị) | Pack / gen | Pack đầy đủ / gen | apx / full | apx == full | apx: top-2 / Spearman |
|---|---:|---:|---:|---:|---:|---|
| p33unc03 | 0.43–0.55 s | 66.6–68.4 % | 332 ms | 0.994 | 84.4 % số kiến | 100 % / 1.000 |
| p85bsc03 | 1.25–1.35 s | 63.6–64.6 % | 878 ms | 0.996 | 90.8 % số kiến | 100 % / 1.000 |

Gen 1–20 và 20 gen cuối cho kết quả như nhau: apx vẫn 100 % và 1.000, apx/full nằm trong khoảng 0.989–1.005. Xem `analysis.txt`.

## Ý nghĩa cho plan

1. **Không làm `--surrogate-topk`.** Ở E4 và E5, hướng C3 (tăng tốc `pack()`) đều NO-GO vì cùng một nguyên nhân: chi phí tỉ lệ với số item, và không có cách rẻ nào để bỏ item hoặc bỏ kiến mà vẫn giữ được chất lượng.
2. **Một quan sát có thể đưa vào phần phân tích của bài:** với fast path + cận SDS, greedy "chỉ dùng cận" đã cho đúng lời giải của greedy đầy đủ ở 88 % số kiến, và chi phí của nó bằng greedy đầy đủ. Nói cách khác, nhánh quét chính xác của `pack()` gần như không còn tốn gì.
3. Thời gian dành cho C3 nên chuyển sang **C1** (polish, E8).

## File

| File | Nội dung |
|---|---|
| `run_e5.py` | Chạy 6 run (biến môi trường `GENS`, `SEEDS`; tham số là số tiến trình) |
| `analyze_e5.py` | Top-2 hit, Spearman, profit mất, mô hình chi phí, theo nhóm và theo giai đoạn |
| `analysis.txt` | Đầu ra của `analyze_e5.py` |
| `out/*.err` | Log `[topk]` của từng run |
