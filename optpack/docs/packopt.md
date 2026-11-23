# Tối ưu thời gian Greedy Packing cho Large-scale Thief Orienteering Problem (ThOP)

## Tóm tắt

Với một tour cố định gồm `k` cạnh và `m` items nằm trên tour, Greedy Packing thường:

1. Tính score của các items.
2. Sắp xếp theo score giảm dần.
3. Thử thêm từng item nếu không vượt capacity và giới hạn thời gian.

Nếu mỗi lần thử lại mô phỏng toàn bộ tour, độ phức tạp cho một packing attempt là:

\[
O(m\log m+mk).
\]

Có bốn hướng tăng tốc đáng ưu tiên:

1. **Chỉ đánh giá phần suffix bị ảnh hưởng**, không mô phỏng lại tour từ đầu.
2. **Sử dụng lower/upper bounds để kiểm tra feasibility** mà không phải đánh giá chính xác tất cả items.
3. **Gộp các cạnh có cùng trọng lượng thành những đoạn**, giúp exact evaluation phụ thuộc vào số vị trí có selected items thay vì số cạnh.
4. **Giảm overhead sorting/scoring và cấp phát bộ nhớ**, đặc biệt khi gọi Greedy Packing nhiều lần trong ACO.

Các hướng 1–3 có thể giữ nguyên quyết định chọn items của greedy (với cùng thứ tự xét và xử lý sai số floating-point nhất quán). Hướng giới hạn top-`L` thay đổi heuristic và có thể thay đổi chất lượng nghiệm.

---

## 1. Ký hiệu và công thức thời gian

| Ký hiệu | Ý nghĩa |
|---|---|
| `k` | Số cạnh trong tour cố định, đánh số `0, ..., k-1` |
| `m` | Số items thuộc các cities trên tour |
| `P` | Số packing attempts |
| `r` | Vị trí city chứa item đang thử; item tác động lên cạnh `r` trở đi |
| `d_i` | Độ dài cạnh `i` |
| `q_i` | Trọng lượng đã mang trên cạnh `i` trước khi thử item mới |
| `w` | Trọng lượng item mới |
| `W` | Sức chứa knapsack |
| `T_max` | Giới hạn thời gian |
| `v_max, v_min` | Vận tốc lớn nhất và nhỏ nhất, với `v_min > 0` |
| `lambda` | `(v_max - v_min) / W` |
| `s` | Số vị trí city phân biệt hiện có selected items |
| `a` | Số items phải thực hiện exact evaluation sau khi lọc bằng bounds |

Mô hình tốc độ:

\[
v(q)=v_{\max}-\lambda q,\qquad
\lambda=\frac{v_{\max}-v_{\min}}{W}.
\]

Thời gian tour:

\[
T=\sum_{i=0}^{k-1}\frac{d_i}{v_{\max}-\lambda q_i}.
\]

Nếu thêm item nặng `w` tại vị trí `r`, phần thời gian tăng là:

\[
\boxed{\Delta T(r,w)=\sum_{i=r}^{k-1}d_i
\left[\frac{1}{v_{\max}-\lambda(q_i+w)}
-\frac{1}{v_{\max}-\lambda q_i}\right].}
\]

Dạng tính toán tương đương:

\[
\boxed{\Delta T(r,w)=\sum_{i=r}^{k-1}
\frac{d_i\lambda w}{(v_{\max}-\lambda q_i)
(v_{\max}-\lambda(q_i+w))}.}
\]

Công thức chỉ dùng khi `currentWeight + w <= W`; khi đó mẫu số dương.

---

## 2. Baseline và nút thắt thời gian

### 2.1. Greedy nguyên bản

```cpp
for (const auto& item : sortedItems) {
    if (currentWeight + item.weight > capacity)
        continue;

    selected[item.id] = true;
    double newTime = evaluateTourTime(); // O(k)

    if (newTime > timeLimit)
        selected[item.id] = false;
    else
        currentTime = newTime;
}
```

| Công đoạn | Chi phí |
|---|---:|
| Score item | `O(m)` |
| Sort theo score | `O(m log m)` |
| Kiểm tra feasibility cho từng item | `O(mk)` worst-case |
| **Một packing attempt** | **`O(m log m + mk)`** |
| `P` attempts | **`O(P(m log m + mk))`** |

