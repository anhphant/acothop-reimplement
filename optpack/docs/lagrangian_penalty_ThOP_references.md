# Lagrangian Penalty trong ThOP: Cơ sở lý thuyết và tài liệu tham khảo

## 1. Tổng quan

**Lagrangian penalty** là kỹ thuật kinh điển trong tối ưu tổ hợp, đặc biệt liên quan đến Knapsack Problem, Orienteering Problem và Prize-Collecting Traveling Salesman Problem.

Trong hướng xây dựng **Packing Potential** của thành phố $j$ cho Tour Construction của ACO-ThOP, ta đề xuất:

$$
\boxed{
R_j=\max_{\substack{S\subseteq I(j)\\w(S)\le B}}
\left[p(S)-\lambda_W w(S)-\lambda_T\widehat{\Delta T}(S)\right]
}
$$

Trong đó:

- $I(j)$: tập vật phẩm tại thành phố $j$.
- $S$: tập con vật phẩm được chọn.
- $p(S)=\sum_{k\in S}p_k$: tổng profit của tập $S$.
- $w(S)=\sum_{k\in S}w_k$: tổng trọng lượng.
- $B$: giới hạn sức chứa dùng trong đánh giá cục bộ.
- $\widehat{\Delta T}(S)$: thời gian tăng thêm ước lượng do mang tập item $S$.
- $\lambda_W,\lambda_T\ge0$: hệ số phạt tài nguyên.

> **Lưu ý:** Công thức $R_j$ ở trên là một **đề xuất heuristic áp dụng cho ThOP**, chưa phải công thức được xác nhận xuất hiện nguyên dạng trong các paper dưới đây. Vì vẫn giữ ràng buộc $w(S)\le B$, đây không phải Lagrangian relaxation đầy đủ của ràng buộc sức chứa.

## 2. Các paper đáng tham khảo

### 2.1. Lagrangean heuristics combined with reoptimization for the 0–1 bidimensional knapsack problem

- **Tác giả:** Thiongane, Nagih & Plateau.
- **Năm:** 2006.
- **Tạp chí:** *Discrete Applied Mathematics*.
- **DOI:** https://doi.org/10.1016/j.dam.2005.04.013
- **Liên hệ với ThOP:** Giải thích việc dùng nhân tử Lagrange để tạo ra các profit đã điều chỉnh, chẳng hạn $p_k-\lambda w_k$, trong bài toán knapsack có nhiều ràng buộc; có thể tham khảo cách cập nhật multiplier.

### 2.2. Solving the team orienteering problem with nonidentical agents: A Lagrangian approach

- **Tạp chí:** *Networks*.
- **DOI:** https://doi.org/10.1002/net.22023
- **Liên hệ với ThOP:** Ứng dụng Lagrangian relaxation trong một biến thể Orienteering, nơi thuật toán tối đa hóa reward/profit dưới giới hạn tài nguyên, có thể dùng để tham khảo cách xây cận và phân rã bài toán.

### 2.3. Formulations and a Lagrangian relaxation approach for the prize collecting traveling salesman problem

- **Tạp chí:** *International Transactions in Operational Research*.
- **DOI:** https://doi.org/10.1111/itor.13039
- **Liên hệ với ThOP:** Có thể nghiên cứu cách mô hình hóa việc ghé thăm/bỏ qua thành phố, chi phí di chuyển, reward/penalty và relaxation cho bài toán prize-collecting.

### 2.4. Minimum directed 1-subtree relaxation for score orienteering problem

- **Tạp chí:** *European Journal of Operational Research*.
- **Đường dẫn:** https://www.sciencedirect.com/science/article/pii/S0377221796003098
- **Liên hệ với ThOP:** Tham khảo cấu trúc relaxation dựa trên 1-subtree cho Score Orienteering; liên quan tới ý tưởng phát triển một đại lượng tương tự alpha-nearness nhưng phù hợp với bài toán chọn thành phố để nhận reward.

### 2.5. The Lagrangian Relaxation Method for Solving Integer Programming Problems

- **Tác giả:** Marshall L. Fisher.
- **Năm:** 1981.
- **Tạp chí:** *Management Science*, 27(1), 1–18.
- **DOI:** https://doi.org/10.1287/mnsc.27.1.1
- **PDF tham khảo:** https://www.dep.ufmg.br/old/professores/miranda/OtiComb/lagrange.pdf
- **Liên hệ với ThOP:** Tài liệu nền tảng về Lagrangian relaxation, dual bounds, multipliers và cách chuyển ràng buộc sang hàm mục tiêu.

### 2.6. Combinatorial Algorithms for Rooted Prize-Collecting Walks and Applications to Orienteering and Minimum-Latency Problems

- **ArXiv:** https://arxiv.org/abs/2111.07414
- **Liên hệ với ThOP:** Tham khảo mối liên hệ giữa prize-collecting walks, các bài toán orienteering và kỹ thuật Lagrangian.

## 3. Liên hệ toán học với Packing Phase của ThOP

Giả sử $\pi$ là tour cố định, $z_k\in\{0,1\}$ chỉ việc chọn item $k$.

Bài toán packing:

$$
\max_z\sum_k p_kz_k
$$

