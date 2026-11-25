#include <bits/stdc++.h>
using namespace std;

// Heuristic is computed on the fly (no O(n^2) matrix). The item part is
// precomputed per city once; the distance part uses distance() directly.
double city_factor[MAX_CITIES];
// Static item part of city_factor (alpha3/alpha4 top-K factor), saved by
// compute_heuristic(). Lagrangian penalty sets city_factor = base_factor * f_j
// and then calls refresh_heuristic(); with f_j == 1 nothing changes.
double base_factor[MAX_CITIES];
double nn_heur[MAX_CITIES][MAX_KN];   // precomputed heuristic_ij(i, knn[i][k])

double heuristic_ij(int i, int j) {
    if (i == j) return 0.0;
    long int rounded_d = (long int)(distance(i, j) + 0.5);
    return pow(1.0 / ((double)rounded_d + params.eps1), params.alpha2) * city_factor[j];
}

class Pheromone {
private:
    // Flat kNN store: n x NN_ANTS (n x 20, ~5 MB). phe_nn[i][k] is the
    // pheromone of arc (i, knn[i][k]); total_nn[i][k] is the transition value
    // phe^alpha1 * heuristic already folded, so the construction hot path is a
    // single array read (no hash, no pow, no sqrt).
    // The map is only used for the few deposited arcs that lie outside every
    // kNN list (ESACO tier-2/3). Arcs with at least one kNN direction never
    // enter the map; their reverse direction mirrors the kNN slot.
    float base = 10000000.0f;
    double trail_0 = 10000000.0;   // initial pheromone level
    double trail_max = 10000000.0; // current MMAS upper trail limit
    double trail_min = 10000000.0; // current MMAS lower trail limit
    int n = 0;

    float phe_nn[MAX_CITIES][MAX_KN];
    double total_nn[MAX_CITIES][MAX_KN];
    // Reverse-direction mirror for a kNN slot whose reverse arc is not itself
    // in a kNN list. The old symmetric matrix kept this stale value until the
    // nn-list symmetrization; keeping it flat preserves that behaviour without
    // putting kNN arcs back into the hash map.
    float rev_phe[MAX_CITIES][MAX_KN];
    unordered_map<long long, pair<float, float>> nn;   // non-kNN arcs only

    static long long key(int i, int j) {
        return (i >= j) ? (long long)i * MAX_CITIES + j
                        : (long long)j * MAX_CITIES + i;
    }

    // Directed entry [i][j] of a pair in the overlay (key stores (min,max),
    // entry.first == [min][max], entry.second == [max][min]).
    static inline float& dir(int i, int j, pair<float, float>& e) {
        return (i < j) ? e.first : e.second;
    }
    static inline float dir(int i, int j, const pair<float, float>& e) {
        return (i < j) ? e.first : e.second;
    }

    // Rank k of j in knn[i], or -1 when (i,j) is not a kNN arc.
    int nn_rank(int i, int j) const {
        if (i < 0 || i >= n || j < 0 || j >= n) return -1;
        for (int k = 0; k < NN_ANTS; ++k)
            if (knn[i][k] == j) return k;
        return -1;
    }

    // Single write point: keep phe_nn and its cached transition value in sync.
    inline void set_phe(int i, int k, float v) {
        phe_nn[i][k] = v;
        double p = (double)v;
        if (params.alpha1 != 1.0) p = pow(p, params.alpha1);
        total_nn[i][k] = p * nn_heur[i][k];
    }

    void rebuild_total_nn() {
        for (int i = 0; i < n; ++i)
            for (int k = 0; k < NN_ANTS; ++k)
                set_phe(i, k, phe_nn[i][k]);
    }

    // Write both directions of pair {i,j}. kNN slots take precedence; the map
    // is touched only when neither direction has a kNN slot.
    void set_arc(int i, int j, float v) {
        int ki = nn_rank(i, j);
        int kj = nn_rank(j, i);
        if (ki >= 0) { set_phe(i, ki, v); rev_phe[i][ki] = v; }
        if (kj >= 0) { set_phe(j, kj, v); rev_phe[j][kj] = v; }
        if (ki < 0 && kj < 0) {
            auto it = nn.find(key(i, j));
            if (it != nn.end()) it->second.first = it->second.second = v;
            else nn.emplace(key(i, j), make_pair(v, v));
        }
    }

