# E0: script hồi quy cho `opt-ver-2` (03/12/2026)

Thuộc kế hoạch `docs/experiment_plan.md`, mục E0.

## Script

- **File:** `scripts/regress_optv2.sh`. Chạy từ `optpack/`: `bash scripts/regress_optv2.sh [REF_COMMIT]`. REF mặc định là `046345c`.
- **Cách làm:**
  - Lấy `src/opt-ver-2` của REF bằng `git archive` vào `build/regress/ref_src/`.
  - Build song song binary tham chiếu (`build/regress/ref`) và binary từ working tree (`build/regress/cur`).
  - Chạy cả hai với `--seed 10 --max-generations 30`, cùng bộ cờ chung của plan. Dùng `--time 100000` để chỉ số generation quyết định lúc dừng.
- **Instance:** `dsj1000_10_bsc_10_03`, `pla7397_10_bsc_10_03`, `pla33810_10_bsc_10_03`. Có thể thêm instance qua biến `REGRESS_EXTRA_INST`.
- **Bộ cờ** (biến `FLAGSETS`):
  - `default`: RWT-B bật, δ = 0.05;
  - `rwt0`: `--rwt-adapt 0`, tức hành vi trước RWT.
  - Cờ thử nghiệm mới phải mặc định tắt, nên không cần thêm vào đây.
- **Điều kiện PASS:** file `.sol` trùng từng byte, **và** quỹ đạo `best <profit>, iteration: <g>` trùng khớp (bỏ cột time).
- **Mã thoát:** 0 = mọi cặp trùng; 1 = có cặp khác; 2 = lỗi build hoặc lỗi chạy.
- Chạy được trên cả Windows (Git Bash, thêm `-Wl,--stack`) lẫn Linux (`ulimit -s unlimited`).
- `deploy_e1_rwt_heldout.ps1` chạy E0 trước khi deploy, và **dừng nếu E0 fail**.

## Kết quả

**Lần chạy dương:** working tree so với `046345c` (HEAD), Windows, g++ 15.2, mất 40 s.

```
SAME  dsj1000_10_bsc_10_03 [default]   Best objective: 9385534     gens=30
SAME  dsj1000_10_bsc_10_03 [rwt0]      Best objective: 9306065     gens=30
SAME  pla7397_10_bsc_10_03 [default]   Best objective: 53870896    gens=30
SAME  pla7397_10_bsc_10_03 [rwt0]      Best objective: 51129031    gens=30
SAME  pla33810_10_bsc_10_03 [default]  Best objective: 282784634   gens=30
SAME  pla33810_10_bsc_10_03 [rwt0]     Best objective: 280827389   gens=30
[E0] 6/6 identical
```

**Lần chạy âm (kiểm tra script có bắt được sai khác):** REF = `ee8945d`, tức trước khi RWT-B thành mặc định.
- `dsj1000 [default]` báo **DIFF**: ref 9 306 065, cur 9 385 534. Lưu ý 9 306 065 đúng bằng kết quả `rwt0` của bản hiện tại, khớp với việc ở `ee8945d` RWT còn tắt mặc định.
- Bộ cờ `rwt0` báo lỗi chạy (exit 2), vì `ee8945d` chưa có cờ `--rwt-adapt`.
- Vậy script phát hiện được thay đổi hành vi.

## Kết luận

**E0 xong.** Mốc hồi quy là `046345c`. Từ nay, trước mọi lần deploy hoặc thêm cờ mới (C1/C3), phải chạy `bash scripts/regress_optv2.sh` và đạt 6/6.
