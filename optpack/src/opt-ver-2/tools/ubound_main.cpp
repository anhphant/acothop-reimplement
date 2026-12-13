// I1 (docs/GECCO.md): certified upper bound on the profit of ANY feasible ThOP solution. Offline, one instance.
// Every level must pass tests/ub_check.py (tiny brute force + all known .sol + negative control) before its numbers
// are used anywhere (docs/ub_validation.md).
//
// Levels:
//   B0  Fractional knapsack (Dantzig) over the items that can be picked at all. Valid because:
//       - speed <= vmax, so a route of length L takes >= L / vmax;
//       - a route through city c has length >= d(start, c) + d(c, dest) (triangle inequality, holds for CEIL_2D);
//       - so an item whose city fails (d(start,c) + d(c,dest)) / vmax <= maxTime, or whose weight exceeds C,
//         is in no feasible solution; the LP relaxation of the knapsack on the rest bounds every integer packing;
//       - if d(start, dest) / vmax > maxTime no solution is feasible: the bound is 0.
//       The reachability test is relaxed by a factor (1 + 1e-12) so that rounding can only make the bound larger.
//
//   B1  Lagrangian bound with a load tangent and disks (docs/GECCO.md I1). s = start, t = dest, nu = (vmax-vmin)/C.
//       (1) Leg time d/(vmax - nu W) is convex in W, so for any fixed What in [0, vmax/(2 nu)]:
//           1/(vmax - nu W) >= a + b W,  vh = vmax - nu What,  a = (vmax - 2 nu What)/vh^2 >= 0,  b = nu/vh^2.
//           T >= a L + b sum_legs d_k W_k, and sum_legs d_k W_k = sum_j w_j x_j (route distance from c_j to t)
//           >= sum_j w_j x_j d(c_j, t)   (CEIL_2D satisfies the triangle inequality).
//       (2) Disks: r_c = half the Euclidean distance from c to its nearest other city (exact grid search). The open
//           disks are pairwise disjoint and contain no other city, so a route spends >= 2 r_c inside c's disk when it
//           visits an intermediate city c, and >= r_s, r_t inside the endpoint disks. CEIL length >= Euclidean length,
//           so L >= r_s + r_t + sum_{visited c} 2 r_c.
//       (3) For lam, mu >= 0 every feasible solution has P <= P + lam (maxTime - T) + mu (C - W). With (1), (2):
//           P <= lam maxTime + mu C - lam a (r_s + r_t) + sum_c value_c, where
//           item value  q_j = max(0, p_j - w_j (lam b d(c_j, t) + mu)),
//           value_c = max(0, sum_{j at c} q_j - 2 lam a r_c) for an intermediate city, sum_{j at c} q_j at s and t.
//       Valid for EVERY (lam, mu, What): the search (grid on What, nested golden on lam and mu, both convex for a
//       fixed What) only tightens it; the reported value is the smallest bound actually evaluated. Unreachable cities
//       and over-capacity items are dropped as in B0. Rounding: the result is multiplied by (1 + 1e-9).
//   B2  B1 with the disks replaced by moats (Juenger-Pulleyblank). Same Lagrangian, same load tangent.
//       (1) Shortcut: dropping a visited city where nothing is picked keeps the solution feasible with the same profit
//           (triangle inequality: L, T and every carried-weight leg can only shrink). So it suffices to bound routes
//           whose intermediate cities all lie in V' = {cities with an eligible item} u {s, t}.
//       (2) Moats: Euclidean MST of V'; single-linkage dendrogram (Kruskal order). Node A formed at tau_A (leaf: 0,
//           internal: half its MST edge), parent at tau_P; width y_A = tau_P - tau_A. For i, j in V' the y_A of the
//           nodes separating i and j sum to 2 tau_LCA = the longest MST edge on the i-j tree path <= Eucl d(i, j)
//           (cycle property) <= CEIL d(i, j). Summing over the route's legs: L >= sum_A y_A |delta(A) n route|.
//           A route crosses delta(A) >= 2 times if A contains neither s nor t but a visited city, and an odd number
//           (>= 1) of times if A contains exactly one of s, t.
//       (3) As in B1, P <= lam maxTime + mu C + max over visited sets of [sum_c q-values - lam a * moat crossings],
//           and the max over a laminar family is a tree DP: V(A) = max(0, own + sum V(child) - 2 lam a y_A) if A has
//           neither s nor t, own + sum V(child) - lam a y_A if exactly one, own + sum V(child) if both (root).
//           Leaves are the B1 disks with radius >= B1's (nearest neighbour taken in V' subset of V), and the extra
//           penalties are >= 0, so B2 <= B1 for every (lam, mu, What). Widths are scaled by (1 - 1e-12).
//   best  min(B0, B1, B2).
//
// --sabotage s multiplies the bound by s. ONLY for the negative control of tests/ub_check.py (an invalid bound must
// be caught); never use it otherwise.
// build: g++ -std=c++17 -O2 [-Wl,--stack,1073741824 on Windows] -o build/ubound src/opt-ver-2/tools/ubound_main.cpp
// usage: ubound <instance.thop> [--level B0|B1|B2|B3|B4|best] [--sabotage s]
// stdout: RESULT_UB,ub=<bound>,level=<L>,n=,items=,eligible=,sabotage=,ub_B0=,ub_B1=,lam=,mu=,What=,evals=
#include "../core/common.cpp"
#include "../core/instance.cpp"
using namespace std;

