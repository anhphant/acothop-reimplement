/*
 * LÀM GÌ: tìm thành phố gần nhất chưa đi trong số các cung "base" cho Ant::choose_best_next
 * (opt-time.md §1.1), và cho tour láng giềng gần nhất ban đầu.
 * GỌI TỪ: Pheromone::best_next (core/pheromone.cpp), nearest_neighbor_tour (core/setup.cpp).
 * KHẢO SÁT: docs/nextgridsurvey.md (kế hoạch), docs/1212report.md (kết quả S1–S6).
 *
 * Every arc that is not kNN / reverse-kNN / map carries pheromone == base, so
 * among those "base" arcs the argmax of getTotal is the unvisited city with the
 * smallest rounded distance d (ties: smallest id), because eta = (1/(d+eps1))^a2
 * is non-increasing in d.
 *
 *   1. backup list: the BACKUP_K nearest real cities of every city, sorted by
 *      (d, id). It is an EXACT prefix of that order (strict stop rule below),
 *      so its first valid entry is the global (d, id)-minimum of valid cities.
 *   2. exact grid ring search when the whole backup list is visited/special.
 *
 * Exactness of the ring stop rule: after rings 0..r are scanned every unseen
 * city is at Euclidean distance >= r*cell, so its rounded distance (lround or
 * ceil) is >= r*cell - 0.5. Stopping only when d_best + 1 <= r*cell therefore
 * guarantees every unseen city has a strictly larger rounded distance.
 *
 * Survey flags (docs/nextgridsurvey.md), all off by default, none changes the result:
 *   -DNG_BACKUP_K=<k>   size of the backup list (default 128; 0 = ring search only)
 *   -DNG_DENSITY=<x>    average cities per grid cell (default 2)
 *   -DNG_COUNTGRID      each ant keeps the number of unvisited cities per cell; the ring
 *                       search skips the cells that are empty for this ant
 *   -DNG_KDTREE         the second tier is a static kd-tree search instead of the rings
 *   -DNG_SCAN           Ant::choose_best_next uses the old O(n) scan (reference/best_next_scan.cpp)
 *   -DNG_INIT_SCAN      the initial tour uses the old O(n^2) scan (reference/nn_tour_scan.cpp)
 *   -DNG_PROF           counters, histograms and timers, printed at the end ([ng] lines)
 */
#ifndef NG_BACKUP_K
#define NG_BACKUP_K 128
#endif
#ifndef NG_DENSITY
#define NG_DENSITY 2.0
#endif
constexpr int BACKUP_K = NG_BACKUP_K;

// ---------------------------------------------------------------------------------------------
// -DNG_PROF: measurement only.
#ifdef NG_PROF
struct NgProf {
    static constexpr int R_BINS = 65, STEP_BINS = 20;
    long long calls = 0, backup_hit = 0, ring_calls = 0, none = 0;
    long long cells = 0, empty_cells = 0, skipped_cells = 0, points = 0;
    vector<long long> hit_pos;              // position in the backup list of a hit
    long long ring_r[R_BINS] = {};          // radius at which the ring search stopped (last bin: >= 64)
    long long step_bin[STEP_BINS] = {};     // tour position (sequenceSize / n) of a fallback call
    long long steps = 0, fallback = 0, tours = 0, tour_len = 0, base_wins = 0;
    double ns_backup = 0, ns_ring = 0, ns_best_next = 0;
    double ms_construction = 0, ms_pack = 0, ms_ls = 0;
    double build_ms = 0, init_ms = 0;
    int generations = 0;
    void on_fallback(int seq, int n) {
        ++fallback;
        int b = (int)((long long)seq * STEP_BINS / max(1, n));
        step_bin[min(b, STEP_BINS - 1)]++;
    }
} ngp;
static inline double ng_ns_since(chrono::steady_clock::time_point t0) {
    return (double)chrono::duration_cast<chrono::nanoseconds>(chrono::steady_clock::now() - t0).count();
}
#define NGP(x) x
#else
#define NGP(x)
#endif