Ở large-scale ThOP, việc tính lại thời gian nhiều lần mới thường là nút thắt chính, không phải phép tính score đơn lẻ. Cần profile để xác nhận trong từng implementation.

### 2.2. Tối ưu chính xác 1: Chỉ tính suffix của item

Items tại vị trí `r` không ảnh hưởng thời gian ở các cạnh trước `r`.

```cpp
// q[i] là trọng lượng hiện tại trên cạnh i.
double marginalTime(int r, double w) {
    double dt = 0.0;
    for (int i = r; i < k; ++i) {
        double speed = vmax - lambda * q[i];
        double drop = lambda * w;
        dt += d[i] * drop / (speed * (speed - drop));
    }
    return dt;
}
```

Chi phí mỗi thử nghiệm:

\[
\boxed{O(k-r)}.
\]

Worst-case vẫn là `O(k)`, nhưng item ở cuối tour chỉ ảnh hưởng ít cạnh.

---

## 3. Tối ưu chính xác 2: Bounds `O(1)` cho marginal time

### 3.1. Xây dựng cận

Tính suffix distance một lần:

\[
D_r=\sum_{i=r}^{k-1}d_i,
\qquad D_k=0.
\]

Đặt:

- `q_r`: trọng lượng trên cạnh `r` trước khi thêm item.
- `q_total`: tổng trọng lượng items đã chọn.
- `w`: trọng lượng item đang thử.

Với bài toán chỉ *lấy thêm* items (trọng lượng không âm):

\[
q_r\le q_i\le q_{\mathrm{total}}\quad\text{với mọi } i\ge r.
\]

Vì hàm

\[
f(q;w)=\frac{\lambda w}{(v_{\max}-\lambda q)
(v_{\max}-\lambda(q+w))}
\]

không giảm theo `q` trên miền hợp lệ, ta có:

\[
\boxed{
LB(r,w)=\frac{\lambda w D_r}
{(v_{\max}-\lambda q_r)(v_{\max}-\lambda(q_r+w))}
}
\]

\[
\boxed{
UB(r,w)=\frac{\lambda w D_r}
{(v_{\max}-\lambda q_{\mathrm{total}})
(v_{\max}-\lambda(q_{\mathrm{total}}+w))}
}
\]

và bảo đảm:

\[
LB(r,w)\le\Delta T(r,w)\le UB(r,w).
\]

Cả hai cận là **cận hợp lệ**, không phải xấp xỉ Taylor. Sau khi đã có `D_r`, `q_r` và `q_total`, thời gian tính cận là `O(1)`.

Để duy trì `q_r`, có thể dùng Fenwick Tree theo vị trí city:

- Truy vấn `q_r`: `O(log k)`.
- Cập nhật trọng lượng khi nhận item: `O(log k)`.

Một lựa chọn cận dưới thô hơn là đặt `q_r = 0`, khi đó tính cận không cần Fenwick nhưng lọc kém hiệu quả hơn.

### 3.2. Quy tắc accept/reject

Nếu thời gian hiện tại `T` được biết *chính xác*:

- `T + UB <= T_max`: chấp nhận item ngay (sau khi kiểm tra capacity).
- `T + LB > T_max`: loại item ngay.
- Ngược lại: tính chính xác `DeltaT`.

**Không được** cộng thẳng một bound vào `T` rồi tiếp tục coi `T` là thời gian thực tế.

### 3.3. Duy trì interval thời gian nếu chấp nhận chỉ bằng bound

Đặt:

\[
T_{\mathrm{lower}}\le T_{\mathrm{actual}}\le T_{\mathrm{upper}}.
\]

Khởi tạo tour rỗng:

\[
T_{\mathrm{lower}}=T_{\mathrm{upper}}
=\sum_i\frac{d_i}{v_{\max}}.
\]

Để xử lý item mới:

1. Nếu `T_upper + UB <= T_max`, chấp nhận và cập nhật:

   \[
   T_{\mathrm{lower}}\gets T_{\mathrm{lower}}+LB,
   \qquad
   T_{\mathrm{upper}}\gets T_{\mathrm{upper}}+UB.
   \]

2. Nếu `T_lower + LB > T_max`, loại ngay.
3. Nếu không thể kết luận, tính lại `T_actual` chính xác, sau đó dùng exact `DeltaT` để quyết định và đặt lại interval thành một giá trị chính xác.

