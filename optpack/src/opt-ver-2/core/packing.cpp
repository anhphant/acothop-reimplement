// LÀM GÌ:   chọn đồ cho MỘT lộ trình cố định: pack_items(tour).
//
// BÀI TOÁN CON. Lộ trình x_0 = 0, x_1, ..., x_{L-1} = đích đã cố định. Chọn tập món S để
//     max Σ_{j∈S} p_j    sao cho    Σ_{j∈S} w_j ≤ C    và    T(S) ≤ maxTime.
// "Trạm" là thành phố có ít nhất một món được chọn (thêm đích). Người đi thẳng từ trạm này sang trạm
// kế tiếp, nên lộ trình thực tế là 0 → trạm_1 → ... → đích. Đoạn thứ k dài d_k (khoảng cách giữa hai
// trạm liên tiếp) và được đi với vận tốc v_k = v_max − ν·W_k, W_k = tổng khối lượng đã nhặt trước
// đoạn đó, ν = (v_max − v_min)/C. Thời gian:  T(S) = Σ_k d_k / v_k.
//
// THUẬT TOÁN (tham lam ngẫu nhiên, theo Polyakovskiy và cộng sự, GECCO 2015):
//   lặp ptries lần:
//     rút θ, δ, γ ngẫu nhiên trong (0,1), chuẩn hóa để θ + δ + γ = 1;
//     điểm của món j:  s_j = p_j^θ / ( w_j^δ · D_j^γ ),   D_j = quãng đường còn lại từ thành phố của j
//                      đến đích dọc lộ trình (món nhặt sớm phải mang xa → điểm thấp);
//     xét các món theo s_j giảm dần; lấy món nếu sau khi lấy vẫn  Σw ≤ C  và  T ≤ maxTime;
//   trả về lần thử có tổng giá trị lớn nhất.
// Bản dễ đọc nhất của đúng thuật toán này: reference/pack_reference.cpp (khoảng 100 dòng, chậm).
// Bản ở đây cho kết quả giống hệt từng bit (-DPACK_VERIFY so hai bản), nhưng nhanh hơn nhiều nhờ:
//   (1) lối tắt: nếu lấy HẾT mọi món trên lộ trình mà vẫn khả thi thì đó là đáp án (pack_items);
//   (2) thay vì tính lại T(S ∪ {j}) từ đầu cho mỗi món, ước lượng phần tăng thêm Δt bằng một cận dưới
//       và một cận trên rẻ; chỉ khi hai cận không quyết định được mới tính chính xác (StationRoute).
//
// ĐẦU VÀO:  tour (thành phố theo thứ tự đi), bộ sinh số ngẫu nhiên toàn cục (3·ptries lần rút).
// ĐẦU RA:   Packing: picked[j] cho mỗi món, tổng giá trị, tổng khối lượng.
// GỌI TỪ:   State::solution_cost (core/route.cpp), core/setup.cpp, extensions/, tools/.
// TÀI LIỆU: README.md §3–§7 (chứng minh các cận), walkthrough.md §4.

#include <bits/stdc++.h>
#include "data_structures.cpp"   // Fenwick, radix_sort_scores
using namespace std;

struct Packing {
    bool picked[MAX_ITEMS];
    long totalWeight = 0, totalProfit = 0;
};

struct PackParameter {
    int ptries = 20;   // số lần thử với (θ, δ, γ) khác nhau; main đặt bằng --ptries
} packParams;

// ---- dữ liệu cố định của instance (packInit) ----
int itemsByCity[MAX_ITEMS];          // chỉ số món, xếp theo thành phố
int cityItemStart[MAX_CITIES + 1];   // món của thành phố c: itemsByCity[cityItemStart[c] .. cityItemStart[c+1])
int cityIdToNodeIdx[MAX_CITIES];     // số hiệu thành phố trong file -> chỉ số 0..n-1
long long cityW[MAX_CITIES], cityP[MAX_CITIES];   // tổng khối lượng / giá trị mọi món của thành phố
double nu;                           // ν = (v_max − v_min) / C: vận tốc giảm theo mỗi đơn vị khối lượng

// Điểm tính trong không gian log: log s_j = θ log p_j − δ log w_j − γ log D_j. Cùng thứ tự với s_j
// (log đơn điệu) nhưng bỏ được 3 phép pow cho mỗi món. Chỉ dùng được khi mọi p_j, w_j > 0.
static bool useLogScore = false;
static double logProfit[MAX_ITEMS], logWeight[MAX_ITEMS];

