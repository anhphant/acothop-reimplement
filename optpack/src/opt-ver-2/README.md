# opt-ver-2: những chỗ đã tối ưu

`opt-ver-2` là solver ThOP tốt nhất hiện tại, dùng MMAS + 2-opt + heuristic pack. README này chỉ ra **tối ưu nằm ở file nào, hàm nào, dòng nào**, và mỗi tối ưu được bao nhiêu. Cách build, chạy và luồng tổng thể xem trong [walkthrough.md](walkthrough.md).

Gốc của bản này là `experiments-esaco-opt/src/esaco` (ACO++/ESACO), ghép với heuristic pack nhanh của teacher. Các số liệu đo trên `pla33810_10_*_10_03` và `pla85900_10_bsc_10_03`.

## Tóm tắt

| # | Tối ưu | File | Đổi lời giải? | Tác dụng chính |
|---|---|---|---|---|
| 1 | kNN bằng lưới | `core/nextgrid.cpp` (`NextGrid::build`, `grid_knn()`) | không | thay việc sort O(n² log n) lúc khởi tạo |
| 2 | Chỉ mục kNN ngược (CSR) | `core/pheromone.cpp` | không | bỏ được `nn_rank()` khi tra pheromone ngược |
| 3 | `choose_best_next` bằng lưới + 128 láng giềng dự phòng | `core/nextgrid.cpp`, `core/pheromone.cpp` `best_next()`, `core/ant.cpp` | không | construction trên pla85900: 45–92 s → 0.07–0.12 s mỗi gen |
| 4 | Điểm pack trong không gian log | `core/packing.cpp` | không (cùng thứ tự) | bỏ 3 lần `pow` cho mỗi vật phẩm |
| 5 | Station theo vị trí tour + Fenwick | `core/packing.cpp` `greedy_pack()` | không | greedy trên pla85900: 58.8 s → 10.4 s |
| 6 | bỏ pack trước LS (tùy chọn `--prepack` đã xóa 12/12) | `core/solver.cpp` | **có** | số lần pack giảm một nửa, ×1.75 generation |
| 7 | Cận Σ d/s² + early reject | `core/packing.cpp` (`StationRoute`, `tighten_with_sds`) | không | số bước exact trên pla85900: 7.8·10⁹ → 7.5·10⁶; pack ×2 |
| 8 | Radix sort ổn định | `core/packing.cpp` `radix_sort_scores()` | không | sort ×2.7–2.9; +10 % đến +59 % generation |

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

## 1. kNN bằng lưới — `core/nextgrid.cpp`

`NextGrid::build()` chia mặt phẳng thành lưới và tìm 128 láng giềng gần nhất của mỗi thành phố theo các vành ô, sắp theo (khoảng cách, id), với luật dừng chặt (§3.1 của walkthrough). Kết quả giống hệt việc sort toàn bộ khoảng cách, nhưng không cần O(n²). Danh sách này dùng cho cả ba việc: kNN của kiến (`build_knn()` trong `core/setup.cpp`), láng giềng của 2-opt (`core/two_opt.cpp`), và `grid_knn(k, out)` (k phần tử đầu, cho polish và `tools/`). Vì kNN của kiến chính là phần đầu danh sách này, `best_next` (khi tìm cung nền tốt nhất) bắt đầu quét từ sau phần đó (`knn_backup_prefix`), vì các phần tử ấy luôn đã bị đánh dấu. Hai thành phố đầu và cuối được xếp dummy node lên đầu danh sách láng giềng, với khoảng cách 0, giống ACO++.

## 2. Chỉ mục kNN ngược — `core/pheromone.cpp`

Pheromone được lưu thưa:

- `phe` của các cung kNN nằm trong mảng phẳng;
- `rev_phe[i][k]` mirror chiều ngược;
- cung ngoài kNN nằm trong bảng băm;
- mọi cung còn lại mang chung giá trị nền.

`build_reverse_index()` dựng một CSR gồm `rev_start`, `rev_src`, `rev_k`: với mỗi thành phố t, nó liệt kê các j có t trong kNN của j, kèm vị trí k của t trong danh sách đó. Nhờ vậy, khi duyệt các cung đặc biệt, ta không phải gọi `nn_rank(j, t)` (quét lại danh sách kNN của j) nữa.