**Điều kiện quan trọng:** `LB, UB` phải dùng các trọng lượng hiện tại, trước khi thử item, và chỉ áp dụng cho fixed tour có tốc độ giảm khi trọng lượng tăng. Trong cài đặt floating-point, nên có tolerance bảo thủ để tránh chấp nhận nhầm near-boundary.

### 3.4. Độ phức tạp

Với `a` items phải exact evaluation:

- Dựng suffix distance: `O(k)`.
- `m` lần bounds: `O(m)` nếu biết `q_r`, hoặc `O(m log k)` nếu truy vấn Fenwick.
- Exact evaluation: `O(ak)` worst-case khi vẫn duyệt từng cạnh.

Tổng (chưa tính sorting):

\[
O(k+m\log k+ak).
\]

Worst-case `a=m`, nhưng thực tế có thể nhỏ hơn nhiều.

---

## 4. Tối ưu chính xác 3: Gộp các đoạn có cùng trọng lượng

### 4.1. Ý tưởng

Một tour có thể đi qua rất nhiều cities, nhưng knapsack chỉ thay đổi trọng lượng ở các cities có selected items.

Nếu trọng lượng trên các cạnh từ `a` tới `b-1` không đổi bằng `q`, thì:

\[
T_{a:b}=\frac{\sum_{i=a}^{b-1}d_i}
{v_{\max}-\lambda q}.
\]

Với suffix distance:

\[
\sum_{i=a}^{b-1}d_i=D_a-D_b,
\]

nên:

\[
\boxed{T_{a:b}=\frac{D_a-D_b}{v_{\max}-\lambda q}.}
\]

Nhờ đó, tính exact time theo các **đoạn có trọng lượng không đổi**, thay vì từng cạnh.

### 4.2. Cấu trúc dữ liệu

- `suffixDistance[k+1]`: tổng khoảng cách còn lại, tiền xử lý `O(k)`.
- `std::map<int, double> cityLoad`: chỉ lưu các vị trí city đang có tổng trọng lượng selected items dương.
- Fenwick Tree: duy trì tổng trọng lượng theo vị trí để truy vấn `q_r`.

Gọi `s` là số city positions có selected items, `s_r` là số city positions như thế nằm sau `r`.

Một phép exact marginal time mất:

\[
\boxed{O(\log k+s_r)}
\]

bao gồm truy vấn Fenwick để lấy `q_r` và duyệt các đoạn. Cập nhật accepted item mất `O(log k)` cho Fenwick và `O(log s)` cho ordered map.

Nếu `s \ll k`, lợi ích lớn; nếu gần mọi city có selected items (`s \approx k`), lợi ích giảm.

### 4.3. Hàm C++ tính exact marginal time theo đoạn

Giả định `cityLoad` lưu các vị trí `0..k-1` của những city hiện có items được chọn, và `weightAtR` đã bao gồm các items hiện có tại `r`:

```cpp
#include <map>
#include <vector>

// suffix.size() == k + 1, suffix[k] == 0.
double exactMarginalTimeBySegments(
    int r,
    double itemWeight,
    double weightAtR,
    double vmax,
    double lambda,
    const std::vector<double>& suffix,
    const std::map<int, double>& cityLoad
) {
    const int k = static_cast<int>(suffix.size()) - 1;
    double delta = 0.0;
    double q = weightAtR;
    int pos = r;

    // Chỉ cần các thay đổi trọng lượng SAU r.
    auto it = cityLoad.upper_bound(r);

    while (pos < k) {
        const int next = (it == cityLoad.end()) ? k : it->first;
        const double distance = suffix[pos] - suffix[next];
        const double speed = vmax - lambda * q;
        const double loss = lambda * itemWeight;

        delta += distance * loss / (speed * (speed - loss));
        pos = next;

        if (it != cityLoad.end()) {
            q += it->second;
            ++it;
        }
    }
    return delta;
}
```

Điều kiện gọi: `currentWeight + itemWeight <= capacity`, `v_min > 0`, `r` là vị trí hợp lệ. Trường hợp một city có nhiều items, cập nhật `cityLoad[r]` bằng tổng weight các items đã chọn ở city đó.

### 4.4. Exact total tour time theo đoạn