struct UBResult { double ub; long eligible; };

static UBResult bound_B0(double cap = -1) {
    if (cap < 0) cap = (double)capacity;
    const int s = 0, t = (int)nCities - 1;
    const double lim = maxTime * (1 + 1e-12);
    if (distance(s, t) / maxSpeed > lim) return {0.0, 0};
    vector<int> el;
    for (long j = 0; j < nItems; ++j) {
        const int c = (int)items[j].city;
        if (items[j].weight > capacity) continue;
        if ((double)(distance(s, c) + distance(c, t)) / maxSpeed > lim) continue;
        el.push_back((int)j);
    }
    sort(el.begin(), el.end(), [](int a, int b) {   // p_a / w_a > p_b / w_b, exact in integers
        return (__int128)items[a].profit * items[b].weight > (__int128)items[b].profit * items[a].weight;
    });
    double ub = 0, w = 0;
    for (int j : el) {
        if (w + items[j].weight <= cap) { w += items[j].weight; ub += items[j].profit; continue; }
        ub += (cap - w) / items[j].weight * items[j].profit;
        break;
    }
    return {ub, (long)el.size()};
}

// Exact Euclidean nearest-neighbour distance of every city (uniform grid, ring search, rings clipped to the grid).
static vector<double> nn_dist() {
    const int n = (int)nCities;
    vector<double> res(n, numeric_limits<double>::infinity());
    if (n < 2) return res;
    double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
    for (int i = 0; i < n; ++i) x0 = min(x0, nodes[i].x), y0 = min(y0, nodes[i].y), x1 = max(x1, nodes[i].x), y1 = max(y1, nodes[i].y);
    const double span = max(max(x1 - x0, y1 - y0), 1e-9);
    const double cell = max(span / max(1.0, sqrt((double)n / 2)), 1e-9);
    const int cx = (int)((x1 - x0) / cell) + 1, cy = (int)((y1 - y0) / cell) + 1;
    vector<vector<int>> g((size_t)cx * cy);
    auto cof = [&](int i, int& a, int& b) { a = min(cx - 1, (int)((nodes[i].x - x0) / cell)); b = min(cy - 1, (int)((nodes[i].y - y0) / cell)); };
    for (int i = 0; i < n; ++i) { int a, b; cof(i, a, b); g[(size_t)b * cx + a].push_back(i); }
    for (int i = 0; i < n; ++i) {
        int a, b; cof(i, a, b);
        double best = numeric_limits<double>::infinity();
        for (int k = 0; k <= max(cx, cy); ++k) {
            for (int yy = max(0, b - k); yy <= min(cy - 1, b + k); ++yy) {
                const bool edge_row = (yy == b - k || yy == b + k);
                for (int xx = max(0, a - k); xx <= min(cx - 1, a + k); ++xx) {
                    if (!edge_row && xx != a - k && xx != a + k) continue;   // ring k only
                    for (int j : g[(size_t)yy * cx + xx]) {
                        if (j == i) continue;
                        const double dx = nodes[i].x - nodes[j].x, dy = nodes[i].y - nodes[j].y;
                        best = min(best, sqrt(dx * dx + dy * dy));
                    }
                }
            }
            if (best <= k * cell) break;                                     // ring k+1 and beyond are >= k*cell away
        }
        res[i] = best;
    }
    return res;
}

