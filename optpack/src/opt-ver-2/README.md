# opt-ver-2: những chỗ đã tối ưu

`opt-ver-2` là solver ThOP tốt nhất hiện tại, dùng MMAS + 2-opt + heuristic pack. README này chỉ ra **tối ưu nằm ở file nào, hàm nào, dòng nào**, và mỗi tối ưu được bao nhiêu. Cách build, chạy và luồng tổng thể xem trong [walkthrough.md](walkthrough.md).

Gốc của bản này là `experiments-esaco-opt/src/esaco` (ACO++/ESACO), ghép với heuristic pack nhanh của teacher. Các số liệu đo trên `pla33810_10_*_10_03` và `pla85900_10_bsc_10_03`.

## Tóm tắt

| # | Tối ưu | File | Đổi lời giải? | Tác dụng chính |
|---|---|---|---|---|
| 1 | kNN bằng lưới | `problem/thopproblem.cpp:127` `grid_knn()` | không | thay việc sort O(n² log n) lúc khởi tạo |
| 2 | Chỉ mục kNN ngược (CSR) | `pheromone/pheromone.cpp:62–100` | không | bỏ được `nn_rank()` khi tra pheromone ngược |
| 3 | `choose_best_next` bằng lưới + 128 láng giềng dự phòng | `pheromone/nextgrid.cpp`, `pheromone/pheromone.cpp:397` `best_next()`, `colony/ant.cpp:50` | không | construction trên pla85900: 45–92 s → 0.07–0.12 s mỗi gen |
| 4 | Điểm pack trong không gian log | `packing/packing.cpp:251–273` | không (cùng thứ tự) | bỏ 3 lần `pow` cho mỗi vật phẩm |
| 5 | Station theo vị trí tour + Fenwick | `packing/packing.cpp:294–560` (`#ifndef PACK_RANK`) | không | greedy trên pla85900: 58.8 s → 10.4 s |
| 6 | `--prepack 0`: bỏ pack trước LS | `daemon_actions/optional.cpp:62–128` | **có** | số lần pack giảm một nửa, ×1.75 generation |
| 7 | Cận Σ d/s² + early reject | `packing/packing.cpp:332–545` (`#ifndef NO_SDS`) | không | số bước exact trên pla85900: 7.8·10⁹ → 7.5·10⁶; pack ×2 |
| 8 | Radix sort ổn định | `packing/packing.cpp:87–150` `radix_sort_scores()` | không | sort ×2.7–2.9; +10 % đến +59 % generation |

"Không đổi lời giải" nghĩa là đã kiểm tra rằng file `.sol` và quỹ đạo `best ...` giống hệt từng byte với bản trước, khi chạy cùng seed và cùng `--max-generations`. Bộ kiểm tra gồm dsj1000, pr107, pla7397 và pla33810 (bsc, unc, usw), mỗi instance 30 gen. Riêng tối ưu 7 được kiểm thêm 300 gen trên pla33810 bsc và pla85900 bsc.

Hiệu quả cộng dồn trên pla33810 (900 s, trung bình 2 seed):

| Phiên bản | Generation | Δ profit so với ACO++ |
|---|---:|---:|
| ACO++ | 6 | — |
| teacher gốc | 68 | +7.96 % |
| + 3 | 206 | +8.39 % |
| + 5 | 684 | +8.67 % |
| + 6 | 1 207 | +9.01 % |
| + 7 + 8 (opt-ver-2)* | 1 129–1 268 | +8.99 % |

\* Số của opt-ver-2 lấy từ một đợt chạy khác. Trong cùng đợt với bản "+ 6", opt-ver-2 chạy được bsc 1 268 gen so với 798, unc 1 129 so với 1 023, usw 1 224 so với 1 012. Profit bằng nhau trên bsc và unc, và cao hơn 0.12 % trên usw.

---

## Profile trước khi tối ưu pack

Đây là bản `--prepack 0`, chưa có tối ưu 7 và 8:

