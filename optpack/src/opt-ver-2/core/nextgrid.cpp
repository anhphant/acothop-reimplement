// City grid: the BACKUP_K nearest cities of each city sorted by (d, id), and the nearest valid city by exact
// ring search. Rings 0..r scanned => unseen cities have rounded d >= r·cell − 0.5, so stopping at
// d_best + 1 <= r·cell is exact. Used by best_next, the NN tour, the ants' kNN, 2-opt and grid_knn.
constexpr int BACKUP_K = 128;
constexpr double GRID_DENSITY = 2.0;   // cities per cell
static_assert(BACKUP_K >= MAX_KN, "grid_knn reads up to MAX_KN neighbours");

struct NextGrid {
    int m = 0, gx = 0, gy = 0, K = 0;
    double minx = 0, miny = 0, cell = 1;
    vector<int> head, pts, cellx, celly, cell_of, cell_total, backup;   // backup: m × K
    struct Stats { long long calls = 0, hit_backup = 0, ring_calls = 0, ring_cells = 0, none = 0; } st;

    void build() {
        m = (int)nCities;
        double maxx = -1e300, maxy = -1e300;
        minx = miny = 1e300;
        for (int i = 0; i < m; ++i) {
            minx = min(minx, nodes[i].x); maxx = max(maxx, nodes[i].x);
            miny = min(miny, nodes[i].y); maxy = max(maxy, nodes[i].y);
        }
        cell = max(1.0, sqrt(max(1.0, (maxx - minx) * (maxy - miny)) * GRID_DENSITY / max(1, m)));
        cell = max(cell, max(maxx - minx, maxy - miny) * GRID_DENSITY / max(1, m));   // flat box: bound the cells per side
        gx = (int)((maxx - minx) / cell) + 1;
        gy = (int)((maxy - miny) / cell) + 1;
        cellx.assign(m, 0); celly.assign(m, 0); cell_of.assign(m, 0); pts.assign(m, 0);
        head.assign((size_t)gx * gy + 1, 0);
        for (int i = 0; i < m; ++i) {
            cellx[i] = min(gx - 1, (int)((nodes[i].x - minx) / cell));
            celly[i] = min(gy - 1, (int)((nodes[i].y - miny) / cell));
            head[(size_t)(cell_of[i] = celly[i] * gx + cellx[i]) + 1]++;
        }
        cell_total.assign(head.begin() + 1, head.end());
        partial_sum(head.begin(), head.end(), head.begin());
        vector<int> fill(head.begin(), head.end() - 1);
        for (int i = 0; i < m; ++i) pts[fill[(size_t)cell_of[i]]++] = i;
        K = min(BACKUP_K, max(0, m - 1));
        backup.assign((size_t)m * K, -1);
        vector<pair<int, int>> cand;
        for (int i = 0; i < m && K > 0; ++i) {
            cand.clear();
            for (int r = 0; r <= gx + gy + 1; ++r) {
                for_ring(i, r, [&](int p) { if (p != i) cand.push_back({distance(i, p), p}); });
                if ((int)cand.size() >= K) {
                    nth_element(cand.begin(), cand.begin() + (K - 1), cand.end());
                    if ((double)cand[K - 1].first + 1.0 <= (double)r * cell) break;
                }
            }
            partial_sort(cand.begin(), cand.begin() + K, cand.end());
            for (int t = 0; t < K; ++t) backup[(size_t)i * K + t] = cand[t].second;
        }
    }

    // f(p) for every city p in the cells of Chebyshev ring r around city i (inside the grid only);
    // cells with free[c] == 0 are skipped. Returns the number of cells looked at.
    template <class F> int for_ring(int i, int r, F&& f, const int* free = nullptr) const {
        const int x0 = cellx[i], y0 = celly[i];
        int ncell = 0;
        for (int yy = max(0, y0 - r); yy <= min(gy - 1, y0 + r); ++yy) {
            const int step = (yy == y0 - r || yy == y0 + r || r == 0) ? 1 : 2 * r;
            for (int xx = step == 1 ? max(0, x0 - r) : x0 - r; xx <= x0 + r && xx < gx; xx += step) {
                if (xx < 0) continue;
                const size_t c = (size_t)yy * gx + xx;
                ++ncell;
                if (free && free[c] == 0) continue;
                for (int t = head[c]; t < head[c + 1]; ++t) f(pts[t]);
            }
        }
        return ncell;
    }

    // Nearest city j by (d, id) with !visited[j] && mark[j] != stamp; -1 if none. The caller promises that
    // backup[i][0..skip-1] are all marked (best_next: they are kNN slots), so the scan starts at skip.
    int nearest(int i, const bool* visited, const int* mark, int stamp, const int* free = nullptr, int skip = 0) {
        ++st.calls;
        for (int t = skip; t < K; ++t) {
            const int j = backup[(size_t)i * K + t];
            if (!visited[j] && mark[j] != stamp) { ++st.hit_backup; return j; }
        }
        ++st.ring_calls;
        int bj = -1, bd = INT_MAX;
        for (int r = 0; r <= gx + gy + 1; ++r) {
            st.ring_cells += for_ring(i, r, [&](int p) {
                if (visited[p] || mark[p] == stamp) return;
                const int d = distance(i, p);
                if (d < bd || (d == bd && p < bj)) bd = d, bj = p;
            }, free);
            if (bj >= 0 && (double)bd + 1.0 <= (double)r * cell) break;
        }
        if (bj < 0) ++st.none;
        return bj;
    }
} nextGrid;

void grid_knn(int k, int (*out)[MAX_KN]) {   // out[c][0..k-1]: the k nearest cities of c, by (d, id)
    if (nextGrid.m != (int)nCities) nextGrid.build();
    for (int i = 0; i < nextGrid.m; ++i) copy_n(&nextGrid.backup[(size_t)i * nextGrid.K], min(k, nextGrid.K), out[i]);
}
