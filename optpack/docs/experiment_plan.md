# Kế hoạch thử nghiệm: thứ Năm 03/12 → thứ Ba 08/12/2026

- **Mục tiêu tuần này:** thử nhanh (pilot) **mọi ý tưởng đang có** cho `opt-ver-2`, mỗi ý tưởng ra một quyết định **GO / NO-GO** trước tối thứ Ba 08/12. Sau đó mới viết code đầy đủ theo `docs/gecco2027_plan.md` (tuần 2 trở đi).
- **Bản gốc để so:** `src/opt-ver-2` HEAD `046345c`, RWT-B bật mặc định (`--rwt-adapt 0.05`). Base không RWT là `--rwt-adapt 0`.
- **Cờ chung:** `--ants 10 --alpha 1 --beta 2 --rho 0.5 --localsearch 1 --nnants 20 --nnls 20 --prepack 0`.
- **Máy:**
  - Server SSH 12 nhân (`deploy_*.ps1`). Chạy 10 run song song. Run pla85900 900 s tốn khoảng 16 phút tính cả init, nên **khoảng 35 run/giờ, khoảng 400 run/đêm (12 h)**.
  - Máy local: dùng cho code, kiểm thử, tool offline và các run ngắn (≤ 60 gen).
- **Quy tắc chung:**
  - Chỉ so các config **trong cùng một batch**: chạy cùng seed, khởi động cùng lúc (xem `bestoverall.md` §3b).
  - Mọi `.sol` đều phải qua `verification/thop_check.py`.
  - Thống kê: Wilcoxon signed-rank ghép cặp theo seed, hai phía. Báo cáo Δ%, W/T/L và p. Khi có nhiều nhóm thì báo cáo thêm p sau hiệu chỉnh Holm.
  - Cờ mới mặc định **tắt**. Khi tắt, `.sol` phải trùng từng byte với `046345c` (script hồi quy E0).

---

## Tổng quan các thí nghiệm

| ID | Ý tưởng | Câu hỏi cần trả lời | Chạy ở | Chi phí | Quyết định lúc |
|---|---|---|---|---|---|
| E0 | Script hồi quy | Cờ mới tắt thì kết quả có giữ nguyên không? | local | 0.5 ngày | Thứ Năm |
| E1 | RWT-B trên instance chưa dùng + quét δ | B có tổng quát không? δ nào tốt nhất? | server | khoảng 320 run, 1 đêm | Thứ Sáu |
| E2 | Bộ chuẩn: ACO++ với `opt-ver-2` (pilot) | Trên instance nhỏ, opt-ver-2 có thua ACO++ không? Cả bộ tốn bao nhiêu CPU? | server | 1 đêm | Thứ Bảy |
| E3 | C1: station polish + refill (offline) | Route station của best-known còn dư địa không? | local | 3 ngày code, chạy vài phút | **Chủ Nhật** |
| E4 | C3: core item pool (offline) | Pack trên core nhanh hơn ≥ 2× mà profit giữ ≥ 99.9 % không? | local | 1.5 ngày | Chủ Nhật |
| E5 | C3: surrogate xếp hạng kiến | Surrogate có giữ đúng top-1 thật không? | local | 0.5 ngày | Chủ Nhật |
| E6 | C2: giá thời gian λ_T / R_j (chẩn đoán offline) | R_j có tương quan với vị trí tốt trên tour không? | local | 0.5 ngày | Thứ Hai |
| E7 | Lịch MMAS (ρ, restart) | Chất lượng còn bị chặn bởi hội tụ sớm không? | server | khoảng 120 run | Thứ Hai |
| E8 | Pilot 900 s cho các ý tưởng đã GO (C1 và/hoặc C3) | Trong vòng ACO, ý tưởng có thực sự tăng profit không? | server | 1 đêm | **Thứ Ba** |

Thứ tự ưu tiên khi thiếu thời gian: **E0 > E1 > E3 > E4 > E2 > E5 > E8 > E6 > E7**.

