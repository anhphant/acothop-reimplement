# Packing Potential kiểu Lagrange cho ACO-ThOP: công thức và các bước cài đặt

> Tài liệu này đi kèm *lagrangian_penalty_ThOP_references.md*. Nội dung gồm: công thức đã chỉnh (4 điểm sửa), cách ước lượng multiplier, các bước cài vào code `experiments-esaco-opt` và kế hoạch thực nghiệm.
> **Lưu ý:** $R_j$ là một **heuristic dẫn hướng** lấy cảm hứng từ Lagrange, không phải cận đối ngẫu. Lời giải cuối cùng luôn được đánh giá bằng `pack()` với hàm mục tiêu và ràng buộc thật của ThOP.

---

## 1. Ký hiệu

| Ký hiệu | Ý nghĩa |
|---|---|
| $n,\ M$ | số thành phố, tổng số item |
| $I(j)$ | tập item tại thành phố $j$ |
| $p_k,\ w_k$ | profit và trọng lượng của item $k$ |
| $W,\ T_{\max}$ | capacity, giới hạn thời gian |
| $v_{\max},\ v_{\min}$ | tốc độ lớn nhất và nhỏ nhất |
| $\nu=\dfrac{v_{\max}-v_{\min}}{W}$ | độ giảm tốc độ trên một đơn vị trọng lượng |
| $v(q)=v_{\max}-\nu q$ | tốc độ khi đang chở tải $q$ |
| $d_{ij}$ | khoảng cách (`CEIL_2D`) |
| $t$ | đích (thành phố $n$) |
| $\pi^\*,\ z^\*$ | tour và packing của kiến tốt nhất ở thế hệ trước |
| $\lambda_W,\ \lambda_T\ge 0$ | multiplier của capacity và thời gian |

---

## 2. Mô hình thời gian

Với tour cố định $\pi$ và các trạm (thành phố có nhặt item) $s=1..a$ theo thứ tự đi:

$$
T(\pi,z)=\sum_{s=1}^{a}\frac{d_s}{v_{\max}-\nu W_{s-1}},\qquad W_s=\sum_{r\le s}\ \sum_{k\in I(r)} w_k z_k
$$

trong đó $d_s$ là khoảng cách từ trạm $s-1$ (hoặc điểm xuất phát) đến trạm $s$, đoạn cuối kết thúc tại đích.

**Tính chất cần dùng:** $W_s$ tuyến tính theo $z$, còn $x\mapsto 1/(v_{\max}-\nu x)$ là hàm lồi và tăng. Do đó $T$ **lồi** theo $z$ trên miền nới lỏng liên tục. Hệ quả là tiếp tuyến (đạo hàm tại tải hiện tại) luôn cho **cận dưới** của thời gian tăng thêm.

---

## 3. Thời gian tăng thêm khi nhặt item $k$ tại thành phố $j$

Gọi $D_j$ là quãng đường **mang item từ $j$ đến đích theo tour thật**, $W_j^-$ là tải ngay trước $j$, và $W_{\text{tot}}$ là tải cuối cùng.

### 3.1 Cận dưới và cận trên chính xác (đang dùng trong `packing.cpp`)

$$
\underbrace{\frac{\text{detour}_j}{s_1}+\frac{\nu\,w_k\,D_j}{s_1^{2}}}_{\Delta T^{\text{LB}}}
\ \le\ \Delta T_k\ \le\
\underbrace{\frac{\text{detour}_j}{s_{\min}}+\frac{\nu\,w_k\,D_j}{s_{\min}^{2}}}_{\Delta T^{\text{UB}}}
$$

với $s_1=v_{\max}-\nu W_j^-$ và $s_{\min}=v_{\max}-\nu\,(W_{\text{tot}}+w_k)$.

Cả hai cận suy ra từ đẳng thức $\dfrac1{s-x}-\dfrac1s=\dfrac{x}{s(s-x)}$ cùng tính đơn điệu của tốc độ dọc theo tour.

### 3.2 Xấp xỉ dùng khi xây tour (chưa biết tour thật)

Lúc xây tour, kiến chưa biết $D_j$, $W_j^-$ hay detour thật, nên thay bằng các ước lượng sau.

**Quãng đường mang item.** Theo bất đẳng thức tam giác thì $d_{jt}\le D_j$, nên dùng thẳng $d_{jt}$ sẽ đánh giá thấp chi phí. Ta nhân thêm một hệ số hiệu chỉnh:

$$
\hat D_j=\kappa\, d_{jt},\qquad
\kappa=\operatorname{median}_{j\in\text{trạm}(\pi^\*)}\frac{D_j(\pi^\*)}{d_{jt}}\quad(\kappa\ge1)
$$