Có thể tính `T_actual` bằng cách duyệt `cityLoad` từ đầu tour rồi cộng thời gian của từng đoạn có trọng lượng không đổi, thay vì duyệt `k` cạnh. Độ phức tạp là `O(s+1)` nếu đã duy trì ordered map.

---

## 5. Tối ưu Scoring và Sorting

### 5.1. Chuyển score sang log-space

Với score randomized greedy:

\[
s_j=\frac{p_j^{\theta}}{w_j^{\delta}D_j^{\gamma}},
\]

với `p_j > 0`, `w_j > 0`, `D_j > 0`, so sánh tương đương bằng:

\[
\boxed{\log s_j=
\theta\log p_j-\delta\log w_j-\gamma\log D_j.}
\]

Precompute `log(profit)`, `log(weight)` và `log(suffixDistance)` khi dữ liệu tương ứng không đổi. Điều này loại bỏ nhiều phép `pow` trong mỗi packing attempt, nhưng không thay đổi Big-O. Cần quy ước rõ cho trường hợp có giá trị 0 và tie-breaking nếu muốn giữ thứ tự tuyệt đối ổn định.

### 5.2. Giảm số lần sorting

- Nếu cần duyệt **toàn bộ** greedy list, dùng `std::sort`: `O(m log m)`.
- Nếu chấp nhận chỉ xét top-`L` candidates: `std::nth_element` chọn top-`L` trong thời gian **trung bình** `O(m)`, rồi sort top-`L`: `O(L log L)`.

\[
\boxed{O(m+L\log L)}\quad\text{(trung bình, top-`L`)}.
\]

**Quan trọng:** Chỉ xét top-`L` thay đổi thuật toán và không bảo đảm cùng packing plan hoặc cùng profit như greedy đầy đủ.

### 5.3. Tổ chức bộ nhớ

- Chỉ thu thập items nằm trên tour hiện tại: `m <= M`.
- Dùng CSR (city-to-items) hoặc arrays liên tục theo thành phần để truy cập cache-friendly.
- Tái sử dụng `vector` tạm theo thread qua nhiều packing attempts.
- Tránh `std::map` nếu performance profiling cho thấy allocations là nút thắt; có thể dùng danh sách sorted selected-city positions kết hợp Fenwick Tree, tùy kiểu cập nhật.
- Cache `suffixDistance`, `cityPosition`, và dữ liệu `log` có thể tái sử dụng.

---

## 6. Fast Greedy Packing: Pseudocode tích hợp

```text
FAST_GREEDY_PACKING(tour, items):
    suffixDistance = buildSuffixDistance(tour)       // O(k)
    sortedItems = sortByOriginalGreedyScore(items)   // O(m log m)

    currentWeight = 0
    emptyTime = suffixDistance[0] / vmax
    timeLower = emptyTime
    timeUpper = emptyTime

    cityLoad = empty ordered map
    weightBIT = empty Fenwick tree
    selected = empty packing plan

    for item in sortedItems:
        if currentWeight + item.weight > capacity:
            continue

        r = item.cityPosition
        w = item.weight
        q_r = weightBIT.prefixSum(r)

        LB = marginalLowerBound(r, w, q_r)
        UB = marginalUpperBound(r, w, currentWeight)

        if timeUpper + UB <= timeLimit:
            acceptItem(item, selected, cityLoad, weightBIT)
            currentWeight += w
            timeLower += LB
            timeUpper += UB
            continue

        if timeLower + LB > timeLimit:
            continue

        // Trạng thái interval chưa đủ để kết luận:
        actualTime = exactTimeBySegments(cityLoad, suffixDistance)
        timeLower = actualTime
        timeUpper = actualTime

        if actualTime + LB > timeLimit:
            continue

        delta = exactMarginalTimeBySegments(
            r, w, weightBIT.prefixSum(r),
            vmax, lambda, suffixDistance, cityLoad)

        if actualTime + delta <= timeLimit:
            acceptItem(item, selected, cityLoad, weightBIT)
            currentWeight += w
            timeLower = actualTime + delta
            timeUpper = actualTime + delta

    return selected
```

**Nhất quán trạng thái:** `acceptItem` phải cập nhật cả `cityLoad` và `weightBIT`; các hàm bound và exact phải luôn được gọi với packing hiện tại *trước khi thử* item mới. Trong triển khai thực tế, `timeLower/timeUpper` cần được cập nhật có biên an toàn số học.