// Per-ant counts of unvisited cities per cell (-DNG_COUNTGRID); nullptr = do not skip cells.
// Set by Ant::choose_best_next before Pheromone::best_next.
static const int* ng_cell_free = nullptr;

#ifdef NG_KDTREE
// Static kd-tree over the real cities; nearest valid city by (rounded d, id).
struct KdTree {
    struct Node { int lo, hi, left, right; double x0, x1, y0, y1; };
    vector<int> idx;
    vector<Node> nodes;
    static constexpr int LEAF = 8;

    void build(int m) {
        idx.resize(m);
        for (int i = 0; i < m; ++i) idx[i] = i;
        nodes.clear();
        nodes.reserve(2 * (m / LEAF + 1) + 8);
        if (m > 0) make(0, m);
    }
    int make(int lo, int hi) {
        Node nd{lo, hi, -1, -1, 1e300, -1e300, 1e300, -1e300};
        for (int t = lo; t < hi; ++t) {
            const Point& p = nodes_of(idx[t]);
            nd.x0 = min(nd.x0, p.x); nd.x1 = max(nd.x1, p.x);
            nd.y0 = min(nd.y0, p.y); nd.y1 = max(nd.y1, p.y);
        }
        int me = (int)nodes.size();
        nodes.push_back(nd);
        if (hi - lo > LEAF) {
            int mid = (lo + hi) / 2;
            bool by_x = (nd.x1 - nd.x0) >= (nd.y1 - nd.y0);
            nth_element(idx.begin() + lo, idx.begin() + mid, idx.begin() + hi, [&](int a, int b) {
                return by_x ? nodes_of(a).x < nodes_of(b).x : nodes_of(a).y < nodes_of(b).y;
            });
            int l = make(lo, mid);
            int r = make(mid, hi);
            nodes[me].left = l;
            nodes[me].right = r;
        }
        return me;
    }
    static const Point& nodes_of(int i) { return ::nodes[i]; }
    static double box_dist(const Node& nd, double px, double py) {
        double dx = max(0.0, max(nd.x0 - px, px - nd.x1));
        double dy = max(0.0, max(nd.y0 - py, py - nd.y1));
        return sqrt(dx * dx + dy * dy);
    }
    // every city in a box is at Euclidean distance >= box_dist, so its rounded distance is
    // >= box_dist - 0.5; the box can be skipped once box_dist > bd + 0.5
    void search(int t, int i, const bool* visited, const int* mark, int stamp, int& bd, int& bj) const {
        const Node& nd = nodes[t];
        const double px = ::nodes[i].x, py = ::nodes[i].y;
        if (bj >= 0 && box_dist(nd, px, py) > bd + 0.5) return;
        NGP(ngp.cells++);
        if (nd.left < 0) {
            for (int s = nd.lo; s < nd.hi; ++s) {
                int p = idx[s];
                NGP(ngp.points++);
                if (visited[p] || mark[p] == stamp) continue;
                int d = distance(i, p);
                if (d < bd || (d == bd && p < bj)) { bd = d; bj = p; }
            }
            return;
        }
        int a = nd.left, b = nd.right;
        if (box_dist(nodes[b], px, py) < box_dist(nodes[a], px, py)) swap(a, b);
        search(a, i, visited, mark, stamp, bd, bj);
        search(b, i, visited, mark, stamp, bd, bj);
    }
};
#endif

struct NextGrid {
    int m = 0, gx = 0, gy = 0, K = 0;
    double minx = 0, miny = 0, cell = 1;
    vector<int> head, pts, cellx, celly;
    vector<int> backup;       // m * K, row i = K nearest of i by (d, id)
    vector<int> cell_of;      // cell index of each city (for -DNG_COUNTGRID and the initial tour)
    vector<int> cell_total;   // number of cities in each cell
#ifdef NG_KDTREE
    KdTree kd;
#endif

    // statistics (reset by the caller after printing)
    long long calls = 0, hit_backup = 0, ring_calls = 0, ring_cells = 0, none = 0;

