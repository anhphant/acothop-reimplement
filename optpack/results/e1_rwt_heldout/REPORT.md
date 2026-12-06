# E1: RWT-B trên instance chưa dùng khi phát triển + quét δ

Thuộc kế hoạch `docs/experiment_plan.md`, mục E1.

> **Trạng thái (04/12): XONG.** 320/320 run `rc=0` (run cuối bắt đầu 06:43). Đã fetch về `out/`, `best_sol/`, `run.log` lúc 14:35.

## Câu hỏi

1. **E1a:** RWT-B có còn tốt hơn base trên các instance **chưa từng dùng khi phát triển RWT** không?
2. **E1b:** δ = 0.02 hoặc 0.03 có tốt hơn δ = 0.05 (mặc định) không? Cụ thể: lấy lại được phần lợi trên bsc mà C đã cho, nhưng không làm `p33 unc` (nhóm yếu nhất của B) xấu thêm.

## Thiết kế

| | Instance | Mã nhóm |
|---|---|---|
| E1a (6) | `pla85900_10_{bsc,unc,usw}_10_{01,02}` | `p85bsc01`, `p85unc01`, `p85usw01`, `p85bsc02`, `p85unc02`, `p85usw02` |
| E1b (2) | `pla85900_10_bsc_10_03`, `pla33810_10_unc_10_03` | `p85bsc03`, `p33unc03` |

- **Config:**
  - `base` = `--rwt-adapt 0`;
  - `B02`, `B03`, `B05` = `--rwt-adapt 0.02 / 0.03 / 0.05`. `B05` là mặc định hiện tại.
- **Cờ chung:** `--ants 10 --time 900 --localsearch 1 --prepack 0 --alpha 1 --beta 2 --rho 0.5 --nnants 20 --nnls 20`.
- Seed 1–10, ghép cặp theo seed. Tổng 8 × 4 × 10 = **320 run**.
- **Chạy song song:** `NPROC = 12`. Bốn config của cùng một (instance, seed) chạy đồng thời, nên các config so với nhau chịu cùng mức tải máy. Hàng đợi chạy hết E1a trước rồi mới tới E1b.
- **Ước lượng thời gian:** 320 / 12 × khoảng 16 phút, tức **khoảng 7–9 h**.
- **Binary:** `src/opt-ver-2` ở HEAD `046345c`, build trên server bằng `g++ -std=c++17 -O2`. Trước khi deploy phải qua E0, 6/6 trùng (xem `results/e0_regress/REPORT.md`).
- **Kiểm lời giải:** sau khi chạy xong, mọi `.sol` được kiểm bằng `verification/thop_check.py`, kết quả ở `out/check.txt`. Với mỗi instance, `.sol` tốt nhất được chép vào `best_sol/`.

## File

| File | Vai trò |
|---|---|
| `deploy_e1_rwt_heldout.ps1` (trong `optpack/`) | Deploy, build, chạy. `-Status` xem tiến độ, `-Fetch` lấy kết quả về và phân tích |
| `remote_run.py` | Hàng đợi 320 run, check feasibility, chép best_sol. Biến môi trường: `NPROC`, `TL`, `SEEDS`, `ONLY` (smoke test), `BASH_EXE` và `PY_EXE` (chạy trên Windows) |
| `analyze.py` | Bảng Δ% / thắng / Wilcoxon theo nhóm, p sau Holm, phân tích gộp E1a, anytime ở mốc 100 s, tổng hợp kiểm tra lời giải |

## Smoke test (local, 03/12)

- **Cấu hình:** `ONLY=p33unc03 SEEDS=1,2 TL=20 NPROC=8`, tức 8 run.
- **Kết quả:**
  - 8/8 run chạy xong (`rc=0`);
  - 8/8 `feasible=1`, profit của checker trùng `Best objective` của solver;
  - `best_sol/` có đúng 1 file;
  - `analyze.py` in đủ các bảng.
- Các Δ% trong smoke test (khoảng +5 % sau 20 s) **không có ý nghĩa**. Chúng chỉ phản ánh RWT giúp nhanh ở giai đoạn đầu.
- **Lỗi đã sửa nhờ smoke test:**
  1. `match` bị báo `True` khi cả hai profit đều `None`.
  2. Đường dẫn Windows trong `bash -c`. Chỉ ảnh hưởng khi chạy local.
  3. Lỗi encoding khi in ra console Windows.

## Tiêu chí quyết định (đặt trước khi có kết quả)

