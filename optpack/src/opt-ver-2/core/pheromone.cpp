// Sparse pheromone, bit-identical to the old n×n matrix: kNN arcs in flat arrays (+ the reverse direction of
// a kNN slot in rev_phe), the few other deposited arcs in a hash map, all remaining arcs share "base".
int knn[MAX_CITIES][MAX_KN];   // knn[i][0..NN_ANTS-1] (core/setup.cpp build_knn)
int NN_ANTS = 0;
int knn_backup_prefix[MAX_CITIES];   // nextGrid.backup[i][0..p-1] all lie in knn[i]: best_next skips them (ACOinit)
double nn_heur[MAX_CITIES][MAX_KN];

double heuristic_ij(int i, int j) { return i == j ? 0.0 : pow(1.0 / ((double)distance(i, j) + params.eps1), params.alpha2); }

class Pheromone {
    float base = 1e7f;
    double trail_max = 1e7, trail_min = 1e7;
    int n = 0, stamp = 0;
    float phe_nn[MAX_CITIES][MAX_KN], rev_phe[MAX_CITIES][MAX_KN];
    double total_nn[MAX_CITIES][MAX_KN];                 // phe^alpha1 * heuristic of each kNN slot
    unordered_map<long long, pair<float, float>> nn;     // non-kNN pairs {min,max}: ([min][max], [max][min])
    int rev_start[MAX_CITIES + 1], rev_src[MAX_CITIES * MAX_KN];   // CSR: sources j with t in knn[j]
    unsigned char rev_k[MAX_CITIES * MAX_KN];            // ... and the first rank of t in knn[j]
    int map_cnt[MAX_CITIES + 1], mark[MAX_CITIES + 1];
    vector<int> map_adj[MAX_CITIES + 1];                 // partners of the map pairs of i

    static long long key(int i, int j) { return i >= j ? (long long)i * MAX_CITIES + j : (long long)j * MAX_CITIES + i; }
    static float& dir(int i, int j, pair<float, float>& e) { return i < j ? e.first : e.second; }
    static float dir(int i, int j, const pair<float, float>& e) { return i < j ? e.first : e.second; }
    int nn_rank(int i, int j) const {
        if (i < 0 || i >= n || j < 0 || j >= n) return -1;
        for (int k = 0; k < NN_ANTS; ++k) if (knn[i][k] == j) return k;
        return -1;
    }
    int rev_rank(int t, int j) const {   // == nn_rank(j, t)
        if (t < 0 || t >= n || j < 0 || j >= n) return -1;
        for (int p = rev_start[t]; p < rev_start[t + 1]; ++p) if (rev_src[p] == j) return rev_k[p];
        return -1;
    }
    void build_reverse_index() {
        vector<int> cnt(n + 1, 0);
        auto each = [&](auto&& f) {   // f(j, k, t) for the first occurrence k of each t in knn[j]
            for (int j = 0; j < n; ++j)
                for (int k = 0; k < NN_ANTS; ++k) {
                    const int t = knn[j][k];
                    if (t >= 0 && t < n && find(knn[j], knn[j] + k, t) == knn[j] + k) f(j, k, t);
                }
        };
        each([&](int, int, int t) { cnt[t + 1]++; });
        partial_sum(cnt.begin(), cnt.end(), rev_start);
        copy(rev_start, rev_start + n, cnt.begin());
        each([&](int j, int k, int t) { rev_src[cnt[t]] = j; rev_k[cnt[t]++] = (unsigned char)k; });
    }
    void clear_map() {
        nn.clear();
        for (int i = 0; i <= n; ++i) map_cnt[i] = 0, map_adj[i].clear();
    }
    void set_phe(int i, int k, float v) {
        phe_nn[i][k] = v;
        total_nn[i][k] = (params.alpha1 != 1.0 ? pow((double)v, params.alpha1) : (double)v) * nn_heur[i][k];
    }
    void set_arc(int i, int j, float v) {   // both directions; the map only when neither has a kNN slot
        const int ki = nn_rank(i, j), kj = rev_rank(i, j);
        if (ki >= 0) set_phe(i, ki, v), rev_phe[i][ki] = v;
        if (kj >= 0) set_phe(j, kj, v), rev_phe[j][kj] = v;
        if (ki >= 0 || kj >= 0) return;
        auto [it, added] = nn.emplace(key(i, j), make_pair(v, v));
        if (!added) it->second = {v, v};
        else {
            map_cnt[i]++; map_adj[i].push_back(j);
            if (j != i) map_cnt[j]++, map_adj[j].push_back(i);
        }
    }
  public:
    float read_dir(int i, int j) const {
        int k = nn_rank(i, j);
        if (k >= 0) return phe_nn[i][k];
        if ((k = rev_rank(i, j)) >= 0) return rev_phe[j][k];
        if (i < 0 || i >= n || map_cnt[i] == 0) return base;
        auto it = nn.find(key(i, j));
        return it != nn.end() ? dir(i, j, it->second) : base;
    }
  private:
    template <class F> void each_slot(F&& f) { for (int i = 0; i < n; ++i) for (int k = 0; k < NN_ANTS; ++k) f(i, k); }
    friend struct PheromoneCheck;   // tests/check_main.cpp

public:
    void init(int n_, double trail_0) {
        n = n_;
        trail_max = trail_0;
        base = (float)trail_0;
        each_slot([&](int i, int k) { phe_nn[i][k] = rev_phe[i][k] = base; });
        clear_map();
        build_reverse_index();
    }
    void compute_heuristic() {
        each_slot([&](int i, int k) { nn_heur[i][k] = heuristic_ij(i, knn[i][k]); });
        each_slot([&](int i, int k) { set_phe(i, k, phe_nn[i][k]); });
    }
    // realbench pheromone_trail_update with LS (compute_nn_list_total_information): phe[h][i] = min(phe[h][i], phe[i][h])
    void prepare_next_generation() {
        if (params.local_search_flag == 0) return;
        each_slot([&](int i, int j) {
            const int h = knn[i][j], kh = nn_rank(h, i);
            if (kh >= 0) { if (phe_nn[i][j] < phe_nn[h][kh]) set_phe(h, kh, phe_nn[i][j]); }
            else if (phe_nn[i][j] < rev_phe[i][j]) rev_phe[i][j] = phe_nn[i][j];
        });
    }
    void pheromone_evaporation() {
        auto evap = [&](float v) { return (float)((double)v * (1.0 - params.rho)); };
        if (params.local_search_flag > 0)   // realbench mmas_evaporation_nn_list: kNN arcs, clamp to trail_min
            each_slot([&](int i, int k) { float d = evap(phe_nn[i][k]); set_phe(i, k, d < trail_min ? (float)trail_min : d); });
        else {
            base = evap(base);
            for (auto& e : nn) e.second = {evap(e.second.first), evap(e.second.second)};
            each_slot([&](int i, int k) { set_phe(i, k, evap(phe_nn[i][k])); rev_phe[i][k] = evap(rev_phe[i][k]); });
        }
    }
    void deposit(int i, int j, double val) { set_arc(i, j, (float)min((double)(float)((double)read_dir(i, j) + val), trail_max)); }
    void update_trail_limits(double fitness) {
        if (fitness <= 0) return;
        trail_max = 1.0 / (params.rho * fitness);
        const double p_x = exp(log(0.05) / n);   // realbench no-LS formula; (NN_ANTS + 1) / 2 is integer division
        trail_min = params.local_search_flag > 0 ? trail_max / (2.0 * n)
                                                 : trail_max * (1.0 * (1.0 - p_x) / (p_x * (double)((NN_ANTS + 1) / 2)));
    }
    void check_pheromone_trail_limits(double fitness) {
        update_trail_limits(fitness);
        auto clamp = [&](float v) { if (v > trail_max) v = (float)trail_max; return v < trail_min ? (float)trail_min : v; };
        base = clamp(base);
        for (auto& e : nn) e.second = {clamp(e.second.first), clamp(e.second.second)};
        each_slot([&](int i, int k) { set_phe(i, k, clamp(phe_nn[i][k])); rev_phe[i][k] = clamp(rev_phe[i][k]); });
    }
    void reset_pheromone() {   // MMAS restart
        base = (float)trail_max;
        each_slot([&](int i, int k) { set_phe(i, k, base); rev_phe[i][k] = base; });
        clear_map();
    }
    double getTotal(int i, int j) const { return pow(read_dir(i, j), params.alpha1) * heuristic_ij(i, j); }
    double getTotal_nn(int i, int k) const { return total_nn[i][k]; }