---

## Lịch theo ngày

| Ngày | Local (code + offline) | Server (chạy đêm) |
|---|---|---|
| **Thứ Năm 03/12** | E0 (sáng). Gom `best_sols/`. Chuẩn bị E1. Bắt đầu C1.2 `eval_route` | **Tối: deploy E1** |
| **Thứ Sáu 04/12** | Phân tích E1. C1.2 xong (khớp `thop_check`). C1.3 Or-opt. E4: đo `PACK_PROF` (C3.1) | **Tối: deploy E2** |
| **Thứ Bảy 05/12** | C1.3 2-opt, C1.4 refill (i). E4: harness core pool | Phân tích E2. Server rảnh thì chạy E7 |
| **Chủ Nhật 06/12** | **Chạy E3 trên toàn bộ `best_sols/` → GO/NO-GO C1.** E4 → GO/NO-GO core. E5 | E7 (nếu chưa chạy) |
| **Thứ Hai 07/12** | Tích hợp những gì đã GO (C1.6 bản tối giản, `--core-kappa`). E6. Chạy E0 hồi quy | **Tối: deploy E8** |
| **Thứ Ba 08/12** | Phân tích E8. Viết bảng quyết định (cuối file này). Cập nhật `gecco2027_plan.md` và `bestoverall.md` | — |

---

## E0. Script hồi quy (thứ Năm, sáng)

- **File:** `scripts/regress_optv2.sh`.
- Build hai binary: `build/ref_046345c` (từ `git worktree` ở `046345c`) và binary hiện tại.
- Chạy `--max-generations 30 --seed 10` trên `dsj1000_10_bsc_10_03`, một instance `pla7397_*` và `pla33810_10_bsc_10_03`. Sau đó `cmp` file `.sol` và so các dòng `best`.
- **Xong khi:** binary hiện tại với mọi cờ mới tắt trùng 3/3.
- Chạy lại E0 trước **mỗi** lần deploy lên server.

---

## E1. RWT-B: tổng quát hóa + quét δ (deploy tối thứ Năm)

**Batch E1a: instance chưa dùng khi phát triển.**
- Instance: `pla85900_10_{bsc,unc,usw}_10_{01,02}` (6 instance).
- Config: `base` (`--rwt-adapt 0`), `B.02`, `B.03`, `B.05`.
- 10 seed (1–10), 900 s.
- Tổng: 6 × 4 × 10 = 240 run, khoảng 7 h.

**Batch E1b: quét δ trên instance phát triển (chỉ dùng để chọn δ).**
- Instance: `pla85900_10_bsc_10_03` và `pla33810_10_unc_10_03`. Đây là nhóm mà B mạnh nhất và nhóm yếu nhất.
- Config: `base`, `B.02`, `B.03`, `B.05`, cùng batch.
- Tổng: 2 × 4 × 10 = 80 run, khoảng 2 h.

**Đầu ra:**
- `results/e1_rwt_heldout/`: `analysis.md`, `best_sol/`.
- Cập nhật bảng best-known trong `bestoverall.md` §2. Sáu instance này hiện vẫn lấy best từ solver cũ.

**Quyết định:**

| Kết quả trên E1a (gộp 60 cặp, B.05 so với base) | Quyết định |
|---|---|
| Δ > 0 và p < 0.05, không nhóm nào âm có ý nghĩa | Giữ B làm mặc định. B là "C2-lite" của bài |
| Δ > 0 nhưng p ≥ 0.05 | Giữ B, nhưng trong bài chỉ coi là thành phần phụ |
| Δ < 0 có ý nghĩa | Tắt B, quay về `--rwt-adapt 0` |

- **Chọn δ:** lấy δ có Δ gộp lớn nhất trên E1a. Đổi khỏi 0.05 chỉ khi δ mới **không làm `p33 unc` xấu hơn** trong E1b.

---

