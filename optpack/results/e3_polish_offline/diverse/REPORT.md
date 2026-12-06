# E3-diverse: kiểm tra tính đúng của polish trên 83 instance đa dạng (04/12/2026)

Bổ sung cho `../REPORT.md`. Ở đó E3 chỉ được kiểm trên 7 nhóm pla33810/pla85900 cỡ lớn. Ở đây mục tiêu là **chắc chắn tool đúng** trên mọi loại instance, và xem gain thay đổi thế nào theo từng chiều của bài toán.

## Kết luận

**Tool đúng trên cả 83 instance.** Không vi phạm bất biến nào trong 190 lượt chạy.

| Kiểm tra | Kết quả |
|---|---|
| Lỗi tool (crash, không ra kết quả) | **0** / 190 |
| Đầu ra infeasible theo `thop_check.py` (khi đầu vào feasible) | **0** |
| Profit của tool ≠ profit của checker | **0** |
| \|T_tool − T_checker\| > 1e-6 (tương đối) | **0** |
| Profit giảm sau polish (P1 < P0) | **0** |
| Route-LS làm T tăng | **0** |
| `-DSLS_VERIFY`: T/tải/vị trí cập nhật dần sai so với tính lại từ đầu, hoặc route sau LS không còn là hoán vị của đầu vào | **0** trên **25 447** lần kiểm. Sai số tích lũy lớn nhất 1.05e-14 |
| **Vét cạn** (eil51, pr107: 24 instance): sau route-LS, còn bước Or-opt-1/2/3 hoặc 2-opt nào giảm T không? | **24/24 PASS**. Đã thử toàn bộ 241–57 889 bước mỗi instance, không bước nào cải thiện |

Trường hợp duy nhất infeasible là `pla7397_01_bsc_01_01`. Ở đó **chính đầu vào từ solver** đã infeasible, vì instance **không có lời giải khả thi** (xem "Phát hiện phụ"). Tool giữ nguyên đầu vào, không thêm gì.

## Bộ instance

- **Chọn phân tầng** (`gen_inputs.py`, danh sách trong `instances.json`):
  - 8 họ TSP: eil51, pr107, a280, dsj1000, d2103, pla7397, d15112, pla33810, tức từ 51 đến 33 810 thành phố.
  - Với mỗi họ: 3 loại KP (bsc/unc/usw) × 3 mức capacity (01/05/10). Item factor (01/03/05/10) và mức thời gian (01/02/03) được xoay vòng.
  - Thêm 3 instance capacity `inf` (vmin = vmax, tức **vận tốc không phụ thuộc tải**) cho 4 họ nhỏ.
  - Tổng **83 instance**. `pla33810_03_bsc_05_02` không có trong bộ dữ liệu.
- **Đầu vào:** lời giải của `opt-ver-2` hiện tại (HEAD, cờ mặc định, seed 1), chạy ngắn: 200 gen cho họ nhỏ, 25 gen cho pla33810.
  - **Lưu ý:** các đầu vào này kém hơn nhiều so với lời giải sau 900 s, nên **độ lớn gain ở đây không so được** với `../REPORT.md` (khoảng +1 % trên lời giải 900 s). Bộ này dùng để kiểm *tính đúng* và *nơi polish có tác dụng*.
- **Config:**
  - `full`;
  - `noLS` (chỉ refill);
  - `lsonly_fullnbh` (chỉ route-LS, k = 100, L = 1e5, tức neighbourhood đầy đủ trên instance nhỏ). Config này dùng cho phép vét cạn.
- Binary: `build/polish_verify.exe` (`-DSLS_VERIFY`). Kết quả số giống hệt bản thường (đã so trên `p33usw_s5_A`).

## Gain theo từng chiều (config full)

| Họ TSP | n | trung vị | TB | max | tăng | T giảm nhờ LS (trung vị) | T/maxTime của đầu vào (trung vị) |
|---|---:|---:|---:|---:|---:|---:|---:|
| eil51 | 12 | +0.000 | +0.000 | +0.000 | 0/12 | 0.00 % | 99.72 % |
| pr107 | 12 | +0.012 | +0.416 | +2.771 | 6/12 | 0.34 % | 99.91 % |
| a280 | 12 | +0.435 | +0.817 | +2.414 | 11/12 | 0.98 % | 99.95 % |
| dsj1000 | 12 | +0.396 | +1.134 | +4.613 | 9/12 | 3.51 % | 99.98 % |
| d2103 | 9 | +0.000 | +0.118 | +0.897 | 4/9 | 8.91 % | 33.41 % |
| pla7397 | 9 | +1.494 | +5.068 | +26.006 | 8/9 | 0.75 % | 100.00 % |
| d15112 | 9 | +0.005 | +1.181 | +7.659 | 7/9 | 4.88 % | 87.57 % |
| pla33810 | 8 | +4.278 | +6.973 | +17.507 | 8/8 | 1.86 % | 100.00 % |