void packInit() {
    for (long i = 0; i < nCities; ++i) cityIdToNodeIdx[nodes[i].id] = (int)i;

    // món theo thành phố (đếm, cộng dồn, điền)
    static int count[MAX_CITIES];
    for (long i = 0; i < nCities; ++i) count[i] = 0;
    for (long k = 0; k < nItems; ++k) count[cityIdToNodeIdx[items[k].city]]++;
    cityItemStart[0] = 0;
    for (long i = 0; i < nCities; ++i) cityItemStart[i + 1] = cityItemStart[i] + count[i];
    for (long i = 0; i < nCities; ++i) count[i] = cityItemStart[i];
    for (long k = 0; k < nItems; ++k) itemsByCity[count[cityIdToNodeIdx[items[k].city]]++] = (int)k;

    for (long i = 0; i < nCities; ++i) { cityW[i] = 0; cityP[i] = 0; }
    for (long k = 0; k < nItems; ++k) {
        const int c = cityIdToNodeIdx[items[k].city];
        cityW[c] += items[k].weight;
        cityP[c] += items[k].profit;
    }

    nu = (maxSpeed - minSpeed) / capacity;

    useLogScore = true;
    for (long k = 0; useLogScore && k < nItems; ++k)
        if (items[k].profit <= 0 || items[k].weight <= 0) useLogScore = false;
    if (useLogScore)
        for (long k = 0; k < nItems; ++k) {
            logProfit[k] = log((double)items[k].profit);
            logWeight[k] = log((double)items[k].weight);
        }
    log_debug("packing: initialized, logscore=", (int)useLogScore);
}

// ============================================================================================
// Bước 1. Thông tin của lộ trình (không đổi trong một lần gọi): vị trí mỗi thành phố, quãng đường
// còn lại đến đích, các món nằm trên lộ trình.
// ============================================================================================
static bool in_tour[MAX_CITIES];
static int tour_pos[MAX_CITIES];          // vị trí của thành phố trên tour
static int dist_to_dest[MAX_CITIES];      // khoảng cách thẳng thành phố -> đích
static double dist_along[MAX_CITIES];     // quãng đường dọc tour từ thành phố 0 đến thành phố này
static double log_d_end[MAX_CITIES];      // log D (D = quãng đường còn lại đến đích)
static double pow_d_end[MAX_CITIES];      // D^γ (chỉ khi không dùng log)
static int tour_items[MAX_ITEMS];         // các món trên lộ trình, chỉ số tăng dần
static ItemScore item_scores[MAX_ITEMS];

static int prepare_route(const int* tour, int L, double& route_length) {
    PK_TIMER(c_collect);
    const int dest = tour[L - 1];
    for (int i = 0; i < L; ++i) {
        const int u = tour[i];
        in_tour[u] = true;
        tour_pos[u] = i;
        dist_to_dest[u] = distance(u, dest);
    }
    double along = 0.0;
    for (int i = 0; i < L - 1; ++i) {
        dist_along[tour[i]] = along;
        along += distance(tour[i], tour[i + 1]);
    }
    dist_along[tour[L - 1]] = along;
    route_length = along;

    int n = 0;
    for (int j = 0; j < nItems; ++j)
        if (in_tour[cityIdToNodeIdx[items[j].city]]) tour_items[n++] = j;

    if (useLogScore)
        for (int i = 0; i < L; ++i) {
            const int u = tour[i];
            log_d_end[u] = log(max(route_length - dist_along[u], 1e-12));
        }
    return n;
}

// ============================================================================================
// Bước 2. Điểm của các món cho một bộ (θ, δ, γ), rồi sắp xếp.
// Khóa sắp xếp TĂNG dần là −s_j (hoặc −log s_j), tức s_j giảm dần; hòa thì chỉ số món nhỏ trước.
// ============================================================================================
static void score_and_sort_items(const int* tour, int L, int n_items, double route_length,
                                 double theta, double delta, double gamma) {
    {
        PK_TIMER(c_score);
        if (useLogScore) {
            for (int it = 0; it < n_items; ++it) {
                const int j = tour_items[it];
                const int c = cityIdToNodeIdx[items[j].city];
                item_scores[it] = {delta * logWeight[j] + gamma * log_d_end[c] - theta * logProfit[j], j};
            }
        } else {
            for (int i = 0; i < L; ++i) {
                const int u = tour[i];
                pow_d_end[u] = pow(max(route_length - dist_along[u], 1e-12), gamma);
            }
            for (int it = 0; it < n_items; ++it) {
                const int j = tour_items[it];
                const int c = cityIdToNodeIdx[items[j].city];
                item_scores[it] = {-pow((double)items[j].profit, theta) /
                                   (pow((double)items[j].weight, delta) * pow_d_end[c]), j};
            }
        }
    }
    PK_TIMER(c_sort);
    radix_sort_scores(item_scores, n_items);
}