| Kết quả E1a (gộp 60 cặp, B05 so với base) | Quyết định |
|---|---|
| Δ > 0, p < 0.05, không nhóm nào âm có ý nghĩa | Giữ B làm mặc định. Trong bài, B là "C2-lite" |
| Δ > 0, p ≥ 0.05 | Giữ B, nhưng chỉ coi là thành phần phụ |
| Δ < 0 có ý nghĩa | Tắt B (`--rwt-adapt 0` làm base cho E8) |

**Chọn δ:** lấy δ có Δ gộp E1a lớn nhất. Chỉ đổi khỏi 0.05 khi trên E1b, δ mới **không** làm `p33unc03` kém hơn B05.

## Kết quả

Δ% = trung bình (B − base)/base theo cặp seed; thắng = số seed B > base; p = Wilcoxon ký hạng (chưa Holm).

| Nhóm | base TB | gen base p50 | B02 | B03 | B05 | b_eff B05 p50 |
|---|---:|---:|---|---|---|---:|
| p85bsc01 | 446 471 976 | 373 | +0.359 % (8/10, 0.010) | +0.400 % (8/10, 0.010) | +0.212 % (6/10, 0.193) | 1.094 |
| p85unc01 | 161 531 506 | 338 | +0.197 % (8/10, 0.084) | +0.162 % (7/10, 0.232) | +0.121 % (8/10, 0.193) | 1.129 |
| p85usw01 | 145 058 003 | 390 | +0.116 % (7/10, 0.695) | +0.113 % (6/10, 0.375) | −0.066 % (7/10, 1.000) | 1.119 |
| p85bsc02 | 588 450 858 | 434 | +0.294 % (9/10, 0.010) | +0.220 % (8/10, 0.014) | +0.246 % (8/10, 0.020) | 1.102 |
| p85unc02 | 223 008 617 | 320 | +0.253 % (7/10, 0.037) | +0.226 % (7/10, 0.037) | +0.215 % (7/10, 0.131) | 1.225 |
| p85usw02 | 200 850 606 | 390 | +0.091 % (5/10, 0.492) | +0.096 % (6/10, 0.232) | +0.136 % (7/10, 0.160) | 1.162 |
| **p85bsc03** (E1b) | 693 064 889 | 454 | +0.172 % (9/10, 0.014) | +0.236 % (9/10, 0.004) | +0.145 % (8/10, 0.049) | 1.119 |
| **p33unc03** (E1b) | 108 437 115 | 1147 | −0.237 % (3/10, 0.160) | −0.353 % (2/10, 0.014) | −0.123 % (4/10, 0.492) | 1.297 |

**E1a gộp (6 nhóm × 10 seed = 60 cặp):**

| Config | Δ TB | Δ trung vị | Thắng | p | Nhóm kém có ý nghĩa |
|---|---:|---:|---:|---:|---|
| B02 | +0.218 % | +0.249 % | 44/60 | < 0.0001 | không |
| B03 | +0.203 % | +0.187 % | 42/60 | < 0.0001 | không |
| B05 | +0.144 % | +0.164 % | 43/60 | 0.0009 | không |

- Sau Holm theo nhóm, không nhóm E1a nào riêng lẻ đạt p < 0.05 (nhỏ nhất: B02/B03 trên p85bsc01, p85bsc02, p_holm ≈ 0.06). Hiệu ứng nhỏ nhưng nhất quán; chỉ có ý nghĩa khi gộp.
- **Anytime @100 s (B05 so với base):** +0.24 % … +0.99 % trên mọi nhóm pla85900; p33unc03 −0.20 %.
- **Kiểm lời giải:** 320/320 feasible, profit của checker trùng `Best objective` của solver.

## Quyết định

1. **E1a → giữ RWT-B làm mặc định.** B05 gộp Δ = +0.144 % > 0, p = 0.0009 < 0.05, không nhóm nào âm có ý nghĩa → rơi vào dòng đầu của tiêu chí. Trong bài, B là "C2-lite".
2. **δ → giữ 0.05** (theo đúng luật đặt trước). δ có Δ gộp E1a lớn nhất là 0.02 (+0.218 %), nhưng trên E1b nó làm `p33unc03` kém hơn B05 (−0.237 % so với −0.123 %); δ = 0.03 còn kém hơn nữa (−0.353 %, p = 0.014 so với base). Vì vậy không đổi khỏi 0.05.
   - Ghi chú: δ nhỏ hơn rõ ràng tốt hơn trên pla85900 (đặc biệt bsc). `p33unc03` vẫn là điểm yếu của mọi δ: instance nhỏ, nhiều gen (~1150), RWT có vẻ hại khi tìm kiếm đã hội tụ đủ lâu. Đây là ứng viên cho một δ phụ thuộc kích thước/thời gian (ví dụ tắt dần theo số gen), không phải cho việc đổi hằng số.