## 3. `choose_best_next` — `core/nextgrid.cpp`, `core/pheromone.cpp`, `core/ant.cpp`

Trước đây, khi cả 20 láng giềng đã ghé, kiến quét cả n thành phố để tìm τ^α·η^β lớn nhất. Hàm này được gọi rất nhiều về cuối tour, nên tổng chi phí là O(n²) mỗi kiến.

Bây giờ `Pheromone.best_next(i, visited)` (`core/pheromone.cpp`) làm như sau:

1. **Cung đặc biệt** (kNN của i, kNN ngược nhờ CSR ở mục 2, cung trong bảng băm): duyệt trực tiếp, đánh dấu `mark[j] = stamp`.
2. **Cung nền**: τ bằng nhau và η chỉ phụ thuộc khoảng cách, nên ứng viên tốt nhất là **thành phố chưa ghé, chưa đánh dấu, gần nhất theo (d làm tròn, id)**. Ứng viên này do `nextGrid.nearest()` tìm (`core/nextgrid.cpp`):
   - trước hết thử `backup`, danh sách 128 thành phố gần nhất của i, tính sẵn trong `build()`;
   - nếu không có, tìm theo vành trên lưới khoảng 2 điểm mỗi ô và dừng khi `d + 1 <= r * cell`. Biên `+1` bù cho việc làm tròn, nên kết quả là chính xác.
3. So ứng viên nền với ứng viên đặc biệt tốt nhất.

Để kiểm tra, chạy `tests/check.sh`: trên các tiền tố của tour kiến (thành phố đã đi = k thành phố đầu), `Pheromone::best_next()` được so với bản quét O(n) cũ `reference/best_next_scan.cpp`. Khoảng 150 000 lần so trên 13 run, không có lần nào lệch (trước 12/12/2026 kiểm bằng cờ `-DNEXT_VERIFY`: khoảng 65 000 lần gọi, 0 lệch).

## 4. Điểm pack trong không gian log — `core/packing.cpp`

Điểm gốc là `p^θ / (w^δ · D^γ)`. Bản này dùng khóa `δ·log w + γ·log D − θ·log p`, với `log w`, `log p` tính sẵn một lần. Thứ tự sắp xếp không đổi (log đơn điệu), và ta bỏ được 3 lần `pow` cho mỗi vật phẩm ở mỗi lần pack. Cách tính bằng `pow` chỉ còn dùng tự động khi có vật phẩm với profit hoặc weight ≤ 0 (cờ `--logscore` đã xóa 2026-12-11).

## 5. Station theo vị trí tour — `core/packing.cpp`

Bản cũ (đã xóa ngày 2026-12-11, vẫn còn trong lịch sử git) lưu station trong mảng nén theo thứ hạng. Mỗi station mới phải dịch mảng, trung bình khoảng 21 500 phần tử trên pla85900.

Bản mới đánh chỉ số mọi thứ theo **vị trí p trên tour**:

Tất cả nằm trong `struct StationRoute`:

| Cấu trúc | Vai trò |
|---|---|
| `station_prev[]`, `station_next[]` | danh sách liên kết đôi các station |
| `seg_len[q]`, `time_after[q]`, `load_after[q]` | độ dài đoạn vào q, thời gian và tải khi rời q |
| `fen_len` | Fenwick của độ dài đoạn → quãng đường sau p, O(log L) |
| `fen_load` | Fenwick của khối lượng station → khối lượng trước p |
| `fen_count` + `kth_one()` | đếm station; tìm station thứ k → station trước/sau trong O(log L) (`locate()`) |
| `refresh_times()` | tính lại thời gian từ station lỗi thời đầu tiên (`first_stale`), theo đúng thứ tự phép cộng cũ |

Cây Fenwick và radix sort nằm ở đầu `core/packing.cpp`. Thêm hoặc gỡ một station chỉ tốn O(log L) (`link()`, `unlink()`, `commit()`). Phép tính số thực giữ nguyên thứ tự, nên `.sol` giống hệt trên 28 cấu hình.