    // Directed value as in the old full matrix, now served from the flat kNN
    // store when possible; the map is consulted only for non-kNN pairs.
    float read_dir(int i, int j) const {
        int k = nn_rank(i, j);
        if (k >= 0) return phe_nn[i][k];
        k = nn_rank(j, i);
        if (k >= 0) return rev_phe[j][k];
        auto it = nn.find(key(i, j));
        if (it != nn.end()) return dir(i, j, it->second);
        return base;
    }

public:
    void init(int n_, double initial_trail) {
        n = n_;
        trail_0 = initial_trail;
        trail_max = initial_trail;
        base = (float)initial_trail;
        for (int i = 0; i < n; ++i) {
            active_count[i] = 0;
        }
        for (int i = 0; i < n; ++i)
            for (int k = 0; k < NN_ANTS; ++k) {
                phe_nn[i][k] = base;
                rev_phe[i][k] = base;
            }
        nn.clear();
    }

    // Call once after params and problem are loaded.
    // Precomputes the static (distance + item) part of the heuristic and the
    // matching cached transition values for all kNN slots.
    void compute_heuristic() {
        for (int j = 0; j < n; ++j) {
            double w = city_weight_topk[j];
            double d_profit = city_profit_topk[j];
            double profit_factor = (params.alpha4 > 0.0 && d_profit > 0.0) ? pow(d_profit, params.alpha4) : 1.0;
            double weight_factor = (params.alpha3 > 0.0) ? pow(1.0 / (w + params.eps2), params.alpha3) : 1.0;
            city_factor[j] = weight_factor * profit_factor;
            base_factor[j] = city_factor[j];
        }
        refresh_heuristic();
    }

    // Recompute the cached kNN heuristic (nn_heur) and transition values
    // (total_nn) from the current city_factor[]. Must be called after any
    // change to city_factor[]; heuristic_ij() (tier-2/3, full scan) reads
    // city_factor[] directly and needs no refresh. Consumes no RNG.
    void refresh_heuristic() {
        for (int i = 0; i < n; ++i)
            for (int k = 0; k < NN_ANTS; ++k)
                nn_heur[i][k] = heuristic_ij(i, knn[i][k]);
        rebuild_total_nn();
    }

    void compute_total_information() {
        // total_nn is kept in sync on every write; nothing to recompute here.
    }