struct B1Result { double ub, lam, mu, What; long evals; };

static B1Result bound_B1() {
    const int s = 0, t = (int)nCities - 1;
    const double lim = maxTime * (1 + 1e-12);
    if (distance(s, t) / maxSpeed > lim) return {0.0, 0, 0, 0, 0};
    const double nu = (maxSpeed - minSpeed) / (double)capacity;
    vector<double> nn = nn_dist(), r(nCities);
    for (long c = 0; c < nCities; ++c) r[c] = isfinite(nn[c]) ? 0.5 * nn[c] * (1 - 1e-12) : 0.0;

    // eligible items grouped by city (CSR); per item: p, w, d(c, t)
    vector<int> cnt(nCities + 1, 0), el;
    for (long j = 0; j < nItems; ++j) {
        const int c = (int)items[j].city;
        if (items[j].weight > capacity) continue;
        if ((double)(distance(s, c) + distance(c, t)) / maxSpeed > lim) continue;
        el.push_back((int)j); cnt[c + 1]++;
    }
    for (long c = 0; c < nCities; ++c) cnt[c + 1] += cnt[c];
    vector<double> P(el.size()), Wt(el.size()), Dt(el.size());
    vector<int> fill_(cnt.begin(), cnt.end() - 1);
    for (int j : el) {
        const int c = (int)items[j].city, k = fill_[c]++;
        P[k] = (double)items[j].profit; Wt[k] = (double)items[j].weight; Dt[k] = (double)distance(c, t);
    }
    vector<int> cities;
    for (long c = 0; c < nCities; ++c) if (cnt[c + 1] > cnt[c]) cities.push_back((int)c);

    long evals = 0;
    B1Result best{numeric_limits<double>::infinity(), 0, 0, 0, 0};
    auto f = [&](double lam, double mu, double What) {
        const double vh = maxSpeed - nu * What, a = (maxSpeed - 2 * nu * What) / (vh * vh), b = nu / (vh * vh);
        double ub = lam * maxTime + mu * (double)capacity - lam * a * (r[s] + r[t]);
        for (int c : cities) {
            double q = 0;
            for (int k = cnt[c]; k < cnt[c + 1]; ++k) q += max(0.0, P[k] - Wt[k] * (lam * b * Dt[k] + mu));
            ub += (c == s || c == t) ? q : max(0.0, q - 2 * lam * a * r[c]);
        }
        ++evals;
        if (ub < best.ub) best = {ub, lam, mu, What, 0};
        return ub;
    };
    // minimize a convex function of one variable on [0, inf): bracket by doubling, then golden section
    auto argmin1 = [&](auto&& g, double scale, int iters) {
        const double g0 = g(0.0);
        double hi = max(scale, 1e-300);
        for (int k = 0; k < 200 && g(hi) < g0; ++k) hi *= 2;
        double lo = 0, x1 = hi - 0.618033988749895 * (hi - lo), x2 = lo + 0.618033988749895 * (hi - lo);
        double f1 = g(x1), f2 = g(x2);
        for (int it = 0; it < iters; ++it) {
            if (f1 <= f2) { hi = x2; x2 = x1; f2 = f1; x1 = hi - 0.618033988749895 * (hi - lo); f1 = g(x1); }
            else { lo = x1; x1 = x2; f1 = f2; x2 = lo + 0.618033988749895 * (hi - lo); f2 = g(x2); }
        }
        return min(min(f1, f2), g0);
    };
    double sumP = 0, maxPW = 0;
    for (size_t k = 0; k < P.size(); ++k) sumP += P[k], maxPW = max(maxPW, P[k] / Wt[k]);
    const double lam_scale = max(sumP, 1.0) / maxTime * maxSpeed, mu_scale = max(maxPW, 1e-12);
    auto solve_W = [&](double What) {
        return argmin1([&](double lam) { return argmin1([&](double mu) { return f(lam, mu, What); }, mu_scale, 40); }, lam_scale, 40);
    };
    const double Wmax = min((double)capacity, maxSpeed / (2 * nu));
    const int G = 8;
    double bestW = 0, bestv = numeric_limits<double>::infinity();
    for (int g = 0; g <= G; ++g) { const double W = Wmax * g / G, v = solve_W(W); if (v < bestv) bestv = v, bestW = W; }
    for (double step = Wmax / G / 2; step > Wmax * 1e-3; step /= 2)            // local refinement (What is not convex)
        for (double W : {bestW - step, bestW + step})
            if (W >= 0 && W <= Wmax) { const double v = solve_W(W); if (v < bestv) bestv = v, bestW = W; }
    best.ub *= 1 + 1e-9;
    best.evals = evals;
    return best;
}