// ============================================================================================
// Bước 3. Lộ trình theo trạm, và câu hỏi "thêm món j thì có còn kịp giờ không?"
//
// Mọi đại lượng của một trạm được lưu tại VỊ TRÍ q của nó trên tour (không theo thứ tự trạm), nên
// thêm/bỏ một trạm chỉ tốn O(log L):
//   station_prev[q], station_next[q]  trạm liền trước / liền sau (danh sách liên kết theo thứ tự đi)
//   seg_len[q]              d của đoạn đi VÀO trạm q (từ trạm trước, hoặc từ thành phố 0)
//   load_at[c]              khối lượng đã chọn tại thành phố c
//   time_after[q], load_after[q]  thời gian và tải trọng khi rời trạm q (chỉ đúng với q < first_stale)
//   fen_len, fen_load, fen_count  tổng tiền tố (Fenwick) theo vị trí của d, của khối lượng, của số trạm
//
// Thêm món j (khối lượng w) ở vị trí p làm thời gian tăng Δt vì hai lý do:
//   (a) nếu p chưa là trạm: đường đi vòng qua p, đoạn trước→sau dài d_old được thay bằng
//       d_in + d_out; phần dài thêm g = d_in + d_out − d_old ≥ 0 (bất đẳng thức tam giác, CEIL_2D);
//   (b) mọi đoạn sau p chở nặng thêm w nên chậm hơn:  d/(v − νw) − d/v = d·ν·w / (v(v − νw)).
// Vận tốc giảm dọc tour và không bao giờ dưới  v_min' = v_max − ν(W + w), nên với v_p = vận tốc ngay
// tại p và D_after = tổng d các đoạn sau p:
//   cận dưới  Δt ≥ g / v_p     + ν·w·D_after / v_p²
//   cận trên  Δt ≤ g / v_min'  + ν·w·D_after / v_min'²
// Một cận chặt hơn (README §7, "cận Σd/s²") dùng A = Σ_q d_q / v_q² tại một trạng thái chính xác gần
// nhất. Quyết định:
//   T_lo + cận dưới  > maxTime (có biên)  → loại món, khỏi tính;
//   T_hi + cận trên  ≤ maxTime (có biên)  → nhận món, khỏi tính (T_lo, T_hi được cộng thêm hai cận);
//   còn lại → tính chính xác thời gian mới từ p đến đích (exact_check).
// Biên an toàn 1e-9·maxTime lớn hơn nhiều sai số làm tròn, nên mọi quyết định trùng với cách tính
// chính xác (đã kiểm với -DPACK_VERIFY).
// ============================================================================================
static int station_prev[MAX_CITIES], station_next[MAX_CITIES], seg_len[MAX_CITIES];
static long load_at[MAX_CITIES];
static double time_after[MAX_CITIES], new_time_after[MAX_CITIES];
static long load_after[MAX_CITIES], new_load_after[MAX_CITIES];
static long long fen_len_arr[MAX_CITIES + 2], fen_load_arr[MAX_CITIES + 2];
static int fen_count_arr[MAX_CITIES + 2];
#ifndef NO_SDS
// cận Σd/s²: vận tốc và d/v² của đoạn vào q tại lần dựng A gần nhất; Fenwick của d/v²
static double seg_speed[MAX_CITIES], seg_A[MAX_CITIES], fen_A_arr[MAX_CITIES + 2];
#endif

const double TIME_EPS = 1e-9;   // biên tuyệt đối khi loại món bằng cận

// Một món đang được xét, đặt vào lộ trình hiện tại.
struct Candidate {
    int item, city, pos;          // món, thành phố của nó, vị trí p trên tour
    long w;
    bool new_station;             // p chưa là trạm
    int prev_pos = -1, next_pos = -1;   // trạm trước / sau p (khi p là trạm mới)
    int d_in = 0, d_out = 0, d_old = 0, detour = 0;   // g = d_in + d_out − d_old
    long long len_after = 0;      // D_after: tổng d các đoạn sau p (sau khi chèn p)
};

