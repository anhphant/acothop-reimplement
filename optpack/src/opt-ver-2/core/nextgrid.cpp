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
 * Survey S1-S6 (docs/nextgridsurvey.md, docs/1212report.md) fixed BACKUP_K = 128 and
 * GRID_DENSITY = 2 (S4) and kept the rings over a per-ant cell count or a kd-tree (S5). The survey
 * variants (-DNG_* flags) were removed afterwards; they are in git tag optv2-last-ifdef.
 */
constexpr int BACKUP_K = 128;          // size of the backup list (0 = ring search only)
constexpr double GRID_DENSITY = 2.0;   // average number of cities per grid cell

struct NextGrid {
    int m = 0, gx = 0, gy = 0, K = 0;
    double minx = 0, miny = 0, cell = 1;
    vector<int> head, pts, cellx, celly;
    vector<int> backup;       // m * K, row i = K nearest of i by (d, id)
    vector<int> cell_of;      // cell index of each city (for the initial tour)
    vector<int> cell_total;   // number of cities in each cell

    // statistics (reset by the caller after printing)
    long long calls = 0, hit_backup = 0, ring_calls = 0, ring_cells = 0, none = 0;

    void build() {
        m = (int)nCities;
        double maxx = -1e300, maxy = -1e300;
        minx = miny = 1e300;
        for (int i = 0; i < m; ++i) {
            minx = min(minx, nodes[i].x); maxx = max(maxx, nodes[i].x);
            miny = min(miny, nodes[i].y); maxy = max(maxy, nodes[i].y);
        }
        double area = max(1.0, (maxx - minx) * (maxy - miny));
        cell = max(1.0, sqrt(area * GRID_DENSITY / max(1, m)));   // ~GRID_DENSITY points per cell
        // flat box (e.g. all cities on a line): the area is ~0, so the rule above gives ~1-unit cells
        // and up to (span / 1) cells. Bound the number of cells along the long side by m / density.
        cell = max(cell, max(maxx - minx, maxy - miny) * GRID_DENSITY / max(1, m));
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
                if (free && free[c] == 0) continue;
                for (int t = head[c]; t < head[c + 1]; ++t) f(pts[t]);
            }
        }
        return ncell;
    }

    // Nearest real city j (by (d, id)) with !visited[j] && mark[j] != stamp; -1 if none.
    // free (optional): unvisited cities per cell, lets the ring search skip empty cells.
    int nearest(int i, const bool* visited, const int* mark, int stamp, const int* free = nullptr) {
        ++calls;
        const int* row = backup.data() + (size_t)i * K;
        for (int t = 0; t < K; ++t) {
            int j = row[t];
            if (!visited[j] && mark[j] != stamp) {
                ++hit_backup;
                return j;
            }
        }
        ++ring_calls;
        int bj = -1, bd = INT_MAX;
        for (int r = 0;; ++r) {
            int nc = for_ring(i, r, [&](int p) {
                if (visited[p] || mark[p] == stamp) return;
                int d = distance(i, p);
                if (d < bd || (d == bd && p < bj)) { bd = d; bj = p; }
            }, free);
            ring_cells += nc;
            if (bj >= 0 && (double)bd + 1.0 <= (double)r * cell) break;
            if (r > gx + gy) break;
        }
        if (bj < 0) ++none;
        return bj;
    }
} nextGrid;
