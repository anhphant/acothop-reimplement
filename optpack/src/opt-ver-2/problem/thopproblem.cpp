/*
 * File goc: experiments-esaco-opt/src/esaco/problem/thopproblem.cpp
 * Thay doi (large-scale speedup):
 *   - distance(Point,Point): cache co CEIL_2D (truoc day so sanh chuoi o moi lan goi, ~20% runtime)
 *   - grid_knn(): kNN chinh xac bang luoi, thay cho sort O(n^2 log n)
 */
#include <bits/stdc++.h>
using namespace std;

class Parameter {
public:
    double alpha1 = 1.0;
    double alpha2 = 1.0;
    // alpha3/alpha4/eps2 (item-based city factor in the heuristic) were removed:
    // heuristic_ij = (1/(d+eps1))^alpha2 only.
    double eps1 = 0.1;
    double rho = 0.1;
    double delta = 1.0;
    bool flag_online_step_by_step_pheromone_update = false;
    bool flag_online_delayed_pheromone_update = false;
    string inputfile = "";
    string outputfile = "";
    int number_of_ants = 10;
    int number_of_packing = 0;
    int ptries = 1;
    int local_search_flag = 0; // 0: no local search   1: 2-opt   2: 2.5-opt   3: 3-opt
    double time_limit = 100.0;
    int seed = 1910;
    int nn_ants = 20;
    int nn_ls = 20;
    int esaco = 0;   // ESACO S1: pheromone-aware LS candidate injection (0=off, 1=on)
    int esaco2 = 0;  // ESACO S2: sparse pheromone store — evicted arc resets to tau_0
    int esaco3 = 0;  // ESACO S3: 3-tier transition rule (0=off, 1=on)
    int logscore = 1;        // packing score: 0 = pow (teacher), 1 = log-space (baseline)
    int max_generations = 0; // testing only: 0 = use time limit, N = stop after N gens
    int prepack = 0;         // 1 = also pack every ant BEFORE LS (old behaviour, enables LS revert); 0 = pack only after LS
    // Resource-Window Termination (next_improvement.md §2.2); r = shadow all-items time / maxTime
    double rwt_a = 0.0;      // > 0: mask the destination while r < rwt_a (RWT-L)
    double rwt_b = 0.0;      // > 0: append the destination as soon as r >= rwt_b (RWT-U)
    int rwt_cap = 0;         // 1: append the destination as soon as the all-items load exceeds capacity
    // Generic RWT (instance-agnostic, calibrated on the incumbent; results/rwt_generic)
    int rwt_theta = 0;       // A: shadow counts only items with p/w >= theta*, theta* calibrated on the incumbent
    double rwt_adapt = 0.05; // B (default since 2026-12-02): > 0 -> b = r* (1 + rwt_adapt), r* = construction r_end of the incumbent's ant; 0 = off. Overrides --rwt-b
    int rwt_mono = 0;        // 1: b_eff never decreases (b = max(b, r_end (1 + rwt_adapt))); E2 diagnosis 2026-12-08
    // C1.6 station-route polish inside the solver (ls/polish_aco.cpp, E8); 0 = off
    int polish = 0;              // 1 = polish the best once at the end, 2 = also every polish_every generations
    int polish_every = 50;       // --polish 2: period in generations (only if the best changed)
    double polish_reserve = 60;  // seconds at the end of the time limit kept for the final polish
    double polish_max_s = 30;    // --polish 2: time cap of one periodic polish
    string logfile = "";
} params;

struct Point { int id; double x, y; };

struct Item {
    long int id, profit, weight, city;
};

string name, knapsackType, edgeWeightType;
long nCities = 0, nItems = 0, capacity = 0;
double maxTime = 0, minSpeed = 0, maxSpeed = 0;

Point nodes[MAX_CITIES];
Item items[MAX_ITEMS];
double city_profit[MAX_CITIES];
double city_weight[MAX_CITIES];

// ========================================================

double distance(Point i, Point j) {
    double xd = i.x - j.x;
    double yd = i.y - j.y;
    double r = sqrt(xd * xd + yd * yd);

    static int is_ceil = -1;
    if (is_ceil < 0) is_ceil = (edgeWeightType.find("CEIL_2D") != string::npos);
    if (is_ceil) {
        return ceil(r);
    }
    // Default to EUC_2D
    return r;
}

// On-the-fly CEIL_2D distance (no O(n^2) memo): recompute from coordinates.
// Dummy node (id == nCities) has no coordinates and is "far" from every city
// except start (0) and destination (nCities-1), matching the old memo semantics.
inline int distance(int i, int j) {
    if (i == j) return 0;
    const int dummy = (int)nCities;
    if (i == dummy || j == dummy) {
        int other = (i == dummy) ? j : i;
        if (other == 0 || other == (int)nCities - 1) return 0;
        return 1000000000;   // far: LS never pulls the dummy into the tour
    }
    return (int)lround(distance(nodes[i], nodes[j]));
}