struct StationRoute {
    const int* tour = nullptr;
    int L = 0, dest = 0, head = 0;      // head = trạm đầu tiên
    Fenwick<long long> fen_len, fen_load;
    Fenwick<int> fen_count;
    long long len_total = 0;            // tổng d của mọi đoạn
    double time_exact = 0;              // T chính xác tại lần tính chính xác gần nhất
    double time_lo = 0, time_hi = 0;    // cận dưới / trên của T hiện tại
    int first_stale = INT_MAX;          // time_after/load_after chỉ đúng với trạm ở vị trí < first_stale
    double SAFE = 0, REJ = 0;           // maxTime·(1 − 1e-9) và maxTime·(1 + 1e-9) + TIME_EPS
#ifndef NO_SDS
    Fenwick<double> fen_A;
    double A_total = 0, slowest = 0;    // A = Σ d/v² và vận tốc chậm nhất tại lần dựng A
    long load_since_A = 0;              // khối lượng đã nhận kể từ lần dựng A
#endif

    // lộ trình rỗng: chỉ một đoạn 0 → đích
    void start(const int* tour_, int L_) {
        tour = tour_; L = L_; dest = tour[L - 1]; head = L - 1;
        fen_len.init(fen_len_arr, L); fen_load.init(fen_load_arr, L); fen_count.init(fen_count_arr, L);
        station_prev[L - 1] = -1; station_next[L - 1] = -1;
        seg_len[L - 1] = distance(0, dest);
        time_after[L - 1] = distance(0, dest) * (1.0 / maxSpeed);
        load_after[L - 1] = 0;
        time_exact = time_after[L - 1];
        fen_len.add(L - 1, seg_len[L - 1]);
        fen_count.add(L - 1, 1);
        len_total = seg_len[L - 1];
        first_stale = INT_MAX;
        time_hi = time_exact; time_lo = time_exact;
        SAFE = maxTime * (1.0 - 1e-9);
#ifndef NO_SDS
        REJ = maxTime * (1.0 + 1e-9) + TIME_EPS;
        fen_A.init(fen_A_arr, L);
        A_total = 0; slowest = maxSpeed; load_since_A = 0;
        rebuild_A();
#endif
    }

    // trả Fenwick và load_at về 0 cho lần thử sau (chỉ ở các trạm, không quét cả tour)
    void finish() {
        for (int q = head; q >= 0; q = station_next[q]) {
            fen_len.add(q, -(long long)seg_len[q]);
            fen_load.add(q, -(long long)load_at[tour[q]]);
            fen_count.add(q, -1);
        }
        for (int q = head; q >= 0; q = station_next[q]) load_at[tour[q]] = 0;
    }

    Candidate locate(int j) const {
        Candidate c;
        c.item = j; c.w = items[j].weight;
        c.city = cityIdToNodeIdx[items[j].city];
        c.pos = tour_pos[c.city];
        const int p = c.pos;
        c.new_station = (load_at[c.city] == 0 && c.city != dest);
        if (c.new_station) {
            const int before = fen_count.prefix(p - 1);           // số trạm trước p
            c.prev_pos = (before == 0) ? -1 : fen_count.kth_one(before);
            c.next_pos = fen_count.kth_one(before + 1);           // luôn có: đích ở vị trí L-1 > p
            const int prev_city = (c.prev_pos < 0) ? 0 : tour[c.prev_pos];
            c.d_in = distance(prev_city, c.city);
            c.d_out = distance(c.city, tour[c.next_pos]);
            c.d_old = seg_len[c.next_pos];
            c.detour = c.d_in + c.d_out - c.d_old;
            c.len_after = len_total - fen_len.prefix(p) - c.d_old + c.d_out;
        } else {
            c.len_after = len_total - fen_len.prefix(p);
        }
        return c;
    }

