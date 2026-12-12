// LÀM GÌ:   2-opt "first improvement" trên một lộ trình: lặp lại "tìm hai cạnh có thể nối chéo lại cho
//           ngắn hơn, nối lại ngay" cho đến khi không còn cặp nào như vậy. Bản chép trung thành ls.c của
//           aco++ / realbench (Thomas Stützle, GPL): cùng thứ tự duyệt, cùng số lần rút RNG, nên cùng
//           kết quả. Khoảng cách tính lại từ tọa độ thay cho ma trận n × n.
// ĐẦU VÀO:  tour đóng [0, ..., đích, dummy, 0] (Solver::ls_run dựng nó). Dummy cách đích và 0 một
//           khoảng 0, cách mọi thành phố khác 1e9, nên lộ trình mở 0 → đích thành một chu trình.
// ĐẦU RA:   tour đã sửa tại chỗ, xoay lại để bắt đầu bằng 0.
// GỌI TỪ:   Solver::ls_run (core/solver.cpp).
//
// Một bước 2-opt. Bỏ hai cạnh (a, b) và (c, e) của chu trình, nối lại thành (a, c) và (b, e), tức là đảo
// ngược đoạn b ... c. Độ dài thay đổi một lượng
//     gain = d(a, c) + d(b, e) − d(a, b) − d(c, e),
// và gain < 0 nghĩa là đường ngắn đi.
// Hai mẹo giúp tìm nhanh (không bỏ sót bước nào mà bản quét hết sẽ thấy trước):
//   - Láng giềng gần. Nếu gain < 0 thì ít nhất một cạnh mới ngắn hơn cạnh cũ kề nó. Vì vậy từ mỗi nút a
//     chỉ cần thử các c trong danh sách láng giềng gần của a, theo khoảng cách tăng dần, và dừng ngay khi
//     d(a, c) ≥ d(a, b). Thử cả hai phía: b là nút sau a, rồi b là nút trước a.
//   - Don't-look bit. Nút đã thử mà không tìm được bước nào thì bỏ qua, cho đến khi một cạnh kề nó đổi.

#include <bits/stdc++.h>
using namespace std;

long int nn_ls   = 20;   // số láng giềng gần dùng trong 2-opt (--nnls; ACOinit đặt lại)
long int nn_ants = 20;   // số láng giềng gần khi kiến vẽ đường (--nnants; ACOinit đặt lại)

static long int LS_N;    // nCities + 1 (kể cả dummy), như instance.n của realbench

void ls_init() {
    LS_N = (long int)nCities + 1;
}

/* ---- Danh sách láng giềng theo thành phố: tính một lần mỗi run ----------------------------------
 * d(a, b) chỉ phụ thuộc tọa độ, không phụ thuộc lộ trình, nên k = min(max(nn_ls, nn_ants), nCities − 1)
 * thành phố gần nhất của mỗi thành phố được tính một lần bằng grid_knn(). Mỗi lần gọi 2-opt chỉ còn
 * đổi tên thành phố sang vị trí trong tour: O(n · k) thay cho sort O(n² log n) của realbench. */
static long int city_nn[MAX_CITIES + 1][MAX_KN + 1];
static long int city_nn_k = 0;
static bool city_nn_ready = false;

static void build_city_nn() {
    long int k = max(nn_ls, nn_ants);
    const long int m = (long int)nCities;
    if (k >= m) k = m - 1;
    if (k > MAX_KN) k = MAX_KN;
    city_nn_k = k;
    city_nn_ready = true;
    if (k <= 0) return;
    static int g[MAX_CITIES][MAX_KN];
    grid_knn((int)k, g);
    for (long int city = 0; city < m; ++city)
        for (long int i = 0; i < k; ++i) city_nn[city][i] = g[city][i];
}

/* ---- Một lần chạy 2-opt trên một tour ------------------------------------------------------------
 * Bên trong, mỗi nút được gọi bằng vị trí ban đầu của nó trong tour (0 .. n − 1); city_of[v] là thành
 * phố thật. tour[p] là nút đang ở vị trí p, pos[v] là vị trí của nút v, và tour[n] = tour[0]. */
struct TwoOpt {
    long int* tour;
    long int n;                   // số nút của chu trình (kể cả dummy)
    long int K;                   // số láng giềng thử từ mỗi nút: min(n − 1, nn_ls)
    vector<long int> city_of;     // nút → thành phố
    vector<long int> pos;         // nút → vị trí
    vector<long int> nn;          // nn[v·K + h]: láng giềng gần thứ h của nút v (dạng nút)
    vector<char> dont_look;
    long int exchanges = 0;

    long int d(long int a, long int b) const { return distance((int)city_of[a], (int)city_of[b]); }
    long int next(long int v) const { return tour[pos[v] + 1]; }
    long int prev(long int v) const { return pos[v] > 0 ? tour[pos[v] - 1] : tour[n - 1]; }

    TwoOpt(long int* t, long int t_size) : tour(t), n(t_size - 1) {
        K = min(n - 1, nn_ls);
        city_of.assign(tour, tour + n);
        build_neighbor_lists();
        for (long int i = 0; i < n; i++) tour[i] = i;   // từ đây tour chứa nút, không chứa thành phố
        pos.resize(n);
        for (long int i = 0; i < n; i++) pos[tour[i]] = i;
        dont_look.assign(n, 0);
    }