    // argmax over unvisited real cities j of getTotal(i, j), ties -> smallest id; -1 if none (realbench
    // choose_best_next). Special arcs (kNN, reverse kNN, map) are evaluated exactly; every other arc has
    // pheromone == base, so the best of them is the nearest valid city (nextGrid).
    int best_next(int i, const bool* visited) {
        if (++stamp == INT_MAX) fill(mark, mark + n + 1, 0), stamp = 1;
        int bj = -1;
        double bv = -1.0;
        auto consider = [&](int j, auto value) {
            if (mark[j] == stamp) return;   // duplicate kNN slot: the first one wins
            mark[j] = stamp;
            if (j >= nCities || visited[j]) return;
            const double v = value();
            if (v > bv || (v == bv && j < bj)) bv = v, bj = j;
        };
        mark[i] = stamp;
        for (int k = 0; k < NN_ANTS; ++k) consider(knn[i][k], [&] { return total_nn[i][k]; });
        for (int p = rev_start[i]; p < rev_start[i + 1]; ++p)
            consider(rev_src[p], [&] { return pow((double)rev_phe[rev_src[p]][rev_k[p]], params.alpha1) * heuristic_ij(i, rev_src[p]); });
        for (int j : map_adj[i])
            consider(j, [&] { return pow((double)dir(i, j, nn.find(key(i, j))->second), params.alpha1) * heuristic_ij(i, j); });
        const int jb = nextGrid.nearest(i, visited, mark, stamp, nullptr, i < nCities ? knn_backup_prefix[i] : 0);
        if (jb >= 0) {
            const double v = pow((double)base, params.alpha1) * heuristic_ij(i, jb);
            if (v > bv || (v == bv && jb < bj)) bv = v, bj = jb;
        }
        return bj;
    }
} Pheromone;
