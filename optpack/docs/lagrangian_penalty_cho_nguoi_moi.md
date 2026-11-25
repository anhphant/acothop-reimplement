# Lagrangian Penalty — giải thích từ con số 0

> Tài liệu này dành cho người **chưa biết gì** về tối ưu hóa. Không cần nhớ công thức, chỉ cần đọc theo thứ tự.
> Phần lý thuyết sâu hơn và danh sách paper nằm ở [`lagrangian_penalty_ThOP_references.md`](lagrangian_penalty_ThOP_references.md).

---

## 0. Ý tưởng trong một câu

> **Thay vì cấm vi phạm một giới hạn, ta "bán" tài nguyên đó với một mức giá. Ai dùng nhiều thì trả nhiều.**
> Mức giá đó gọi là **nhân tử Lagrange**, ký hiệu **λ** (đọc là "lam-đa").

Chỉ vậy thôi. Mọi thứ phía dưới là giải thích tại sao ý tưởng này hữu ích và dùng nó thế nào.

---

## 1. Câu chuyện đời thường: đi chợ với cái balo

Bạn đi chợ với một cái balo chỉ chịu được **8 kg**. Ở chợ có 4 món hàng, mỗi món mang lại một "lợi ích" (profit):

| Món | Lợi ích $p$ | Nặng $w$ (kg) | Lợi ích / kg |
|---|---|---|---|
| A | 10 | 5 | 2.00 |
| B | 7 | 4 | 1.75 |
| C | 5 | 3 | 1.67 |
| D | 2 | 1 | 2.00 |

**Bài toán:** chọn món nào để tổng lợi ích lớn nhất mà tổng cân nặng ≤ 8 kg?

Đây chính là **bài toán cái túi (Knapsack Problem)** — trái tim của phần *packing* trong ThOP.

Thử hết các cách thì đáp án tốt nhất là **A + C**: nặng 8 kg, lợi ích **15**.

Có 2 thành phần ta cần phân biệt:

- **Hàm mục tiêu** — cái muốn làm to nhất: *tổng lợi ích*.
- **Ràng buộc** — luật không được phá: *tổng cân nặng ≤ 8*.

Cái khó nằm ở ràng buộc: món này chọn hay không lại phụ thuộc món kia đã chiếm bao nhiêu chỗ. Các món "đánh nhau" để giành chỗ trong balo.

---

## 2. Mẹo của Lagrange: biến luật cấm thành phí

Giả sử chủ chợ nói: *"Không giới hạn gì cả, nhưng mỗi kg bạn mang ra phải trả **λ** đồng."*

Bây giờ mỗi món có một **điểm đã điều chỉnh**:

$$
\text{điểm}_k = p_k - \lambda \cdot w_k
\quad = \quad \text{lợi ích} - \text{tiền phí cân nặng}
$$

Và quy tắc chọn trở nên **cực kỳ đơn giản**:

> **Món nào có điểm dương thì lấy, điểm âm thì bỏ.**

Không cần so sánh món này với món kia nữa — mỗi món tự quyết định độc lập. Đó là lý do kỹ thuật này mạnh: **một bài toán rối rắm được tách thành nhiều quyết định nhỏ dễ dàng.**

Để ý: $p_k - \lambda w_k > 0 \iff p_k / w_k > \lambda$. Tức là **λ đóng vai trò một "ngưỡng hiệu quả"**: chỉ lấy món nào mang lại hơn λ lợi ích trên mỗi kg.

---

## 3. Thử với các mức giá khác nhau

| λ (giá/kg) | Điểm A | Điểm B | Điểm C | Điểm D | Chọn | Tổng kg | Hợp lệ? |
|---|---|---|---|---|---|---|---|
| 0 | 10 | 7 | 5 | 2 | A B C D | 13 | ❌ quá nặng |
| 1.0 | 5 | 3 | 2 | 1 | A B C D | 13 | ❌ quá nặng |
| 1.7 | 1.5 | 0.2 | −0.1 | 0.3 | A B D | 10 | ❌ quá nặng |
| 1.8 | 1.0 | −0.2 | −0.4 | 0.2 | A D | 6 | ✅ (lợi ích 12) |
| 2.5 | −2.5 | −3 | −2.5 | −0.5 | không gì | 0 | ✅ (lợi ích 0) |