    // cận dưới / trên đơn giản của Δt (xem đầu mục)
    double cheap_lower(const Candidate& c) const {
        const double v_p = maxSpeed - nu * (double)(c.new_station ? fen_load.prefix(c.pos - 1) : fen_load.prefix(c.pos));
        return c.detour / v_p + nu * (double)c.w * (double)c.len_after / (v_p * v_p);
    }
    double cheap_upper(const Candidate& c, long load_with_item) const {
        const double v_min = maxSpeed - nu * (double)load_with_item;
        return c.detour / v_min + nu * (double)c.w * (double)c.len_after / (v_min * v_min);
    }

#ifndef NO_SDS
    // Dựng lại A = Σ d_q / v_q² từ trạng thái chính xác hiện tại. O(L).
    void rebuild_A() {
        SP(pk.rebuild_n++; pk.rebuild_len += L);
        PK_TIMER(c_rebuild);
        for (int i = 1; i <= L; ++i) fen_A.f[i] = 0.0;
        long load = 0; A_total = 0;
        for (int q = head; q >= 0; q = station_next[q]) {
            const double speed = maxSpeed - nu * load;
            seg_speed[q] = speed; seg_A[q] = seg_len[q] / (speed * speed);
            fen_A.f[q + 1] = seg_A[q]; A_total += seg_A[q];
            load += load_at[tour[q]];
        }
        for (int i = 1; i <= L; ++i) { const int up = i + (i & -i); if (up <= L) fen_A.f[up] += fen_A.f[i]; }
        slowest = maxSpeed - nu * load; load_since_A = 0;
    }

    // Cận Σd/s² của Δt. Từ lần dựng A, mỗi vận tốc thật v'_q nằm trong [v_q − ν·dW, v_q]
    // (dW = load_since_A), nên với A_after = Σ_{q sau p} d_q / v_q²:
    //   ν·w·A_after ≤ phần (b) ≤ ν·w·A_after · s² / ((s − ν dW)(s − ν(dW + w))),  s = slowest.
    void sds_bounds(const Candidate& c, double& lo, double& hi) const {
        PK_INC(sds_n);
        double A_after;
        if (c.new_station) {
            const double sn = seg_speed[c.next_pos];
            A_after = A_total - fen_A.prefix(c.next_pos - 1) - seg_A[c.next_pos] + c.d_out / (sn * sn);
        } else {
            A_after = A_total - fen_A.prefix(c.pos);
        }
        const double errA = 1e-12 * A_total;   // sai số cộng dồn của Fenwick số thực
        const double lo1 = slowest - nu * (double)load_since_A, lo2 = slowest - nu * (double)(load_since_A + c.w);
        const double F = (slowest * slowest) / (lo1 * lo2);
        double g_lo = 0, g_hi = 0;               // phần (a): g / v với v trong [sn − ν dW, sn]
        if (c.new_station) {
            const double sn = seg_speed[c.next_pos], sl = sn - nu * (double)load_since_A;
            if (c.detour >= 0) { g_lo = c.detour / sn; g_hi = c.detour / sl; }
            else               { g_lo = c.detour / sl; g_hi = c.detour / sn; }
        }
        const double nw = nu * (double)c.w;
        lo = g_lo + nw * max(0.0, A_after - errA);
        hi = (g_hi + nw * (A_after + errA) * F) * (1.0 + 1e-12) + 1e-12;
    }

    // Thử thắt hai cận bằng cận Σd/s². Trả false nếu cận dưới đủ để loại món.
    bool tighten_with_sds(const Candidate& c, double cheap_hi, double& lo, double& hi) const {
        double lo2, hi2;
        sds_bounds(c, lo2, hi2);
        if (time_lo + lo2 > REJ) { PK_INC(lb2_skip); return false; }
        hi = min(cheap_hi, hi2); lo = max(lo, lo2);
        return true;
    }
#endif

    // Tính lại chính xác time_after/load_after từ trạm cũ nhất bị lỗi thời đến đích.
    void refresh_times() {
        SP(pk.recomp_n++);
        PK_TIMER(c_recomp);
        const int d = first_stale, pv = station_prev[d];
        double t = (pv < 0) ? 0.0 : time_after[pv];
        long load = (pv < 0) ? 0 : load_after[pv];
        for (int q = d; q >= 0; q = station_next[q]) {
            PK_INC(recomp_len);
            const double speed = maxSpeed - nu * load;
            t += seg_len[q] / speed;
            load += load_at[tour[q]];
            time_after[q] = t;
            load_after[q] = load;
        }
        time_exact = t;
        time_hi = t; time_lo = t;
        first_stale = INT_MAX;
    }

    void link(const Candidate& c) {          // chèn trạm p giữa prev_pos và next_pos
        const int p = c.pos;
        station_prev[p] = c.prev_pos; station_next[p] = c.next_pos;
        station_prev[c.next_pos] = p;
        if (c.prev_pos < 0) head = p; else station_next[c.prev_pos] = p;
        seg_len[p] = c.d_in;
        seg_len[c.next_pos] = c.d_out;
        fen_count.add(p, 1);
    }
    void unlink(const Candidate& c) {
        station_prev[c.next_pos] = c.prev_pos;
        if (c.prev_pos < 0) head = c.next_pos; else station_next[c.prev_pos] = c.next_pos;
        seg_len[c.next_pos] = c.d_old;
        fen_count.add(c.pos, -1);
    }