## E2. Bộ chuẩn: pilot ACO++ với `opt-ver-2` (deploy tối thứ Sáu)

**Mục đích:**
1. Phát hiện sớm nếu `opt-ver-2` (RWT-B, fast path, `--prepack 0`) **thua** ACO++ trên instance nhỏ.
2. Đo thời gian thực để lên lịch cho bộ chuẩn đầy đủ (khoảng 4 300 giờ CPU theo plan GECCO).

**Chuẩn bị (thứ Sáu):**
- eil51 và a280 nằm ở `../pickitem-opt/instances/{eil51,a280}-thop`. pr107 và dsj1000 nằm ở `../instances/`.
- Lấy công thức budget thời gian của Chagas & Wagner và **ghi rõ vào script**.
- ACO++ được giả lập bằng `esaco_head` với ESACO tắt, giống `scripts/run_all_versions_pla33810.py`.

**Thiết kế:**
- Lấy tập con phân tầng: với mỗi TSP (4) × KP type (bsc/unc/usw), chọn 2 instance (cap/time khác nhau). Tổng 24 instance.
- 10 seed, 2 thuật toán, tổng 480 run.
- **Nếu budget × 480 / 10 > 12 h thì giảm xuống 5 seed.**

**Đầu ra:**
- `results/e2_std_pilot/analysis.md`: W/T/L theo instance và Δ% theo TSP.
- Ước lượng giờ CPU cho bộ đầy đủ.

**Quyết định:**
- Nếu opt-ver-2 thua ACO++ có ý nghĩa trên một TSP nào đó, ghi lại thành vấn đề cần sửa, và thử `--rwt-adapt 0` trên đúng TSP đó.
- Nếu không thua, đặt máy chạy bộ đầy đủ ngay từ tuần 2.

---

## E3. C1: station polish + refill, offline (code thứ Năm → thứ Bảy, chạy Chủ Nhật)

Đây là bản **tối giản** của C1.1–C1.5 trong `gecco2027_plan.md`. Bản này chỉ cần đủ để quyết định GO/NO-GO.

| Phần | Làm trong pilot | Để sau |
|---|---|---|
| `eval_route`, `rebuild()` (C1.2) | Có. Phải khớp `thop_check.py` với sai số < 1e-6 | — |
| Route-LS (C1.3) | Or-opt-1/2/3 và 2-opt (`j−i ≤ 1000`), ứng viên k-NN = 10 trên tập station, first-improvement | Lọc hai pha bằng prefix `S2` (pilot dùng tính chính xác) |
| Refill (C1.4) | (i) thêm item tại station sẵn có, bằng `pack()` warm start (`const bool* preset`); **(ii) chèn thành phố mới, bản đơn giản.** Bắt buộc vì trên bsc mọi station đã lấy hết item (xem `docs/E3.md` §2.3) | (iii) swap 1-1 |
| Vòng lặp (C1.5) | `rounds = 3` | — |

- **File:** `src/opt-ver-2/tools/polish_main.cpp`, `src/opt-ver-2/ls/station_ls.cpp`.
- **Đầu vào:** `verification/best_sols/` gồm các `.sol` tốt nhất của mọi run trên server:
  - `results/rwt_generic/best_sol/`;
  - `results/allver_pla33810/`;
  - kết quả E1 (từ thứ Sáu).
- Nếu có thì thêm 1–2 file dsj1000 và pla7397.
- **Kiểm thử:**
  - so Or-opt-1 với vét cạn trên eil51 và pr107;
  - mọi `out.sol` đều phải qua `thop_check.py`.
- **Đầu ra:** `results/e3_polish_offline/gain.csv`, gồm các cột `instance, P0, P1, gain%, T0, T1, a0, a1, ms`, kèm bảng theo nhóm bsc/unc/usw × cap.

**Quyết định (giữ nguyên tiêu chí của plan GECCO):**

