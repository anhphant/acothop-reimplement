/*
 * Station-route polish (C1, docs/E3.md). Used by tools/polish_main.cpp (offline, E3) and by the solver via ls/polish_aco.cpp (--polish, E8).
 *
 * Route model (same as pack()/thop_check.py):
 *   A[0] = 0 (start), A[1..m] = stations, A[m+1] = dest.
 *   Load on leg k (A[k-1] -> A[k]) = weight picked at A[0..k-1].
 *   T = sum_k d(A[k-1],A[k]) / (vmax - nu * load_k).
 *
 * (A) route_ls(): Or-opt-1/2/3 (both orientations) and 2-opt, candidates from city kNN that are
 *     stations, window |j-i| <= L, exact O(window) evaluation, first improvement + don't-look bits.
 * (B) refill_items(): add unpicked items at stations, greedy by p / (w * G[k]).
 *     refill_cities(): insert new cities (with their good items) at the cheapest gap.
 *     Both: batch with stale G, exact rebuild, binary-search rollback if infeasible.
 * The time limit used everywhere is maxTime - SAFETY (rounding margin vs. the Python checker).
 */
#include <bits/stdc++.h>
using namespace std;

namespace sls {

const double SAFETY = 1e-3;

struct Route {
    vector<int> A;            // A[0]=0 ... A[m+1]=dest
    vector<int> pos;          // node -> position, -1 if not on route
    vector<char> picked;      // item -> picked
    vector<long long> wst;    // node -> picked weight
    vector<long long> pst;    // node -> picked profit
    // derived (rebuild)
    vector<long long> Wb;     // Wb[k] = load on leg k
    vector<double> legT;      // legT[k]
    vector<double> G;         // G[k] = dT/dw for weight added at A[k] = nu * sum_{r>k} d_r / v_r^2
    double T = 0; long long W = 0, P = 0;
    int m() const { return (int)A.size() - 2; }
};

inline double speed(long long w) { return maxSpeed - nu * (double)w; }

void rebuild(Route& R) {
    const int n = (int)R.A.size();
    R.Wb.assign(n, 0); R.legT.assign(n, 0.0); R.G.assign(n, 0.0);
    long long w = R.wst[R.A[0]];
    double T = 0;
    for (int k = 1; k < n; ++k) {
        R.Wb[k] = w;
        R.legT[k] = distance(R.A[k - 1], R.A[k]) / speed(w);
        T += R.legT[k];
        w += R.wst[R.A[k]];
    }
    R.T = T; R.W = w;
    double acc = 0;
    for (int k = n - 1; k >= 0; --k) {
        R.G[k] = nu * acc;                       // legs after k
        if (k >= 1) { double v = speed(R.Wb[k]); acc += distance(R.A[k - 1], R.A[k]) / (v * v); }
    }
    long long P = 0;
    for (int k = 0; k < n; ++k) P += R.pst[R.A[k]];
    R.P = P;
    for (int k = 0; k < n; ++k) R.pos[R.A[k]] = k;
}

// --- (A) route LS ---------------------------------------------------------------------------
struct LSStats { long long oropt = 0, twoopt = 0, evals = 0; double gain_T = 0; };

// -DSLS_VERIFY: after every accepted move, recompute T, loads and positions from scratch and
// compare with the incrementally maintained values; at the end of route_ls, check that the
// route is a permutation of the input stations (LS must not add or drop anything).
struct VerifyStats { long long checks = 0, bad_T = 0, bad_load = 0, bad_pos = 0, bad_perm = 0; double max_rel = 0; } g_verify;
static void verify_route(const Route& R) {
#ifdef SLS_VERIFY
    g_verify.checks++;
    const int n = (int)R.A.size();
    long long w = R.wst[R.A[0]]; double T = 0, Tinc = 0; bool bl = false, bp = false;
    for (int k = 1; k < n; ++k) {
        if (R.Wb[k] != w) bl = true;
        T += distance(R.A[k - 1], R.A[k]) / speed(w);
        Tinc += R.legT[k];
        w += R.wst[R.A[k]];
    }
    for (int k = 0; k < n; ++k) if (R.pos[R.A[k]] != k) bp = true;
    double rel = fabs(T - R.T) / max(1.0, T), rel2 = fabs(T - Tinc) / max(1.0, T);
    g_verify.max_rel = max(g_verify.max_rel, max(rel, rel2));
    if (rel > 1e-9 || rel2 > 1e-9) g_verify.bad_T++;
    if (bl) g_verify.bad_load++;
    if (bp) g_verify.bad_pos++;
#else
    (void)R;
#endif
}

// time of legs lo..hi+1 if positions lo..hi hold seq[0..len-1] (A[lo-1], A[hi+1] fixed)
static double window_time(const Route& R, int lo, int hi, const int* seq) {
    long long w = R.Wb[lo];
    int prev = R.A[lo - 1];
    double t = 0;
    for (int q = 0; q <= hi - lo; ++q) {
        int u = seq[q];
        t += distance(prev, u) / speed(w);
        w += R.wst[u]; prev = u;
    }
    t += distance(prev, R.A[hi + 1]) / speed(w);
    return t;
}
static void apply_window(Route& R, int lo, int hi, const int* seq) {
    for (int q = 0; q <= hi - lo; ++q) { R.A[lo + q] = seq[q]; R.pos[seq[q]] = lo + q; }
    long long w = R.Wb[lo];
    for (int k = lo; k <= hi + 1; ++k) {
        R.Wb[k] = w;
        R.legT[k] = distance(R.A[k - 1], R.A[k]) / speed(w);
        w += R.wst[R.A[k]];
    }
}

void route_ls(Route& R, int (*knn)[MAX_KN], int K, int L, LSStats& st, double time_budget_s) {
    rebuild(R);
#ifdef SLS_VERIFY
    vector<int> perm0(R.A.begin(), R.A.end()); sort(perm0.begin(), perm0.end());
#endif
    const int m = R.m();
    auto t_start = chrono::steady_clock::now();
    vector<int> buf(2 * L + 8);
    vector<char> inq(nCities + 1, 0);
    deque<int> q;
    for (int k = 1; k <= m; ++k) { q.push_back(R.A[k]); inq[R.A[k]] = 1; }
    auto push = [&](int k) { if (k >= 1 && k <= m && !inq[R.A[k]]) { inq[R.A[k]] = 1; q.push_back(R.A[k]); } };
    auto old_time = [&](int lo, int hi) { double t = 0; for (int k = lo; k <= hi + 1; ++k) t += R.legT[k]; return t; };
    long long iter = 0;
    while (!q.empty()) {
        if ((++iter & 1023) == 0 &&
            chrono::duration<double>(chrono::steady_clock::now() - t_start).count() > time_budget_s) break;
        int u = q.front(); q.pop_front(); inq[u] = 0;
        int i = R.pos[u];
        if (i < 1 || i > m) continue;
        bool improved = false;
        for (int c = 0; c < K && !improved; ++c) {
            int v = knn[u][c];
            int p = R.pos[v];
            if (p < 1 || p > m || p == i) continue;
            if (abs(p - i) > L) continue;
            // ---- 2-opt: make u-v adjacent by reversing the stretch between them
            {
                int lo, hi;
                if (p > i) { lo = i + 1; hi = p; }        // ... u | A[i+1] .. v | ... -> u v .. A[i+1]
                else       { lo = p; hi = i - 1; }        // ... | v .. A[i-1] | u ... -> A[i-1] .. v u
                if (hi > lo) {
                    for (int k = 0; k <= hi - lo; ++k) buf[k] = R.A[hi - k];
                    st.evals++;
                    double d = window_time(R, lo, hi, buf.data()) - old_time(lo, hi);
                    if (d < -1e-7) {
                        apply_window(R, lo, hi, buf.data()); R.T += d; st.gain_T -= d; st.twoopt++; verify_route(R);
                        push(lo - 1); push(lo); push(hi); push(hi + 1); improved = true; break;
                    }
                }
            }
            // ---- Or-opt: move segment starting/ending at u next to v
            for (int len = 1; len <= 3 && !improved; ++len) {
                for (int side = 0; side < 2 && !improved; ++side) {
                    // segment [s, s+len-1] containing u at one end
                    int s = side == 0 ? i : i - len + 1;
                    if (s < 1 || s + len - 1 > m) continue;
                    if (p >= s && p <= s + len - 1) continue;
                    for (int where = 0; where < 2 && !improved; ++where) {
                        int j = where == 0 ? p : p - 1;     // insert between A[j] and A[j+1]
                        if (j >= s - 1 && j <= s + len - 1) continue;
                        for (int rev = 0; rev < 2 && !improved; ++rev) {
                            if (len == 1 && rev) continue;
                            int lo, hi, n2 = 0;
                            auto seg = [&](int k) { return rev ? R.A[s + len - 1 - k] : R.A[s + k]; };
                            if (j >= s + len) {                // move forward
                                lo = s; hi = j;
                                for (int k = s + len; k <= j; ++k) buf[n2++] = R.A[k];
                                for (int k = 0; k < len; ++k) buf[n2++] = seg(k);
                            } else {                           // move backward, j < s-1
                                lo = j + 1; hi = s + len - 1;
                                for (int k = 0; k < len; ++k) buf[n2++] = seg(k);
                                for (int k = j + 1; k <= s - 1; ++k) buf[n2++] = R.A[k];
                            }
                            if (hi - lo > L) continue;
                            st.evals++;
                            double d = window_time(R, lo, hi, buf.data()) - old_time(lo, hi);
                            if (d < -1e-7) {
                                apply_window(R, lo, hi, buf.data()); R.T += d; st.gain_T -= d; st.oropt++; verify_route(R);
                                push(lo - 1); push(lo); push(hi); push(hi + 1);
                                push(R.pos[u] - 1); push(R.pos[u] + 1); improved = true;
                            }
                        }
                    }
                }
            }
        }
        if (improved) push(R.pos[u]);
    }
#ifdef SLS_VERIFY
    { vector<int> perm1(R.A.begin(), R.A.end()); sort(perm1.begin(), perm1.end()); if (perm1 != perm0) g_verify.bad_perm++; }
#endif
    rebuild(R);
}

// --- (B) refill ------------------------------------------------------------------------------
struct RefillStats { long long items_added = 0, cities_added = 0, rollbacks = 0, rebuilds = 0, lambda_relax = 0; long long dP_items = 0, dP_cities = 0; };

static inline bool feasible(const Route& R) { return R.T <= maxTime - SAFETY && R.W <= capacity; }

// (i) add unpicked items at route nodes
void refill_items(Route& R, RefillStats& st) {
    rebuild(R); st.rebuilds++;
    const long long P0 = R.P;
    for (int round = 0; round < 200; ++round) {
        double slack = maxTime - SAFETY - R.T;
        long long cap_left = capacity - R.W;
        if (slack <= 0 || cap_left <= 0) break;
        vector<pair<double, int>> cand;     // (-score, item)
        const int n = (int)R.A.size();
        for (int k = 0; k < n; ++k) {
            int u = R.A[k];
            for (int t = cityItemStart[u]; t < cityItemStart[u + 1]; ++t) {
                int j = itemsByCity[t];
                if (R.picked[j] || items[j].weight > cap_left) continue;
                double g = R.G[k] * items[j].weight;
                double sc = g <= 0 ? 1e300 : items[j].profit / g;
                cand.push_back({-sc, j});
            }
        }
        if (cand.empty()) break;
        sort(cand.begin(), cand.end());
        // batch: stale-G estimate (lower bound of dT), stop at half the slack
        vector<int> batch; double est = 0; long long wadd = 0;
        for (auto& [ns, j] : cand) {
            int u = cityIdToNodeIdx[items[j].city];
            double dt = R.G[R.pos[u]] * items[j].weight;
            if (wadd + items[j].weight > cap_left) continue;
            if (est + dt > 0.5 * slack && !batch.empty()) break;
            if (est + dt > slack) continue;
            batch.push_back(j); est += dt; wadd += items[j].weight;
        }
        if (batch.empty()) break;
        auto set_batch = [&](int cnt, bool on) {
            for (int b = 0; b < cnt; ++b) {
                int j = batch[b]; int u = cityIdToNodeIdx[items[j].city];
                R.picked[j] = on; long long s = on ? 1 : -1;
                R.wst[u] += s * items[j].weight; R.pst[u] += s * items[j].profit;
            }
        };
        set_batch((int)batch.size(), true); rebuild(R); st.rebuilds++;
        if (!feasible(R)) {
            st.rollbacks++;
            set_batch((int)batch.size(), false);
            int lo = 0, hi = (int)batch.size() - 1;     // largest prefix that is feasible
            while (lo < hi) {
                int mid = (lo + hi + 1) / 2;
                set_batch(mid, true); rebuild(R); st.rebuilds++;
                bool ok = feasible(R);
                set_batch(mid, false);
                if (ok) lo = mid; else hi = mid - 1;
            }
            set_batch(lo, true); rebuild(R); st.rebuilds++;
            st.items_added += lo;
            if (lo == 0) {
                // the best candidate alone does not fit: try singles in order with exact check
                bool any = false;
                for (size_t b = 0; b < min<size_t>(cand.size(), 2000); ++b) {
                    int j = cand[b].second; if (R.picked[j]) continue;
                    int u = cityIdToNodeIdx[items[j].city];
                    R.picked[j] = 1; R.wst[u] += items[j].weight; R.pst[u] += items[j].profit;
                    rebuild(R); st.rebuilds++;
                    if (feasible(R)) { st.items_added++; any = true; break; }
                    R.picked[j] = 0; R.wst[u] -= items[j].weight; R.pst[u] -= items[j].profit;
                }
                rebuild(R); st.rebuilds++;
                if (!any) break;
            }
        } else st.items_added += batch.size();
    }
    st.dP_items += R.P - P0;
}

// (ii) insert new cities. lambda = marginal profit per unit time of the picked items
void refill_cities(Route& R, int (*knn)[MAX_KN], int K, RefillStats& st) {
    rebuild(R); st.rebuilds++;
    const long long P0 = R.P;
    const int dest = (int)nCities - 1;
    // lambda: 5th percentile of p/(w*G) over picked items with G > 0
    vector<double> ratios;
    for (int k = 1; k < (int)R.A.size() - 1; ++k) {
        int u = R.A[k];
        for (int t = cityItemStart[u]; t < cityItemStart[u + 1]; ++t) {
            int j = itemsByCity[t];
            if (R.picked[j] && R.G[k] > 0) ratios.push_back(items[j].profit / (items[j].weight * R.G[k]));
        }
    }
    // no load-dependent time (nu = 0, e.g. the 'inf' instances with vmin = vmax) or nothing picked:
    // lambda = 0, i.e. a city qualifies on profit alone and candidates are ranked by profit / detour time
    double lambda = 0;
    if (!ratios.empty()) {
        nth_element(ratios.begin(), ratios.begin() + ratios.size() / 20, ratios.end());
        lambda = ratios[ratios.size() / 20];
    }
    int relax = 0;                       // halve lambda when slack is left but nothing qualifies

    for (int round = 0; round < 400; ++round) {
        double slack = maxTime - SAFETY - R.T;
        long long cap_left = capacity - R.W;
        if (slack <= 0 || cap_left <= 0) break;
        struct Ins { double ratio; int c, k; vector<int> its; long long w, p; };
        vector<Ins> cand;
        vector<char> seen(nCities, 0);
        for (int k = 1; k < (int)R.A.size(); ++k) {
            int u = R.A[k];
            for (int cc = 0; cc < K; ++cc) {
                int c = knn[u][cc];
                if (c == 0 || c == dest || R.pos[c] >= 0 || seen[c]) continue;
                seen[c] = 1;
                // best gap among the gaps adjacent to c's route neighbours
                double best_cost = 1e300; int best_k = -1;
                for (int c2 = 0; c2 < K; ++c2) {
                    int x = knn[c][c2]; int px = R.pos[x];
                    if (px < 0) continue;
                    for (int kk : {px, px + 1}) {          // insert before A[kk]
                        if (kk < 1 || kk >= (int)R.A.size()) continue;
                        double det = distance(R.A[kk - 1], c) + distance(c, R.A[kk]) - distance(R.A[kk - 1], R.A[kk]);
                        double cost = det / speed(R.Wb[kk]);
                        if (cost < best_cost) { best_cost = cost; best_k = kk; }
                    }
                }
                if (best_k < 0) continue;
                double g = R.G[best_k - 1];                 // weight picked at c rides the legs after it
                Ins in{0, c, best_k, {}, 0, 0};
                vector<pair<double, int>> its;
                for (int t = cityItemStart[c]; t < cityItemStart[c + 1]; ++t) {
                    int j = itemsByCity[t];
                    its.push_back({-(double)items[j].profit / items[j].weight, j});
                }
                sort(its.begin(), its.end());
                for (auto& [r, j] : its)
                    if (items[j].profit >= lambda * items[j].weight * g && in.w + items[j].weight <= cap_left) {
                        in.its.push_back(j); in.w += items[j].weight; in.p += items[j].profit;
                    }
                if (in.its.empty()) continue;
                double tcost = best_cost + in.w * g;
                if (in.p - lambda * tcost <= 0) continue;
                in.ratio = in.p / max(tcost, 1e-12);
                cand.push_back(move(in));
            }
        }
        if (cand.empty()) {
            if (slack > 1e-4 * maxTime && relax < 8) { lambda *= 0.5; relax++; continue; }
            break;
        }
        sort(cand.begin(), cand.end(), [](const Ins& a, const Ins& b) { return a.ratio > b.ratio; });
        vector<int> batch; vector<char> gapused(R.A.size() + 1, 0);
        double est = 0; long long wadd = 0;
        for (int b = 0; b < (int)cand.size(); ++b) {
            auto& in = cand[b];
            if (gapused[in.k] || wadd + in.w > cap_left) continue;
            double dt = in.p / in.ratio;
            if (est + dt > 0.5 * slack && !batch.empty()) break;
            if (est + dt > slack) continue;
            batch.push_back(b); gapused[in.k] = 1; est += dt; wadd += in.w;
        }
        if (batch.empty()) break;
        const vector<int> baseA = R.A;
        auto build = [&](int cnt) {
            // reset picks of the previous trial, then insert the first cnt batch entries
            for (int b : batch) { auto& in = cand[b]; for (int j : in.its) R.picked[j] = 0; R.wst[in.c] = 0; R.pst[in.c] = 0; R.pos[in.c] = -1; }
            vector<int> at(baseA.size() + 1, -1);
            for (int q = 0; q < cnt; ++q) at[cand[batch[q]].k] = cand[batch[q]].c;
            R.A.clear();
            for (int k = 0; k < (int)baseA.size(); ++k) { if (at[k] >= 0) R.A.push_back(at[k]); R.A.push_back(baseA[k]); }
            for (int q = 0; q < cnt; ++q) {
                auto& in = cand[batch[q]];
                for (int j : in.its) R.picked[j] = 1;
                R.wst[in.c] = in.w; R.pst[in.c] = in.p;
            }
            rebuild(R); st.rebuilds++;
        };
        build((int)batch.size());
        int kept = (int)batch.size();
        if (!feasible(R)) {
            st.rollbacks++;
            int lo = 0, hi = (int)batch.size() - 1;
            while (lo < hi) {
                int mid = (lo + hi + 1) / 2;
                build(mid);
                if (feasible(R)) lo = mid; else hi = mid - 1;
            }
            build(lo); kept = lo;
        }
        st.cities_added += kept;
        if (kept == 0) {
            if (slack > 1e-4 * maxTime && relax < 8) { lambda *= 0.5; relax++; continue; }
            break;
        }
    }
    st.lambda_relax += relax;
    st.dP_cities += R.P - P0;
}

}  // namespace sls