    // Tính chính xác T sau khi thêm món (đã link và đã cộng load_at). Nếu kịp giờ thì ghi nhận
    // thời gian mới của các trạm từ p đến đích và trả true.
    bool exact_check(const Candidate& c) {
        SP(pk.exact_n++);
        PK_TIMER(c_exact);
        const int p = c.pos;
        double t; long load; int start;
        if (c.new_station) {
            t = (c.prev_pos < 0) ? 0.0 : time_after[c.prev_pos];
            load = (c.prev_pos < 0) ? 0 : load_after[c.prev_pos];
            start = p;
        } else {
            t = time_after[p];
            load = load_after[p] + c.w;
            start = station_next[p];
        }
        for (int q = start; q >= 0; q = station_next[q]) {
            PK_INC(exact_len);
            const double speed = maxSpeed - nu * load;
            t += seg_len[q] / speed;
            if (t > maxTime) { PK_INC(exact_rej); return false; }   // luật của thop_check.py: T ≤ maxTime
#ifndef NO_SDS
            // độ trễ so với lịch cũ chỉ tăng dọc tour, nên T cuối ≥ time_exact + độ trễ hiện tại
            if (q != p && time_exact + (t - time_after[q]) > REJ) { PK_INC(exact_rej); return false; }
#endif
            load += load_at[tour[q]];
            new_time_after[q] = t;
            new_load_after[q] = load;
        }
        PK_INC(exact_acc);
        time_exact = t; time_hi = t; time_lo = t;
        if (!c.new_station) load_after[p] += c.w;
        for (int q = start; q >= 0; q = station_next[q]) {
            time_after[q] = new_time_after[q];
            load_after[q] = new_load_after[q];
        }
        return true;
    }

    // Món đã được nhận: cập nhật tổng tiền tố (và A).
    void commit(const Candidate& c) {
        fen_load.add(c.pos, c.w);
#ifndef NO_SDS
        if (c.new_station) {   // đoạn vào next_pos bị tách làm hai; cả hai giữ vận tốc lúc dựng A
            const double sn = seg_speed[c.next_pos], a_out = c.d_out / (sn * sn);
            seg_speed[c.pos] = sn; seg_A[c.pos] = c.d_in / (sn * sn);
            fen_A.add(c.pos, seg_A[c.pos]);
            fen_A.add(c.next_pos, a_out - seg_A[c.next_pos]);
            A_total += seg_A[c.pos] + a_out - seg_A[c.next_pos];
            seg_A[c.next_pos] = a_out;
        }
        load_since_A += c.w;
#endif
        if (c.new_station) {
            fen_len.add(c.pos, c.d_in);
            fen_len.add(c.next_pos, (long long)c.d_out - c.d_old);
            len_total += c.d_in + c.d_out - c.d_old;
        }
    }

    // Câu hỏi chính: thêm món j vào tập đã chọn (tổng khối lượng hiện tại = load) có còn kịp giờ?
    // Nếu có thì món được ghi nhận vào lộ trình và trả true.
    bool try_add(int j, long load) {
        Candidate c = locate(j);
        double lo = cheap_lower(c);
        if (time_lo + lo > maxTime + TIME_EPS) { PK_INC(lb_skip); return false; }
        const double cheap_hi = cheap_upper(c, load + c.w);
        double hi = cheap_hi;
#ifndef NO_SDS
        if (time_hi + cheap_hi > SAFE && !tighten_with_sds(c, cheap_hi, lo, hi)) return false;
#endif
        bool sure = (time_hi + hi <= SAFE);   // chắc chắn kịp giờ mà không cần tính chính xác
        if (!sure && first_stale != INT_MAX) {
            refresh_times();                  // cận đã lỏng vì nhiều lần nhận "chắc chắn": làm mới
#ifndef NO_SDS
            if (!tighten_with_sds(c, cheap_hi, lo, hi)) return false;
            if (time_hi + hi > SAFE && load_since_A > 0) {   // A cũ quá lỏng: dựng lại rồi thử lần nữa
                rebuild_A();
                if (!tighten_with_sds(c, cheap_hi, lo, hi)) return false;
            }
#endif
            sure = (time_hi + hi <= SAFE);
        }
        if (!sure) {   // cận dưới cổ điển: đi vòng ở v_max và mang w suốt quãng còn lại đến đích ở v_max
            const double slack = maxTime - time_exact;
            const double min_dt = c.detour * (1.0 / maxSpeed) + (c.w * dist_to_dest[c.city]) * (nu / (maxSpeed * maxSpeed));
            if (min_dt > slack + TIME_EPS) { PK_INC(mindt_skip); return false; }
        }

        if (c.new_station) { PK_INC(newst); link(c); }
        load_at[c.city] += c.w;
        bool ok = true;
        if (sure) {
            PK_INC(fast);
            time_hi += hi; time_lo += lo;
            if (c.pos < first_stale) first_stale = c.pos;   // thời gian của các trạm từ p trở đi đã cũ
        } else {
            ok = exact_check(c);
        }
        if (ok) { commit(c); return true; }
        load_at[c.city] -= c.w;
        if (c.new_station) unlink(c);
        return false;
    }
};