| Gain | Quyết định |
|---|---|
| Trung vị ≥ 1 % và ≥ 70 % số file tăng | **GO**: tích hợp vào ACO, chạy E8 |
| 0.2–1 % | GO có điều kiện: C1 là thành phần phụ, vẫn chạy E8 |
| < 0.2 % | NO-GO. Ghi lại "route con đã gần tối ưu" thành kết quả phân tích |

- **Thêm một kiểm tra:** chạy polish trên `.sol` của các kiến **không phải best**, lấy 10 file từ log có sẵn. Nếu gain trên kiến thường lớn hơn nhiều so với trên best thì polish trong vòng ACO (C1.6) vẫn có thể có ích, kể cả khi gain trên best nhỏ.

---

## E4. C3: core item pool, offline (thứ Sáu → Chủ Nhật)

**Bối cảnh đã đổi so với plan GECCO:** pla85900 hiện đã đạt khoảng 550–660 gen trong 900 s, không còn là 3 gen. Phần chi phí còn lại gần như nằm hết ở **các lần fallback của greedy trên route time-binding** (khoảng 212 ms mỗi lần, `next_improvement.md` §1). Core pool chỉ có ích nếu prep/score/sort chiếm phần đáng kể trong mỗi lần fallback.

1. **C3.1 (thứ Sáu, 1 h):**
   - Build với `-DPACK_PROF`, chạy 3 gen trên `pla33810_10_{bsc,unc,usw}_10_03` và `pla85900_10_bsc_10_03`.
   - Ghi lại tỉ lệ prep/score/sort/greedy, `m_tour` và `m_picked/m_tour`.
   - **Nếu greedy > 70 % thời gian pack thì dừng E4 (NO-GO)**, chuyển thời gian sang E3.
2. **C3.2 harness (thứ Bảy):**
   - Viết `verification/core_harness.cpp`: lấy tour của 10 kiến × 5 gen (dump bằng log có sẵn), so `pack(full)` với `pack(core)`.
   - κ ∈ {0.5, 0.7, 0.8, 0.9}.
   - Luôn đưa vào core các item tại 2 % số thành phố gần đích nhất.
3. **GO:** profit `core/full` ≥ 99.9 % trên ≥ 95 % số tour, **và** pack nhanh hơn ≥ 2×.

**Đầu ra:** `results/e4_core/`.

---

## E5. C3: surrogate xếp hạng kiến (Chủ Nhật)

- Dùng đường `TOPK_PROBE` đã có (`daemon_actions/optional.cpp:215`).
- Log `surrogate_rank` và `full_rank` của mọi kiến trong 20 gen, trên `pla85900_10_bsc_10_03` và `pla33810_10_unc_10_03`.
- Surrogate: một lượt greedy, θ/δ/γ cố định, chỉ dùng cận Σd/s², không quét chính xác.
- **GO:** top-1 thật nằm trong top-2 surrogate ở ≥ 95 % số gen, và Spearman ≥ 0.8.
- Ước lượng lợi ích: nếu chỉ pack đầy đủ top-2 thì số gen tăng bao nhiêu (từ thời gian pack trong log).

**Đầu ra:** `results/e5_surrogate/`.

---

## E6. C2: chẩn đoán λ_T và R_j, offline (thứ Hai)

Pilot này **không port** module Lagrange (C2.1 tốn 2 ngày). Thay vào đó, ta tính trực tiếp từ các `.sol` tốt nhất:

- Lấy λ̂_T là trung vị `p_k / (w_k·G[s(k)])` trên q = 50 item biên. γ và R_j tính theo công thức C2.2.
- **M2:** Spearman giữa R_j và vị trí chuẩn hóa của j trên tour. Một Spearman thứ hai giữa R_j và việc j có phải station hay không.
- **GO cho C2.1:** |Spearman| ≥ 0.3 và đúng hướng (R cao thì là station, nằm gần cuối tour).
  - Nếu không đạt, R_j không chứa thông tin mà ACO chưa có. Trong bài, C2 sẽ chỉ là RWT-B (E1).