**Tải tham chiếu.** $\bar W$ là tải trung bình trên các trạm của $(\pi^\*,z^\*)$. Thế hệ đầu tiên lấy $\bar W=0$. Tốc độ tham chiếu là:

$$
\bar s=v_{\max}-\nu\bar W
$$

**Detour tĩnh.** Lấy chi phí chèn $j$ vào giữa hai láng giềng gần nhất $a=nn_1(j)$ và $b=nn_2(j)$:

$$
\widehat{\text{detour}}_j=d_{aj}+d_{jb}-d_{ab}\ \ (\ge0)
$$

Biến thể phụ thuộc trạng thái kiến (O(1) mỗi bước): khi kiến đang ở $i$ và xét $j$, dùng $\widehat{\text{detour}}_{ij}=d_{ij}+d_{jt}-d_{it}$.

**Thời gian tăng thêm do mang item** (theo tiếp tuyến tại $\bar W$):

$$
\boxed{\ \widehat{\Delta T}_k=\frac{\nu\,w_k\,\hat D_j}{\bar s^{\,2}}\ }
$$

---

## 4. Score của item và Packing Potential của thành phố

### 4.1 Score của item (dạng hiệu)

$$
\boxed{\ s_k=p_k-\lambda_W\,w_k-\lambda_T\,\widehat{\Delta T}_k\ }
$$

### 4.2 Packing Potential (đã thêm chi phí cố định detour)

$$
R_j=\max\!\left(0,\ \max_{\substack{S\subseteq I(j)\\ w(S)\le B}}\ \sum_{k\in S}s_k\ -\ \lambda_T\,\frac{\widehat{\text{detour}}_j}{\bar s}\right)
$$

**Rút gọn.** Khi $B\ge w(I(j))$, điều luôn đúng với các instance pla vì mỗi thành phố có khoảng 10 item với tổng trọng lượng rất nhỏ so với $W$, bài knapsack con có lời giải đóng:

$$
\boxed{\ R_j=\max\!\left(0,\ \sum_{k\in I(j)}\max(0,s_k)\ -\ \lambda_T\,\frac{\widehat{\text{detour}}_j}{\bar s}\right)\ }
$$

Chi phí tính là $O(|I(j)|)$. Nếu $B<w(I(j))$, dùng greedy cục bộ theo $s_k/w_k$, tốn $O(|I(j)|\log|I(j)|)$.

**Vì sao dùng dạng hiệu mà không dùng tỉ số?** Hiệu cộng gộp được lên cấp thành phố, còn tỉ số thì không. Bên trong `pack()` vẫn nên giữ sort theo tỉ số $p/\Delta T$ (hoặc $p^\theta/(w^\delta d^\gamma)$), vì với một tài nguyên chặt thì đó là greedy đúng cho knapsack.

---

## 5. Ước lượng multiplier

### 5.1 Xác định ràng buộc nào đang chặt (complementary slackness)

Từ lời giải tốt nhất $(\pi^\*,z^\*)$, tính hai mức sử dụng tài nguyên:

$$
u_T=\frac{T(\pi^\*,z^\*)}{T_{\max}},\qquad u_W=\frac{w(z^\*)}{W}
$$

| Trường hợp | Kết luận |
|---|---|
| $u_T\ge 0.99$ và $u_W<0.95$ | chặt về thời gian: $\lambda_W=0$ |
| $u_W\ge 0.99$ và $u_T<0.95$ | chặt về capacity: $\lambda_T=0$ |
| cả hai $\ge 0.99$ | cập nhật cả hai |
| cả hai $<0.95$ | $\lambda_W=\lambda_T=0$ (thiếu item) |

Số đo trên repo: pla7397 và pla33810 thuộc trường hợp chặt về thời gian; dsj1000_01_bsc_01_01 thuộc trường hợp chặt về capacity.

### 5.2 Giá biên (không dùng subgradient nguyên bản)

Lời giải greedy luôn khả thi ($T\le T_{\max}$), nên bước subgradient $\lambda_T\leftarrow\lambda_T+\alpha\,(T-T_{\max})$ luôn âm và đẩy $\lambda_T$ về 0. Thay vào đó, lấy **giá biên** từ chính lần `pack()` của $\pi^\*$.

Gọi $A_q$ là $q$ item **được nhận cuối cùng** theo thứ tự greedy (mặc định $q=50$). Với mỗi item $k\in A_q$:

$$
\rho^T_k=\frac{p_k}{\Delta T_k},\qquad \Delta T_k=\frac{\nu\,w_k\,D_{j(k)}}{\big(v_{\max}-\nu W^-_{j(k)}\big)^2}
$$

$$
\rho^W_k=\frac{p_k}{w_k}
$$