    // realbench compute_nn_list_total_information (ants.c:240), used when LS is on:
    // for each directed nn arc, copy phe[i][h] onto phe[h][i] when smaller.
    // With the flat store the reverse slot is updated directly; when the
    // reverse direction is not a kNN arc, read_dir(h,i) already mirrors it.
    void compute_nn_list_total_information() {
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < NN_ANTS; ++j) {
                int h = knn[i][j];
                int kh = nn_rank(h, i);
                if (kh >= 0) {
                    if (phe_nn[i][j] < phe_nn[h][kh]) set_phe(h, kh, phe_nn[i][j]);
                } else if (phe_nn[i][j] < rev_phe[i][j]) {
                    rev_phe[i][j] = phe_nn[i][j];
                }
            }
    }

    void pheromone_evaporation(){
        if (params.local_search_flag > 0) {
            // realbench mmas_evaporation_nn_list: evaporate candidate-list arcs
            // and clamp to trail_min (only lower bound, no trail_max check).
            for (int i = 0; i < n; ++i)
                for (int k = 0; k < NN_ANTS; ++k) {
                    float d = (float)((double)phe_nn[i][k] * (1.0 - params.rho));
                    if (d < trail_min) d = (float)trail_min;
                    set_phe(i, k, d);
                }
        } else {
            base = (float)((double)base * (1.0 - params.rho));
            for (auto& e : nn) {
                e.second.first = (float)((double)e.second.first * (1.0 - params.rho));
                e.second.second = (float)((double)e.second.second * (1.0 - params.rho));
            }
            for (int i = 0; i < n; ++i)
                for (int k = 0; k < NN_ANTS; ++k) {
                    set_phe(i, k, (float)((double)phe_nn[i][k] * (1.0 - params.rho)));
                    rev_phe[i][k] = (float)((double)rev_phe[i][k] * (1.0 - params.rho));
                }
        }
    }

    void deposit_pheromone_on_the_visited_arc(int i, int j) {
        deposit_impl(i, j, params.delta);
        if (params.esaco3 || params.esaco2 || params.esaco) { add_active(i, j); add_active(j, i); }
    }
    void deposit_pheromone_on_the_visited_arc(int i, int j, double val) {
        deposit_impl(i, j, val);
        if (params.esaco3 || params.esaco2 || params.esaco) { add_active(i, j); add_active(j, i); }
    }

    void update_trail_limits(double fitness) {
        if (fitness <= 0) return;
        trail_max = 1.0 / (params.rho * fitness);
        if (params.local_search_flag > 0) {
            // realbench LS case: trail_min = trail_max / (2*n)
            trail_min = trail_max / (2.0 * n);
        } else {
            // realbench no-LS case (ants.c update_statistics): p_x formula.
            // Note (NN_ANTS+1)/2 is INTEGER division, matching realbench.
            double p_x = exp(log(0.05) / n);
            trail_min = 1.0 * (1.0 - p_x) / (p_x * (double)((NN_ANTS + 1) / 2));
            trail_min = trail_max * trail_min;
        }
    }
    void check_pheromone_trail_limits(double fitness) {
        update_trail_limits(fitness);
        if (base > trail_max) base = (float)trail_max;
        if (base < trail_min) base = (float)trail_min;
        for (auto& e : nn) {
            if (e.second.first > trail_max) e.second.first = (float)trail_max;
            if (e.second.first < trail_min) e.second.first = (float)trail_min;
            if (e.second.second > trail_max) e.second.second = (float)trail_max;
            if (e.second.second < trail_min) e.second.second = (float)trail_min;
        }
        for (int i = 0; i < n; ++i)
            for (int k = 0; k < NN_ANTS; ++k) {
                float v = phe_nn[i][k];
                if (v > trail_max) v = (float)trail_max;
                if (v < trail_min) v = (float)trail_min;
                set_phe(i, k, v);
                float r = rev_phe[i][k];
                if (r > trail_max) r = (float)trail_max;
                if (r < trail_min) r = (float)trail_min;
                rev_phe[i][k] = r;
            }
    }
    void reset_pheromone() {
        // MMAS pheromone trail re-initialization (used on stagnation restart).
        base = (float)trail_max;
        for (int i = 0; i < n; ++i) active_count[i] = 0;
        for (int i = 0; i < n; ++i)
            for (int k = 0; k < NN_ANTS; ++k) {
                set_phe(i, k, base);
                rev_phe[i][k] = base;
            }
        nn.clear();
    }
    double getPheromone(int i, int j) const {
        return read_dir(i, j);
    }
    double getTotal(int i, int j) const {
        return pow(read_dir(i, j), params.alpha1) * heuristic_ij(i, j);
    }
    // Hot path: cached transition value for NN slot k of node i (O(1), no hash).
    double getTotal_nn(int i, int k) const {
        return total_nn[i][k];
    }
    // ESACO S1: neighbor j (city id) with max pheromone from i, real cities only.
    int argmax_pheromone(int i) const {
        if (i < 0 || i >= n) return -1;
        int best = -1;
        double best_val = -1.0;
        for (int k = 0; k < active_count[i]; ++k) {
            int j = active[i][k];
            double v = read_dir(i, j);
            if (v > best_val) { best_val = v; best = j; }
        }
        return best;
    }

    // ESACO S3: per-node list of arcs whose pheromone != trail_0 (the "sparse" view).
    int active[MAX_CITIES][MAX_KS];
    int active_count[MAX_CITIES];

    // Record arc (i,j) as deposited; drop the lowest-pheromone entry when full.
    // ESACO S2: a dropped (evicted) arc is forgotten — its pheromone reverts to
    // a value clamped to the current trail limits; the sparse list is authoritative.
    void add_active(int i, int j) {
        if (i < 0 || i >= nCities || j < 0 || j >= nCities) return;  // real cities only
        for (int k = 0; k < active_count[i]; ++k)
            if (active[i][k] == j) return;
        if (active_count[i] < MAX_KS) {
            active[i][active_count[i]++] = j;
        } else {
            int worst = 0;
            for (int k = 1; k < MAX_KS; ++k)
                if (read_dir(i, active[i][k]) < read_dir(i, active[i][worst])) worst = k;
            if (params.esaco2) {
                int evicted = active[i][worst];
                double reset_val = trail_0;
                if (reset_val > trail_max) reset_val = trail_max;
                if (reset_val < trail_min) reset_val = trail_min;
                set_arc(i, evicted, (float)reset_val);
                remove_active(evicted, i);
            }
            active[i][worst] = j;
        }
    }

    // ESACO S3/S2: drop arc (i,j) from i's active list (mirror cleanup after eviction).
    void remove_active(int i, int j) {
        if (i < 0 || i >= nCities) return;
        for (int k = 0; k < active_count[i]; ++k) {
            if (active[i][k] == j) {
                active[i][k] = active[i][active_count[i] - 1];
                active_count[i]--;
                return;
            }
        }
    }

    // On-the-fly transition value for non-nn arcs (tier-2/3).
    double get_total_direct(int i, int j) const {
        return pow(read_dir(i, j), params.alpha1) * heuristic_ij(i, j);
    }

private:
    // Old deposit: phe[i][j] += val (clamped to trail_max); phe[j][i] = phe[i][j].
    void deposit_impl(int i, int j, double val) {
        float nv = (float)((double)read_dir(i, j) + val);
        if (nv > trail_max) nv = (float)trail_max;
        set_arc(i, j, nv);
    }
} Pheromone;