- Có thể viết bằng Python trên `.sol` và file `.thop` (dùng lại `thop_check.py`), không cần sửa C++.

**Đầu ra:** `results/e6_lambda/`.

---

## E7. Lịch MMAS (server, khi rảnh: thứ Bảy hoặc Chủ Nhật)

- **Cơ sở:** trong các run cũ, best thường được tìm thấy ở khoảng gen 50–150 trên tổng số 300+ gen (`bestoverall.md` §4).
- **Kiểm trước:** đọc `colony/` và `pheromone/` để xác định cờ restart/stagnation có sẵn. **Chỉ dùng cờ đã có, không viết code mới.**
- **Config:**
  - `ρ ∈ {0.5 (gốc), 0.2, 0.1}`;
  - nếu có ngưỡng restart theo branching factor: thêm một mức chặt hơn.
- **Instance:** `pla33810_10_{bsc,unc}_10_03`. 10 seed, 900 s. Tổng khoảng 60–120 run, khoảng 3 h.
- Ghi thêm **gen tìm thấy best cuối cùng** cho mỗi run.
- **GO** nếu một config hơn ρ = 0.5 với p < 0.05 trên cả hai instance.

**Đầu ra:** `results/e7_mmas/`.

---

## E8. Pilot 900 s cho các ý tưởng đã GO (deploy tối thứ Hai)

Chỉ chạy những ý tưởng đã GO ở E3, E4 hoặc E5.

- **C1 (nếu GO):** C1.6 bản tối giản.
  - Polish iteration-best sau `phase2_done`. Mỗi 10 gen polish thêm global best.
  - Deposit trên route station, phương án (a).
  - Kiểm `termination_criterion()` sau mỗi vòng polish.
  - Cờ `--polish 1`.
- **C3 (nếu GO):** `--core-kappa κ*`. Thêm `--surrogate-topk 2` nếu E5 GO.
- **Instance:** `pla33810_10_{bsc,unc,usw}_10_03` và `pla85900_10_bsc_10_03`.
- 10 seed, 900 s. Config gồm `base(B)`, `+C1`, `+C3`, `+C1+C3`, tùy cái nào GO. Tối đa 4 × 4 × 10 = 160 run, khoảng 5 h.
- Trước khi deploy: chạy E0 với mọi cờ tắt, và `thop_check` trên 1 run ngắn của mỗi config.

**Quyết định:** dùng cùng tiêu chí như E1, tức Δ gộp > 0, p < 0.05 và không nhóm nào âm có ý nghĩa. Ý tưởng nào đạt thì đưa vào ablation chính (tuần 4–5 trong plan GECCO).

**Đầu ra:** `results/e8_pilot/`.

---

## E9. RWT-B trên instance lớn: kiểm chứng toàn diện (server, thêm 08/12)

**Lý do:** E2 cho thấy RWT-B (B02) **thua** rwt0 trên instance nhỏ: nhóm `_03_*_01_01` mất trung bình −2.2 %, nhóm `_10_*_10_03` mất −0.2 %. Chẩn đoán (chạy lại ở local, đọc vết `[rwt-upd]`):
- **b_eff trôi xuống.** `b_eff = r_end × (1 + δ)` được đặt lại mỗi khi có incumbent mới. Incumbent mới chỉ có thể đến từ tour có `r ≤ b_eff`, nên mỗi lần cập nhật ngưỡng tăng tối đa δ nhưng có thể giảm tuỳ ý. Ví dụ a280_03_unc s1: 13.7 → 4.6 qua 38 lần cập nhật; 30–45 % số kiến bị buộc về đích.
- **Thang đo `r` lệch khi capacity chặt.** r giả định lấy mọi item; khi tổng trọng lượng vượt capacity, phần còn lại tính ở vmin, nên r lên tới 2–25 (thay vì khoảng 1), ngưỡng trở thành giới hạn độ dài tour.
- Instance nhỏ chạy hàng nghìn đến hàng chục nghìn thế hệ (nhiều lần cập nhật), pla85900 chỉ khoảng 300–450, nên E1 không thấy lỗi. E1 cũng chỉ phủ n ≥ 33810, k = 10, gần như chỉ capacity lớp 10.
- Thử sửa `--rwt-mono 1` (b_eff không giảm, mặc định tắt, E0 6/6): giảm thiệt hại nhưng chưa hết (6 run local). Chưa dùng trong E9.

