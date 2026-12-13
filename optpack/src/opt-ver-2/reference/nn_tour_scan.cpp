// Definition of the initial NN tour (tests only): O(n^2) scan.
static void nearest_neighbor_tour_scan(State& s) {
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