// ---------------------------------------------------------------- B2: moats
// Dendrogram over V' (see the header). Nodes 0..m-1 are leaves, m..2m-2 internal in creation (= tau) order, so every
// child has a smaller index than its parent. kind: 0 neither s nor t, 1 exactly one, 2 both.
struct Moats { vector<int> city_of_leaf, parent; vector<double> y; vector<char> kind; int m = 0; };

static Moats build_moats(const vector<int>& vset) {
    Moats M; const int m = (int)vset.size(); M.m = m; M.city_of_leaf = vset;
    // Prim O(m^2) on Euclidean distances: exact, no geometric data structure to get wrong.
    vector<double> best(m, numeric_limits<double>::infinity()); vector<int> from(m, -1); vector<char> in(m, 0);
    vector<double> X(m), Y(m);
    for (int i = 0; i < m; ++i) X[i] = nodes[vset[i]].x, Y[i] = nodes[vset[i]].y;
    struct E { double w; int a, b; }; vector<E> edges; edges.reserve(max(0, m - 1));
    best[0] = 0;
    for (int it = 0; it < m; ++it) {
        int u = -1; double bu = numeric_limits<double>::infinity();
        for (int i = 0; i < m; ++i) if (!in[i] && best[i] < bu) bu = best[i], u = i;
        in[u] = 1;
        if (from[u] >= 0) edges.push_back({bu, from[u], u});
        const double ux = X[u], uy = Y[u];
        for (int i = 0; i < m; ++i) if (!in[i]) {
            const double dx = X[i] - ux, dy = Y[i] - uy, d = sqrt(dx * dx + dy * dy);
            if (d < best[i]) best[i] = d, from[i] = u;
        }
    }
    sort(edges.begin(), edges.end(), [](const E& p, const E& q) { return p.w < q.w; });
    const int N = 2 * m - 1;
    M.parent.assign(N, -1); M.y.assign(N, 0); M.kind.assign(N, 0);
    vector<double> tau(N, 0); vector<int> uf(N), top(N);
    for (int i = 0; i < N; ++i) uf[i] = i, top[i] = i;
    function<int(int)> find = [&](int x) { while (uf[x] != x) x = uf[x] = uf[uf[x]]; return x; };
    const int s = 0, t = (int)nCities - 1;
    for (int i = 0; i < m; ++i) M.kind[i] = (char)((vset[i] == s) + (vset[i] == t));
    int next = m;
    for (const E& e : edges) {
        const int ra = find(e.a), rb = find(e.b), A = top[ra], B = top[rb], node = next++;
        tau[node] = 0.5 * e.w;
        M.parent[A] = M.parent[B] = node;
        M.kind[node] = (char)(M.kind[A] + M.kind[B]);
        uf[ra] = rb; top[rb] = node;
    }
    for (int i = 0; i < N; ++i)
        if (M.parent[i] >= 0) M.y[i] = max(0.0, tau[M.parent[i]] - tau[i]) * (1 - 1e-12);
    return M;
}

struct B2Result { double ub, lam, mu, What; long evals; int m; };

