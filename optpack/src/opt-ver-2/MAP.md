# Bản đồ `opt-ver-2` (đọc trước khi đọc code)

**Bài toán (ThOP).** Một người đi từ thành phố xuất phát đến thành phố đích và có giới hạn thời gian. Ở các thành phố có đồ vật, mỗi món có giá trị và cân nặng. Ba lô có sức chứa giới hạn, và **ba lô càng nặng thì đi càng chậm**. Câu hỏi: nên đi qua những thành phố nào, theo thứ tự nào, và nhặt những món nào, để tổng giá trị lớn nhất mà vẫn đến đích kịp giờ?

**Cách giải bằng lời.** Lặp lại cho đến khi hết giờ:

1. **Đàn kiến vẽ đường.** 10 "con kiến", mỗi con vẽ một lộ trình. Kiến thích đi tới thành phố gần, và thích những đoạn đường từng nằm trong các lộ trình tốt (đánh dấu bằng "pheromone", giống mùi kiến để lại).
2. **Sửa đường cho ngắn.** Mỗi lộ trình được làm gọn bằng 2-opt: gỡ những chỗ đường đi bắt chéo nhau.
3. **Chọn đồ.** Với mỗi lộ trình, chọn đồ theo kiểu tham lam: món nào đáng giá so với cân nặng và quãng đường còn phải mang thì lấy trước, miễn là vẫn kịp giờ và không quá tải.
4. **Ghi nhớ.** Giữ lại lời giải tốt nhất từ trước đến giờ.
5. **Để lại dấu.** Tăng pheromone trên các đoạn của một lời giải tốt; mọi dấu cũ phai dần.
6. **Làm lại nếu bị kẹt.** Nếu cả đàn cứ đi mãi một kiểu thì xóa dấu và bắt đầu lại.

```
 đọc instance ─► tạo đường ban đầu ─► ┌──────────────────────────────┐
                                      │ 1. kiến vẽ đường             │
                                      │ 2. 2-opt sửa đường           │
                                      │ 3. chọn đồ                   │  lặp đến hết giờ
                                      │ 4. ghi nhớ lời giải tốt nhất │
                                      │ 5-6. pheromone / restart     │
                                      └──────────────┬───────────────┘
                                                     ▼
                                             ghi lời giải ra file
```

Các số 1–6 trùng với chú thích trong vòng lặp ở `main.cpp`.

**Cái mới so với bản gốc** (chi tiết và số đo ở `README.md`):

- Bước 1 và bước 3 nhanh hơn hàng chục lần **mà không đổi kết quả**: cùng thời gian, thuật toán chạy được nhiều vòng hơn.
- Bỏ lượt chọn đồ trước 2-opt (có đổi kết quả; nhanh gấp 1.75 lần).
- Polish (mặc định bật, `--polish 2`): cứ 100 generation và lúc cuối run, đánh bóng lộ trình tốt nhất (sắp lại thứ tự trạm, thêm đồ, thêm thành phố). E10: +1.69 % so với không polish.

## Muốn biết... thì xem file nào

| Câu hỏi | File |
|---|---|
| Thứ tự các bước, vòng lặp chính? | `main.cpp` |
| Đọc tham số dòng lệnh? | `core/config.cpp` |
| Đọc file bài toán, tính khoảng cách? | `core/instance.cpp` |
| Con kiến chọn thành phố tiếp theo thế nào? | `core/ant.cpp` |
| Chọn đồ thế nào? Bản dễ đọc | `reference/pack_reference.cpp` |
| Chọn đồ thế nào? Bản chạy nhanh | `core/packing.cpp` (gồm Fenwick và radix sort; giải thích ở `README.md` §3–§8) |
| Pheromone lưu và cập nhật ra sao? | `core/pheromone.cpp` |
| 2-opt ở đâu? | `core/two_opt.cpp` |
| Mỗi vòng làm gì với từng con kiến, giữ lời giải tốt nhất ra sao? | `core/solver.cpp` |
| Lời giải ban đầu, điều kiện dừng? | `core/setup.cpp` |
| Ghi file kết quả? | `core/output.cpp` |
| Polish lộ trình tốt nhất | `extensions/polish/` |
| Đo thời gian, đếm số lần | `pack_stats`, `phase_times` (`core/common.cpp`), in ở `core/output.cpp`, dòng `[prof]` ở `core/solver.cpp` (không ảnh hưởng kết quả) |
| Làm sao biết bản nhanh đúng? | `tests/check.sh` (so với `reference/`), `tests/golden.sh` (không đổi lời giải) |

## Từ điển

| Từ | Nghĩa |
|---|---|
| generation | một vòng lặp: cả đàn vẽ đường, sửa đường, chọn đồ |
| pheromone | điểm "đường này từng tốt", tăng khi được dùng, phai dần theo thời gian |
| kNN | danh sách k thành phố gần nhất của mỗi thành phố |
| station | thành phố có nhặt ít nhất một món đồ |
| MMAS | biến thể của thuật toán đàn kiến, có giới hạn trên và dưới cho pheromone |
| seed | con số khởi tạo của bộ sinh số ngẫu nhiên; cùng seed thì cùng kết quả |
| "không đổi lời giải" | bản nhanh cho ra file kết quả giống hệt từng byte bản chậm (`tests/golden.sh` kiểm) |
| fast path | nếu lấy hết mọi món trên lộ trình mà vẫn kịp giờ và không quá tải thì đó là đáp án, khỏi tính tiếp |

## Build và chạy

```bash
g++ -std=c++17 -O2 -o optv2 main.cpp            # Windows/MinGW: thêm -Wl,--stack,1073741824
./optv2 --inputfile x.thop --ants 10 --beta 2 --rho 0.5 --time 600 --seed 1 --outputfile x.sol
tests/golden.sh /tmp/g                           # 9 cấu hình kiểm "không đổi lời giải"
tests/check.sh /tmp/c                            # bản nhanh == bản định nghĩa (reference/)
```
