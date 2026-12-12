// LÀM GÌ:   "polish" một lời giải theo trạm (trạm = thành phố có nhặt đồ). Ba bước:
//             (A) route_ls():      giữ nguyên tập trạm, sắp lại thứ tự cho thời gian đi ngắn hơn;
//             (B) refill_items():  dùng thời gian dư để nhặt thêm đồ ở các thành phố đang ghé;
//             (C) refill_cities(): ghé thêm thành phố mới (cùng các món đáng nhặt ở đó).
// ĐẦU VÀO:  Route (lộ trình theo trạm + kế hoạch nhặt đồ), kNN theo thành phố.
// ĐẦU RA:   Route sửa tại chỗ, luôn khả thi với biên an toàn: T ≤ maxTime − SAFETY và W ≤ capacity.
// GỌI TỪ:   extensions/polish/polish_aco.cpp (--polish, mặc định), tools/polish_main.cpp, tools/gapcert_main.cpp.
// TÀI LIỆU: docs/E3.md (thiết kế), docs/experiment_plan.md E8, E10 (kết quả).
//
// Mô hình (giống pack_items() và thop_check.py). A[0] = 0 (xuất phát), A[1..m] = các trạm, A[m+1] = đích.
// Chặng k đi từ A[k−1] tới A[k] và chở tải W_k = tổng cân nặng đã nhặt ở A[0..k−1]:
//     T = Σ_k d(A[k−1], A[k]) / v(W_k),      v(w) = vmax − ν·w.
// Nhặt thêm cân nặng ở A[k] làm mọi chặng sau k chậm đi. Đạo hàm
//     G[k] = ∂T/∂w tại A[k] = ν · Σ_{r>k} d_r / v(W_r)²,
// nên G[k]·w là ước lượng thời gian tăng khi nhặt món nặng w ở A[k]. Vì 1/v(w) lồi theo w, đây là cận dưới.
#include <bits/stdc++.h>
using namespace std;

namespace sls {

const double SAFETY = 1e-3;   // biên làm tròn so với checker Python

struct Route {
    vector<int> A;            // A[0] = 0, A[1..m] = trạm, A[m+1] = đích
    vector<int> pos;          // thành phố → vị trí trong A, −1 nếu không có
    vector<char> picked;      // món → có nhặt không
    vector<long long> wst;    // thành phố → tổng cân nặng nhặt ở đó
    vector<long long> pst;    // thành phố → tổng giá trị nhặt ở đó
    // tính lại bằng rebuild()
    vector<long long> Wb;     // Wb[k] = W_k, tải trên chặng k
    vector<double> legT;      // legT[k] = thời gian chặng k
    vector<double> G;         // G[k] = ∂T/∂w tại A[k]
    double T = 0; long long W = 0, P = 0;
    int m() const { return (int)A.size() - 2; }
};

inline double speed(long long w) { return maxSpeed - nu * (double)w; }

static inline bool feasible(const Route& R) { return R.T <= maxTime - SAFETY && R.W <= capacity; }

// Tính lại mọi đại lượng dẫn xuất (Wb, legT, G, T, W, P, pos) từ A, wst, pst.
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
    double acc = 0;                              // ν · Σ d_r / v_r² trên các chặng sau k
    for (int k = n - 1; k >= 0; --k) {
        R.G[k] = nu * acc;
        if (k >= 1) { double v = speed(R.Wb[k]); acc += distance(R.A[k - 1], R.A[k]) / (v * v); }
    }
    long long P = 0;
    for (int k = 0; k < n; ++k) P += R.pst[R.A[k]];
    R.P = P;
    for (int k = 0; k < n; ++k) R.pos[R.A[k]] = k;
}

// -DSLS_VERIFY: sau mỗi bước được nhận, tính lại T, tải và vị trí từ đầu rồi so với giá trị cập nhật dần.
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

// Lớn nhất cnt trong [0, n − 1] mà fits(cnt) đúng (tìm nhị phân; fits(0) coi như đúng, cnt = n đã hỏng).
template <class F> static int largest_fitting_prefix(int n, F fits) {
    int lo = 0, hi = n - 1;
    while (lo < hi) {
        const int mid = (lo + hi + 1) / 2;
        if (fits(mid)) lo = mid; else hi = mid - 1;
    }
    return lo;
}

