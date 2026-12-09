# E6: chẩn đoán giá thời gian λ_T và tiềm năng thành phố R_j, offline (06/12/2026)

Thuộc kế hoạch `docs/experiment_plan.md`, mục E6. Công thức lấy từ `docs/gecco2027_plan.md` C2.2.

## Kết luận

**NO-GO cho C2.1** (port module Lagrange sang `opt-ver-2`). Theo luật của plan, trong bài C2 chỉ còn là RWT-B (E1).

| Chỉ số (35 lời giải) | Trung vị | Khoảng | Số file có \|ρ\| ≥ 0.3 |
|---|---:|---|---:|
| **M2:** ρ(R_j, vị trí chuẩn hóa trên route) | +0.104 | −0.259 … +0.548 | 4/35 |
| ρ(R_j, j có phải station) | +0.036 | −0.100 … +0.312 | 1/35 |
| *Đối chứng:* ρ(−d(j, đích), vị trí) | +0.282 | −0.642 … +0.696 | 21/35 |
| *Đối chứng:* ρ(−d(j, đích), station) | +0.088 | −0.371 … +0.428 | 5/35 |
| ρ(R0_j = Σ(p − λ_W·w)⁺, station), tức chỉ giá trị item | +0.003 | −0.021 … +0.012 | 0/35 |
| **ρ(R_j, station) trong cùng một nhóm khoảng cách tới đích** | **+0.029** | −0.010 … +0.077 | 0/35 |

**Đọc bảng:**

1. **Ngưỡng GO (|ρ| ≥ 0.3, đúng hướng) gần như không đạt.** Chỉ 5/35 file đạt, tất cả là lời giải *typical* trên bsc. Không có file best hay polished nào đạt.
2. **Ngay cả ở 5 file đó, R_j không thêm thông tin gì.**
   - Đối chứng chỉ dùng khoảng cách tới đích `−d(j, đích)` luôn cho |ρ| **lớn hơn** R_j.
   - R_j tương quan với vị trí chỉ vì nó chứa số hạng `−λ_T·w·γ·d(j, đích)`.
   - Khi cố định khoảng cách tới đích (tính ρ trong từng nhóm ngũ phân vị của d), ρ(R_j, station) chỉ còn **+0.03**.
3. **Chiều tương quan không ổn định.** ρ(R, vị trí) đổi dấu giữa các seed của cùng một instance, ví dụ p85usw từ −0.23 đến +0.15. Lý do: tour của ACO không nhất thiết tiến dần về đích. Có tour đi qua vùng gần đích từ sớm, cũng như đối chứng `−d` đổi dấu (−0.64 … +0.70).
4. **Giá trị item (R0) gần như không liên quan gì đến việc thành phố nào là station** (|ρ| ≤ 0.02). Trên unc/usw, 98–99.9 % thành phố có R_j > 0. Thành phố bị bỏ khỏi route vì ngân sách thời gian đã hết tại vị trí của nó trên tour, không phải vì hàng ở đó kém.

**Ý nghĩa:** chất lượng lời giải không bị giới hạn bởi "chọn thành phố có giá trị". R_j chỉ dẫn kiến về gần đích, và ACO đã có thông tin này qua khoảng cách. Phần còn thiếu nằm ở **thứ tự station có tính tải**. Đó chính là điều E3 (C1) đã chứng minh, với khoảng +1 %.

## Thiết lập

- **Script:** `e6_lambda.py`, Python + numpy/scipy. Không sửa C++, chạy hết 35 file trong khoảng 10 s.
- **Đầu vào: 35 lời giải trên 7 nhóm** (p33 bsc/unc/usw/cap, p85 bsc/unc/usw):
  - `best`: 7 file, `results/rwt_generic/best_sol/`;
  - `polished`: 7 file, `results/e3_polish_offline/best_sol/`;
  - `typical`: 21 file, `results/e3_polish_offline/inputs/typical/`.
- **Tính toán** (theo C2.2; detour giống `src/esaco/lagrange/lagrange.cpp`):
  - route `A = 1 + station + n`;
  - `G[s] = ν·Σ_{r≥s} d_r / v_r²`;
  - `λ̂_T` = trung vị `p/(w·G[s(k)])` trên q = 50 item biên;
  - `λ_W` = trung vị `p/w` của 50 item rẻ nhất nếu W ≥ 0.99·C, ngược lại bằng 0;
  - `γ` = trung vị `G[s] / d(A[s], đích)`;
  - `detour_j` = `d(a,j) + d(j,b) − d(a,b)`, với a, b là 2 láng giềng gần nhất (bỏ đích);
  - `R_j = Σ_k max(0, p_k − λ_T·w_k·γ·d(j, đích) − λ_W·w_k) − λ_T·detour_j / v_max`.
- **Kiểm tra:** T/maxTime tính ra khớp với các số đã báo cáo trước đó, ví dụ p33b best 0.999597 (E3.md §2.3: 99.96 %) và p33cap polished 0.973527 (E3: 97.353 %).
- **Đại lượng khác:**
  - λ̂_T ổn định giữa best, polished và typical của cùng instance (p33b khoảng 2.0, p85b khoảng 2.6). Nhóm cap có λ_W = 1.1, λ_T khoảng 0.6.
  - Nghĩa là λ_T **ước lượng được** một cách ổn định. Chỉ có R_j suy ra từ nó là không mang thông tin.

## File

| File | Nội dung |
|---|---|
| `e6_lambda.py` | Tính λ_T, λ_W, γ, R_j, các Spearman và đối chứng |
| `e6.txt` | Kết quả từng file |
| `e6.csv` | Kết quả dạng bảng |