    void build() {
        NGP(auto t_build = chrono::steady_clock::now());
        m = (int)nCities;
        double maxx = -1e300, maxy = -1e300;
        minx = miny = 1e300;
        for (int i = 0; i < m; ++i) {
            minx = min(minx, nodes[i].x); maxx = max(maxx, nodes[i].x);
            miny = min(miny, nodes[i].y); maxy = max(maxy, nodes[i].y);
        }
        double area = max(1.0, (maxx - minx) * (maxy - miny));
        cell = max(1.0, sqrt(area * NG_DENSITY / max(1, m)));   // ~NG_DENSITY points per cell
        // flat box (e.g. all cities on a line): the area is ~0, so the rule above gives ~1-unit cells
        // and up to (span / 1) cells. Bound the number of cells along the long side by m / density.
        cell = max(cell, max(maxx - minx, maxy - miny) * NG_DENSITY / max(1, m));
        gx = (int)((maxx - minx) / cell) + 1;
        gy = (int)((maxy - miny) / cell) + 1;
        cellx.assign(m, 0); celly.assign(m, 0); cell_of.assign(m, 0);
        head.assign((size_t)gx * gy + 1, 0);
        pts.assign(m, 0);
        for (int i = 0; i < m; ++i) {
            cellx[i] = min(gx - 1, (int)((nodes[i].x - minx) / cell));
            celly[i] = min(gy - 1, (int)((nodes[i].y - miny) / cell));
            cell_of[i] = celly[i] * gx + cellx[i];
            head[(size_t)cell_of[i] + 1]++;
        }
        cell_total.assign((size_t)gx * gy, 0);
        for (size_t c = 0; c + 1 < head.size(); ++c) cell_total[c] = head[c + 1];
        for (size_t c = 0; c + 1 < head.size(); ++c) head[c + 1] += head[c];
        vector<int> fill(head.begin(), head.end() - 1);
        for (int i = 0; i < m; ++i) pts[fill[(size_t)cell_of[i]]++] = i;

        K = min(BACKUP_K, max(0, m - 1));
        backup.assign((size_t)m * K, -1);
        vector<pair<int, int>> cand;
        for (int i = 0; i < m && K > 0; ++i) {
            cand.clear();
            for (int r = 0;; ++r) {
                for_ring(i, r, [&](int p) { if (p != i) cand.push_back({distance(i, p), p}); });
                if ((int)cand.size() >= K) {
                    nth_element(cand.begin(), cand.begin() + (K - 1), cand.end());
                    if ((double)cand[K - 1].first + 1.0 <= (double)r * cell) break;
                }
                if (r > gx + gy) break;
            }
            partial_sort(cand.begin(), cand.begin() + K, cand.end());
            for (int t = 0; t < K; ++t) backup[(size_t)i * K + t] = cand[t].second;
        }
#ifdef NG_KDTREE
        kd.build(m);
#endif
        NGP(ngp.build_ms = ng_ns_since(t_build) / 1e6; ngp.hit_pos.assign(max(1, K), 0); ngp.empty_cells = 0);
    }

    // Visit every point of the cells at Chebyshev ring r around city i. Cells with
    // free[c] == 0 are skipped when free is given. Returns the number of cells looked at.
    template <class F>
    inline int for_ring(int i, int r, F&& f, const int* free = nullptr) const {
        // only the rows and columns inside the grid are visited (a flat grid has gy = 1, and
        // looping over all 2r+1 rows would cost O(r) per ring even though one row exists)
        int x0 = cellx[i], y0 = celly[i], ncell = 0;
        for (int yy = max(0, y0 - r); yy <= min(gy - 1, y0 + r); ++yy) {
            bool edge_row = (yy == y0 - r || yy == y0 + r);
            int step = (edge_row || r == 0) ? 1 : 2 * r;
            int xx = x0 - r;
            if (step == 1) xx = max(0, xx);
            for (; xx <= x0 + r && xx < gx; xx += step) {
                if (xx < 0) continue;
                size_t c = (size_t)yy * gx + xx;
                ++ncell;
                if (free && free[c] == 0) { NGP(ngp.skipped_cells++); continue; }
                NGP(if (head[c] == head[c + 1]) ngp.empty_cells++);
                for (int t = head[c]; t < head[c + 1]; ++t) f(pts[t]);
            }
        }
        return ncell;
    }