- Pack chiếm **79–87 %** thời gian vòng lặp, LS 10–15 %, construction 3–5 %.
- Bên trong pack, greedy chiếm khoảng 75 % và sort khoảng 21 %.
- Gần như mọi lượt exact sweep đều kết thúc bằng **reject**: bsc có 369 accept so với 180 375 reject, pla85900 có 162 so với 134 555. Mỗi lượt đi qua 24–58 nghìn station.

Vì vậy, các tối ưu 7 và 8 nhắm thẳng vào hai phần này.

---

## 1. kNN bằng lưới — `problem/thopproblem.cpp:127`

`grid_knn(k, out)` chia mặt phẳng thành lưới và tìm k láng giềng gần nhất theo các vành ô. Kết quả giống hệt việc sort toàn bộ khoảng cách, nhưng không cần O(n²). Hàm được gọi trong `ACOinit()` (`aco.cpp`). Hai thành phố đầu và cuối được xếp dummy node lên đầu danh sách láng giềng, với khoảng cách 0, giống ACO++.

## 2. Chỉ mục kNN ngược — `pheromone/pheromone.cpp:62–100`

Pheromone được lưu thưa:

- `phe` của các cung kNN nằm trong mảng phẳng;
- `rev_phe[i][k]` mirror chiều ngược;
- cung ngoài kNN nằm trong bảng băm;
- mọi cung còn lại mang chung giá trị nền.

`build_reverse_index()` dựng một CSR gồm `rev_start`, `rev_src`, `rev_k`: với mỗi thành phố t, nó liệt kê các j có t trong kNN của j, kèm vị trí k của t trong danh sách đó. Nhờ vậy, khi duyệt các cung đặc biệt, ta không phải gọi `nn_rank(j, t)` (quét lại danh sách kNN của j) nữa.

## 3. `choose_best_next` — `pheromone/nextgrid.cpp`, `pheromone.cpp:397`, `colony/ant.cpp:50`

Trước đây, khi cả 20 láng giềng đã ghé, kiến quét cả n thành phố để tìm τ^α·η^β lớn nhất. Hàm này được gọi rất nhiều về cuối tour, nên tổng chi phí là O(n²) mỗi kiến.

Bây giờ `Pheromone.best_next(i, visited)` (`pheromone.cpp:397`) làm như sau:

1. **Cung đặc biệt** (kNN của i, kNN ngược nhờ CSR ở mục 2, cung trong bảng băm): duyệt trực tiếp, đánh dấu `mark[j] = stamp`.
2. **Cung nền**: τ bằng nhau và η chỉ phụ thuộc khoảng cách, nên ứng viên tốt nhất là **thành phố chưa ghé, chưa đánh dấu, gần nhất theo (d làm tròn, id)**. Ứng viên này do `nextGrid.nearest()` tìm (`nextgrid.cpp:89`):
   - trước hết thử `backup`, danh sách 128 thành phố gần nhất của i, tính sẵn trong `build()`;
   - nếu không có, tìm theo vành trên lưới khoảng 2 điểm mỗi ô và dừng khi `d + 1 <= r * cell`. Biên `+1` bù cho việc làm tròn, nên kết quả là chính xác.
3. So ứng viên nền với ứng viên đặc biệt tốt nhất.

Để kiểm tra, build với `-DNEXT_VERIFY`. Khi đó mỗi lần gọi đều được so với `choose_best_next_scan()` (bản O(n) cũ, giữ lại ở `ant.cpp:68`), và chương trình `abort()` nếu lệch. Đã chạy khoảng 65 000 lần gọi, không có lần nào lệch.

## 4. Điểm pack trong không gian log — `packing/packing.cpp:251–273`

Điểm gốc là `p^θ / (w^δ · D^γ)`. Bản này dùng khóa `δ·log w + γ·log D − θ·log p`, với `log w`, `log p` tính sẵn một lần. Thứ tự sắp xếp không đổi (log đơn điệu), và ta bỏ được 3 lần `pow` cho mỗi vật phẩm ở mỗi lần pack. Dùng `--logscore 0` để quay về cách tính bằng `pow`.

## 5. Station theo vị trí tour — `packing/packing.cpp:294–560`

Bản cũ (giữ lại sau `-DPACK_RANK`) lưu station trong mảng nén theo thứ hạng. Mỗi station mới phải dịch mảng, trung bình khoảng 21 500 phần tử trên pla85900.