static B2Result bound_B2(double capB = -1) {
    if (capB < 0) capB = (double)capacity;
    const int s = 0, t = (int)nCities - 1;
    const double lim = maxTime * (1 + 1e-12);
    if (distance(s, t) / maxSpeed > lim) return {0.0, 0, 0, 0, 0, 0};
    const double nu = (maxSpeed - minSpeed) / (double)capacity;

    vector<int> cnt(nCities + 1, 0), el;
    for (long j = 0; j < nItems; ++j) {
        const int c = (int)items[j].city;
        if ((double)items[j].weight > capB) continue;
        if ((double)(distance(s, c) + distance(c, t)) / maxSpeed > lim) continue;
        el.push_back((int)j); cnt[c + 1]++;
    }
    for (long c = 0; c < nCities; ++c) cnt[c + 1] += cnt[c];
    vector<double> P(el.size()), Wt(el.size()), Dt(el.size());
    vector<int> fill_(cnt.begin(), cnt.end() - 1);
    for (int j : el) {
        const int c = (int)items[j].city, k = fill_[c]++;
        P[k] = (double)items[j].profit; Wt[k] = (double)items[j].weight; Dt[k] = (double)distance(c, t);
    }
    vector<int> vset;
    for (long c = 0; c < nCities; ++c) if (c == s || c == t || cnt[c + 1] > cnt[c]) vset.push_back((int)c);
    const Moats M = build_moats(vset);
    const int N = 2 * M.m - 1;
    vector<double> val(N);

    long evals = 0;
    B2Result best{numeric_limits<double>::infinity(), 0, 0, 0, 0, M.m};
    auto f = [&](double lam, double mu, double What) {
        const double vh = maxSpeed - nu * What, a = (maxSpeed - 2 * nu * What) / (vh * vh), b = nu / (vh * vh);
        for (int i = 0; i < M.m; ++i) {
            const int c = M.city_of_leaf[i];
            double q = 0;
            for (int k = cnt[c]; k < cnt[c + 1]; ++k) q += max(0.0, P[k] - Wt[k] * (lam * b * Dt[k] + mu));
            val[i] = q;
        }
        for (int i = M.m; i < N; ++i) val[i] = 0;
        const double la = lam * a;
        double root = 0;
        for (int i = 0; i < N; ++i) {
            double v = val[i];
            if (M.kind[i] == 0) v = max(0.0, v - 2 * la * M.y[i]);
            else if (M.kind[i] == 1) v -= la * M.y[i];
            if (M.parent[i] >= 0) val[M.parent[i]] += v; else root = v;
        }
        const double ub = lam * maxTime + mu * capB + root;
        ++evals;
        if (ub < best.ub) best = {ub, lam, mu, What, 0, M.m};
        return ub;
    };
    auto argmin1 = [&](auto&& g, double scale, int iters) {
        const double g0 = g(0.0);
        double hi = max(scale, 1e-300);
        for (int k = 0; k < 200 && g(hi) < g0; ++k) hi *= 2;
        double lo = 0, x1 = hi - 0.618033988749895 * (hi - lo), x2 = lo + 0.618033988749895 * (hi - lo);
        double f1 = g(x1), f2 = g(x2);
        for (int it = 0; it < iters; ++it) {
            if (f1 <= f2) { hi = x2; x2 = x1; f2 = f1; x1 = hi - 0.618033988749895 * (hi - lo); f1 = g(x1); }
            else { lo = x1; x1 = x2; f1 = f2; x2 = lo + 0.618033988749895 * (hi - lo); f2 = g(x2); }
        }
        return min(min(f1, f2), g0);
    };
    double sumP = 0, maxPW = 0;
    for (size_t k = 0; k < P.size(); ++k) sumP += P[k], maxPW = max(maxPW, P[k] / Wt[k]);
    const double lam_scale = max(sumP, 1.0) / maxTime * maxSpeed, mu_scale = max(maxPW, 1e-12);
    auto solve_W = [&](double What) {
        return argmin1([&](double lam) { return argmin1([&](double mu) { return f(lam, mu, What); }, mu_scale, 40); }, lam_scale, 40);
    };
    const double Wmax = min(capB, maxSpeed / (2 * nu));
    const int G = 8;
    double bestW = 0, bestv = numeric_limits<double>::infinity();
    for (int g = 0; g <= G; ++g) { const double W = Wmax * g / G, v = solve_W(W); if (v < bestv) bestv = v, bestW = W; }
    for (double step = Wmax / G / 2; step > Wmax * 1e-3; step /= 2)
        for (double W : {bestW - step, bestW + step})
            if (W >= 0 && W <= Wmax) { const double v = solve_W(W); if (v < bestv) bestv = v, bestW = W; }
    best.ub *= 1 + 1e-9;
    best.evals = evals;
    return best;
}

// ---------------------------------------------------------------- B3: load carried over the remaining route
struct B3Result { double ub, Wstar, rstar; int thetas; };