| Loại KP | n | trung vị | TB | tăng |
|---|---:|---:|---:|---:|
| bsc | 27 | +0.029 | +1.093 | 18/27 |
| unc | 28 | +0.213 | +2.620 | 20/28 |
| usw | 28 | +0.179 | +1.378 | 15/28 |

| Capacity | n | trung vị | TB | tăng |
|---|---:|---:|---:|---:|
| 01 | 24 | +0.088 | +0.940 | 15/24 |
| 05 | 23 | +0.289 | +2.843 | 17/23 |
| 10 | 24 | +0.318 | +1.883 | 16/24 |
| inf (vmin = vmax) | 12 | +0.000 | +0.695 | 5/12 |

- **Toàn bộ:** 53/83 instance tăng, 30 instance gain = 0. Không instance nào giảm.
- Gain `noLS` có trung vị +0.000 % ở mọi họ. Kết luận của `../REPORT.md` vẫn đúng: **gain đến từ route-LS**.
- Thời gian polish: trung vị 72 ms, lâu nhất 11.9 s.

## Vì sao 30 instance không tăng (gain = 0, hoặc dưới 0.05 %)

Mọi trường hợp đều có lý do hợp lệ và đều khớp với cơ chế của C1:

| Lý do | Instance | Giải thích |
|---|---|---|
| **Route đã tối ưu cục bộ** (instance nhỏ) | 12/12 eil51; 4 instance pr107; a280_05_usw_01_01 | Sau 200 gen, ACO + 2-opt đã tìm được route mà route-LS không giảm được T (eil51: giảm 0.00 %). Có thể giảm vài phần nghìn T nhưng chưa đủ để thêm một item nào |
| **Bị chặn bởi sức chứa, không phải thời gian** | d2103 ×6, d15112 ×6, pr107_03_bsc_05_02 | W/cap = 99.95–100 %, trong khi T chỉ dùng 9–98 % maxTime. Route-LS vẫn giảm T 1.4–12 %, nhưng túi đã đầy nên không dùng được. Giống nhóm `p33cap` trong E3 |
| **Đã lấy hết mọi item** (`inf`, vmin = vmax) | dsj1000 inf ×3, eil51/pr107 inf | Không còn item nào để thêm. Ví dụ dsj1000 inf: 998 station, T chỉ 6.5 % maxTime |
| **Instance không có lời giải khả thi** | pla7397_01_bsc_01_01 | Xem bên dưới |

Không có trường hợp nào polish bỏ lỡ cơ hội rõ ràng. Riêng các instance bị chặn bởi sức chứa cần refill (iii) (đổi item), đây là phần chưa làm.

## Phát hiện phụ: một số instance pla7397 không có lời giải khả thi

Với `pla7397_*_01_01` (time level 01), **chỉ riêng việc đi thẳng từ start tới dest** đã mất:

| Instance | Đi thẳng / maxTime |
|---|---:|
| pla7397_01_bsc_01_01 | **245.5 %** |
| pla7397_01_unc_01_01 | **190.5 %** |
| pla7397_01_usw_01_01 | **340.3 %** |
| pla7397_03_usw_01_01 | **113.9 %** |
| (các item factor khác) | 18.8 – 68.3 % |

Bốn instance này **không có lời giải khả thi nào**. Solver trả về route rỗng (0 item) nhưng vẫn vi phạm thời gian. **Cần loại chúng khỏi bộ benchmark của bài**, hoặc báo cáo riêng. Nên kiểm tra tương tự cho d15112, pla33810 và pla85900 trước khi chạy thí nghiệm chính (E2/E8).

## Thay đổi code trong đợt này

- `ls/station_ls.cpp`:
  - thêm `-DSLS_VERIFY` (kiểm tính nhất quán sau mỗi bước LS, và kiểm route sau LS là hoán vị của đầu vào);
  - **sửa refill (ii) khi ν = 0** (vmin = vmax): trước đây không tính được λ nên bỏ qua việc chèn thành phố, nay đặt λ = 0. Đầu ra của 7 nhóm trong `../REPORT.md` không đổi, vì ở đó ν > 0.
- `tools/polish_main.cpp`: in dòng `VERIFY,...` khi build với `-DSLS_VERIFY`.
- E0 vẫn đạt 6/6 (solver không đổi).

## File

| File | Vai trò |
|---|---|
| `gen_inputs.py` | Chọn instance (`instances.json`), sinh `.sol` đầu vào bằng opt-ver-2 |
| `run_diverse.py` | Chạy polish (bản verify), `thop_check` đầu vào và đầu ra, vét cạn trên eil51/pr107 → `diverse.csv` |
| `brute_ls_check.py` | Kiểm tối ưu cục bộ bằng vét cạn, viết bằng Python, độc lập với C++ |
| `analyze_diverse.py` | Các bất biến + bảng gain |
| `out/*.log`, `out/*.sol` | Log và lời giải từng lượt chạy |
