// 2-opt first improvement with neighbour lists and don't-look bits: a faithful port of aco++ ls.c (same scan
// order and RNG draws). Input: closed tour [0 .. dest, dummy, 0]; output: same cycle rotated to start at 0.
long nn_ls = 20, nn_ants = 20;   // ACOinit

struct TwoOpt {
    long* tour;
    long n, K;                     // nodes (= initial positions) of the cycle; neighbours tried per node
    vector<long> city_of, pos, nn;   // node -> city, node -> position, nn[v*K + h] = h-th neighbour of v
    vector<char> dont_look;

    long d(long a, long b) const { return distance((int)city_of[a], (int)city_of[b]); }
    long next(long v) const { return tour[pos[v] + 1]; }
    long prev(long v) const { return pos[v] > 0 ? tour[pos[v] - 1] : tour[n - 1]; }

    TwoOpt(long* t, long t_size) : tour(t), n(t_size - 1), K(min(n - 1, nn_ls)), city_of(t, t + n), pos(n), nn(n * K), dont_look(n, 0) {
        // neighbours of v: the nearest cities of city_of[v] (backup list, first k_city) present in the tour, else the dummy
        const long k_city = min<long>({max(nn_ls, nn_ants), nCities - 1, MAX_KN});
        vector<long> node_of(nCities + 1, -1);
        for (long i = 0; i < n; ++i) node_of[city_of[i]] = i;
        const long dummy = node_of[nCities];
        for (long v = 0; v < n; v++) {
            long cnt = 0;
            if (city_of[v] < nCities)
                for (long i = 0; i < k_city && cnt < K; ++i) {
                    const long c2 = nextGrid.backup[(size_t)city_of[v] * nextGrid.K + i];
                    if (c2 != city_of[v] && c2 < nCities && node_of[c2] >= 0) nn[v * K + cnt++] = node_of[c2];
                }
            for (; cnt < K; ++cnt) nn[v * K + cnt] = dummy >= 0 ? dummy : v;
        }
        for (long i = 0; i < n; i++) tour[i] = pos[i] = i;
    }
    // improving move around a: drop (m0, m1), (m2, m3). Gain expression in realbench order (32-bit long).
    bool find_move(long a, long m[4]) const {
        const long* list = &nn[a * K];
        const long b = next(a), p = prev(a);
        long radius = d(a, b);
        for (long h = 0; h < K && radius > d(a, list[h]); h++) {
            const long c = list[h], e = next(c);
            if (-radius + d(a, c) + d(b, e) - d(c, e) < 0) { m[0] = a; m[1] = b; m[2] = c; m[3] = e; return true; }
        }
        radius = d(p, a);
        for (long h = 0; h < K && radius > d(a, list[h]); h++) {
            const long c = list[h], q = prev(c);
            if (q == a || p == c) continue;
            if (-radius + d(a, c) + d(p, q) - d(q, c) < 0) { m[0] = p; m[1] = a; m[2] = q; m[3] = c; return true; }
        }
        return false;
    }
    void swap_positions(long i, long j) { swap(tour[i], tour[j]); pos[tour[i]] = i; pos[tour[j]] = j; }
    // drop (h1,h2), (h3,h4), add (h1,h3), (h2,h4): reverse h2..h3, or the shorter complement h4..h1
    void apply_move(long h1, long h2, long h3, long h4) {
        dont_look[h1] = dont_look[h2] = dont_look[h3] = dont_look[h4] = 0;
        if (pos[h3] < pos[h1]) swap(h1, h3), swap(h2, h4);
        if (pos[h3] - pos[h2] < n / 2 + 1) {
            for (long i = pos[h2], j = pos[h3]; i < j; i++, j--) swap_positions(i, j);
        } else {
            long i = pos[h1], j = pos[h4];
            const long len = j > i ? n - (j - i) + 1 : (i - j) + 1;
            for (long s = 0; s < len / 2; s++) {
                swap_positions(i, j);
                if (--i < 0) i = n - 1;
                if (++j >= n) j = 0;
            }
        }
        tour[n] = tour[0];
    }
    void run() {
        vector<long> order(n);
        iota(order.begin(), order.end(), 0L);
        for (long i = 0; i < n; i++) swap(order[i], order[i + (long)(ran01(&seed) * (n - i))]);
        long m[4];
        for (bool improved = true; improved; ) {
            improved = false;
            for (long a : order)
                if (!dont_look[a]) {
                    if (find_move(a, m)) improved = true, apply_move(m[0], m[1], m[2], m[3]);
                    else dont_look[a] = 1;
                }
        }
    }
};

void two_opt_first(long* tour, long t_size) {
    TwoOpt ls(tour, t_size);
    ls.run();
    const long n = ls.n;
    for (long i = 0; i < n; i++) tour[i] = ls.city_of[tour[i]];
    if (tour[0] != 0 || tour[1] == nCities) {   // realbench rotate_tour
        long p0 = 1;
        while (p0 < n && tour[p0] != 0) p0++;
        if (tour[p0 - 1] != nCities) {
            reverse(tour, tour + p0 + 1);
            if (p0 + 1 < n) reverse(tour + p0 + 1, tour + n);
        } else rotate(tour, tour + p0, tour + n);
    }
    tour[n] = tour[0];
}