---

## 7. Độ phức tạp sau tối ưu

Giả sử:

- `a` items phải exact evaluation sau cận.
- `s` là chặn trên số positions đang có selected items trong quá trình greedy.
- Duy trì Fenwick Tree và ordered map.

| Thành phần | Độ phức tạp |
|---|---:|
| Suffix distance | `O(k)` |
| Scoring + sorting | `O(m log m)` |
| Bounds + truy vấn cumulative weight | `O(m log k)` |
| Exact marginal evaluation theo selected-city segments | `O(as)` (cộng overhead tìm vị trí) |
| Exact state refresh khi cần | `O(as)` worst-case theo `s` |
| Accepted item updates | `O(m log k)` upper bound |
| **Tổng một attempt** | **`O(k + m log m + m log k + as)`** |

Trong trường hợp xấu `a=m`, `s=k`, vẫn có thể là `O(mk)`; không nên quảng cáo đây là thuật toán exact worst-case `O(m log m)`.

Nếu `a \ll m` và `s \ll k`, mức giảm số bước xử lý có thể rất lớn.

Ví dụ minh họa *không phải benchmark*:

- `k=100,000` edges, `m=1,000,000` items.
- Mô phỏng `k` cạnh mỗi item: worst-case khoảng `10^11` phép xử lý cạnh.
- Khi `a=10,000` và `s=500`, phần exact theo đoạn chỉ cần cỡ `a*s=5*10^6` lượt xử lý đoạn, chưa tính sorting, Fenwick và overhead khác.

Để chứng minh tăng tốc thực sự, cần đo wall-clock time trên cùng instances và cùng compiler flags.

---

## 8. Thứ tự triển khai và kiểm thử

### Giai đoạn A — Tối ưu nhưng giữ nguyên output

1. Cache suffix distances theo tour.
2. Thay `evaluateTourTime` toàn bộ bằng exact suffix delta.
3. Thêm `LB/UB` để accept/reject nhanh, không gọi full simulation khi đã đủ kết luận.
4. Duy trì interval `timeLower/timeUpper` khi nhận item từ cận.
5. Thay exact suffix scan bằng selected-city segment scan.
6. Tối ưu scoring/log-space và tái sử dụng buffers.

### Giai đoạn B — Thay đổi heuristic có kiểm soát

7. Chọn top-`L` nếu cần speed-up hơn, đánh giá mức giảm profit.
8. Adaptive packing attempts và adaptive candidate count.
9. Kết hợp Add/Drop/Swap hoặc city-aware repair sau greedy.

### Benchmark để xác minh

Ghi nhận tối thiểu:

- `packing_time_ms`.
- `score_time_ms`, `sort_time_ms`, `feasibility_time_ms`.
- `number_of_bound_accepts`, `number_of_bound_rejects`.
- `number_of_exact_evaluations`.
- `selected_city_count`.
- Số items được chọn, profit, total weight, exact travel time.
- Peak memory và tỷ lệ packing time trên tổng thời gian ACO.

Đối với mỗi instance/seed/tour, so sánh bản gốc và bản tối ưu với **cùng thứ tự items**. Kiểm tra tính khả thi bằng một evaluator độc lập tính đúng công thức travel time trên toàn tour; đối chiếu profit, total weight, selected bitset và time trong sai số chấp nhận được. Khi khác biệt xảy ra, kiểm tra first-diverging-item để tìm nguyên nhân.

---

## 9. Kết luận

Với Greedy Packing cho large-scale ThOP, tôi đề xuất ưu tiên:

\[
\boxed{
\text{Suffix distance}
\to\text{Bound filtering}
\to\text{Segment-based exact evaluation}
\to\text{Score/sort optimizations}.
}
\]

Điểm mạnh của cách tiếp cận này là tập trung giảm chi phí **feasibility evaluation**, thường là thao tác lặp nhiều nhất khi chọn items. Các bounds giúp tránh exact evaluation ở trường hợp rõ ràng; khi cần chính xác, segment-based evaluation chỉ duyệt những nơi trọng lượng thực sự thay đổi.

Đây là hướng hợp lý để tối ưu C++ Greedy Packing trước khi chuyển sang heuristic phức tạp hơn hoặc dữ liệu xấp xỉ có rủi ro về feasibility.