// Fractional knapsack upper bound, matching realbench read_thop_instance (inout.c:331-353).
static void ub_swap2(double *v, int *v2, int i, int j) {
    double tmp = v[i]; v[i] = v[j]; v[j] = tmp;
    int tmp2 = v2[i]; v2[i] = v2[j]; v2[j] = tmp2;
}
static void ub_sort2(double *v, int *v2, int left, int right) {
    int k, last;
    if (left >= right) return;
    ub_swap2(v, v2, left, (left + right) / 2);
    last = left;
    for (k = left + 1; k <= right; k++)
        if (v[k] < v[left]) ub_swap2(v, v2, ++last, k);
    ub_swap2(v, v2, left, last);
    ub_sort2(v, v2, left, last);
    ub_sort2(v, v2, last + 1, right);
}
double compute_upper_bound() {
    static double item_vector[MAX_ITEMS];
    static int help_vector[MAX_ITEMS];
    for (int j = 0; j < nItems; ++j) {
        item_vector[j] = (-1.0 * items[j].profit) / items[j].weight;
        help_vector[j] = j;
    }
    ub_sort2(item_vector, help_vector, 0, nItems - 1);
    double UB = 0;
    long int _w = 0;
    for (int k = 0; k < nItems; ++k) {
        int j = help_vector[k];
        if (_w + items[j].weight <= capacity) {
            _w += items[j].weight;
            UB += items[j].profit;
        } else {
            UB += ceil((capacity - _w) / (double)items[j].weight * items[j].profit);
            break;
        }
    }
    return UB;
}


// Grid-based exact kNN over real cities (O(n * k) average instead of O(n^2 log n)).
// out[c][0..k-1] = k nearest real cities of c (excluding c), sorted by (distance, id).
void grid_knn(int k, int (*out)[MAX_KN]) {
    const int m = (int)nCities;
    if (k > m - 1) k = m - 1;
    double minx = 1e300, miny = 1e300, maxx = -1e300, maxy = -1e300;
    for (int i = 0; i < m; ++i) {
        minx = min(minx, nodes[i].x); maxx = max(maxx, nodes[i].x);
        miny = min(miny, nodes[i].y); maxy = max(maxy, nodes[i].y);
    }
    double area = max(1.0, (maxx - minx) * (maxy - miny));
    double cell = max(1.0, sqrt(area * 2.0 / m));          // ~2 points per cell
    int gx = (int)((maxx - minx) / cell) + 1, gy = (int)((maxy - miny) / cell) + 1;
    vector<int> head(gx * gy + 1, 0), pts(m);
    auto cx = [&](int i) { return min(gx - 1, (int)((nodes[i].x - minx) / cell)); };
    auto cy = [&](int i) { return min(gy - 1, (int)((nodes[i].y - miny) / cell)); };
    for (int i = 0; i < m; ++i) head[cy(i) * gx + cx(i) + 1]++;
    for (int c = 0; c < gx * gy; ++c) head[c + 1] += head[c];
    vector<int> fill(head.begin(), head.end() - 1);
    for (int i = 0; i < m; ++i) pts[fill[cy(i) * gx + cx(i)]++] = i;
    vector<pair<int,int>> cand;
    for (int i = 0; i < m; ++i) {
        int x0 = cx(i), y0 = cy(i);
        cand.clear();
        for (int r = 0;; ++r) {
            for (int yy = y0 - r; yy <= y0 + r; ++yy) {
                if (yy < 0 || yy >= gy) continue;
                bool edge_row = (yy == y0 - r || yy == y0 + r);
                for (int xx = x0 - r; xx <= x0 + r; xx += (edge_row || r == 0) ? 1 : 2 * r) {
                    if (xx < 0 || xx >= gx) continue;
                    int c = yy * gx + xx;
                    for (int t = head[c]; t < head[c + 1]; ++t)
                        if (pts[t] != i) cand.push_back({distance(i, pts[t]), pts[t]});
                }
            }
            if ((int)cand.size() >= k) {
                nth_element(cand.begin(), cand.begin() + (k - 1), cand.end());
                if (cand[k - 1].first <= (double)r * cell) break;   // unseen points are >= r*cell away
            }
            if (r > gx + gy) break;
        }
        int take = min(k, (int)cand.size());
        partial_sort(cand.begin(), cand.begin() + take, cand.end());
        for (int t = 0; t < take; ++t) out[i][t] = cand[t].second;
    }
}

bool readData(const string& path) {
    log_debug("thopproblem: loading data from ", path);
    ifstream fin(path);
    if (!fin) {
        log_debug("thopproblem: failed to open input file ", path);
        return false;
    }

    string line;

    auto skip = [&] { getline(fin, line); };
    auto take_after_prefix = [&](size_t prefix) {
        return line.size() > prefix ? line.substr(prefix) : string{};
    };

    skip(); name = take_after_prefix(14);
    skip(); knapsackType = take_after_prefix(19);

    fin.ignore(256, ':'); fin >> nCities;
    fin.ignore(256, ':'); fin >> nItems;
    fin.ignore(256, ':'); fin >> capacity;
    fin.ignore(256, ':'); fin >> maxTime;
    fin.ignore(256, ':'); fin >> minSpeed;
    fin.ignore(256, ':'); fin >> maxSpeed;

    fin.ignore(256, '\n');
    skip(); edgeWeightType = line.substr(17);

    skip();                      // NODE_COORD_SECTION

    for (long i = 0; i < nCities; ++i) {
        fin >> nodes[i].id >> nodes[i].x >> nodes[i].y;
        nodes[i].id--;
    }

    fin.ignore(256, '\n');
    skip();                      // ITEMS SECTION

    for (long k = 0; k < nItems; ++k) {
        fin >> items[k].id >> items[k].profit >> items[k].weight >> items[k].city;
        items[k].id--;
        items[k].city--;
    }

    for (int i = 0; i <= nCities; ++i) {
        city_profit[i] = 0.0;
        city_weight[i] = 0.0;
    }
    for (long k = 0; k < nItems; ++k) {
        city_profit[items[k].city] += items[k].profit;
        city_weight[items[k].city] += items[k].weight;
    }

    log_debug("thopproblem: read header -> cities=", nCities,
         ", items=", nItems, ", capacity=", capacity,
         ", maxTime=", maxTime);
    log_debug("thopproblem: loaded ", nCities, " nodes and ",
         nItems, " items");
    return true;
}