## 6. `--prepack 0` — `core/solver.cpp`

`do_prepack = (params.prepack != 0 || local_search_flag == 0)`. Mặc định là 0: chỉ pack **sau** 2-opt.

Bản cũ pack hai lần (trước và sau LS) để có thể hoàn tác LS nếu profit giảm (`:128`). Khi đo, việc hoàn tác chỉ xảy ra 20 trên 800 lần, và lượt pack trước LS chưa lần nào tạo ra best của generation.

Đây là tối ưu **duy nhất làm đổi quỹ đạo**. Trên pla85900 bsc với 6 seed: ×1.75 gen, profit trung bình +0.12 %, thắng 4/6 seed, Wilcoxon p = 0.31.

## 7. Cận Σ d/s² + early reject — `core/packing.cpp`

Cơ chế cũ: với mỗi vật phẩm (khối lượng w, tại vị trí p), đường nhanh giữ một khoảng `[time_lo, time_hi]`. Khi khoảng này không kết luận được, chương trình chạy **exact sweep** trên toàn bộ hậu tố tour. Cận dưới cũ dùng tốc độ tại p (tốc độ cao nhất) cho mọi đoạn phía sau, nên quá lỏng.

Cận mới:

- `seg_speed[q]` là tốc độ trên đoạn vào q tại lần tính chính xác gần nhất. `seg_A[q] = seg_len[q] / seg_speed[q]²`, và `fen_A` là cây Fenwick của `seg_A` (`rebuild_A()`).
- `dW` (`load_since_A`) là khối lượng đã nhận kể từ lần đó. Tốc độ thật s' nằm trong `[s − ν·dW, s]`.
- Mức tăng thời gian là `Δt = Σ_{q>p} d_q·ν·w / (s'_q (s'_q − ν·w))`, nên:
  - **cận dưới** = `ν·w·ΣA`;
  - **cận trên** = `ν·w·ΣA · s_end² / ((s_end − ν·dW)(s_end − ν(dW + w)))`.
- Với station mới, cộng thêm phần vòng hình học `d_in + d_out − d_old`, được chặn tương tự. Hàm `sds_bounds()`.

Quyết định có biên an toàn (`SAFE`, `REJ` trong `StationRoute`, dùng ở `try_add()`):

- reject nếu `time_lo + cận dưới > REJ = maxTime·(1 + 1e-9) + EPS`;
- accept bằng đường nhanh nếu `time_hi + cận trên <= SAFE = maxTime·(1 − 1e-9)`.

Biên là **tương đối**: 1e-9·maxTime (0.18 đơn vị thời gian với pla85900, 2·10⁻⁷ với eil51). Sai số làm tròn của một sweep cũng tỉ lệ với maxTime: khoảng 10⁵ phép cộng double, mỗi phép sai tương đối cỡ 10⁻¹⁶, tức cỡ 10⁻¹¹·maxTime, nhỏ hơn biên khoảng 100 lần trên mọi instance. Vì vậy mọi quyết định trùng với exact sweep (kiểm thêm bằng `tests/check.sh`, so với `reference/pack_reference.cpp`, trên eil51, pr107, pla7397 và 9 instance biên). Riêng `errA = 1e-12·A_total` cho cây Fenwick là hằng số chọn tay, chưa có phân tích riêng (`conventional.md` §2.2).

Các chi tiết giữ cho cận rẻ:

| Chi tiết | Hàm |
|---|---|
| Chỉ truy vấn Fenwick khi cận rẻ `time_hi + cheap_upper > SAFE` không quyết được | `try_add()` → `tighten_with_sds()` |
| Sau `refresh_times()`, chỉ `rebuild_A()` (O(L)) khi vẫn chưa quyết được **và** `dW > 0`. A cũ vẫn hợp lệ, chỉ lỏng hơn | `try_add()` |
| **Early reject trong sweep**: dừng khi `time_exact + (t − time_after[q]) > REJ`. Độ trễ so với lịch cũ chỉ tăng dọc tour | `exact_check()` |
| Khi accept một station mới: tách `seg_A` của đoạn thành hai phần, cập nhật `fen_A` trong O(log L), `dW += w` | `commit()` |