// ============================================================================================
// Bước 4. Một lần thử tham lam, và toàn bộ greedy_pack.
// ============================================================================================
static int picked_items[MAX_ITEMS], best_picked_items[MAX_ITEMS];

struct GreedyResult { long profit = 0, weight = 0; int n_picked = 0; };

static GreedyResult greedy_fill(const int* tour, int L, int n_items) {
    PK_TIMER(c_greedy);
    static StationRoute route;
    route.start(tour, L);
    GreedyResult g;
    for (int k = 0; k < n_items; ++k) {
        const int j = item_scores[k].idx;
        if (g.weight + items[j].weight > capacity) { PK_INC(cap_skip); continue; }
        PK_INC(tried);
        if (!route.try_add(j, g.weight)) continue;
        PK_INC(accepted);
        g.profit += items[j].profit;
        g.weight += items[j].weight;
        picked_items[g.n_picked++] = j;
    }
    route.finish();
    return g;
}

long long g_pack_calls = 0;
static Packing greedy_pack(const int* tour, int tourLen) {
    ++g_pack_calls;
    SP(pk.calls++);
    PK_TIMER(c_total);
    double route_length;
    const int n_items = prepare_route(tour, tourLen, route_length);
    SP(pk.items_avail += n_items; g_pk_last_avail = n_items);

    GreedyResult best;
    for (int attempt = 0; attempt < packParams.ptries; attempt++) {
        SP(pk.attempts++);
        double theta = ran01(&seed), delta = ran01(&seed), gamma = ran01(&seed);
        const double sum = theta + delta + gamma;
        theta /= sum; delta /= sum; gamma /= sum;
        score_and_sort_items(tour, tourLen, n_items, route_length, theta, delta, gamma);
        const GreedyResult g = greedy_fill(tour, tourLen, n_items);
        if (g.profit > best.profit) {
            best = g;
            memcpy(best_picked_items, picked_items, g.n_picked * sizeof(int));
        }
    }

    for (int i = 0; i < tourLen; ++i) in_tour[tour[i]] = false;
    Packing plan;
    memset(plan.picked, 0, nItems);
    for (int q = 0; q < best.n_picked; ++q) plan.picked[best_picked_items[q]] = true;
    plan.totalProfit = best.profit;
    plan.totalWeight = best.weight;
    SP(g_pk_last_sel = best.n_picked);
    return plan;
}

// ============================================================================================
// Lối tắt "lấy hết". Nếu lấy MỌI món của mọi thành phố trên lộ trình mà vẫn  W ≤ C  và  T ≤ maxTime
// thì đó là đáp án tối ưu cho lộ trình này, và greedy_pack cũng sẽ trả đúng kế hoạch đó (mọi tập con
// của một tập khả thi đều khả thi, vì bỏ trạm chỉ làm đường ngắn đi — bất đẳng thức tam giác). Khi đó
// bỏ qua toàn bộ việc tính điểm, sắp xếp, tham lam. Vẫn rút 3·ptries số ngẫu nhiên như greedy_pack
// để dãy số ngẫu nhiên về sau không đổi. Kiểm chứng: -DFP_VERIFY. Tắt để so sánh: -DNO_FASTPATH.
// ============================================================================================
struct FastPathStat {
    long long calls = 0, hits = 0, fallback = 0, fb_cap = 0, fb_time = 0;
    long long hit_items = 0, check_cities = 0;
    double t_check_hit = 0, t_check_fb = 0, t_fill = 0, t_full_fb = 0, t_total = 0;
} fp;
static inline double fp_now() { return chrono::duration<double>(chrono::steady_clock::now().time_since_epoch()).count(); }