static B3Result bound_B3() {
    const int s = 0, t = (int)nCities - 1;
    const double lim = maxTime * (1 + 1e-12);
    if (distance(s, t) / maxSpeed > lim) return {0.0, 0, 0, 0};
    const double nu = (maxSpeed - minSpeed) / (double)capacity;

    // weight of the eligible items at each city (an item is eligible as in B0)
    vector<double> wsum(nCities, 0.0);
    double Wall = 0;
    for (long j = 0; j < nItems; ++j) {
        const int c = (int)items[j].city;
        if (items[j].weight > capacity) continue;
        if ((double)(distance(s, c) + distance(c, t)) / maxSpeed > lim) continue;
        wsum[c] += (double)items[j].weight; Wall += (double)items[j].weight;
    }
    vector<int> vset;
    for (long c = 0; c < nCities; ++c) if (c == s || c == t || wsum[c] > 0) vset.push_back((int)c);
    const Moats M = build_moats(vset);
    const int m = M.m, N = 2 * m - 1;
    int tleaf = -1;
    for (int i = 0; i < m; ++i) if (vset[i] == t) tleaf = i;
    vector<char> onchain(N, 0);
    vector<int> chain;                                   // A_0 = leaf t, A_1, ..., root
    for (int x = tleaf; x >= 0; x = M.parent[x]) onchain[x] = 1, chain.push_back(x);
    vector<int> sib(chain.size(), -1);                   // sib[k] = the child of A_k that is not A_{k-1}
    for (int i = 0; i < N; ++i)
        if (!onchain[i] && M.parent[i] >= 0 && onchain[M.parent[i]])
            for (size_t k = 1; k < chain.size(); ++k) if (chain[k] == M.parent[i]) sib[k] = i;

    // g(theta) = max over (S, f) of [w(S) - theta * crossings], see the header. One tree DP.
    vector<double> V0(N), V1(N), S0(N), BD(N);
    auto g = [&](double th) {
        for (int i = 0; i < N; ++i) S0[i] = 0, BD[i] = -numeric_limits<double>::infinity();
        for (int i = 0; i < N; ++i) {
            if (onchain[i]) continue;
            double v0, v1;
            if (i < m) { const double own = wsum[vset[i]]; v0 = max(0.0, own - 2 * th * M.y[i]); v1 = own - th * M.y[i]; }
            else { v0 = max(0.0, S0[i] - 2 * th * M.y[i]); v1 = S0[i] + BD[i] - th * M.y[i]; }
            V0[i] = v0; V1[i] = v1;
            const int p = M.parent[i];
            if (p >= 0 && !onchain[p]) { S0[p] += v0; BD[p] = max(BD[p], v1 - v0); }
        }
        double acc = wsum[t], pen = 0, bonus = -numeric_limits<double>::infinity(), ans = acc;
        for (size_t k = 1; k < chain.size(); ++k) {
            pen += th * M.y[chain[k - 1]];
            const int b = sib[k];
            acc += V0[b]; bonus = max(bonus, V1[b] - V0[b]);
            ans = max(ans, acc - pen + bonus);
        }
        return ans;
    };
    // K(r) <= min_theta theta r + g(theta): on a theta grid, then on an r grid.
    double ymin = numeric_limits<double>::infinity();
    for (int i = 0; i < N; ++i) if (M.y[i] > 0) ymin = min(ymin, M.y[i]);
    const double Rtop = maxTime * maxSpeed * (1 + 1e-9);                // no feasible route is longer
    vector<double> TH, GV;
    for (double th = max(Wall, 1.0) / Rtop * 1e-3; th < max(Wall, 1.0) / max(ymin, 1e-9) * 1e3; th *= 1.05) TH.push_back(th), GV.push_back(g(th));
    const int R = 6000;
    vector<double> rg(R + 1), Kg(R + 1);
    const double cap_w = min(Wall, (double)capacity);
    for (int i = 0; i <= R; ++i) {
        rg[i] = Rtop * (double)i / R * (double)i / R;
        double k = Wall;
        for (size_t q = 0; q < TH.size(); ++q) k = min(k, TH[q] * rg[i] + GV[q]);
        Kg[i] = k;
    }
    for (int i = R - 1; i >= 0; --i) Kg[i] = min(Kg[i], Kg[i + 1]);  // monotone (min over theta already is)
    const double dst = (double)distance(s, t);
    // tau(W): lower bound on the time of any route that picks total weight W. On (r_i, r_{i+1}] K <= Kg[i+1].
    auto tau = [&](double W, double* rstar) {
        int first = R + 1;                                               // first grid index with Kg >= W
        for (int i = 0; i <= R; ++i) if (Kg[i] >= W) { first = i; break; }
        if (first > R) { *rstar = Rtop; return numeric_limits<double>::infinity(); }
        const double Lmin = max(dst, first > 0 ? rg[first - 1] : 0.0);
        *rstar = Lmin;
        double T = 0;
        for (int i = 0; i < R && rg[i] < Lmin; ++i) {
            const double hi = min(rg[i + 1], Lmin), load = max(0.0, W - Kg[i + 1]);
            T += (hi - rg[i]) / (maxSpeed - nu * load);
        }
        if (Lmin > rg[R]) T += (Lmin - rg[R]) / maxSpeed;
        return T;
    };
    double lo = 0, hi = cap_w, rs = 0;
    if (tau(hi, &rs) <= maxTime * (1 + 1e-9)) lo = hi;
    else for (int it = 0; it < 100; ++it) { const double mid = 0.5 * (lo + hi); (tau(mid, &rs) <= maxTime * (1 + 1e-9) ? lo : hi) = mid; }
    const double Wstar = hi == lo ? lo : hi;                              // hi is infeasible-or-equal: safe side
    tau(Wstar, &rs);
    return {bound_B0(Wstar).ub * (1 + 1e-9), Wstar, rs, (int)TH.size()};
}

