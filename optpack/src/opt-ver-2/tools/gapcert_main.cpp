// E12 (docs/E12_order_hardness.md): where is a ThOP solution's profit gap - packing, order, or city subset?
// Offline, on one .sol. For the solution's route R0 = (0, stations..., dest) it measures:
//   (A) packing, CERTIFIED: UB_pack >= max profit of ANY packing of the items at R0's nodes that is
//       feasible on R0 with R0's order kept. Valid by convexity of the leg times + LP duality (§ below).
//       Constructive counterpart: refill_items on R0; fresh pack_items() on R0 + refill_items.
//   (B) order, sandwich: Held-Karp lower bound LB_HK on the length of any 0 -> dest Hamiltonian path through
//       R0's nodes (subgradient ascent on a sparse kNN graph, then ONE exact dense Prim at the best
//       penalties: the reported LB is valid for every penalty vector, so the sparse graph only affects
//       tightness). Constructive: route LS (Or-opt + 2-opt, station kNN) on R0 with the items kept.
//   (C) profit after reordering: LS -> refill_items (same stations: order effect),
//       then refill_cities + refill_items (adds the subset effect); and subset alone without LS.
//   (D) optional --giant: G = NN path over all cities + LS (like the solver's init); L(G restricted to R0's nodes).
// build: g++ -std=c++17 -O2 [-Wl,--stack,1073741824 on Windows] -o build/gapcert src/opt-ver-2/tools/gapcert_main.cpp
// usage: gapcert <instance.thop> <in.sol> <out_prefix> [--L 1000] [--k 16] [--ls-time 600] [--hk-iters 600] [--hk-rounds 6]
//                [--giant 0|1] [--seed 1]
// stdout: one line "RESULT_GAP,key=value,..."; writes <out_prefix>_pack.sol and <out_prefix>_order.sol
//
// Packing bound. Leg k (A[k-1] -> A[k]) has time t_k(W_k) = d_k / (vmax - nu W_k), convex in the load W_k.
// For any reference loads W0_k: t_k(W) >= t_k(W0_k) + t'_k(W0_k)(W - W0_k). W_k is linear in the picks x,
// so T(x) >= C0 + sum_j w_j g_j x_j with g_j = sum_{legs after j's node} t'_k(W0_k) (= Route::G), and
// C0 = T(x0) - sum_j w_j g_j x0_j when W0 = loads of x0. Every feasible x satisfies the two linear
// constraints sum w g x <= maxTime - C0 and sum w x <= capacity, so the LP max over 0 <= x <= 1 bounds
// it, and by weak duality phi(lam, mu) = lam B + mu C + sum_j max(0, p_j - w_j (lam g_j + mu)) bounds it
// for EVERY lam, mu >= 0 (the search for small phi only tightens it).
#include <bits/stdc++.h>
#include "../core/common.cpp"
#include "../core/instance.cpp"

#include "../core/packing.cpp"
#include "../extensions/polish/station_ls.cpp"
using namespace std;

static int knn_all[MAX_CITIES][MAX_KN];   // kNN over all cities (refill_cities, giant LS)
static int knn_st[MAX_CITIES][MAX_KN];    // kNN restricted to the route's nodes (route LS)

static vector<long> parse_list(const string& s) {
    vector<long> v; long cur = 0; bool in = false;
    for (char ch : s) {
        if (isdigit((unsigned char)ch)) { cur = cur * 10 + (ch - '0'); in = true; }
        else if (in) { v.push_back(cur); cur = 0; in = false; }
    }
    if (in) v.push_back(cur);
    return v;
}

static double now_s() { static auto t0 = chrono::steady_clock::now(); return chrono::duration<double>(chrono::steady_clock::now() - t0).count(); }

static long long route_len(const vector<int>& A) { long long L = 0; for (size_t k = 1; k < A.size(); ++k) L += distance(A[k - 1], A[k]); return L; }

static void write_sol(const sls::Route& R, const string& path) {
    ofstream fo(path);
    fo << "[";
    bool first = true;
    for (int k = 1; k <= R.m(); ++k) { int u = R.A[k]; if (R.wst[u] == 0) continue; fo << (first ? "" : ", ") << nodes[u].id + 1; first = false; }
    fo << "]\n[";
    first = true;
    vector<long> ids;
    for (long j = 0; j < nItems; ++j) if (R.picked[j]) ids.push_back(items[j].id + 1);
    sort(ids.begin(), ids.end());
    for (long id : ids) { fo << (first ? "" : ", ") << id; first = false; }
    fo << "]\n";
}

