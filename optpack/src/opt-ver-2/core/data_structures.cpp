// LÀM GÌ:   hai cấu trúc dữ liệu cho core/packing.cpp. Người đọc thuật toán chọn đồ có thể coi
//           chúng là hộp đen, chỉ cần biết chúng làm gì:
//             Fenwick<T>          dãy a[0..n-1] (ban đầu toàn 0) với 3 thao tác, mỗi thao tác O(log n):
//                                   add(i, v)       a[i] += v
//                                   prefix(i)       a[0] + a[1] + ... + a[i]       (prefix(-1) = 0)
//                                   kth_one(k)      khi mọi a[i] là 0 hoặc 1: vị trí i của số 1 thứ k
//             radix_sort_scores() sắp các món theo (điểm tăng dần, hòa thì chỉ số tăng dần) trong O(n);
//                                 cho đúng thứ tự như std::sort với ItemScore::operator<.
// GỌI TỪ:   core/packing.cpp (include file này).

// =============================================================================================
// Cây Fenwick (Fenwick 1994).
//
// Ý tưởng: không lưu a[] mà lưu f[1..n], mỗi f[j] là tổng một ĐOẠN của a kết thúc ở a[j-1].
// Độ dài đoạn = bit 1 thấp nhất của j, tức low(j) = j & -j:
//
//     f[j] = a[j - low(j)] + ... + a[j - 1]
//
//     j      :  1    2      3    4          5    6      7    8
//     low(j) :  1    2      1    4          1    2      1    8
//     f[j]   :  a0   a0+a1  a2   a0+..+a3   a4   a4+a5  a6   a0+..+a7
//
// prefix(i): tổng a[0..i] = ghép các đoạn, đi từ j = i+1 xuống, mỗi bước j -= low(j).
//            ví dụ prefix(6) = f[7] + f[6] + f[4] = a6 + (a4+a5) + (a0+..+a3).
// add(i, v): mọi f[j] có đoạn chứa a[i]; đi từ j = i+1 lên, mỗi bước j += low(j).
// Cả hai vòng chỉ có O(log n) bước.
//
// Bộ nhớ f[] do người gọi cấp (mảng tĩnh, ban đầu toàn 0); init() không xóa nó.
template <class T>
struct Fenwick {
    T* f = nullptr;
    int n = 0;
    int top = 1;   // lũy thừa của 2 lớn nhất <= n: bước nhảy đầu tiên của kth_one

    void init(T* storage, int size) {
        f = storage;
        n = size;
        top = 1;
        while (top * 2 <= n) top *= 2;
    }

    void add(int i, T v) {
        for (int j = i + 1; j <= n; j += j & -j) f[j] += v;
    }

    T prefix(int i) const {
        T sum = 0;
        for (int j = i + 1; j > 0; j -= j & -j) sum += f[j];
        return sum;
    }

    // Khi mọi a[i] là 0 hoặc 1 (Fenwick "đếm"): vị trí i sao cho a[i] = 1 và prefix(i) = k (k >= 1).
    // Tìm nhị phân trên cây: thử nhảy các bước top, top/2, ..., 1; nhảy nếu đoạn nhảy qua
    // chứa ít hơn k số 1 (bớt k đi số đó). Cuối cùng j = số phần tử đứng trước vị trí cần tìm.
    int kth_one(int k) const {
        int j = 0;
        for (int step = top; step > 0; step /= 2) {
            if (j + step <= n && f[j + step] < k) {
                j += step;
                k -= f[j];
            }
        }
        return j;
    }
};

// =============================================================================================
// Sắp xếp các món theo điểm.

// Một món và điểm của nó. Thứ tự: điểm tăng dần, hòa thì chỉ số món tăng dần.
struct ItemScore {
    double score;
    int idx;
    bool operator<(const ItemScore& other) const {
        return score < other.score || (score == other.score && idx < other.idx);
    }
};

