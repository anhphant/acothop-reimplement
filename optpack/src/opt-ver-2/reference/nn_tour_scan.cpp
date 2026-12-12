// LÀM GÌ:   "định nghĩa" của tour láng giềng gần nhất ban đầu: quét O(n) mỗi bước, O(n^2) cả tour
//           (bản cũ của core/setup.cpp nearest_neighbor_tour, trước 12/12/2026).
//           Bản mặc định dùng nextGrid và cho đúng tour này (docs/1212report.md, S6).
// GỌI TỪ:   core/setup.cpp khi build với -DNG_INIT_SCAN.
// Greedy open tour 0 -> ... -> nCities-1: from the current city, go to the nearest unvisited
// city (rounded distance, lowest index on ties); the destination nCities-1 comes last.
static void nearest_neighbor_tour(State& s) {
    vector<bool> visited(nCities, false);
    int len = 0;
    s.sequence[len++] = 0;
    visited[0] = true;
    for (int cur = 0; len < nCities - 1; ) {
        int next = -1;
        long int best = numeric_limits<long int>::max();
        for (int j = 0; j < nCities - 1; ++j) {
            if (visited[j]) continue;
            long int d = (long int)(distance(cur, j) + 0.5);
            if (d < best) { best = d; next = j; }
        }
        s.sequence[len++] = next;
        visited[next] = true;
        cur = next;
    }
    s.sequence[len++] = nCities - 1;
    s.sequenceSize = len;
}