// kNN among a point subset (grid buckets, exact): out[u][0..k-1] for every u in pts
static void subset_knn(const vector<int>& pts, int K, int (*out)[MAX_KN]) {
    double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
    for (int u : pts) { x0 = min(x0, nodes[u].x); y0 = min(y0, nodes[u].y); x1 = max(x1, nodes[u].x); y1 = max(y1, nodes[u].y); }
    const int n = (int)pts.size();
    int G = max(1, (int)sqrt(n / 2.0));
    double cw = max((x1 - x0) / G, 1e-9), ch = max((y1 - y0) / G, 1e-9);
    vector<vector<int>> cell(G * G);
    auto cx = [&](double x) { return min(G - 1, max(0, (int)((x - x0) / cw))); };
    auto cy = [&](double y) { return min(G - 1, max(0, (int)((y - y0) / ch))); };
    for (int u : pts) cell[cy(nodes[u].y) * G + cx(nodes[u].x)].push_back(u);
    const int Ke = min(K, n - 1);
    vector<pair<double, int>> cand;
    for (int u : pts) {
        int ux = cx(nodes[u].x), uy = cy(nodes[u].y);
        for (int r = 0;; ++r) {
            cand.clear();
            for (int yy = max(0, uy - r); yy <= min(G - 1, uy + r); ++yy)
                for (int xx = max(0, ux - r); xx <= min(G - 1, ux + r); ++xx)
                    for (int v : cell[yy * G + xx]) if (v != u) {
                        double dx = nodes[u].x - nodes[v].x, dy = nodes[u].y - nodes[v].y;
                        cand.push_back({dx * dx + dy * dy, v});
                    }
            // ring r covers every point within distance r * min(cw, ch) of u
            double safe = r * min(cw, ch);
            if ((int)cand.size() >= Ke) {
                nth_element(cand.begin(), cand.begin() + (Ke - 1), cand.end());
                if (cand[Ke - 1].first <= safe * safe || r >= G) break;
            } else if (r >= G) break;
        }
        sort(cand.begin(), cand.end());
        for (int c = 0; c < K; ++c) out[u][c] = c < (int)cand.size() ? cand[c].second : u;
    }
}

// ---------------- (A) certified packing upper bound on a fixed route ----------------
struct PackUB { double ub, lam, mu; long nItemsOn; };
static PackUB pack_ub(const sls::Route& R) {
    // items at route nodes, with g_j = R.G[pos]
    vector<double> p, w, g;
    double C0 = R.T;
    for (int k = 0; k < (int)R.A.size(); ++k) {
        int u = R.A[k];
        for (int t = cityItemStart[u]; t < cityItemStart[u + 1]; ++t) {
            int j = itemsByCity[t];
            p.push_back(items[j].profit); w.push_back(items[j].weight); g.push_back(R.G[k]);
            if (R.picked[j]) C0 -= items[j].weight * R.G[k];
        }
    }
    const double B = maxTime - C0, C = capacity;
    const size_t N = p.size();
    auto phi = [&](double lam, double mu) {
        double s = lam * B + mu * C;
        for (size_t j = 0; j < N; ++j) { double r = p[j] - w[j] * (lam * g[j] + mu); if (r > 0) s += r; }
        return s;
    };
    double lmax = 0, mmax = 0;
    for (size_t j = 0; j < N; ++j) { mmax = max(mmax, p[j] / w[j]); if (g[j] > 0) lmax = max(lmax, p[j] / (w[j] * g[j])); }
    const double gr = (sqrt(5.0) - 1) / 2;
    auto inner = [&](double mu, double& lam_best) {
        double a = 0, b = lmax;
        double c = b - gr * (b - a), d = a + gr * (b - a), fc = phi(c, mu), fd = phi(d, mu);
        for (int it = 0; it < 60; ++it) {
            if (fc < fd) { b = d; d = c; fd = fc; c = b - gr * (b - a); fc = phi(c, mu); }
            else { a = c; c = d; fc = fd; d = a + gr * (b - a); fd = phi(d, mu); }
        }
        double cands[3] = {0.0, a, b}; double best = 1e300;
        for (double l : cands) { double f = phi(l, mu); if (f < best) { best = f; lam_best = l; } }
        return best;
    };
    PackUB out{1e300, 0, 0, (long)N};
    auto consider = [&](double mu) { double l; double f = inner(mu, l); if (f < out.ub) { out.ub = f; out.lam = l; out.mu = mu; } return f; };
    consider(0.0);                     // capacity slack: common for time-tight instances
    double a = 0, b = mmax;
    double c = b - gr * (b - a), d = a + gr * (b - a), fc = consider(c), fd = consider(d);
    for (int it = 0; it < 50; ++it) {
        if (fc < fd) { b = d; d = c; fd = fc; c = b - gr * (b - a); fc = consider(c); }
        else { a = c; c = d; fc = fd; d = a + gr * (b - a); fd = consider(d); }
    }
    // the reported bound is phi at the final (lam, mu): recompute from scratch (valid for any lam, mu >= 0)
    out.ub = phi(out.lam, out.mu);
    return out;
}