    // Láng giềng của nút v = các thành phố gần city_of[v] (theo city_nn) có mặt trong tour, đổi sang nút.
    // Thiếu thì chèn nút dummy vào cuối: d(·, dummy) = 1e9 nên vòng thử luôn dừng ở đó.
    void build_neighbor_lists() {
        if (!city_nn_ready) build_city_nn();
        vector<long int> node_of(LS_N, -1);              // thành phố → nút (−1: không có trong tour)
        for (long int i = 0; i < n; ++i) node_of[city_of[i]] = i;
        const long int dummy = node_of[nCities];
        nn.resize(n * K);
        for (long int v = 0; v < n; v++) {
            long int* list = &nn[v * K];
            long int cnt = 0;
            const long int city = city_of[v];
            if (city >= 0 && city < (long int)nCities) {
                for (long int i = 0; i < city_nn_k && cnt < K; ++i) {
                    const long int c2 = city_nn[city][i];
                    if (c2 == city || c2 >= (long int)nCities || node_of[c2] < 0) continue;
                    list[cnt++] = node_of[c2];
                }
            }
            for (; cnt < K; ++cnt) list[cnt] = (dummy >= 0) ? dummy : v;
        }
    }

    // Tìm một bước cải thiện quanh nút a. Có thì ghi vào m = {a', b', c', e'}: bỏ (a', b') và (c', e').
    // Biểu thức gain giữ đúng thứ tự cộng của realbench (long 32 bit trên Windows có thể tràn với 1e9).
    bool find_move(long int a, long int m[4]) const {
        const long int* list = &nn[a * K];
        // phía sau: b = nút sau a, e = nút sau c
        const long int b = next(a);
        long int radius = d(a, b);
        for (long int h = 0; h < K; h++) {
            const long int c = list[h];
            const long int dac = d(a, c);
            if (!(radius > dac)) break;
            const long int e = next(c);
            const long int gain = -radius + dac + d(b, e) - d(c, e);
            if (gain < 0) { m[0] = a; m[1] = b; m[2] = c; m[3] = e; return true; }
        }
        // phía trước: p = nút trước a, q = nút trước c; bỏ (p, a) và (q, c)
        const long int p = prev(a);
        radius = d(p, a);
        for (long int h = 0; h < K; h++) {
            const long int c = list[h];
            const long int dac = d(a, c);
            if (!(radius > dac)) break;
            const long int q = prev(c);
            if (q == a || p == c) continue;
            const long int gain = -radius + dac + d(p, q) - d(q, c);
            if (gain < 0) { m[0] = p; m[1] = a; m[2] = q; m[3] = c; return true; }
        }
        return false;
    }

    // Bỏ (h1, h2), (h3, h4), nối (h1, h3), (h2, h4). Đảo đoạn h2 ... h3, hoặc đoạn bù h4 ... h1 nếu nó
    // ngắn hơn (cùng một chu trình, chỉ khác chiều đi).
    void apply_move(long int h1, long int h2, long int h3, long int h4) {
        exchanges++;
        dont_look[h1] = dont_look[h2] = dont_look[h3] = dont_look[h4] = 0;
        if (pos[h3] < pos[h1]) { swap(h1, h3); swap(h2, h4); }
        if (pos[h3] - pos[h2] < n / 2 + 1) {
            for (long int i = pos[h2], j = pos[h3]; i < j; i++, j--) swap_positions(i, j);
        } else {
            long int i = pos[h1], j = pos[h4];
            const long int len = (j > i) ? n - (j - i) + 1 : (i - j) + 1;
            for (long int s = 0; s < len / 2; s++) {
                swap_positions(i, j);
                i--; j++;
                if (i < 0) i = n - 1;
                if (j >= n) j = 0;
            }
        }
        tour[n] = tour[0];
    }

    void swap_positions(long int i, long int j) {
        const long int u = tour[i], v = tour[j];
        tour[i] = v; tour[j] = u;
        pos[u] = j; pos[v] = i;
    }

    // Thứ tự thử các nút: hoán vị ngẫu nhiên, rút RNG đúng như realbench (n lần ran01).
    vector<long int> random_order() const {
        vector<long int> r(n);
        iota(r.begin(), r.end(), 0L);
        for (long int i = 0; i < n; i++) {
            const long int k = (long int)(ran01(&seed) * (n - i));
            assert(i + k < n);
            swap(r[i], r[i + k]);
        }
        return r;
    }

    void run() {
        const vector<long int> order = random_order();
        long int m[4];
        for (bool improved = true; improved; ) {
            improved = false;
            for (long int a : order) {
                if (dont_look[a]) continue;
                if (!find_move(a, m)) { dont_look[a] = 1; continue; }
                improved = true;
                apply_move(m[0], m[1], m[2], m[3]);
            }
        }
    }
};

// Xoay chu trình (đã là thành phố) về dạng bắt đầu bằng 0, như rotate_tour của realbench: nếu dummy đứng
// ngay trước 0 thì chỉ cần xoay; nếu không thì đảo hai đoạn quanh vị trí của 0.
static void rotate_tour(long int* tour, long int n) {
    long int p0 = 1;
    while (p0 < n && tour[p0] != 0) p0++;
    if (tour[p0 - 1] != LS_N - 1) {
        reverse(tour, tour + p0 + 1);
        if (p0 + 1 < n) reverse(tour + p0 + 1, tour + n);
    } else {
        rotate(tour, tour + p0, tour + n);
    }
}

void two_opt_first(long int* tour, long int t_size) {
    TwoOpt ls(tour, t_size);
    ls.run();
    const long int n = ls.n;
    for (long int i = 0; i < n; i++) tour[i] = ls.city_of[tour[i]];   // nút → thành phố
    if (tour[0] != 0 || tour[1] == LS_N - 1) rotate_tour(tour, n);
    tour[n] = tour[0];
    SP(g_ls_last_exch = ls.exchanges);
}