/* ==== (A) Sắp lại thứ tự trạm ================================================================
 * Hai loại bước, chỉ giữa trạm u và một láng giềng gần v của nó (cũng là trạm), |vị trí u − vị trí v| ≤ L:
 *   - 2-opt:  đảo đoạn giữa u và v để u, v đứng cạnh nhau;
 *   - Or-opt: chuyển đoạn 1–3 trạm có u ở một đầu tới ngay trước hoặc ngay sau v, giữ hoặc đảo chiều.
 * Mỗi bước chỉ đổi một cửa sổ vị trí lo..hi, nên chỉ cần tính lại thời gian các chặng lo..hi+1 (O(cửa sổ)).
 * Nhận bước đầu tiên làm T giảm hơn 1e-7. Các trạm quanh chỗ vừa đổi được đưa lại vào hàng đợi. */
struct LSStats { long long oropt = 0, twoopt = 0, evals = 0; double gain_T = 0; };

// Thời gian các chặng lo..hi+1 nếu vị trí lo..hi chứa seq[0..hi−lo] (A[lo−1] và A[hi+1] giữ nguyên).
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
static double current_window_time(const Route& R, int lo, int hi) {
    double t = 0;
    for (int k = lo; k <= hi + 1; ++k) t += R.legT[k];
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

struct RouteLS {
    Route& R;
    int (*knn)[MAX_KN];
    const int K, L, m;
    LSStats& st;
    vector<int> buf;              // cửa sổ mới đang thử
    vector<char> queued;          // thành phố → đang trong hàng đợi
    deque<int> q;

    RouteLS(Route& R_, int (*knn_)[MAX_KN], int K_, int L_, LSStats& st_)
        : R(R_), knn(knn_), K(K_), L(L_), m(R_.m()), st(st_), buf(2 * L_ + 8), queued(nCities + 1, 0) {
        for (int k = 1; k <= m; ++k) { q.push_back(R.A[k]); queued[R.A[k]] = 1; }
    }

    void push(int k) {
        if (k >= 1 && k <= m && !queued[R.A[k]]) { queued[R.A[k]] = 1; q.push_back(R.A[k]); }
    }

    // Thay vị trí lo..hi bằng buf nếu T giảm hơn 1e-7.
    bool accept_if_faster(int lo, int hi, long long& counter) {
        st.evals++;
        const double d = window_time(R, lo, hi, buf.data()) - current_window_time(R, lo, hi);
        if (!(d < -1e-7)) return false;
        apply_window(R, lo, hi, buf.data()); R.T += d; st.gain_T -= d; counter++; verify_route(R);
        push(lo - 1); push(lo); push(hi); push(hi + 1);
        return true;
    }

    // u ở vị trí i, v ở vị trí p. Đảo đoạn giữa hai trạm: ... u | A[i+1] .. v | ...  →  ... u v .. A[i+1] ...
    // (hoặc đối xứng khi v đứng trước u).
    bool try_two_opt(int i, int p) {
        int lo, hi;
        if (p > i) { lo = i + 1; hi = p; }
        else       { lo = p; hi = i - 1; }
        if (hi <= lo) return false;
        for (int k = 0; k <= hi - lo; ++k) buf[k] = R.A[hi - k];
        return accept_if_faster(lo, hi, st.twoopt);
    }

    // Đoạn [s, s+len−1] có u ở một đầu, chèn vào giữa A[j] và A[j+1] với j = p hoặc p − 1 (sau / trước v).
    bool try_or_opt(int u, int i, int p) {
        for (int len = 1; len <= 3; ++len)
            for (int side = 0; side < 2; ++side) {
                const int s = side == 0 ? i : i - len + 1;
                if (s < 1 || s + len - 1 > m) continue;
                if (p >= s && p <= s + len - 1) continue;
                for (int where = 0; where < 2; ++where) {
                    const int j = where == 0 ? p : p - 1;
                    if (j >= s - 1 && j <= s + len - 1) continue;
                    for (int rev = 0; rev < 2; ++rev) {
                        if (len == 1 && rev) continue;
                        auto seg = [&](int k) { return rev ? R.A[s + len - 1 - k] : R.A[s + k]; };
                        int lo, hi, n2 = 0;
                        if (j >= s + len) {                  // chuyển đoạn về sau
                            lo = s; hi = j;
                            for (int k = s + len; k <= j; ++k) buf[n2++] = R.A[k];
                            for (int k = 0; k < len; ++k) buf[n2++] = seg(k);
                        } else {                             // chuyển đoạn về trước (j < s − 1)
                            lo = j + 1; hi = s + len - 1;
                            for (int k = 0; k < len; ++k) buf[n2++] = seg(k);
                            for (int k = j + 1; k <= s - 1; ++k) buf[n2++] = R.A[k];
                        }
                        if (hi - lo > L) continue;
                        if (accept_if_faster(lo, hi, st.oropt)) {
                            push(R.pos[u] - 1); push(R.pos[u] + 1);
                            return true;
                        }
                    }
                }
            }
        return false;
    }

    void run(double time_budget_s) {
        const auto t_start = chrono::steady_clock::now();
        long long iter = 0;
        while (!q.empty()) {
            if ((++iter & 1023) == 0 &&
                chrono::duration<double>(chrono::steady_clock::now() - t_start).count() > time_budget_s) break;
            const int u = q.front(); q.pop_front(); queued[u] = 0;
            const int i = R.pos[u];
            if (i < 1 || i > m) continue;
            bool improved = false;
            for (int c = 0; c < K && !improved; ++c) {
                const int p = R.pos[knn[u][c]];
                if (p < 1 || p > m || p == i || abs(p - i) > L) continue;
                improved = try_two_opt(i, p) || try_or_opt(u, i, p);
            }
            if (improved) push(R.pos[u]);
        }
    }
};

void route_ls(Route& R, int (*knn)[MAX_KN], int K, int L, LSStats& st, double time_budget_s) {
    rebuild(R);
#ifdef SLS_VERIFY
    vector<int> perm0(R.A.begin(), R.A.end()); sort(perm0.begin(), perm0.end());
#endif
    RouteLS(R, knn, K, L, st).run(time_budget_s);
#ifdef SLS_VERIFY
    // LS không được thêm hay bớt trạm nào
    { vector<int> perm1(R.A.begin(), R.A.end()); sort(perm1.begin(), perm1.end()); if (perm1 != perm0) g_verify.bad_perm++; }
#endif
    rebuild(R);
}

/* ==== (B) Nhặt thêm đồ ở các thành phố đang ghé ================================================
 * Mỗi vòng: xếp các món chưa nhặt theo p / (G[k]·w) (giá trị trên thời gian tăng ước lượng), lấy một lô
 * theo thứ tự đó cho đến khi thời gian tăng ước lượng chạm nửa thời gian dư, nhặt cả lô rồi tính lại chính
 * xác. Nếu hỏng: tìm nhị phân tiền tố dài nhất của lô vẫn khả thi; nếu cả món đầu cũng hỏng thì thử từng món
 * một theo thứ tự (tối đa 2000 món). Dừng khi hết thời gian dư, hết sức chứa hoặc không nhặt được gì. */
struct RefillStats { long long items_added = 0, cities_added = 0, rollbacks = 0, rebuilds = 0, lambda_relax = 0; long long dP_items = 0, dP_cities = 0; };

static void set_picked(Route& R, int j, bool on) {
    const int u = cityIdToNodeIdx[items[j].city];
    R.picked[j] = on; const long long s = on ? 1 : -1;
    R.wst[u] += s * items[j].weight; R.pst[u] += s * items[j].profit;
}
static void set_picked(Route& R, const vector<int>& js, int cnt, bool on) {
    for (int b = 0; b < cnt; ++b) set_picked(R, js[b], on);
}

// (−điểm, món) của mọi món chưa nhặt ở thành phố trên lộ trình, còn vừa sức chứa; tốt nhất trước.
static vector<pair<double, int>> item_candidates(const Route& R, long long cap_left) {
    vector<pair<double, int>> cand;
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
    sort(cand.begin(), cand.end());
    return cand;
}

// Lô món: thời gian tăng ước lượng (G cũ, cận dưới) dừng ở nửa thời gian dư, luôn lấy ít nhất một món nếu được.
static vector<int> item_batch(const Route& R, const vector<pair<double, int>>& cand, double slack, long long cap_left) {
    vector<int> batch; double est = 0; long long wadd = 0;
    for (auto& [ns, j] : cand) {
        int u = cityIdToNodeIdx[items[j].city];
        double dt = R.G[R.pos[u]] * items[j].weight;
        if (wadd + items[j].weight > cap_left) continue;
        if (est + dt > 0.5 * slack && !batch.empty()) break;
        if (est + dt > slack) continue;
        batch.push_back(j); est += dt; wadd += items[j].weight;
    }
    return batch;
}

// Thử từng món theo thứ tự, nhận món đầu tiên còn khả thi.
static bool add_first_item_that_fits(Route& R, const vector<pair<double, int>>& cand, RefillStats& st) {
    for (size_t b = 0; b < min<size_t>(cand.size(), 2000); ++b) {
        const int j = cand[b].second;
        if (R.picked[j]) continue;
        set_picked(R, j, true); rebuild(R); st.rebuilds++;
        if (feasible(R)) { st.items_added++; return true; }
        set_picked(R, j, false);
    }
    return false;
}

void refill_items(Route& R, RefillStats& st) {
    rebuild(R); st.rebuilds++;
    const long long P0 = R.P;
    for (int round = 0; round < 200; ++round) {
        const double slack = maxTime - SAFETY - R.T;
        const long long cap_left = capacity - R.W;
        if (slack <= 0 || cap_left <= 0) break;
        const vector<pair<double, int>> cand = item_candidates(R, cap_left);
        if (cand.empty()) break;
        const vector<int> batch = item_batch(R, cand, slack, cap_left);
        if (batch.empty()) break;
        const int nb = (int)batch.size();
        set_picked(R, batch, nb, true); rebuild(R); st.rebuilds++;
        if (feasible(R)) { st.items_added += nb; continue; }

        st.rollbacks++;
        set_picked(R, batch, nb, false);
        const int keep = largest_fitting_prefix(nb, [&](int cnt) {
            set_picked(R, batch, cnt, true); rebuild(R); st.rebuilds++;
            const bool ok = feasible(R);
            set_picked(R, batch, cnt, false);
            return ok;
        });
        set_picked(R, batch, keep, true); rebuild(R); st.rebuilds++;
        st.items_added += keep;
        if (keep == 0) {
            const bool any = add_first_item_that_fits(R, cand, st);
            rebuild(R); st.rebuilds++;
            if (!any) break;
        }
    }
    st.dP_items += R.P - P0;
}

/* ==== (C) Ghé thêm thành phố mới ===============================================================
 * λ = "giá" của một đơn vị thời gian = phân vị 5 % của p / (G·w) trên các món đang nhặt.
 * Ứng viên: thành phố c chưa ghé, là láng giềng gần của một thành phố trên lộ trình. Chèn c vào khe rẻ nhất
 * cạnh các láng giềng của nó (thời gian đi vòng det / v), nhặt các món ở c có p ≥ λ·G·w, và giữ c nếu
 * giá trị lớn hơn λ × thời gian tăng ước lượng. Xếp theo giá trị / thời gian, chọn một lô (mỗi khe một
 * thành phố) đến nửa thời gian dư, chèn cả lô rồi tìm nhị phân tiền tố khả thi như (B).
 * Không ứng viên nào hoặc không giữ được gì mà thời gian dư còn > 1e-4·maxTime: giảm λ một nửa (tối đa 8 lần). */
struct CityInsert {
    double ratio;             // giá trị / thời gian tăng ước lượng
    int c, k;                 // thành phố, chèn ngay trước A[k]
    vector<int> its;          // các món nhặt ở c
    long long w, p;           // tổng cân nặng, tổng giá trị của its
};

// λ ban đầu. Không có món nào với G > 0 (ví dụ ν = 0, vmin = vmax) thì λ = 0: chỉ xét giá trị / thời gian đi vòng.
static double initial_lambda(const Route& R) {
    vector<double> ratios;
    for (int k = 1; k < (int)R.A.size() - 1; ++k) {
        int u = R.A[k];
        for (int t = cityItemStart[u]; t < cityItemStart[u + 1]; ++t) {
            int j = itemsByCity[t];
            if (R.picked[j] && R.G[k] > 0) ratios.push_back(items[j].profit / (items[j].weight * R.G[k]));
        }
    }
    if (ratios.empty()) return 0;
    nth_element(ratios.begin(), ratios.begin() + ratios.size() / 20, ratios.end());
    return ratios[ratios.size() / 20];
}

// Ứng viên chèn thành phố, tốt nhất trước.
static vector<CityInsert> city_candidates(const Route& R, int (*knn)[MAX_KN], int K, double lambda, long long cap_left) {
    const int dest = (int)nCities - 1;
    vector<CityInsert> cand;
    vector<char> seen(nCities, 0);
    for (int k = 1; k < (int)R.A.size(); ++k) {
        int u = R.A[k];
        for (int cc = 0; cc < K; ++cc) {
            int c = knn[u][cc];
            if (c == 0 || c == dest || R.pos[c] >= 0 || seen[c]) continue;
            seen[c] = 1;
            // khe rẻ nhất trong các khe kề láng giềng của c đang có trên lộ trình
            double best_cost = 1e300; int best_k = -1;
            for (int c2 = 0; c2 < K; ++c2) {
                int x = knn[c][c2]; int px = R.pos[x];
                if (px < 0) continue;
                for (int kk : {px, px + 1}) {          // chèn ngay trước A[kk]
                    if (kk < 1 || kk >= (int)R.A.size()) continue;
                    double det = distance(R.A[kk - 1], c) + distance(c, R.A[kk]) - distance(R.A[kk - 1], R.A[kk]);
                    double cost = det / speed(R.Wb[kk]);
                    if (cost < best_cost) { best_cost = cost; best_k = kk; }
                }
            }
            if (best_k < 0) continue;
            double g = R.G[best_k - 1];                 // cân nặng nhặt ở c đi trên các chặng sau nó
            CityInsert in{0, c, best_k, {}, 0, 0};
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
    sort(cand.begin(), cand.end(), [](const CityInsert& a, const CityInsert& b) { return a.ratio > b.ratio; });
    return cand;
}

// Lô ứng viên (chỉ số trong cand): mỗi khe nhiều nhất một thành phố, dừng ở nửa thời gian dư.
static vector<int> city_batch(const Route& R, const vector<CityInsert>& cand, double slack, long long cap_left) {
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
    return batch;
}

// Lộ trình = baseA với cnt ứng viên đầu của lô đã chèn (bỏ mọi ứng viên của lần thử trước).
static void insert_cities(Route& R, const vector<int>& baseA, const vector<CityInsert>& cand,
                          const vector<int>& batch, int cnt, RefillStats& st) {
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
}

void refill_cities(Route& R, int (*knn)[MAX_KN], int K, RefillStats& st) {
    rebuild(R); st.rebuilds++;
    const long long P0 = R.P;
    double lambda = initial_lambda(R);
    int relax = 0;
    for (int round = 0; round < 400; ++round) {
        const double slack = maxTime - SAFETY - R.T;
        const long long cap_left = capacity - R.W;
        if (slack <= 0 || cap_left <= 0) break;
        // còn thời gian dư mà không thêm được gì: hạ λ rồi thử lại
        auto relax_lambda = [&]() {
            if (slack > 1e-4 * maxTime && relax < 8) { lambda *= 0.5; relax++; return true; }
            return false;
        };
        const vector<CityInsert> cand = city_candidates(R, knn, K, lambda, cap_left);
        if (cand.empty()) { if (relax_lambda()) continue; break; }
        const vector<int> batch = city_batch(R, cand, slack, cap_left);
        if (batch.empty()) break;
        const vector<int> baseA = R.A;
        const int nb = (int)batch.size();
        insert_cities(R, baseA, cand, batch, nb, st);
        int kept = nb;
        if (!feasible(R)) {
            st.rollbacks++;
            kept = largest_fitting_prefix(nb, [&](int cnt) { insert_cities(R, baseA, cand, batch, cnt, st); return feasible(R); });
            insert_cities(R, baseA, cand, batch, kept, st);
        }
        st.cities_added += kept;
        if (kept == 0) { if (relax_lambda()) continue; break; }
    }
    st.lambda_relax += relax;
    st.dP_cities += R.P - P0;
}

}  // namespace sls