// 0 = khả thi, 1 = quá tải, 2 = trễ giờ. Cùng mô hình trạm và cùng phép tính với greedy_pack.
[[maybe_unused]] static int fits_if_take_everything(const int* tour, int tourLen, long long& W, long long& P, double& t) {
    const int dest = tour[tourLen - 1];
    int prev_station = 0;
    long load = 0;
    W = 0; P = 0; t = 0.0;
    for (int i = 0; i < tourLen; ++i) {
        const int u = tour[i];
        const long long cw = cityW[u];
        if (cw == 0 && u != dest) continue;                // không phải trạm
        t += distance(prev_station, u) / (maxSpeed - nu * load);
        if (t > maxTime) { fp.check_cities += i + 1; return 2; }   // t chỉ tăng thêm
        W += cw; P += cityP[u];
        if (W > capacity) { fp.check_cities += i + 1; return 1; }
        load = (long)W;
        prev_station = u;
    }
    fp.check_cities += tourLen;
    return 0;
}

[[maybe_unused]] static Packing take_everything(const int* tour, int tourLen, long long W, long long P) {
    Packing plan;
    memset(plan.picked, 0, nItems);
    long long n = 0;
    for (int i = 0; i < tourLen; ++i) {
        const int u = tour[i];
        for (int k = cityItemStart[u]; k < cityItemStart[u + 1]; ++k) plan.picked[itemsByCity[k]] = true;
        n += cityItemStart[u + 1] - cityItemStart[u];
    }
    plan.totalProfit = (long)P;
    plan.totalWeight = (long)W;
    for (int a = 0; a < packParams.ptries; ++a) { ran01(&seed); ran01(&seed); ran01(&seed); }
    fp.hit_items += n;
    SP(pk.calls++; pk.items_avail += n; g_pk_last_avail = (int)n; g_pk_last_sel = (int)n);
    return plan;
}

Packing pack_items(const int* tour, int tourLen) {
    const double t0 = fp_now();
    fp.calls++;
    [[maybe_unused]] const long seed_in = seed;   // trạng thái RNG lúc vào, cho các verify hook
#ifndef NO_FASTPATH
    long long W, P; double t_all;
    const int r = fits_if_take_everything(tour, tourLen, W, P, t_all);
    const double t1 = fp_now();
    if (r == 0) {
        fp.hits++; fp.t_check_hit += t1 - t0;
        ++g_pack_calls;
        Packing plan = take_everything(tour, tourLen, W, P);
        const double t2 = fp_now();
        fp.t_fill += t2 - t1; fp.t_total += t2 - t0;
        SP(g_pk_end_tsc = pk_tsc());
        VERIFY_FASTPATH_HIT(tour, tourLen, seed_in, plan, W, P, t_all);
        VERIFY_PACK(tour, tourLen, seed_in, plan);
        return plan;
    }
    fp.fallback++; (r == 1 ? fp.fb_cap : fp.fb_time)++;
    fp.t_check_fb += t1 - t0;
#else
    const double t1 = t0;
#endif
    Packing plan = greedy_pack(tour, tourLen);
    const double t2 = fp_now();
    fp.t_full_fb += t2 - t1; fp.t_total += t2 - t0;
    SP(g_pk_end_tsc = pk_tsc());
    VERIFY_FASTPATH_MISS(tour, tourLen, plan);
    VERIFY_PACK(tour, tourLen, seed_in, plan);
    return plan;
}

void fp_report() {
#ifdef NO_FASTPATH
    printf("[fp] mode=OFF (baseline: pack_full only)\n");
#else
    printf("[fp] mode=ON\n");
#endif
    printf("[fp] pack() calls=%lld hits=%lld (%.1f %%) fallback=%lld (capacity=%lld time=%lld)\n",
           fp.calls, fp.hits, fp.calls ? 100.0 * fp.hits / fp.calls : 0.0, fp.fallback, fp.fb_cap, fp.fb_time);
    printf("[fp] check time: hits %.4f s, fallbacks %.4f s, cities scanned %lld\n",
           fp.t_check_hit, fp.t_check_fb, fp.check_cities);
    printf("[fp] fill (all-items plan + RNG skip): %.4f s for %lld items\n", fp.t_fill, fp.hit_items);
    printf("[fp] pack_full() time on fallback (or all, if OFF) calls: %.3f s\n", fp.t_full_fb);
    printf("[fp] total pack() time: %.3f s\n", fp.t_total);
    VERIFY_REPORT();
}