// ---------------- (B) Held-Karp lower bound on a 0 -> dest Hamiltonian path ----------------
// Cycle on V' + {z}, z joined only to 0 and dest at cost 0. With penalties pi (pi_z = 0):
//   L_path >= MST_{d + pi_i + pi_j}(V') + pi_0 + pi_dest - 2 sum_{V'} pi.
struct DSU { vector<int> p; DSU(int n) : p(n) { iota(p.begin(), p.end(), 0); } int f(int x) { while (p[x] != x) x = p[x] = p[p[x]]; return x; } bool u(int a, int b) { a = f(a); b = f(b); if (a == b) return false; p[a] = b; return true; } };

struct HK { double lb_dense, lb_sparse_best, mst0_dense; int iters, sparse_forest; double secs_dense; };
static HK held_karp(const vector<int>& V, int s, int t, long long ub_len, int K, int iters, int rounds) {
    const int n = (int)V.size();
    vector<int> idx(nCities + 1, -1);
    for (int i = 0; i < n; ++i) idx[V[i]] = i;
    // sparse candidate edges from the subset kNN (knn_st already filled for V)
    vector<array<int, 3>> E;   // (i, j, d)
    for (int i = 0; i < n; ++i) for (int c = 0; c < K; ++c) { int v = knn_st[V[i]][c]; int j = idx[v]; if (j < 0 || j == i) continue; if (i < j) E.push_back({i, j, distance(V[i], V[j])}); else E.push_back({j, i, distance(V[i], V[j])}); }
    const int si = idx[s], ti = idx[t];
    // exact dense Prim (O(n^2)), costs d + pi_i + pi_j; optionally returns the tree edges
    double t0 = now_s();
    vector<double> X(n), Y(n); for (int i = 0; i < n; ++i) { X[i] = nodes[V[i]].x; Y[i] = nodes[V[i]].y; }
    const bool ceil2d = (edgeWeightType.find("CEIL_2D") != string::npos);
    auto prim = [&](const vector<double>& P, vector<array<int, 3>>* edges) {
        vector<double> key(n, 1e300); vector<int> par(n, -1); vector<char> in(n, 0); double w = 0;
        int cur = 0; key[0] = 0;
        for (int step2 = 0; step2 < n; ++step2) {
            in[cur] = 1; w += key[cur];
            if (edges && par[cur] >= 0) { int a = min(cur, par[cur]), b = max(cur, par[cur]); edges->push_back({a, b, distance(V[a], V[b])}); }
            int nxt = -1; double bk = 1e300;
            const double xc = X[cur], yc = Y[cur], pc = P[cur];
            for (int j = 0; j < n; ++j) {
                if (in[j]) continue;
                double dx = xc - X[j], dy = yc - Y[j], r = sqrt(dx * dx + dy * dy);
                double dd = (double)lround(ceil2d ? ceil(r) : r);
                double c = dd + pc + P[j];
                if (c < key[j]) { key[j] = c; par[j] = cur; }
                if (key[j] < bk) { bk = key[j]; nxt = j; }
            }
            if (nxt < 0) break;
            cur = nxt;
        }
        double sumpi = 0; for (double x : P) sumpi += x;
        return w + P[si] + P[ti] - 2 * sumpi;
    };
    HK h{}; h.lb_sparse_best = -1e300; h.sparse_forest = 0;
    // the exact Euclidean MST joins the candidate set: the sparse graph is connected
    h.mst0_dense = prim(vector<double>(n, 0.0), &E);
    h.secs_dense = now_s() - t0;
    sort(E.begin(), E.end()); E.erase(unique(E.begin(), E.end()), E.end());
    vector<double> pi(n, 0.0), best_pi(n, 0.0), g(n), gprev(n, 0.0);
    vector<int> deg(n);
    vector<pair<double, int>> order;
    h.lb_dense = h.mst0_dense;                 // pi = 0 is a valid penalty vector
    h.iters = 0;
    // `rounds` rounds of sparse ascent; after each, one exact dense Prim at the round's best penalties:
    // its value is a certified bound (keep the max) and its tree edges join the candidate set, so the
    // next round's sparse MST cannot profit from edges it does not see (column generation).
    double alpha = 2.0;
    const int per = max(1, iters / max(1, rounds));
    for (int round = 0; round < rounds; ++round) {
        order.resize(E.size());
        h.lb_sparse_best = -1e300; int since = 0; const int period = max(15, per / 6);
        fill(gprev.begin(), gprev.end(), 0.0);
        for (int it = 0; it < per; ++it) {
            for (size_t e = 0; e < E.size(); ++e) order[e] = {E[e][2] + pi[E[e][0]] + pi[E[e][1]], (int)e};
            sort(order.begin(), order.end());
            DSU d(n); fill(deg.begin(), deg.end(), 0); double w = 0; int used = 0;
            for (auto& oe : order) { auto& e = E[oe.second]; if (d.u(e[0], e[1])) { w += oe.first; deg[e[0]]++; deg[e[1]]++; if (++used == n - 1) break; } }
            if (used < n - 1) { h.sparse_forest = 1; }
            deg[si]++; deg[ti]++;
            double sumpi = 0; for (double x : pi) sumpi += x;
            double lb = w + pi[si] + pi[ti] - 2 * sumpi;
            if (used == n - 1 && lb > h.lb_sparse_best) { h.lb_sparse_best = lb; best_pi = pi; since = 0; } else since++;
            double norm = 0; for (int i = 0; i < n; ++i) { g[i] = deg[i] - 2; norm += g[i] * g[i]; }
            h.iters++;
            if (norm == 0) break;                          // the 1-tree is a Hamiltonian path
            if (since >= period) { alpha *= 0.5; since = 0; pi = best_pi; continue; }
            if (alpha < 1e-4) break;
            double step = alpha * max(1.0, (double)ub_len - lb) / norm;
            for (int i = 0; i < n; ++i) { double dir = 0.7 * g[i] + 0.3 * gprev[i]; pi[i] += step * dir; gprev[i] = g[i]; }
        }
        double t1 = now_s();
        size_t before = E.size();
        double lbd = prim(best_pi, &E);
        sort(E.begin(), E.end()); E.erase(unique(E.begin(), E.end()), E.end());
        h.secs_dense += now_s() - t1;
        if (lbd > h.lb_dense) h.lb_dense = lbd;
        fprintf(stderr, "[gap]   HK round %d: sparse %.0f dense %.0f (+%zu edges, alpha %.3g)\n", round, h.lb_sparse_best, lbd, E.size() - before, alpha);
        pi = best_pi;
        if (alpha < 1e-4) break;
        alpha = max(alpha, 0.25);
    }
    return h;
}