Bản mới đánh chỉ số mọi thứ theo **vị trí p trên tour**:

| Cấu trúc | Dòng | Vai trò |
|---|---|---|
| `st_prev[]`, `st_next[]` | | danh sách liên kết đôi các station |
| `segd_at[q]`, `ptime_at[q]`, `pweight_at[q]` | | độ dài đoạn vào q, thời gian tích lũy, khối lượng tích lũy |
| `fen[]` | 159, 312–313 | Fenwick của độ dài đoạn → quãng đường sau p, O(log L) |
| `fwt[]` | 160, 314–315 | Fenwick của khối lượng station → khối lượng trước p |
| `fcnt[]` + `fc_kth()` | 166, 316–326 | đếm station; binary lifting tìm station thứ k → station trước/sau trong O(log L) (`:393–394`) |
| `recompute()` | 363 | tính lại thời gian từ station "bẩn" đầu tiên, theo đúng thứ tự phép cộng cũ |

Thêm hoặc gỡ một station chỉ tốn O(log L) (`:536–560`). Phép tính số thực giữ nguyên thứ tự, nên `.sol` giống hệt trên 28 cấu hình.

## 6. `--prepack 0` — `daemon_actions/optional.cpp:62–128`

`do_prepack = (params.prepack != 0 || local_search_flag == 0)`. Mặc định là 0: chỉ pack **sau** 2-opt.

Bản cũ pack hai lần (trước và sau LS) để có thể hoàn tác LS nếu profit giảm (`:128`). Khi đo, việc hoàn tác chỉ xảy ra 20 trên 800 lần, và lượt pack trước LS chưa lần nào tạo ra best của generation.

Đây là tối ưu **duy nhất làm đổi quỹ đạo**. Trên pla85900 bsc với 6 seed: ×1.75 gen, profit trung bình +0.12 %, thắng 4/6 seed, Wilcoxon p = 0.31.

## 7. Cận Σ d/s² + early reject — `packing/packing.cpp:332–545`

Cơ chế cũ: với mỗi vật phẩm (khối lượng w, tại vị trí p), đường nhanh giữ một khoảng `[t_lb, t_ub]`. Khi khoảng này không kết luận được, chương trình chạy **exact sweep** trên toàn bộ hậu tố tour. Cận dưới cũ dùng tốc độ tại p (tốc độ cao nhất) cho mọi đoạn phía sau, nên quá lỏng.

Cận mới:

- `spd_at[q]` là tốc độ trên đoạn vào q tại lần tính chính xác gần nhất. `aval_at[q] = segd_at[q] / spd_at[q]²`, và `fA[]` là cây Fenwick của `aval_at` (`:168`, `:343–357`).
- `dW` là khối lượng đã nhận kể từ lần đó. Tốc độ thật s' nằm trong `[s − ν·dW, s]`.
- Mức tăng thời gian là `Δt = Σ_{q>p} d_q·ν·w / (s'_q (s'_q − ν·w))`, nên:
  - **cận dưới** = `ν·w·ΣA`;
  - **cận trên** = `ν·w·ΣA · s_end² / ((s_end − ν·dW)(s_end − ν(dW + w)))`.
- Với station mới, cộng thêm phần vòng hình học `d_in + d_out − d_old`, được chặn tương tự. Lambda `sds` ở `:413`.

Quyết định có biên an toàn (`:331`, `:342`):

- reject nếu `t_lb + dlb2 > REJ = maxTime·(1 + 1e-9) + EPS`;
- accept bằng đường nhanh nếu `t_ub + dub <= SAFE = maxTime·(1 − 1e-9)`.

Biên khoảng 0.18 đơn vị thời gian, lớn hơn nhiều so với sai số làm tròn của một sweep (cỡ 1e-3). Vì vậy mọi quyết định trùng với exact sweep.

Các chi tiết giữ cho cận rẻ:

| Chi tiết | Dòng |
|---|---|
| Chỉ gọi `sds()` (truy vấn Fenwick) khi cận cũ `t_ub + dub_old > SAFE` không quyết được | 435–437 |
| Sau `recompute()`, chỉ `rebuildA()` (O(L)) khi vẫn chưa quyết được **và** `dW > 0`. A cũ vẫn hợp lệ, chỉ lỏng hơn | 447–460 |
| **Early reject trong sweep**: dừng khi `current_total_time + (t_time − ptime_at[q]) > REJ`. Độ trễ so với lịch cũ chỉ tăng dọc tour | 509–513 |
| Khi accept một station mới: tách `aval` của đoạn thành hai phần, cập nhật `fA` trong O(log L), `dW += w` | 541–550 |

Kết quả:

| Instance | Số bước exact | Thời gian pack |
|---|---:|---:|
| pla33810 bsc (30 gen) | 4.3·10⁹ → 3.2·10⁵ | 16.6 → 9.3 s |
| pla33810 usw | 6.2·10⁸ → 2.4·10⁵ | 12.0 → 11.2 s |
| pla33810 unc | 9.3·10⁶ → 8.2·10⁵ | 10.7 → 11.0 s (vốn ít exact sweep) |
| pla85900 bsc (10 gen) | 7.8·10⁹ → 7.5·10⁶ | 24.2 → 10.7 s |
| pla85900 bsc (300 gen) | | 602 → 304 s |

Tắt bằng `-DNO_SDS`.

## 8. Radix sort ổn định — `packing/packing.cpp:87–150`, gọi ở `:282`

- `ItemScore::operator<` (`:90`) so `score`, rồi so `idx` khi bằng điểm, nên thứ tự là toàn phần và xác định.
- `radix_sort_scores()` (`:116`):
  - đổi double sang uint64 có giữ thứ tự, gộp −0.0 vào +0.0;
  - chạy LSD radix 11 bit, 6 lượt, **bỏ qua lượt mà mọi khóa cùng chữ số**.
- `item_scores` vốn được điền theo idx tăng dần, nên sort ổn định cho đúng thứ tự (score, idx), giống `operator<`.
- Có 25–77 nghìn cặp vật phẩm cùng điểm, nhưng khóa phụ idx không làm đổi lời giải nào trên 7 instance.

Kết quả: sort trên pla33810 bsc 3.62 → 1.24 s, usw 4.58 → 1.58 s, pla85900 3.78 → 1.41 s. So sánh: `-DSTD_SORT_IDX` dùng `std::sort` với khóa phụ; `-DOLD_SORT` dùng `std::sort` không có khóa phụ (hành vi cũ).

---

## Đo lại

Build với `-DPACK_PROF` để in bộ đếm khi kết thúc:

```
[packprof] calls=... prep=..s score=..s sort=..s greedy=..s
[packprof] items=... ties=... cap_skip=... tried=... lb_skip=... fast=... exact=... exact_len=... recomp=... recomp_len=...
[packprof] newst=... shift=... unshift=... accepted=... rejected=... stations=...
[packprof] exact_acc=... (len ...) exact_rej=... (len ...) early_rej=... lb2_skip=... rebuilds=...
```

Mỗi generation đều in `[prof] it=... construction=...ms` và thống kê `best_next` (calls, backup_hit, ring, ...) vào stderr.

Để kiểm chứng bit-identical, chạy hai bản build (ví dụ có và không có `-DNO_SDS`) với cùng `--seed` và `--max-generations 30`, rồi so `.sol` và các dòng `best` trong stdout.

## Còn có thể làm

1. **Song song hóa theo kiến.** LS và pack của 10 kiến độc lập với nhau và chiếm khoảng 95 % thời gian. Sinh sẵn θ, δ, γ theo thứ tự cũ thì kết quả vẫn giữ nguyên.
2. **Chi phí cố định cho mỗi vật phẩm trong greedy** (các truy vấn Fenwick) hiện chiếm 75–80 % thời gian pack.
3. **Tour NN khởi tạo** (`aco.cpp` `init_from_nn_tour()`) vẫn là O(n²): 38.9 trong 42.9 s khởi tạo trên pla85900. Có thể dùng lại `nextGrid`.
4. **Cơ chế restart/đa dạng hóa của MMAS.** Trên pla85900, best thường đã xuất hiện ở khoảng gen 50–150 trong 300+ gen.