// Đổi double thành số nguyên 64 bit có CÙNG THỨ TỰ, để sắp số nguyên thay cho số thực:
//   số >= 0: bật bit dấu    -> đứng sau mọi số âm, thứ tự giữ nguyên
//   số <  0: đảo mọi bit    -> số âm hơn thành khóa nhỏ hơn
// -0.0 được đổi thành +0.0 trước (hai số này bằng nhau khi so sánh double).
static inline uint64_t score_to_key(double s) {
    if (s == 0.0) s = 0.0;
    uint64_t b;
    memcpy(&b, &s, sizeof b);
    return (b >> 63) ? ~b : (b | 0x8000000000000000ULL);
}
static inline double key_to_score(uint64_t k) {   // ngược lại của score_to_key
    uint64_t b = (k >> 63) ? (k & 0x7FFFFFFFFFFFFFFFULL) : ~k;
    double s;
    memcpy(&s, &b, sizeof s);
    return s;
}

// Radix sort LSD: chia khóa 64 bit thành 6 "chữ số" 11 bit (6 × 11 = 66 >= 64), rồi sắp ổn định
// theo từng chữ số, từ chữ số thấp nhất lên. Sau lượt cuối, các khóa đã được sắp hoàn toàn.
// Mỗi lượt là một counting sort: đếm số khóa có mỗi chữ số, đổi số đếm thành vị trí bắt đầu,
// rồi rải từng khóa vào vị trí của nó (giữ nguyên thứ tự cũ giữa các khóa cùng chữ số = ổn định).
//
// Luật hòa: a[] được điền theo idx tăng dần, và sort ổn định, nên các món cùng điểm vẫn theo idx tăng.
// Tăng tốc: lượt nào mà mọi khóa có cùng một chữ số thì không làm gì, bỏ qua (thường chỉ vài lượt chạy thật).
constexpr int RADIX_BITS = 11;
constexpr int RADIX_BUCKETS = 1 << RADIX_BITS;
constexpr int RADIX_PASSES = 6;

static inline int radix_digit(uint64_t key, int pass) {
    return (int)((key >> (pass * RADIX_BITS)) & (RADIX_BUCKETS - 1));
}

// Hai cặp mảng (khóa, chỉ số), dùng luân phiên làm nguồn và đích của mỗi lượt.
static uint64_t radix_keys_a[MAX_ITEMS], radix_keys_b[MAX_ITEMS];
static int radix_idx_a[MAX_ITEMS], radix_idx_b[MAX_ITEMS];

static void radix_sort_scores(ItemScore* a, int n) {
    // 1. tính khóa, và đếm chữ số của mọi lượt trong cùng một lần duyệt
    static int count[RADIX_PASSES][RADIX_BUCKETS];
    memset(count, 0, sizeof count);
    for (int i = 0; i < n; ++i) {
        uint64_t key = score_to_key(a[i].score);
        radix_keys_a[i] = key;
        radix_idx_a[i] = a[i].idx;
        for (int pass = 0; pass < RADIX_PASSES; ++pass) count[pass][radix_digit(key, pass)]++;
    }

    // 2. mỗi lượt một counting sort, từ chữ số thấp lên
    uint64_t *src_key = radix_keys_a, *dst_key = radix_keys_b;
    int *src_idx = radix_idx_a, *dst_idx = radix_idx_b;
    for (int pass = 0; pass < RADIX_PASSES; ++pass) {
        int* start = count[pass];

        // mọi khóa cùng chữ số <=> ô khác 0 đầu tiên chứa cả n khóa
        bool all_same = false;
        for (int r = 0; r < RADIX_BUCKETS; ++r)
            if (start[r]) { all_same = (start[r] == n); break; }
        if (all_same) continue;

        // số đếm -> vị trí bắt đầu của mỗi ô (tổng tiền tố, không tính ô đó)
        int sum = 0;
        for (int r = 0; r < RADIX_BUCKETS; ++r) { int c = start[r]; start[r] = sum; sum += c; }

        for (int i = 0; i < n; ++i) {
            int pos = start[radix_digit(src_key[i], pass)]++;
            dst_key[pos] = src_key[i];
            dst_idx[pos] = src_idx[i];
        }
        swap(src_key, dst_key);
        swap(src_idx, dst_idx);
    }

    // 3. chép kết quả về a[]
    for (int i = 0; i < n; ++i) {
        a[i].score = key_to_score(src_key[i]);
        a[i].idx = src_idx[i];
    }
}