int main(int argc, char** argv) {
    if (argc < 4) { fprintf(stderr, "usage: gapcert <instance> <in.sol> <out_prefix> [opts]\n"); return 1; }
    int K = 16, L = 1000, hk_iters = 600, hk_rounds = 6, giant = 0; double ls_time = 600;
    for (int i = 4; i < argc; ++i) {
        string a = argv[i];
        if (a == "--k") K = atoi(argv[++i]);
        else if (a == "--L") L = atoi(argv[++i]);
        else if (a == "--ls-time") ls_time = atof(argv[++i]);
        else if (a == "--hk-iters") hk_iters = atoi(argv[++i]);
        else if (a == "--giant") giant = atoi(argv[++i]);
        else if (a == "--hk-rounds") hk_rounds = atoi(argv[++i]);
        else if (a == "--seed") seed = atol(argv[++i]);
    }
    now_s();
    if (!readData(argv[1])) return 2;
    packInit();
    grid_knn(K, knn_all);
    const int dest = (int)nCities - 1;
    const string pre = argv[3];

    ifstream fin(argv[2]);
    string l1, l2; getline(fin, l1); getline(fin, l2);
    vector<long> cities = parse_list(l1), its = parse_list(l2);
    vector<int> id2idx;
    for (long k = 0; k < nItems; ++k) { if (items[k].id >= (long)id2idx.size()) id2idx.resize(items[k].id + 1, -1); id2idx[items[k].id] = (int)k; }

    sls::Route R0;
    R0.pos.assign(nCities + 1, -1); R0.picked.assign(nItems, 0);
    R0.wst.assign(nCities + 1, 0); R0.pst.assign(nCities + 1, 0);
    R0.A.push_back(0);
    for (long c : cities) { int u = cityIdToNodeIdx[c - 1]; if (u != 0 && u != dest) R0.A.push_back(u); }
    R0.A.push_back(dest);
    for (long id : its) {
        if (id - 1 < 0 || id - 1 >= (long)id2idx.size() || id2idx[id - 1] < 0) { fprintf(stderr, "unknown item id %ld\n", id); return 3; }
        int j = id2idx[id - 1]; R0.picked[j] = 1;
        int u = cityIdToNodeIdx[items[j].city]; R0.wst[u] += items[j].weight; R0.pst[u] += items[j].profit;
    }
    sls::rebuild(R0);
    for (long id : its) { int u = cityIdToNodeIdx[items[id2idx[id - 1]].city]; if (R0.pos[u] < 0) { fprintf(stderr, "item %ld off route\n", id); return 3; } }
    const long long P0 = R0.P; const double T0 = R0.T; const int m0 = R0.m(); const long long L0 = route_len(R0.A);
    const int feas0 = (R0.T <= maxTime && R0.W <= capacity);
    fprintf(stderr, "[gap] read: P=%lld T=%.1f/%.1f W=%lld/%ld stations=%d L=%lld feas=%d (%.1fs)\n", P0, T0, maxTime, R0.W, capacity, m0, L0, feas0, now_s());

    // (A) packing
    double tA = now_s();
    PackUB ub = pack_ub(R0);
    fprintf(stderr, "[gap] A pack UB=%.0f (+%.3f%%) lam=%.3g mu=%.3g items_on_route=%ld (%.1fs)\n", ub.ub, 100 * (ub.ub / P0 - 1), ub.lam, ub.mu, ub.nItemsOn, now_s() - tA);
    sls::RefillStats rf;
    sls::Route Ra = R0; sls::refill_items(Ra, rf); const long long P_refill = Ra.P;
    // fresh pack_items() on R0's node sequence (order kept), then refill_items
    static Packing pk;
    pk = pack_items(R0.A.data(), (int)R0.A.size());
    sls::Route Rb = R0;
    fill(Rb.picked.begin(), Rb.picked.end(), 0); fill(Rb.wst.begin(), Rb.wst.end(), 0); fill(Rb.pst.begin(), Rb.pst.end(), 0);
    for (long j = 0; j < nItems; ++j) if (pk.picked[j]) { Rb.picked[j] = 1; int u = cityIdToNodeIdx[items[j].city]; Rb.wst[u] += items[j].weight; Rb.pst[u] += items[j].profit; }
    sls::rebuild(Rb);
    const long long P_pack_raw = Rb.P; const int pack_feas = (Rb.T <= maxTime - sls::SAFETY && Rb.W <= capacity);
    long long P_repack = -1;
    if (pack_feas) { sls::refill_items(Rb, rf); P_repack = Rb.P; }
    const sls::Route& Rpack = (P_repack > P_refill) ? Rb : Ra;
    write_sol(Rpack, pre + "_pack.sol");
    const long long P_packbest = max(P_refill, P_repack);
    fprintf(stderr, "[gap] A constructive: refill=%lld repack_raw=%lld (feas %d) repack+refill=%lld (%.1fs)\n", P_refill, P_pack_raw, pack_feas, P_repack, now_s());

    // (B) order: station kNN, HK bound, route LS
    subset_knn(R0.A, K, knn_st);
    double tB = now_s();
    HK hk = held_karp(R0.A, 0, dest, L0, min(K, 10), hk_iters, hk_rounds);
    fprintf(stderr, "[gap] B HK: LB=%.0f (L0/LB=%.4f) sparse_best=%.0f MST0=%.0f iters=%d forest=%d dense=%.1fs (%.1fs)\n",
            hk.lb_dense, L0 / hk.lb_dense, hk.lb_sparse_best, hk.mst0_dense, hk.iters, hk.sparse_forest, hk.secs_dense, now_s() - tB);
    sls::Route R1 = R0; sls::LSStats ls;
    double tC = now_s();
    sls::route_ls(R1, knn_st, K, L, ls, ls_time);
    const double T1 = R1.T; const long long L1 = route_len(R1.A);
    fprintf(stderr, "[gap] B LS: T %.1f -> %.1f, L %lld -> %lld (oropt=%lld 2opt=%lld, %.1fs)\n", T0, T1, L0, L1, ls.oropt, ls.twoopt, now_s() - tC);

    // (C) profit after reordering
    sls::Route Ro = R1; sls::RefillStats rf2; sls::refill_items(Ro, rf2); const long long P_order = Ro.P;
    write_sol(Ro, pre + "_order.sol");
    sls::Route Ros = Ro; sls::refill_cities(Ros, knn_all, K, rf2); sls::refill_items(Ros, rf2); const long long P_order_subset = Ros.P;
    sls::Route Rs = Ra; sls::RefillStats rf3; sls::refill_cities(Rs, knn_all, K, rf3); sls::refill_items(Rs, rf3); const long long P_subset = Rs.P;
    fprintf(stderr, "[gap] C: order=%lld order+subset=%lld subset_only=%lld (%.1fs)\n", P_order, P_order_subset, P_subset, now_s());

    // (D) giant path G restricted to the route's nodes
    long long L_G = -1, L_Gfull = -1; double secs_G = 0;
    if (giant) {
        double tD = now_s();
        vector<char> vis(nCities, 0); vector<int> G; G.reserve(nCities);
        int cur = 0; vis[0] = 1; vis[dest] = 1; G.push_back(0);
        for (long s = 1; s < nCities - 1; ++s) {
            int nxt = -1;
            for (int c = 0; c < K; ++c) { int v = knn_all[cur][c]; if (!vis[v]) { nxt = v; break; } }
            if (nxt < 0) { double bd = 1e300; for (int v = 1; v < nCities - 1; ++v) if (!vis[v]) { double dx = nodes[cur].x - nodes[v].x, dy = nodes[cur].y - nodes[v].y, d = dx * dx + dy * dy; if (d < bd) { bd = d; nxt = v; } } }
            vis[nxt] = 1; G.push_back(nxt); cur = nxt;
        }
        G.push_back(dest);
        sls::Route RG; RG.A = G; RG.pos.assign(nCities + 1, -1); RG.picked.assign(nItems, 0); RG.wst.assign(nCities + 1, 0); RG.pst.assign(nCities + 1, 0);
        sls::LSStats lsg; sls::route_ls(RG, knn_all, K, L, lsg, ls_time);
        L_Gfull = route_len(RG.A);
        vector<int> posG(nCities, 0); for (int k = 0; k < (int)RG.A.size(); ++k) posG[RG.A[k]] = k;
        vector<int> S(R0.A.begin() + 1, R0.A.end() - 1);
        sort(S.begin(), S.end(), [&](int a, int b) { return posG[a] < posG[b]; });
        S.insert(S.begin(), 0); S.push_back(dest);
        L_G = route_len(S);
        secs_G = now_s() - tD;
        fprintf(stderr, "[gap] D giant: L(G)=%lld L(G|S)=%lld (L(G|S)/LB=%.4f, %.1fs)\n", L_Gfull, L_G, L_G / hk.lb_dense, secs_G);
    }

    printf("RESULT_GAP,file=%s,n=%ld,m=%d,maxTime=%.3f,cap=%ld,P0=%lld,T0=%.3f,W0=%lld,feas0=%d,L0=%lld,"
           "UBpack=%.1f,u_pack=%.6f,P_refill=%lld,P_repack=%lld,P_packbest=%lld,"
           "LB_HK=%.1f,LB_sparse=%.1f,MST0=%.1f,hk_iters=%d,hk_forest=%d,L1=%lld,T1=%.3f,"
           "P_order=%lld,P_order_subset=%lld,P_subset=%lld,L_Gfull=%lld,L_GS=%lld,"
           "eL_c=%.6f,eL_hk=%.6f,eT_c=%.6f,g_pack=%.6f,g_order=%.6f,g_order_subset=%.6f,g_subset=%.6f,dominance=%d,secs=%.1f\n",
           argv[2], nCities, m0, maxTime, capacity, P0, T0, R0.W, feas0, L0,
           ub.ub, ub.ub / P0 - 1, P_refill, P_repack, P_packbest,
           hk.lb_dense, hk.lb_sparse_best, hk.mst0_dense, hk.iters, hk.sparse_forest, L1, T1,
           P_order, P_order_subset, P_subset, L_Gfull, L_G,
           (double)L0 / L1 - 1, L0 / hk.lb_dense - 1, T0 / T1 - 1, (double)P_packbest / P0 - 1, (double)P_order / P0 - 1,
           (double)P_order_subset / P0 - 1, (double)P_subset / P0 - 1, (int)(P_order > ub.ub), now_s());
    return 0;
}