**Câu hỏi:** trên instance lớn, B02 có tốt hơn rwt0 không, và từ kích thước nào trở lên?

**Thiết kế:** `results/e9_rwt_large`, `deploy_e9_rwt_large.ps1`.
- 180 instance: TSP {d2103, pla7397, d15112, pla33810, pla85900} × KP {bsc, unc, usw} × k {01, 10} × capacity {01, 05, 10} × time {01, 03}.
- 2 config chỉ khác cờ RWT: `rwt0` (`--rwt-adapt 0`) và `B02` (`--rwt-adapt 0.02`). Cờ chung như E1, 900 s.
- 5 seed, ghép cặp theo (instance, seed), hai config chạy đồng thời. Thứ tự job theo seed (chạy xong seed nào là thiết kế cân bằng tới seed đó).
- 1800 run, NPROC = 12, khoảng 39 giờ.

**Quy tắc quyết định (cố định trước khi chạy), theo từng TSP:**
- **APPLY:** Δ gộp > 0, Wilcoxon p < 0.05, CI95 bootstrap theo instance nằm trên 0, và không ô nào (k × capacity × time, gộp KP và seed) âm có ý nghĩa sau Holm.
- **NEUTRAL:** p ≥ 0.05 và không ô nào âm có ý nghĩa.
- **DO NOT APPLY:** các trường hợp còn lại.
- Ngưỡng "large scale" = TSP nhỏ nhất mà nó và mọi TSP lớn hơn đều APPLY. RWT-B chỉ bật mặc định từ ngưỡng đó trở lên.

---

## Rủi ro và phương án dự phòng

| Rủi ro | Xử lý |
|---|---|
| C1 chưa code xong trước Chủ Nhật | Bỏ 2-opt, chỉ chạy Or-opt + refill (i). Kết luận vẫn có giá trị |
| `pack()` warm start làm lệch dòng RNG | Refill dùng θ/δ/γ cố định, không gọi `ran01`. E0 sẽ bắt lỗi nếu có |
| Server bận hoặc hỏng | Thứ tự ưu tiên trên server: E1a > E8 > E2 > E1b > E7. Chạy E1b và E7 trên local với 2–3 run song song |
| Kết quả E1a âm | Không đổi kế hoạch C1/C3. Tắt B trong E8 (`--rwt-adapt 0` làm base) |
| Tất cả C1/C3/C2 đều NO-GO | Áp dụng phương án dự phòng của plan GECCO: bài poster (tăng tốc + RWT-B + bộ instance lớn + phân tích) |

---

## Bảng quyết định (điền tối thứ Ba 08/12)

> Cập nhật lần 1: sáng thứ Hai 07/12. Các dòng còn "chưa có" sẽ điền khi có số liệu.