int main(int argc, char** argv) {
    if (argc < 2) { fprintf(stderr, "usage: ubound <instance.thop> [--level B0] [--sabotage s]\n"); return 2; }
    string level = "B0"; double sabotage = 1.0;
    for (int a = 2; a < argc; ++a) {
        string s = argv[a];
        if (s == "--level" && a + 1 < argc) level = argv[++a];
        else if (s == "--sabotage" && a + 1 < argc) sabotage = atof(argv[++a]);
        else { fprintf(stderr, "unknown argument %s\n", s.c_str()); return 2; }
    }
    if (!readData(argv[1])) { fprintf(stderr, "cannot read %s\n", argv[1]); return 2; }
    UBResult r = bound_B0();
    const double ub0 = r.ub;
    B1Result b1{numeric_limits<double>::quiet_NaN(), 0, 0, 0, 0};
    if (level == "B1" || level == "B2" || level == "best") b1 = bound_B1();
    B2Result b2{numeric_limits<double>::quiet_NaN(), 0, 0, 0, 0, 0};
    if (level == "B2" || level == "best") b2 = bound_B2();
    B3Result b3{numeric_limits<double>::quiet_NaN(), 0, 0, 0};
    if (level == "B3" || level == "B4" || level == "best") b3 = bound_B3();
    B2Result b4{numeric_limits<double>::quiet_NaN(), 0, 0, 0, 0, 0};
    if (level == "B4" || level == "best") b4 = bound_B2(b3.Wstar);
    double ub;
    if (level == "B0") ub = ub0;
    else if (level == "B1") ub = b1.ub;
    else if (level == "B2") ub = b2.ub;
    else if (level == "B3") ub = b3.ub;
    else if (level == "B4") ub = min(b3.ub, b4.ub);
    else if (level == "best") ub = min(min(ub0, b3.ub), min(min(b1.ub, b2.ub), b4.ub));
    else { fprintf(stderr, "unknown level %s\n", level.c_str()); return 2; }
    printf("RESULT_UB,ub=%.17g,level=%s,n=%ld,items=%ld,eligible=%ld,sabotage=%g,ub_B0=%.17g,ub_B1=%.17g,ub_B2=%.17g,"
           "lam=%.6g,mu=%.6g,What=%.6g,evals=%ld,lam2=%.6g,mu2=%.6g,What2=%.6g,m2=%d,ub_B3=%.17g,Wstar3=%.17g,rstar3=%.6g,thetas3=%d,ub_B4=%.17g,lam4=%.6g,mu4=%.6g\n",
           ub * sabotage, level.c_str(), nCities, nItems, r.eligible, sabotage, ub0, b1.ub, b2.ub,
           b1.lam, b1.mu, b1.What, b1.evals, b2.lam, b2.mu, b2.What, b2.m, b3.ub, b3.Wstar, b3.rstar, b3.thetas, b4.ub, b4.lam, b4.mu);
    return 0;
}