    // Nearest real city j (by (d, id)) with !visited[j] && mark[j] != stamp; -1 if none.
    // free (optional): unvisited cities per cell, lets the ring search skip empty cells.
    int nearest(int i, const bool* visited, const int* mark, int stamp, const int* free = nullptr) {
        ++calls;
        NGP(ngp.calls++; auto t0 = chrono::steady_clock::now());
        const int* row = backup.data() + (size_t)i * K;
        for (int t = 0; t < K; ++t) {
            int j = row[t];
            if (!visited[j] && mark[j] != stamp) {
                ++hit_backup;
                NGP(ngp.backup_hit++; ngp.hit_pos[t]++; ngp.ns_backup += ng_ns_since(t0));
                return j;
            }
        }
        ++ring_calls;
        NGP(ngp.ring_calls++);
        int bj = -1, bd = INT_MAX;
#ifdef NG_KDTREE
        (void)free;
        kd.search(0, i, visited, mark, stamp, bd, bj);
#else
        for (int r = 0;; ++r) {
            int nc = for_ring(i, r, [&](int p) {
                NGP(ngp.points++);
                if (visited[p] || mark[p] == stamp) return;
                int d = distance(i, p);
                if (d < bd || (d == bd && p < bj)) { bd = d; bj = p; }
            }, free);
            ring_cells += nc;
            NGP(ngp.cells += nc);
            if (bj >= 0 && (double)bd + 1.0 <= (double)r * cell) {
                NGP(ngp.ring_r[min(r, NgProf::R_BINS - 1)]++);
                break;
            }
            if (r > gx + gy) { NGP(ngp.ring_r[NgProf::R_BINS - 1]++); break; }
        }
#endif
        if (bj < 0) ++none;
        NGP(if (bj < 0) ngp.none++; ngp.ns_ring += ng_ns_since(t0));
        return bj;
    }
} nextGrid;

#ifdef NG_PROF
// One block of [ng] lines at the end of the run (parsed by results/ng_survey/analyze.py).
void ng_report(int generations) {
    NgProf& g = ngp;
    printf("[ng] n=%d K=%d gx=%d gy=%d cell=%.3f density=%.2f\n", nextGrid.m, nextGrid.K, nextGrid.gx, nextGrid.gy,
           nextGrid.cell, (double)NG_DENSITY);
    printf("[ng] build_ms=%.1f init_ms=%.1f backup_MB=%.1f\n", g.build_ms, g.init_ms,
           nextGrid.backup.size() * 4.0 / 1048576.0);
    printf("[ng] generations=%d main_loop_s=%.3f construction_ms=%.1f pack_ms=%.1f ls_ms=%.1f\n", generations,
           elapsed_time(), g.ms_construction, g.ms_pack, g.ms_ls);
    printf("[ng] steps=%lld tours=%lld tour_len=%lld fallback=%lld base_wins=%lld\n", g.steps, g.tours,
           g.tour_len, g.fallback, g.base_wins);
    printf("[ng] calls=%lld backup_hit=%lld ring_calls=%lld none=%lld cells=%lld empty_cells=%lld skipped_cells=%lld "
           "points=%lld\n", g.calls, g.backup_hit, g.ring_calls, g.none, g.cells, g.empty_cells, g.skipped_cells,
           g.points);
    printf("[ng] ns_best_next=%.0f ns_backup=%.0f ns_ring=%.0f\n", g.ns_best_next, g.ns_backup, g.ns_ring);
    printf("[ng] hit_pos");
    for (long long v : g.hit_pos) printf(" %lld", v);
    printf("\n[ng] ring_r");
    for (long long v : g.ring_r) printf(" %lld", v);
    printf("\n[ng] step_bin");
    for (long long v : g.step_bin) printf(" %lld", v);
    printf("\n");
}
#endif