với ràng buộc:

$$
\sum_k w_kz_k\le W,\qquad T(\pi,z)\le T_{\max}.
$$

Hàm Lagrangian đối với hai ràng buộc này có dạng:

$$
\begin{aligned}
\mathcal L(z,\lambda_W,\lambda_T)
={}&\sum_kp_kz_k\\
&-\lambda_W\left(\sum_kw_kz_k-W\right)\\
&-\lambda_T\left(T(\pi,z)-T_{\max}\right),
\end{aligned}
$$

với $\lambda_W,\lambda_T\ge0$.

Bỏ các hằng số không phụ thuộc vào $z$, ta thu được phần cần tối đa hóa:

$$
\boxed{
\sum_kp_kz_k
-\lambda_W\sum_kw_kz_k
-\lambda_TT(\pi,z)
}
$$

Diễn giải: **profit trừ đi giá trị tài nguyên tiêu thụ**, khi các tài nguyên được quy đổi thành chi phí thông qua multiplier.

### Vì sao không thể tách đơn giản theo từng item?

Trong ThOP, tốc độ giảm khi tải trọng tăng:

$$
v(q)=v_{\max}-\frac{v_{\max}-v_{\min}}{W}q.
$$

Do đó thời gian $T(\pi,z)$ **không tuyến tính theo các biến lựa chọn item**. Chi phí thêm item $k$ phụ thuộc vào những item khác đã được chọn và vị trí của chúng trong hành trình.

Vì thế, biểu thức item-level:

$$
s_k=p_k-\lambda_Ww_k-\lambda_T\widehat{\Delta T}_k
$$

là một *Lagrangian-inspired score* khi $\widehat{\Delta T}_k$ được tính xấp xỉ; nó không tự động tạo cận Lagrangian chính xác.

## 4. Phân biệt Lagrangian relaxation và penalty heuristic

| Khía cạnh | Lagrangian relaxation | Penalty heuristic cho ThOP |
|---|---|---|
| Mục đích | Tạo bài toán relaxation/cận đối ngẫu | Xếp hạng item hoặc thành phố |
| Ràng buộc | Một số ràng buộc được đưa vào hàm mục tiêu và relax | Có thể vẫn giữ capacity/time feasibility |
| Multipliers | Tối ưu hoặc điều chỉnh theo bài toán đối ngẫu | Có thể cố định, hiệu chỉnh thực nghiệm hoặc thích nghi |
| Tính chính xác | Cận phải dựa trên relaxation hợp lệ | Score chỉ là thông tin định hướng |
| Thời gian trong ThOP | Có thể cần mô hình chính xác hoặc relaxation hợp lệ | Thường dùng marginal-time approximation |

Với bài toán **maximization**, hàm đối ngẫu Lagrangian là:

$$
g(\lambda_W,\lambda_T)
=\max_z\mathcal L(z,\lambda_W,\lambda_T).
$$

Khi relaxation được xây dựng đúng, $g(\lambda_W,\lambda_T)$ là **upper bound** cho optimum khả thi và dual problem tìm:

$$
\min_{\lambda_W,\lambda_T\ge0}g(\lambda_W,\lambda_T).
$$

## 5. Hướng sử dụng cho ACO-ThOP large-scale

Có thể xem $R_j$ là *city-level packing potential* được sử dụng trong Tour Construction, thay cho tổng profit thô của tất cả item tại thành phố.

Quy trình thực dụng:

1. Tiền xử lý danh sách item ứng viên tốt nhất theo profit/weight hoặc các score tính tới carrying time.
2. Dùng local greedy packing nhỏ để xấp xỉ $R_j$, thay vì giải exact knapsack tại mỗi lần lựa chọn.
3. Kết hợp $R_j$ với distance, pheromone và có thể alpha-nearness khi chọn candidate city.
4. Đánh giá cuối cùng bằng objective và feasibility **thực tế** của ThOP, không chỉ bằng score xấp xỉ.
5. Benchmark riêng ảnh hưởng của packing potential, thời gian tiền xử lý và chi phí construction.

**Điểm cần nghiên cứu:** Nếu tính $R_j$ một lần, nó chỉ là tiềm năng theo trạng thái tham chiếu. Nếu muốn phản ánh remaining capacity, remaining time và carrying distance hiện tại, phải cập nhật hoặc xấp xỉ theo trạng thái mỗi ant.

## 6. Thứ tự đọc đề xuất

1. **Thiongane et al. (2006):** Cách dùng adjusted profit và multiplier trong knapsack.
2. **Fisher (1981):** Cơ sở lý thuyết về relaxation và duality.
3. **Team Orienteering — Lagrangian approach:** Cách áp dụng vào bài toán profit có ràng buộc đường đi.
4. **Prize-Collecting TSP — Lagrangian relaxation:** Cách xét lựa chọn ghé thăm hoặc bỏ thành phố.
5. **Minimum directed 1-subtree relaxation:** Hướng phát triển cấu trúc tương tự alpha-nearness.

---

*Tài liệu tổng hợp từ cuộc trao đổi về ThOP. Các liên kết là tài liệu tham khảo cần đối chiếu nội dung gốc trước khi trích dẫn trong một công bố khoa học.*
