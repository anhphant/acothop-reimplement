# Tối ưu tour construction — hướng fix

Bối cảnh đo (`prof.log`, `pla33810_10_bsc_01_01`, `--time-limit 90`, n=33.810 city, 338.080 item, 10 kiến, 8 gen, giờ search 99.1s):

| giai đoạn | thời gian | % search |
|---|---:|---:|
| init (kNN + build_city_nn + UB sort) | 157.4s | trước đồng hồ |
| **tour construction** | **80.3s** | **~81%** |
| pack (knapsack) | 17.7s | ~18% |
| LS (2-opt) | 0.85s | ~1% |

Bottleneck = **tour construction** (`ant.cpp:96-178`), không phải LS. LS rẻ vì `build_city_nn` chạy một lần duy nhất trong init (do `init_from_nn_tour` gọi `ls_run` đầu tiên), các lần LS sau ~20ms/kiến/gen.

## Đường nóng hiện tại

Mỗi bước đi quét 20 NN (`nn_ants`), mỗi candidate gọi `transition_score` → `Pheromone::getTotal` (`pheromone.cpp:161`):

```
getTotal(i,j) = pow(read_dir(i,j), alpha1) * heuristic_ij(i,j)
```

- `read_dir` (`pheromone.cpp:45`) = `nn.find(key(i,j))` — hash `long long` mỗi lần.
- `heuristic_ij` (`pheromone.cpp:8`) = `pow(1/(round(distance)+eps1), alpha2) * city_factor[j]` — 1 `sqrt` + `lround` + 1 `pow`.

Tổng **6.8M lần `getTotal`/gen** (20 × 33.810 × 10), mỗi lần trả 2 `pow` + 1 `sqrt` + 1 hash lookup.

Hệ quả thực nghiệm: `--alpha1 1.0 --alpha2 2.0` (đúng tham số đang chạy) → `pow(x,1.0)` là phép đồng nhất, `pow(x,2.0)` là `x*x`. Cả 2 `pow` đang chạy **vô ích**.

Construction **tăng dần theo gen** (it=1: 3.8s → it=7: 14.5s), nghi do `unordered_map nn` phình mỗi gen (evaporation/deposit materialize thêm cung) làm hash lookup chậm dần.

---

## Hướng fix, xếp theo đòn bẩy

### 1. Bỏ `pow` khi tham số đơn giản [rẻ nhất, làm ngay]

`alpha1=1.0`, `alpha2=2.0`:

```cpp
double getTotal(int i, int j) {
    double phe = read_dir(i, j);
    if (params.alpha1 != 1.0) phe = pow(phe, params.alpha1);
    return phe * heuristic_ij(i, j);
}
double heuristic_ij(int i, int j) {
    if (i == j) return 0.0;
    long int d = (long int)(distance(i, j) + 0.5);
    double base = 1.0 / ((double)d + params.eps1);
    if (params.alpha2 == 2.0) base *= base;
    else if (params.alpha2 != 1.0) base = pow(base, params.alpha2);
    return base * city_factor[j];
}
```

Branch theo tham số chạy một lần/giá trị, nóng nằm ngoài. `ponytail:` chỉ đúng khi alpha nguyên 1/2; giữ nhánh `pow` tổng quát cho mọi alpha khác.

### 2. Cache heuristic NN vào bảng phẳng O(1) [tấn công 81%]

`heuristic_ij(i, knn[i][k])` chỉ phụ thuộc toạ độ + `city_factor`, **hằng sau init**. Precompute một lần:

```cpp
static double nn_heur[MAX_CITIES][MAX_KN];
void compute_heuristic() {
    for (int j = 0; j < n; ++j) {
        // ... city_factor[j] như cũ ...
    }
    for (int i = 0; i < n; ++i)
        for (int k = 0; k < NN_ANTS; ++k)
            nn_heur[i][k] = heuristic_ij(i, knn[i][k]);
}
```

`move_next` (`ant.cpp:114-122`) đổi `transition_score` → `read_dir(i, knn[i][k]) * nn_heur[i][k]` (kết hợp hướng 1). Bỏ hẳn `sqrt` + `lround` + `pow` trong vòng nóng.

### 3. Thay `unordered_map` bằng mảng phẳng theo slot NN [bỏ hash]

`read_dir` hash `long long` 6.8M lần/gen + phình theo gen. Vì ~97% lượt chọn nằm trong 20 NN (ESACO tier-2 hit >0.97), materialize pheromone NN thành mảng định chỉ số:

```cpp
static float nn_phe[MAX_CITIES][MAX_KN];  // phe(i, knn[i][k])
```

- Đọc: O(1) thật, không hash, không cấp phát.
- Ghi (deposit/evaporation): map `j → rank` trong `knn[i]` rồi ghi `nn_phe[i][rank]`. Giữ `unordered_map` chỉ cho cung hiếm ngoài kNN (tier-2/3).

`ponytail:` cần bảng `knn_rank[i][j]` ngược hoặc tìm tuyến tính 20 phần tử khi ghi; ghi hiếm hơn đọc nhiều nên đáng.

### 4. Gộp khởi tạo kNN trùng lặp [giảm init 157s]

Hai khối sort full O(n² log n) y hệt trên cùng n city:

- `ACOinit` kNN (`aco.cpp:149-158`) → `knn[i][j]`
- `build_city_nn` (`ls.cpp:111-131`) → `ls_nn_city[city][i]`

Gộp tính một lần, dùng chung (map city↔position). Cắt ~½ init. `ponytail:` chỉ gộp khi `ls_city_k == NN_ANTS` (mặc định đều 20); nếu khác lấy `max` rồi cắt bớt khi dùng.

### 5. Pack: bỏ repack thừa [~18%]

Mỗi kiến pack 2 lần/gen — phase1 (`optional.cpp:68`) + repack sau LS (`optional.cpp:92`). Khi LS không cải thiện (`post_ls_cost < pre_ls_cost` → revert, `optional.cpp:95-98`) đã có sẵn pack phase1, **bỏ repack**. Chỉ pack lại khi tour thật sự đổi. Kèm: `sort` 338k item/lần (`packing.cpp:139`) và 2 `pow`/item (`packing.cpp:135-136`).

### 6. Fallback `choose_best_next` quét full [nhỏ]

Khi `sum_prob <= 0` (`ant.cpp:132`) fallback quét toàn bộ n city (`ant.cpp:55-59`). Cuối tour nhiều city đã visited → NN cạn → đắt. Ưu tiên active-list (tier-2) trước full scan như ESACO S3.

---

## Thứ tự nên làm

1. **Hướng 1** (bỏ pow) — 1 dòng, không rủi ro, có lời ngay.
2. **Hướng 2** (cache `nn_heur`) — tấn công trực tiếp 81%.
3. **Hướng 4** (gộp kNN init) — cắt 157s init, độc lập, dễ đo.
4. **Hướng 3** (bỏ hash) — làm sau nếu 1+2 chưa đủ.
5. **Hướng 5** (bỏ repack) — rẻ, làm cùng lúc nếu tiện.

Đo lại bằng `[prof]` đã thêm (construction / pack / ls) sau mỗi hướng.

## Ghi chú đo

- Bộ đếm `pack_time`/`ls_time` sẵn ở `optional.cpp:49,67-94`; dòng in `[prof]` ở `optional.cpp` (pack/ls) và `main.cpp` (construction).
- Tắt các `[dbg]` trong `colony.cpp` / `ls.cpp` khi benchmark — I/O `stderr` làm nhiễu số đo.