Bài học rút ra:

1. **Giá quá rẻ (λ nhỏ)** → tham lam lấy hết → vi phạm giới hạn.
2. **Giá quá đắt (λ lớn)** → không dám lấy gì → lãng phí balo.
3. **Giá vừa phải** → lựa chọn gần với đáp án tốt.

Giống hệt **thị trường**: khi cầu vượt cung thì tăng giá, khi hàng ế thì giảm giá.

Nhưng chú ý: ở λ = 1.8 ta được **A + D = 12**, chưa bằng đáp án tốt nhất **15**. Vì món hàng không cắt nhỏ được (lấy cả món hoặc không), nhiều khi **không có mức giá nào cho ra đúng đáp án tối ưu**. Khoảng chênh này gọi là **duality gap**. Vì vậy trong thực tế:

> Lagrangian penalty thường dùng để **định hướng / xếp hạng**, sau đó có một bước "sửa" (ví dụ greedy lấp chỗ trống còn lại: thêm C vào A+D? nặng 9 > 8, không được; nhưng một greedy tốt hơn sẽ thử thay D bằng C → A+C = 15).

---

## 4. Món quà bonus: cận trên (upper bound)

Có một tính chất đẹp: với **bất kỳ** λ ≥ 0,

$$
g(\lambda) = \underbrace{\sum_k \max(0,\; p_k - \lambda w_k)}_{\text{tổng điểm dương}} \;+\; \lambda \cdot W
$$

luôn **lớn hơn hoặc bằng** đáp án tối ưu thật.

Tại sao? Hãy hình dung: phần $\lambda W$ là "tiền hoàn lại" cho 8 kg mà bạn được phép mang. Nếu bạn chọn đúng tập hợp lệ thì phí bạn trả ≤ tiền được hoàn → bạn không bao giờ bị lỗ so với lợi ích thật. Vậy giá trị Lagrange không bao giờ thấp hơn đáp án thật.

Thử với ví dụ ($W = 8$):

| λ | Tổng điểm dương | $+\lambda W$ | $g(\lambda)$ |
|---|---|---|---|
| 1.70 | 1.5 + 0.2 + 0.3 = 2.0 | 13.6 | 15.6 |
| **1.75** | 1.25 + 0 + 0.25 = 1.5 | 14.0 | **15.5** |
| 1.80 | 1.0 + 0.2 = 1.2 | 14.4 | 15.6 |
| 2.00 | 0 | 16.0 | 16.0 |

Tối ưu thật = **15**, cận trên tốt nhất = **15.5**. Không cần thử hết mọi tổ hợp, ta đã biết chắc *"không thể nào được hơn 15.5"*. Đây là **Lagrangian relaxation** — dùng nhiều trong các thuật toán chính xác (branch-and-bound) để biết khi nào dừng tìm kiếm.

> Tìm λ làm $g(\lambda)$ nhỏ nhất gọi là giải **bài toán đối ngẫu (dual problem)**.

---

## 5. Tìm λ tự động: "điều chỉnh giá theo thị trường"

Thay vì đoán λ, ta có thể lặp:

$$
\lambda_{\text{mới}} = \max\Big(0,\; \lambda_{\text{cũ}} + \text{bước} \times (\text{tổng kg đã chọn} - W)\Big)
$$

- Chọn quá nặng → $(\text{kg} - W) > 0$ → **tăng giá**.
- Chọn quá nhẹ → $(\text{kg} - W) < 0$ → **giảm giá**.

Ví dụ, bước = 0.1, bắt đầu λ = 1.0:

| Vòng | λ | Chọn | kg | kg − W | λ tiếp theo |
|---|---|---|---|---|---|
| 1 | 1.00 | ABCD | 13 | +5 | 1.50 |
| 2 | 1.50 | ABCD | 13 | +5 | 2.00 |
| 3 | 2.00 | (A, D điểm = 0) không gì | 0 | −8 | 1.20 |
| 4 | 1.20 | ABCD | 13 | +5 | 1.70 |
| … | … | … | … | … | dao động quanh ~1.75 |

Phương pháp này gọi là **subgradient method**. Thực tế người ta giảm dần "bước" để λ hội tụ thay vì nhảy qua nhảy lại.

---

## 6. Áp vào ThOP: thêm một "tài nguyên" nữa là thời gian

Trong ThOP (Thief Orienteering Problem), tên trộm có **hai** giới hạn:

1. **Balo**: tổng cân nặng ≤ $W$.
2. **Thời gian**: phải về đích trước $T_{\max}$.

Và có một điểm oái oăm: **mang càng nặng thì đi càng chậm**:

$$
v(q) = v_{\max} - \frac{v_{\max} - v_{\min}}{W}\, q
$$

Vậy một món đồ không chỉ "tốn chỗ" trong balo mà còn **tốn thời gian** — và tốn bao nhiêu thời gian phụ thuộc vào việc **phải vác nó đi bao xa**.

Áp dụng đúng mẹo cũ: định giá cả hai tài nguyên.

$$
\boxed{\;s_k = p_k \;-\; \lambda_W\, w_k \;-\; \lambda_T\, \Delta T_k\;}
$$

| Ký hiệu | Nghĩa đời thường |
|---|---|
| $p_k$ | lợi ích của món $k$ |
| $\lambda_W$ | giá mỗi kg chỗ trong balo |
| $w_k$ | cân nặng món $k$ |
| $\lambda_T$ | giá mỗi đơn vị thời gian |
| $\Delta T_k$ | thời gian bị chậm thêm nếu nhặt món $k$ |

### Ví dụ nhỏ

Hai món X và Y **giống hệt nhau**: $p = 10$, $w = 4$. Khác biệt duy nhất:

- X nằm ở **thành phố đầu tour** → phải vác gần hết hành trình → giả sử $\Delta T_X = 20$.
- Y nằm ở **thành phố gần cuối** → chỉ vác một đoạn ngắn → $\Delta T_Y = 1$.

Với $\lambda_W = 1$, $\lambda_T = 0.3$:

- $s_X = 10 - 4 - 0.3 \times 20 = 0$
- $s_Y = 10 - 4 - 0.3 \times 1 = 5.7$

→ Y được ưu tiên hơn hẳn, dù nhìn tỉ lệ lợi ích/kg thì hai món như nhau. Đây là thứ mà một score kiểu "chỉ $p/w$" **không nhìn thấy**.

### Vì sao trong ThOP đây chỉ là "heuristic", không phải lý thuyết chặt?

Ở ví dụ balo (mục 3–4), mỗi món tự quyết định độc lập được vì chi phí của nó (λ·w) **không phụ thuộc món khác**.

Trong ThOP thì không: $\Delta T_k$ phụ thuộc vào **balo đã nặng bao nhiêu** khi đi qua mỗi đoạn đường (balo càng nặng, thêm 1 kg càng làm chậm nhiều hơn). Nên $\Delta T_k$ chỉ là **ước lượng**, và $s_k$ là một **điểm định hướng lấy cảm hứng từ Lagrange** — rất hữu ích để xếp hạng, nhưng **không** đảm bảo cận trên như mục 4. Quyết định cuối cùng vẫn phải kiểm tra bằng thời gian và cân nặng thật.

---

## 7. Dùng ở đâu trong hướng nghiên cứu ACO-ThOP?

**(a) Xếp hạng item khi packing.** Greedy packing sắp item theo score giảm dần rồi nhặt dần. Dùng $s_k$ làm score giúp ưu tiên món "đáng tiền" khi đã tính cả chi phí vác.

**(b) Đánh giá "tiềm năng" của một thành phố khi kiến xây tour.** Thay vì nhìn tổng profit thô của thành phố $j$, đề xuất:

$$
R_j = \max_{\substack{S \subseteq I(j)\\ w(S) \le B}} \Big[\, p(S) - \lambda_W\, w(S) - \lambda_T\, \widehat{\Delta T}(S) \,\Big]
$$

Đọc bằng lời: *"Nếu ghé thành phố $j$ và chọn khôn ngoan một nhóm đồ ở đó, sau khi trừ tiền chỗ balo và tiền thời gian, thì lời được tối đa bao nhiêu?"* Thành phố có $R_j$ cao là thành phố đáng ghé, kể cả khi tổng profit thô của nó không quá cao.

---

## 8. Những chỗ dễ nhầm

- ⚠️ **Hai chữ "lambda" khác nhau.** Trong [`packopt.md`](packopt.md), `lambda = (v_max - v_min)/W` là **độ dốc giảm tốc độ** theo cân nặng — một hằng số vật lý của bài toán. Còn $\lambda_W, \lambda_T$ trong tài liệu này là **giá phạt** mà ta tự chọn. Không liên quan nhau. Trong `src/esaco/daemon_actions/optional.cpp`, `lambda = 0.05` lại là tham số λ-branching của ACO — cũng không phải penalty.
- **λ phải ≥ 0.** Giá âm nghĩa là thưởng cho việc dùng nhiều tài nguyên — vô nghĩa.
- **Điểm $s_k$ không phải lời giải.** Nó chỉ bảo "nên ưu tiên ai". Luôn kiểm tra lại ràng buộc thật.
- **Đơn vị.** $p$, $w$ và $\Delta T$ có đơn vị khác nhau; λ chính là "tỉ giá quy đổi". Đổi instance (profit lớn hơn 100 lần chẳng hạn) thì λ tốt cũng phải đổi theo — nên chuẩn hóa hoặc điều chỉnh λ thích nghi.
- **Relaxation ≠ penalty heuristic.** Relaxation (mục 4) cho cận trên có chứng minh. Penalty heuristic (mục 6–7) chỉ là điểm định hướng. Viết paper cần gọi đúng tên.

---

## 9. Từ điển nhanh

| Thuật ngữ | Nghĩa đơn giản |
|---|---|
| Hàm mục tiêu (objective) | Thứ muốn tối đa/tối thiểu (tổng lợi ích) |
| Ràng buộc (constraint) | Luật không được phá (balo ≤ W, thời gian ≤ T_max) |
| Nhân tử Lagrange (λ, multiplier) | Giá phạt cho mỗi đơn vị tài nguyên |
| Penalty / phạt | Trừ điểm khi dùng tài nguyên |
| Relaxation / nới lỏng | Bỏ luật cứng, thay bằng phí → bài toán dễ hơn |
| Upper bound / cận trên | Con số mà đáp án thật chắc chắn không vượt qua |
| Dual problem / bài toán đối ngẫu | Tìm λ cho cận trên chặt nhất |
| Duality gap | Khoảng chênh giữa cận trên tốt nhất và đáp án thật |
| Subgradient method | Cách chỉnh λ lặp đi lặp lại: dùng lố thì tăng giá, dùng thiếu thì giảm |

---

## 10. Tóm tắt 5 dòng

1. Bài toán có giới hạn tài nguyên thì khó vì các lựa chọn "giành nhau" tài nguyên.
2. Lagrange: gắn **giá λ** cho tài nguyên, trừ vào lợi ích → mỗi lựa chọn tự quyết độc lập.
3. λ quá thấp → vi phạm; λ quá cao → bỏ phí; chỉnh λ như chỉnh giá thị trường.
4. Với bài toán "đẹp" (chi phí cộng dồn), cách này còn cho **cận trên** đáp án tối ưu.
5. Trong ThOP, thời gian phụ thuộc cân nặng nên ta dùng $s_k = p_k - \lambda_W w_k - \lambda_T \Delta T_k$ như **điểm xếp hạng thông minh**, rồi luôn kiểm tra lại bằng mô phỏng thật.
