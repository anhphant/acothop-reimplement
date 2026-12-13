// Station-route polish (docs/E3.md). Route A = 0, stations, destination; leg k carries W_k (weight picked
// before it): T = Σ d_k / (vmax − ν W_k). G[k] = ∂T/∂w at A[k] = ν Σ_{r>k} d_r / v_r² (a lower bound, 1/v convex).
// (A) route_ls: 2-opt / Or-opt between near stations; (B) refill_items: batches by p / (G w), binary search on
// failure; (C) refill_cities: insert near cities worth more than λ × time (λ = 5 % quantile, halved if stuck).
// The route stays feasible with margin: T <= maxTime − SAFETY, W <= capacity.
namespace sls {
const double SAFETY = 1e-3;

struct Route {
    vector<int> A, pos;                  // pos: city -> index in A, -1 if absent
    vector<char> picked;
    vector<long long> wst, pst, Wb;      // weight / profit picked per city; Wb[k] = W_k (rebuild)
    vector<double> legT, G;              // time of leg k; G[k] (rebuild)
    double T = 0; long long W = 0, P = 0;
    int m() const { return (int)A.size() - 2; }
};
struct LSStats { long long oropt = 0, twoopt = 0, evals = 0, filtered = 0; };
// S2 filter (gecco2027_plan C1.3, docs/1312report.md level 2): before the exact O(window) sweep, a lower bound on the
// new window time from Fenwick sums of leg lengths; a move is skipped only when the bound already says "not faster",
// so the accepted moves (and the route) are the same as without the filter (28/28 E3 inputs: same .sol, 2.2x faster).
inline bool ls_filter = true;
struct RefillStats { long long items_added = 0, cities_added = 0, dP_items = 0, dP_cities = 0; };
using StepHook = void (*)(const Route&);   // called after each accepted LS step (tests)

inline double speed(long long w) { return maxSpeed - nu * (double)w; }
static inline bool feasible(const Route& R) { return R.T <= maxTime - SAFETY && R.W <= capacity; }

void rebuild(Route& R) {
    const int n = (int)R.A.size();
    R.Wb.assign(n, 0); R.legT.assign(n, 0.0); R.G.assign(n, 0.0);
    long long w = R.wst[R.A[0]];
    R.T = 0;
    for (int k = 1; k < n; ++k) {
        R.Wb[k] = w;
        R.T += R.legT[k] = distance(R.A[k - 1], R.A[k]) / speed(w);
        w += R.wst[R.A[k]];
    }
    R.W = w; R.P = 0;
    double acc = 0;
    for (int k = n - 1; k >= 0; --k) {
        R.G[k] = nu * acc;
        if (k >= 1) { const double v = speed(R.Wb[k]); acc += distance(R.A[k - 1], R.A[k]) / (v * v); }
    }
    for (int k = 0; k < n; ++k) R.P += R.pst[R.A[k]], R.pos[R.A[k]] = k;
}

template <class F> static int largest_fitting_prefix(int n, F fits) {   // largest cnt in [0, n-1] with fits(cnt)
    int lo = 0, hi = n - 1;
    while (lo < hi) { const int mid = (lo + hi + 1) / 2; if (fits(mid)) lo = mid; else hi = mid - 1; }
    return lo;
}

struct RouteLS {
    Route& R;
    int (*knn)[MAX_KN];
    const int K, L, m;
    LSStats& st;
    StepHook after_step;
    vector<int> buf;
    vector<char> queued;
    deque<int> q;
    // Fenwick trees over legs 1..m+1: leg lengths (integers: exact) and leg times (doubles: rebuilt every 256 accepts,
    // the bound keeps a margin for the rounding drift).
    vector<long long> fd; vector<double> ft; long long accepts = 0;
    double margin = 0;
    void f_add(int k, long long dd, double dt) { for (int j = k; j <= m + 1; j += j & -j) fd[j] += dd, ft[j] += dt; }
    long long fd_sum(int k) const { long long r = 0; for (int j = k; j > 0; j -= j & -j) r += fd[j]; return r; }
    double ft_sum(int k) const { double r = 0; for (int j = k; j > 0; j -= j & -j) r += ft[j]; return r; }
    long long inner(int a, int b) const { return b > a ? fd_sum(b) - fd_sum(a) : 0; }   // Σ d of legs a+1..b
    void f_build() {
        fd.assign(m + 2, 0); ft.assign(m + 2, 0.0);
        for (int k = 1; k <= m + 1; ++k) f_add(k, distance(R.A[k - 1], R.A[k]), R.legT[k]);
        margin = 1e-6 + 1e-9 * R.T;
    }
    // false if the window lo..hi with new length D (first leg d1 at weight Wb[lo], last leg d2 at Wb[hi+1], legs in
    // between at least as heavy as Wb[lo]) cannot beat the current window time
    bool may_improve(int lo, int hi, long long D, long long d1, long long d2) {
        if (!ls_filter) return true;
        const double lb = (double)(D - d2) / speed(R.Wb[lo]) + (double)d2 / speed(R.Wb[hi + 1]);
        (void)d1;
        if (lb - (ft_sum(hi + 1) - ft_sum(lo - 1)) > margin) { st.filtered++; return false; }
        return true;
    }