Kết quả:

| Instance | Số bước exact | Thời gian pack |
|---|---:|---:|
| pla33810 bsc (30 gen) | 4.3·10⁹ → 3.2·10⁵ | 16.6 → 9.3 s |
| pla33810 usw | 6.2·10⁸ → 2.4·10⁵ | 12.0 → 11.2 s |
| pla33810 unc | 9.3·10⁶ → 8.2·10⁵ | 10.7 → 11.0 s (vốn ít exact sweep) |
| pla85900 bsc (10 gen) | 7.8·10⁹ → 7.5·10⁶ | 24.2 → 10.7 s |
| pla85900 bsc (300 gen) | | 602 → 304 s |

Công tắc `--sds 0` đã xóa (12/12); bản cũ ở commit `0b31fe4`.

## 8. Radix sort ổn định — `core/packing.cpp` (`radix_sort_scores`), gọi từ `score_and_sort_items()`

- `ItemScore::operator<` so `score`, rồi so `idx` khi bằng điểm, nên thứ tự là toàn phần và xác định.
- `radix_sort_scores()`:
  - đổi double sang uint64 có giữ thứ tự, gộp −0.0 vào +0.0;
  - chạy LSD radix 11 bit, 6 lượt, **bỏ qua lượt mà mọi khóa cùng chữ số**.
- `item_scores` vốn được điền theo idx tăng dần, nên sort ổn định cho đúng thứ tự (score, idx), giống `operator<`.
- Có 25–77 nghìn cặp vật phẩm cùng điểm, nhưng khóa phụ idx không làm đổi lời giải nào trên 7 instance.

Kết quả: sort trên pla33810 bsc 3.62 → 1.24 s, usw 4.58 → 1.58 s, pla85900 3.78 → 1.41 s. Các cờ so sánh `-DSTD_SORT_IDX` / `-DOLD_SORT` đã bị xóa (2026-12-11); golden xác nhận `std::sort` với khóa phụ cho cùng lời giải với radix.

---

## Đo lại

Mỗi run in, khi kết thúc (stdout): `[fp]` (lối tắt "lấy hết"), `[pack]` (bộ đếm quyết định: cap_skip, lb, lb2, mindt, exact_rej, fast, exact_acc, số exact sweep và độ dài trung bình) và `[stat]` (thời gian từng pha: construction, 2-opt, pack, pheromone, polish). Các bộ đếm luôn bật, không cần cờ build. Phân rã thời gian bên trong pack bằng rdtsc (cờ `-DSTAT_PROF` cũ) đã bỏ ngày 12/12/2026; cần thì lấy ở tag `optv2-last-ifdef`.

Mỗi generation đều in `[prof] it=... construction=...ms` và thống kê `best_next` (calls, backup_hit, ring, ...) vào stderr.

Để kiểm chứng bit-identical, chạy `tests/golden.sh` (so dấu vân tay với một lần chạy trước). Để kiểm bản nhanh so với bản định nghĩa: `tests/check.sh`.

## Còn có thể làm

1. **Song song hóa theo kiến.** LS và pack của 10 kiến độc lập với nhau và chiếm khoảng 95 % thời gian. Sinh sẵn θ, δ, γ theo thứ tự cũ thì kết quả vẫn giữ nguyên.
2. **Chi phí cố định cho mỗi vật phẩm trong greedy** (các truy vấn Fenwick) hiện chiếm 75–80 % thời gian pack.
3. ~~**Tour NN khởi tạo** O(n²)~~: đã dùng `nextGrid` từ 12/12/2026, tour giống hệt; pla85900: phần tour 14.1 s → 13 ms, cả khởi tạo 16.8 s → 2.9 s (`docs/1212report.md` S6).
4. **Cơ chế restart/đa dạng hóa của MMAS.** Trên pla85900, best thường đã xuất hiện ở khoảng gen 50–150 trong 300+ gen.
