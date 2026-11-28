/*
 * nextgrid.cpp: base-edge search for Ant::choose_best_next (opt-time.md §1.1).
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
 */
constexpr int BACKUP_K = 128;

struct NextGrid {
    int m = 0, gx = 0, gy = 0, K = 0;
    double minx = 0, miny = 0, cell = 1;
    vector<int> head, pts, cellx, celly;
    vector<int> backup;   // m * K, row i = K nearest of i by (d, id)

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
        cell = max(1.0, sqrt(area * 2.0 / max(1, m)));   // ~2 points per cell
        gx = (int)((maxx - minx) / cell) + 1;
        gy = (int)((maxy - miny) / cell) + 1;
        cellx.assign(m, 0); celly.assign(m, 0);
        head.assign((size_t)gx * gy + 1, 0);
        pts.assign(m, 0);
        for (int i = 0; i < m; ++i) {
            cellx[i] = min(gx - 1, (int)((nodes[i].x - minx) / cell));
            celly[i] = min(gy - 1, (int)((nodes[i].y - miny) / cell));
            head[(size_t)celly[i] * gx + cellx[i] + 1]++;
        }
        for (size_t c = 0; c + 1 < head.size(); ++c) head[c + 1] += head[c];
        vector<int> fill(head.begin(), head.end() - 1);
        for (int i = 0; i < m; ++i) pts[fill[(size_t)celly[i] * gx + cellx[i]]++] = i;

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

    // Visit every point of the cells at Chebyshev ring r around city i.
    template <class F>
    inline int for_ring(int i, int r, F&& f) const {
        int x0 = cellx[i], y0 = celly[i], ncell = 0;
        for (int yy = y0 - r; yy <= y0 + r; ++yy) {
            if (yy < 0 || yy >= gy) continue;
            bool edge_row = (yy == y0 - r || yy == y0 + r);
            for (int xx = x0 - r; xx <= x0 + r; xx += (edge_row || r == 0) ? 1 : 2 * r) {
                if (xx < 0 || xx >= gx) continue;
                size_t c = (size_t)yy * gx + xx;
                ++ncell;
                for (int t = head[c]; t < head[c + 1]; ++t) f(pts[t]);
            }
        }
        return ncell;
    }

    // Nearest real city j (by (d, id)) with !visited[j] && mark[j] != stamp; -1 if none.
    int nearest(int i, const bool* visited, const int* mark, int stamp) {
        ++calls;
        const int* row = &backup[(size_t)i * K];
        for (int t = 0; t < K; ++t) {
            int j = row[t];
            if (!visited[j] && mark[j] != stamp) { ++hit_backup; return j; }
        }
        ++ring_calls;
        int bj = -1, bd = INT_MAX;
        for (int r = 0;; ++r) {
            ring_cells += for_ring(i, r, [&](int p) {
                if (visited[p] || mark[p] == stamp) return;
                int d = distance(i, p);
                if (d < bd || (d == bd && p < bj)) { bd = d; bj = p; }
            });
            if (bj >= 0 && (double)bd + 1.0 <= (double)r * cell) break;
            if (r > gx + gy) break;
        }
        if (bj < 0) ++none;
        return bj;
    }
} nextGrid;