$$
\lambda_T^{\text{new}}=\operatorname{median}_{k\in A_q}\rho^T_k,\qquad
\lambda_W^{\text{new}}=\operatorname{median}_{k\in A_q}\rho^W_k
$$

Làm mượt theo thời gian, với $\beta\in[0.1,0.3]$:

$$
\lambda\leftarrow(1-\beta)\,\lambda+\beta\,\lambda^{\text{new}}
$$

**Ý nghĩa:** $\lambda_T$ là số profit mà một đơn vị thời gian ở biên quyết định đem lại. Một item có $s_k>0$ là item "đáng giá hơn mức giá biên".

**Lựa chọn khác:** lấy $\rho$ của $q$ item **đầu tiên bị loại vì thời gian**. Giá trị này là cận trên của giá biên, còn cách dùng các item được nhận cuối cho ra cận dưới.

---

## 6. Đưa $R_j$ vào luật chuyển của ACO

$$
\eta_{ij}=\left(\frac{1}{d_{ij}+\varepsilon}\right)^{\alpha_2}\cdot f_j,\qquad
f_j=\left(1+\frac{R_j}{\bar R}\right)^{\alpha_3},\qquad
\bar R=\operatorname{mean}\{R_j:R_j>0\}
$$

$$
P_{ij}=\frac{\tau_{ij}^{\alpha_1}\,\eta_{ij}}{\sum_{l\in N_i}\tau_{il}^{\alpha_1}\,\eta_{il}}
$$

- $f_j$ thay cho `city_factor` hiện tại (vốn dựa trên tổng profit của top-K item).
- Với $\alpha_3=0$, luật chuyển trở về đúng baseline.
- **Tương tác với việc tăng tốc `choose_best_next`:** mẹo "cực đại = thành phố gần nhất chưa thăm" chỉ đúng khi $f_j$ là hằng số. Khi có $R_j$, cần lưu $\max f_j$ cho mỗi ô của grid. Một ô bị bỏ qua nếu

  $$\Big(\tfrac{1}{d_{\min}(\text{ô})+\varepsilon}\Big)^{\alpha_2}\cdot \max f_{\text{ô}}\ \le\ \text{giá trị tốt nhất hiện có}.$$

---

## 7. Các bước cài đặt

### Bước 0: Tiền xử lý (một lần)
1. Gom item theo thành phố dạng CSR. Code đã có `cityItemStart`.
2. Tính $d_{jt}$ cho mọi $j$, và $nn_1(j), nn_2(j)$ từ `grid_knn`. Từ đó tính $\widehat{\text{detour}}_j$.
3. Khởi tạo $\kappa=1$, $\bar W=0$, $\lambda_W=\lambda_T=0$, rồi tính $R_j$ và $f_j$.

### Bước 1: Mỗi thế hệ
```
for generation g:
    1. Kiến xây tour theo P_ij (dùng f_j hiện tại)
    2. LS + pack() cho mỗi kiến (không đổi)
    3. Cập nhật best (π*, z*)
    4. Từ pack(π*):  ghi lại thứ tự item được nhận, D_j, W_j^-   // O(a)
    5. Tính u_T, u_W  -> xác định ràng buộc chặt (mục 5.1)
    6. λ_T, λ_W  <- giá biên + làm mượt (mục 5.2)
    7. κ  <- median D_j / d_jt trên các trạm của π*
       W̄ <- tải trung bình trên các trạm của π*
    8. for j: R_j theo mục 4.2 ; f_j theo mục 6                       // O(M)
    9. Cập nhật pheromone (không đổi)
```

### Bước 2: Những chỗ cần sửa trong code
| File | Thay đổi |
|---|---|
| `packing/packing.cpp` | Thêm tùy chọn ghi thứ tự item được nhận, $D_j$ và $W_j^-$ cho lời giải tốt nhất (đã có `fen`/`fwt` để lấy $D_j$, $W_j^-$ trong $O(\log L)$) |
| `aco.cpp` | Thêm hàm `update_lagrange()` thực hiện bước 1.4–1.8, gọi sau `update_statistics()` |
| `pheromone/pheromone.cpp` | Heuristic `getTotal`/`heuristic_ij` nhân thêm $f_j$ |
| `main.cpp` | Thêm tham số `--lag 0/1`, `--lag-q`, `--lag-beta`, `--lag-detour 0/1`, `--alpha3` |

### Bước 3: Biến thể phụ thuộc trạng thái (chỉ làm nếu bản tĩnh có ích)
Khi kiến ở $i$ với thời gian ước lượng đã dùng là $\hat t$:
- dùng $\widehat{\text{detour}}_{ij}=d_{ij}+d_{jt}-d_{it}$;
- nếu $\hat t+\widehat{\Delta T}_{\text{min}}(j)>T_{\max}$ thì đặt $f_j=1$ (không còn đủ thời gian để nhặt).