| ID | Kết quả chính | Quyết định | Việc tuần 2 |
|---|---|---|---|
| E0 | `.sol` và quỹ đạo `best` trùng 6/6 so với `046345c`. Chạy lại 07/12 sau khi thêm `--polish`: vẫn 6/6 | **Xong** | Chạy lại trước mỗi lần deploy |
| E1 | E1a, pla85900: B05 so với base +0.144 %, p = 0.0009. E1c, pla33810: B05 +0.386 %, p = 0.004. B02 tốt hơn B05 khi gộp 120 cặp, p = 0.009. `p33unc03` là ngoại lệ (`results/e1_rwt_heldout`, `results/e1c_rwt_p33_heldout`) | **GO**: giữ RWT-B, δ = **0.02** | Đổi mặc định `--rwt-adapt` từ 0.05 sang 0.02 trong code, rồi chạy lại E0 (lúc đó phải dời mốc hồi quy) |
| E2 | Script, 24 instance và tham số ACO++ đã sẵn (`results/e2_std_pilot`) | **Chưa chạy** | Deploy lên server khi server rảnh sau E8 |
| E3 (C1) | Polish offline: trung vị +1.02 % trên 7 best-known (7/7 tăng), +1.06 % trên 21 lời giải thường (21/21 tăng). Mất 2–40 s mỗi file. Có 7 best-known `.sol` mới (`results/e3_polish_offline`) | **GO** | Tích hợp vào ACO (C1.6, `--polish`), xác nhận bằng E8 |
| E4 (C3 core) | Core gần bằng toàn bộ item. Greedy cũng tốn thời gian trên từng item, kể cả item bị loại (`docs/E4.md`) | **NO-GO** | — |
| E5 (C3 surrogate) | Xếp hạng kiến đúng (top-1 trùng 100 %, Spearman 1.000) nhưng tốn thời gian bằng `pack()` đầy đủ, pack chậm hơn khoảng 1.34× (`results/e5_surrogate`) | **NO-GO**: bỏ hẳn hướng C3 | — |
| E6 (C2) | Chỉ 5/35 file đạt \|ρ\| ≥ 0.3, không file best hay polished nào đạt (`results/e6_lambda`) | **NO-GO** cho C2.1. Trong bài, C2 chỉ còn RWT-B | — |
| E7 (MMAS) | — | **Chưa chạy** | Chạy nếu server còn thời gian, hoặc chạy local 2–3 run song song |
| E8 | 120/120 run trên server (4 nhóm × B02/P1/P2 × 10 seed, 900 s). So với B02: **P1** +0.975 %, **P2** +1.101 %, cả hai thắng 40/40, p = 1.8e-12, Holm 0.008 ở mọi nhóm. P2 so với P1: +0.125 %, 26/40, p = 0.032; hơn có ý nghĩa trên unc/usw, ngang trên bsc. 120/120 `.sol` đạt `thop_check` (`results/e8_pilot/REPORT.md`) | **GO**: C1.6, cấu hình chính **P2** (`--polish 2 --polish-every 100`); P1 giữ làm phương án rẻ | Đưa vào ablation chính. Đổi mặc định `--polish` cùng `--rwt-adapt` sau E9, rồi chạy lại E0. Thử `--polish-every` lớn hơn trên bsc |

### Trạng thái tuần 1 (07/12)

**Đã làm:**
- E0, E1/E1c, E3, E4, E5, E6 đã có kết quả và quyết định (bảng trên).
- C1.6 `--polish` đã có trong solver: `--polish 1` polish best một lần ở cuối; `--polish 2` polish thêm định kỳ; có thêm `--polish-every`, `--polish-reserve`, `--polish-max`. Mặc định tắt, E0 vẫn 6/6.
- Script E8 (`results/e8_pilot/remote_run.py`, `analyze.py`, `deploy_e8_pilot.ps1`) đã chạy thử được ở local.

**Chưa làm:**
- ~~E8 đầy đủ~~: xong 09/12, GO với P2 (xem bảng trên).
- **E2** (ACO++ so với opt-ver-2) và **E7** (lịch MMAS): chưa chạy.
- Đổi `--rwt-adapt` mặc định sang 0.02 trong code. Hiện E8 truyền giá trị này tường minh.
- Commit code `--polish` cùng E5/E6: đã stage, nhưng chưa commit được vì máy local chưa cấu hình `git user.name/email`.
- Cập nhật `gecco2027_plan.md` và `bestoverall.md` (thêm 7 best-known mới từ E3) theo các quyết định trên.