    RouteLS(Route& R_, int (*knn_)[MAX_KN], int K_, int L_, LSStats& st_, StepHook h)
        : R(R_), knn(knn_), K(K_), L(L_), m(R_.m()), st(st_), after_step(h), buf(2 * L_ + 8), queued(nCities + 1, 0) {
        for (int k = 1; k <= m; ++k) q.push_back(R.A[k]), queued[R.A[k]] = 1;
        if (ls_filter) f_build();
    }
    void push(int k) { if (k >= 1 && k <= m && !queued[R.A[k]]) queued[R.A[k]] = 1, q.push_back(R.A[k]); }
    // positions lo..hi := buf if T drops by more than 1e-7 (only legs lo..hi+1 change)
    bool accept_if_faster(int lo, int hi, long long& counter) {
        st.evals++;
        long long w = R.Wb[lo];
        int prev = R.A[lo - 1];
        double t = 0;
        for (int q2 = 0; q2 <= hi - lo; ++q2) t += distance(prev, buf[q2]) / speed(w), w += R.wst[buf[q2]], prev = buf[q2];
        t += distance(prev, R.A[hi + 1]) / speed(w);
        const double d = t - accumulate(&R.legT[lo], &R.legT[hi + 1] + 1, 0.0);
        if (!(d < -1e-7)) return false;
        for (int q2 = 0; q2 <= hi - lo; ++q2) R.A[lo + q2] = buf[q2], R.pos[buf[q2]] = lo + q2;
        w = R.Wb[lo];
        for (int k = lo; k <= hi + 1; ++k) {
            const long long dk = distance(R.A[k - 1], R.A[k]);
            const double tk = dk / speed(w);
            if (ls_filter) f_add(k, dk - fd_sum(k) + fd_sum(k - 1), tk - R.legT[k]);
            R.Wb[k] = w, R.legT[k] = tk, w += R.wst[R.A[k]];
        }
        R.T += d; counter++;
        if (ls_filter && (++accepts & 255) == 0) f_build();
        if (after_step) after_step(R);
        push(lo - 1); push(lo); push(hi); push(hi + 1);
        return true;
    }
    bool try_two_opt(int i, int p) {   // reverse the stations between u (at i) and v (at p)
        const int lo = p > i ? i + 1 : p, hi = p > i ? p : i - 1;
        if (hi <= lo) return false;
        if (ls_filter) {
            const long long d1 = distance(R.A[lo - 1], R.A[hi]), d2 = distance(R.A[lo], R.A[hi + 1]);
            if (!may_improve(lo, hi, d1 + inner(lo, hi) + d2, d1, d2)) return false;
        }
        for (int k = 0; k <= hi - lo; ++k) buf[k] = R.A[hi - k];
        return accept_if_faster(lo, hi, st.twoopt);
    }
    bool try_or_opt(int u, int i, int p) {   // move 1-3 stations ending at u right after / before v, kept or reversed
        for (int len = 1; len <= 3; ++len)
            for (int side = 0; side < 2; ++side) {
                const int s = side == 0 ? i : i - len + 1;
                if (s < 1 || s + len - 1 > m || (p >= s && p <= s + len - 1)) continue;
                for (int j : {p, p - 1}) {
                    if (j >= s - 1 && j <= s + len - 1) continue;
                    for (int rev = 0; rev < (len == 1 ? 1 : 2); ++rev) {
                        auto seg = [&](int k) { return rev ? R.A[s + len - 1 - k] : R.A[s + k]; };
                        int n2 = 0;
                        const bool later = j >= s + len;
                        const int lo = later ? s : j + 1, hi = later ? j : s + len - 1;
                        if (hi - lo > L) continue;
                        if (ls_filter) {   // window = two runs of the old route: [s+len..j] + seg, or seg + [j+1..s-1]
                            const long long sg = inner(s, s + len - 1), a = seg(0), b = seg(len - 1);
                            long long D, d1, d2;
                            if (later) d1 = distance(R.A[s - 1], R.A[s + len]), d2 = distance(b, R.A[j + 1]),
                                       D = d1 + inner(s + len, j) + distance(R.A[j], a) + sg + d2;
                            else d1 = distance(R.A[j], a), d2 = distance(R.A[s - 1], R.A[s + len]),
                                 D = d1 + sg + distance(b, R.A[j + 1]) + inner(j + 1, s - 1) + d2;
                            if (!may_improve(lo, hi, D, d1, d2)) continue;
                        }
                        if (later) for (int k = s + len; k <= j; ++k) buf[n2++] = R.A[k];
                        for (int k = 0; k < len; ++k) buf[n2++] = seg(k);
                        if (!later) for (int k = j + 1; k <= s - 1; ++k) buf[n2++] = R.A[k];
                        if (accept_if_faster(lo, hi, st.oropt)) { push(R.pos[u] - 1); push(R.pos[u] + 1); return true; }
                    }
                }
            }
        return false;
    }
    void run(double budget_s) {
        const auto t0 = chrono::steady_clock::now();
        for (long long iter = 0; !q.empty(); ) {
            if ((++iter & 1023) == 0 && chrono::duration<double>(chrono::steady_clock::now() - t0).count() > budget_s) break;
            const int u = q.front(), i = R.pos[u];
            q.pop_front(); queued[u] = 0;
            if (i < 1 || i > m) continue;
            bool improved = false;
            for (int c = 0; c < K && !improved; ++c) {
                const int p = R.pos[knn[u][c]];
                if (p >= 1 && p <= m && p != i && abs(p - i) <= L) improved = try_two_opt(i, p) || try_or_opt(u, i, p);
            }
            if (improved) push(R.pos[u]);
        }
    }
};

void route_ls(Route& R, int (*knn)[MAX_KN], int K, int L, LSStats& st, double budget_s, StepHook after_step = nullptr) {
    rebuild(R);
    RouteLS(R, knn, K, L, st, after_step).run(budget_s);
    rebuild(R);
}

static void set_picked(Route& R, const vector<int>& js, int cnt, bool on) {
    for (int b = 0; b < cnt; ++b) {
        const int j = js[b], u = cityIdToNodeIdx[items[j].city];
        const long long s = on ? 1 : -1;
        R.picked[j] = on; R.wst[u] += s * items[j].weight; R.pst[u] += s * items[j].profit;
    }
}
static bool feasible_with(Route& R, const vector<int>& js, int cnt) {   // picks js[0..cnt), rebuilds, tests, undoes
    set_picked(R, js, cnt, true); rebuild(R);
    const bool ok = feasible(R);
    set_picked(R, js, cnt, false);
    return ok;
}

void refill_items(Route& R, RefillStats& st) {
    rebuild(R);
    const long long P0 = R.P;
    for (int round = 0; round < 200; ++round) {
        const double slack = maxTime - SAFETY - R.T;
        const long long cap_left = capacity - R.W;
        if (slack <= 0 || cap_left <= 0) break;
        vector<pair<double, int>> cand;   // (−p / (G w), item), unpicked items at route cities, best first
        for (int k = 0; k < (int)R.A.size(); ++k)
            for (int t = cityItemStart[R.A[k]]; t < cityItemStart[R.A[k] + 1]; ++t) {
                const int j = itemsByCity[t];
                if (R.picked[j] || items[j].weight > cap_left) continue;
                const double g = R.G[k] * items[j].weight;
                cand.push_back({-(g <= 0 ? 1e300 : items[j].profit / g), j});
            }
        if (cand.empty()) break;
        sort(cand.begin(), cand.end());
        vector<int> batch;   // estimated extra time up to half the slack
        double est = 0;
        long long wadd = 0;
        for (auto& [ns, j] : cand) {
            const double dt = R.G[R.pos[cityIdToNodeIdx[items[j].city]]] * items[j].weight;
            if (wadd + items[j].weight > cap_left) continue;
            if (est + dt > 0.5 * slack && !batch.empty()) break;
            if (est + dt > slack) continue;
            batch.push_back(j); est += dt; wadd += items[j].weight;
        }
        if (batch.empty()) break;
        const int nb = (int)batch.size();
        int keep = feasible_with(R, batch, nb) ? nb : largest_fitting_prefix(nb, [&](int c) { return feasible_with(R, batch, c); });
        set_picked(R, batch, keep, true); rebuild(R);
        st.items_added += keep;
        if (keep == 0) {   // one by one, first 2000 candidates
            bool any = false;
            for (size_t b = 0; b < min<size_t>(cand.size(), 2000) && !any; ++b) {
                const vector<int> one{cand[b].second};
                if (!R.picked[one[0]] && feasible_with(R, one, 1)) set_picked(R, one, 1, true), any = true, st.items_added++;
            }
            rebuild(R);
            if (!any) break;
        }
    }
    st.dP_items += R.P - P0;
}

struct CityInsert { double ratio; int c, k; vector<int> its; long long w, p; };   // city c before A[k], items its

static vector<CityInsert> city_candidates(const Route& R, int (*knn)[MAX_KN], int K, double lambda, long long cap_left) {
    vector<CityInsert> cand;
    vector<char> seen(nCities, 0);
    for (int k = 1; k < (int)R.A.size(); ++k)
        for (int cc = 0; cc < K; ++cc) {
            const int c = knn[R.A[k]][cc];
            if (c == 0 || c == nCities - 1 || R.pos[c] >= 0 || seen[c]) continue;
            seen[c] = 1;
            double best_cost = 1e300;
            int best_k = -1;
            for (int c2 = 0; c2 < K; ++c2) {   // cheapest slot next to a neighbour of c on the route
                const int px = R.pos[knn[c][c2]];
                if (px < 0) continue;
                for (int kk : {px, px + 1}) {
                    if (kk < 1 || kk >= (int)R.A.size()) continue;
                    const double cost = (distance(R.A[kk - 1], c) + distance(c, R.A[kk]) - distance(R.A[kk - 1], R.A[kk])) / speed(R.Wb[kk]);
                    if (cost < best_cost) best_cost = cost, best_k = kk;
                }
            }
            if (best_k < 0) continue;
            const double g = R.G[best_k - 1];
            CityInsert in{0, c, best_k, {}, 0, 0};
            vector<pair<double, int>> its;
            for (int t = cityItemStart[c]; t < cityItemStart[c + 1]; ++t) its.push_back({-(double)items[itemsByCity[t]].profit / items[itemsByCity[t]].weight, itemsByCity[t]});
            sort(its.begin(), its.end());
            for (auto& [r, j] : its)
                if (items[j].profit >= lambda * items[j].weight * g && in.w + items[j].weight <= cap_left)
                    in.its.push_back(j), in.w += items[j].weight, in.p += items[j].profit;
            const double tcost = best_cost + in.w * g;
            if (in.its.empty() || in.p - lambda * tcost <= 0) continue;
            in.ratio = in.p / max(tcost, 1e-12);
            cand.push_back(move(in));
        }
    sort(cand.begin(), cand.end(), [](const CityInsert& a, const CityInsert& b) { return a.ratio > b.ratio; });
    return cand;
}

// route = baseA with the first cnt candidates of the batch inserted (undoing any previous trial)
static void insert_cities(Route& R, const vector<int>& baseA, const vector<CityInsert>& cand, const vector<int>& batch, int cnt) {
    for (int b : batch) { for (int j : cand[b].its) R.picked[j] = 0; R.wst[cand[b].c] = R.pst[cand[b].c] = 0; R.pos[cand[b].c] = -1; }
    vector<int> at(baseA.size() + 1, -1);
    for (int q = 0; q < cnt; ++q) at[cand[batch[q]].k] = cand[batch[q]].c;
    R.A.clear();
    for (int k = 0; k < (int)baseA.size(); ++k) { if (at[k] >= 0) R.A.push_back(at[k]); R.A.push_back(baseA[k]); }
    for (int q = 0; q < cnt; ++q) {
        const CityInsert& in = cand[batch[q]];
        for (int j : in.its) R.picked[j] = 1;
        R.wst[in.c] = in.w; R.pst[in.c] = in.p;
    }
    rebuild(R);
}

void refill_cities(Route& R, int (*knn)[MAX_KN], int K, RefillStats& st) {
    rebuild(R);
    const long long P0 = R.P;
    double lambda = 0;   // 5 % quantile of p / (G w) over picked items (0 if no G > 0)
    vector<double> ratios;
    for (int k = 1; k < (int)R.A.size() - 1; ++k)
        for (int t = cityItemStart[R.A[k]]; t < cityItemStart[R.A[k] + 1]; ++t) {
            const int j = itemsByCity[t];
            if (R.picked[j] && R.G[k] > 0) ratios.push_back(items[j].profit / (items[j].weight * R.G[k]));
        }
    if (!ratios.empty()) nth_element(ratios.begin(), ratios.begin() + ratios.size() / 20, ratios.end()), lambda = ratios[ratios.size() / 20];
    for (int round = 0, relax = 0; round < 400; ++round) {
        const double slack = maxTime - SAFETY - R.T;
        const long long cap_left = capacity - R.W;
        if (slack <= 0 || cap_left <= 0) break;
        auto relax_lambda = [&] { return slack > 1e-4 * maxTime && relax < 8 ? (lambda *= 0.5, ++relax, true) : false; };
        const vector<CityInsert> cand = city_candidates(R, knn, K, lambda, cap_left);
        if (cand.empty()) { if (relax_lambda()) continue; break; }
        vector<int> batch;   // one city per slot, estimated time up to half the slack
        vector<char> gapused(R.A.size() + 1, 0);
        double est = 0;
        long long wadd = 0;
        for (int b = 0; b < (int)cand.size(); ++b) {
            const CityInsert& in = cand[b];
            if (gapused[in.k] || wadd + in.w > cap_left) continue;
            const double dt = in.p / in.ratio;
            if (est + dt > 0.5 * slack && !batch.empty()) break;
            if (est + dt > slack) continue;
            batch.push_back(b); gapused[in.k] = 1; est += dt; wadd += in.w;
        }
        if (batch.empty()) break;
        const vector<int> baseA = R.A;
        const int nb = (int)batch.size();
        insert_cities(R, baseA, cand, batch, nb);
        int kept = nb;
        if (!feasible(R)) {
            kept = largest_fitting_prefix(nb, [&](int cnt) { insert_cities(R, baseA, cand, batch, cnt); return feasible(R); });
            insert_cities(R, baseA, cand, batch, kept);
        }
        st.cities_added += kept;
        if (kept == 0) { if (relax_lambda()) continue; break; }
    }
    st.dP_cities += R.P - P0;
}

// ---- refill (iii): exchanges that keep the route full (docs/1312report.md, level 2) ----
struct SwapStats { long long swaps = 0, swap_checks = 0, drops = 0, drop_trials = 0, dP_swap = 0, dP_drop = 0; };

// (iii-a) 1-1 item swap at route cities: drop picked j_out, take unpicked j_in with p_in > p_out. Value of an item
// = p / (w·G/slack_frac + w/cap_frac) (resources weighted by how scarce they are); in-items best value first, for
// each the out-item of least profit whose estimated release (w, G·w) covers the need; exact check by rebuild.
void swap_items(Route& R, SwapStats& st, int max_checks = 4000, double budget_s = 1e30) {
    const auto t0 = chrono::steady_clock::now();
    auto over = [&] { return chrono::duration<double>(chrono::steady_clock::now() - t0).count() > budget_s; };
    rebuild(R);
    const long long P0 = R.P;
    for (int round = 0; round < 1000 && st.swap_checks < max_checks && !over(); ++round) {
        const double slack = max(0.0, maxTime - SAFETY - R.T);
        const long long cap_left = capacity - R.W;
        const double a = 1.0 / (slack / maxTime + 1e-6), b = 1.0 / ((double)cap_left / capacity + 1e-6);
        auto value = [&](int j, int k) { return items[j].profit / (a * items[j].weight * R.G[k] / maxTime + b * (double)items[j].weight / capacity + 1e-300); };
        vector<pair<double, int>> ins;            // (−value, item)
        vector<pair<long long, int>> outs;        // (profit, item), cheapest first
        for (int k = 0; k < (int)R.A.size(); ++k)
            for (int t = cityItemStart[R.A[k]]; t < cityItemStart[R.A[k] + 1]; ++t) {
                const int j = itemsByCity[t];
                if (R.picked[j]) outs.push_back({items[j].profit, j});
                else if (items[j].weight <= capacity) ins.push_back({-value(j, k), j});
            }
        if (ins.empty() || outs.empty()) break;
        sort(outs.begin(), outs.end());
        const size_t n_in = min<size_t>(ins.size(), 3000);
        partial_sort(ins.begin(), ins.begin() + n_in, ins.end());
        bool done = false;
        for (size_t x = 0; x < n_in && !done && st.swap_checks < max_checks && !((x & 63) == 63 && over()); ++x) {
            const int ji = ins[x].second;
            const double gi = R.G[R.pos[cityIdToNodeIdx[items[ji].city]]] * items[ji].weight;
            const long long w_need = items[ji].weight - cap_left;
            int tried = 0;
            for (auto& [po, jo] : outs) {
                if (po >= items[ji].profit) break;
                if (items[jo].weight < w_need) continue;
                if (gi - R.G[R.pos[cityIdToNodeIdx[items[jo].city]]] * items[jo].weight > slack) continue;
                ++st.swap_checks;
                const vector<int> one_out{jo}, one_in{ji};
                set_picked(R, one_out, 1, false); set_picked(R, one_in, 1, true); rebuild(R);
                if (feasible(R)) { st.swaps++; st.dP_swap += items[ji].profit - po; done = true; break; }
                set_picked(R, one_in, 1, false); set_picked(R, one_out, 1, true); rebuild(R);
                if (++tried >= 3 || st.swap_checks >= max_checks) break;
            }
        }
        if (!done) break;
    }
    rebuild(R);
    (void)P0;
}

// (iii-b) drop a weak station (least profit per time saved), refill the slack with refill_items/refill_cities;
// kept only if the profit rises. trials = stations tried in total.
void drop_stations(Route& R, int (*knn)[MAX_KN], int K, SwapStats& st, int trials = 20, double budget_s = 1e30) {
    const auto t0 = chrono::steady_clock::now();
    rebuild(R);
    vector<int> tried_city(nCities + 1, 0);
    for (int t = 0; t < trials && chrono::duration<double>(chrono::steady_clock::now() - t0).count() <= budget_s; ++t) {
        const int n = (int)R.A.size();
        if (n <= 3) break;
        int best_k = -1;
        double best_r = 1e300;
        for (int k = 1; k < n - 1; ++k) {
            if (tried_city[R.A[k]]) continue;
            const double saved = R.legT[k] + R.legT[k + 1] - distance(R.A[k - 1], R.A[k + 1]) / speed(R.Wb[k]) + R.G[k] * R.wst[R.A[k]];
            const double r = R.pst[R.A[k]] / max(saved, 1e-12);
            if (r < best_r) best_r = r, best_k = k;
        }
        if (best_k < 0) break;
        const int u = R.A[best_k];
        tried_city[u] = 1;
        ++st.drop_trials;
        Route C = R;
        for (int q = cityItemStart[u]; q < cityItemStart[u + 1]; ++q) C.picked[itemsByCity[q]] = 0;
        C.wst[u] = C.pst[u] = 0; C.pos[u] = -1;
        C.A.erase(C.A.begin() + best_k);
        rebuild(C);
        RefillStats rf;
        refill_items(C, rf); refill_cities(C, knn, K, rf); refill_items(C, rf);
        if (C.P > R.P && feasible(C)) { st.drops++; st.dP_drop += C.P - R.P; R = move(C); }
    }
    rebuild(R);
}
}  // namespace sls