Chi phí: $O(1)$ mỗi ứng viên.

---

## 8. Độ phức tạp

| Thành phần | Chi phí |
|---|---|
| Tiền xử lý | $O(M+n)$ |
| Ghi thông tin trong `pack(π*)` | $O(a)$ mỗi thế hệ |
| Cập nhật $\lambda$, $\kappa$, $\bar W$ | $O(q\log q + a)$ |
| Tính lại toàn bộ $R_j$, $f_j$ | $O(M)$ mỗi thế hệ (khoảng 3·10⁵ phép tính ở pla33810, so với khoảng 1 s cho mỗi lần `pack`) |
| Luật chuyển | thêm một phép nhân $f_j$ cho mỗi ứng viên |

---

## 9. Kế hoạch thực nghiệm (ablation)

| Mức | Cấu hình |
|---|---|
| A0 | Baseline ($\alpha_3=0$) |
| A1 | $R_j$ với $\lambda$ cố định ($\lambda_T=$ profit$_{\text{NN}}/T_{\max}$, $\lambda_W=0$), không có detour |
| A2 | A1 với $\lambda$ cập nhật theo giá biên (mục 5.2) |
| A3 | A2 thêm hạng tử $\widehat{\text{detour}}_j$ |
| A4 | A3 với biến thể phụ thuộc trạng thái (mục 7, bước 3) |

- **Instance:** tách thành nhóm chặt về thời gian (pla, usw/bsc_10) và nhóm chặt về capacity (bsc_01).
- **Quét tham số:** $\alpha_3\in\{0.5,1,2\}$, $q\in\{20,50,100\}$, $\beta\in\{0.1,0.3\}$.
- **Đo lường:** 10 seed mỗi instance; dùng CPU-time cố định; báo cáo median, IQR, Wilcoxon signed-rank và A12; ghi số thế hệ và thời gian xây tour mỗi thế hệ.
- **Dự đoán:** cải thiện rõ ở nhóm chặt về thời gian. Ở nhóm chặt về capacity, $R_j$ suy biến về dạng $p-\lambda_W w$ nên ít khác baseline.

---

## 10. Những điều cần nhớ

1. $\widehat{\Delta T}_k$ tính bằng tiếp tuyến là **cận dưới** của thời gian thật (do $T$ lồi), nên $s_k$ thiên về lạc quan. Hệ số $\kappa$ và tải tham chiếu $\bar W$ bù một phần cho sai lệch này.
2. Khi chỉ relax ràng buộc thời gian, $g(\lambda)=\max_z\mathcal L(z,\lambda)$ là cận trên hợp lệ. Nhưng $R_j$ dùng thời gian **xấp xỉ**, nên không dùng được làm cận.
3. Khi $\lambda=0$ và $\alpha_3=0$, thuật toán phải cho kết quả trùng baseline. Đây là phép kiểm tra hồi quy bắt buộc.
4. Nhớ sửa checker trước khi đánh giá: instance pla có chỉ số item bị nhảy cóc.

---

## 11. Tài liệu tham khảo (đã kiểm tra)

1. Thiongane, B., Nagih, A., & Plateau, G. (2006). Lagrangean heuristics combined with reoptimization for the 0–1 bidimensional knapsack problem. *Discrete Applied Mathematics*, 154(15), 2200–2211. https://doi.org/10.1016/j.dam.2005.04.013
2. Chakraborty, S., & Agarwal, Y. K. Solving the team orienteering problem with nonidentical agents: A Lagrangian approach. *Networks*. https://doi.org/10.1002/net.22023
3. Formulations and a Lagrangian relaxation approach for the prize collecting traveling salesman problem. *International Transactions in Operational Research*, 29(2), 729–759. https://doi.org/10.1111/itor.13039
4. Kataoka, S., Yamada, T., & Morito, S. (1998). Minimum directed 1-subtree relaxation for score orienteering problem. *European Journal of Operational Research*, 104(1), 139–153.
5. Fisher, M. L. (1981). The Lagrangian relaxation method for solving integer programming problems. *Management Science*, 27(1), 1–18. https://doi.org/10.1287/mnsc.27.1.1
6. Dezfuli, S., Friggstad, Z., Post, I., & Swamy, C. (2022). Combinatorial algorithms for rooted prize-collecting walks and applications to orienteering and minimum-latency problems. *IPCO 2022*, LNCS 13265, 195–209. arXiv:2111.07414
7. Ramesh, R., Yoon, Y.-S., & Karwan, M. H. (1992). An optimal algorithm for the orienteering tour problem. *INFORMS Journal on Computing*, 4(2), 155–165. https://doi.org/10.1287/ijoc.4.2.155
