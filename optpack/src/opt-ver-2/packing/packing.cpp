/*
 * File goc: experiments-esaco-opt/src/esaco/packing/packing.cpp
 * Thay doi (large-scale speedup):
 *   - seg_d[]: cache khoang cach giua cac tram lien tiep (khong goi distance() trong suffix sweep)
 *   - fen[] / fwt[]: 2 Fenwick tree theo vi tri tour -> D_after va W_truoc_p trong O(log L)
 *   - Cap can UB/LB cho Delta t: nhan nhanh / loai nhanh, chi quet chinh xac khi roi vao vung giua
 *   - Quyet dinh chon item giong het ban goc (da kiem tra quy dao tren pla7397)
 * Ghep tu baseline esaco-opt (2026-11-27):
 *   - score log-space (--logscore 1, mac dinh): bo 3 pow / item / attempt
 *   - luu best dang sparse (chi so item da nhat) thay vi memcpy nItems
 */
#include <bits/stdc++.h>
using namespace std;

// reference to https://cs.adelaide.edu.au/~optlog/research/ttp/2015gecco-ttp.pdf

struct Packing {
    bool picked[MAX_ITEMS];
    long totalWeight = 0, totalProfit = 0;
};

struct PackParameter {
    int ptries = 20;
    int logscore = 1;  // 0 = pow score, 1 = log-space score (same order, no pow per item)
} packParams;

static bool useLogScore = false;
static double logProfit[MAX_ITEMS], logWeight[MAX_ITEMS];
static double log_d_end[MAX_CITIES];
static int best_picked_idx[MAX_ITEMS];

// itemsAtCity via CSR (sorted-by-city flat layout)
int itemsByCity[MAX_ITEMS];          // item indices, grouped by city
int cityItemStart[MAX_CITIES + 1];   // start offset per city (exclusive end at +1)
int cityIdToNodeIdx[MAX_CITIES];     // 1-based city ID -> 0-based node index

double nu;

// All-items fast path (branch optv2-allitems-fastpath): per-city item totals.
long long cityW[MAX_CITIES], cityP[MAX_CITIES];
// Shadow per-city totals used by Ant's RWT shadow state. == cityW/cityP unless --rwt-theta
// filters them to the items with p/w >= g_rwt_theta (rwt_update_from_best in optional.cpp).
long long shW[MAX_CITIES], shP[MAX_CITIES];
double g_rwt_theta = -1.0;     // current ratio threshold (A), -1 = all items
double g_rwt_b_eff = 0.0;      // effective upper bound on r (0 = off); fixed --rwt-b or adaptive (B)
long long g_rwt_updates = 0;   // number of incumbent recalibrations
bool g_rwt_capped = false;     // A/B: past capacity, keep timing with the load capped at capacity (vmin)

void packInit() {
    log_debug("packing: initializing packing structures");
    log_debug("packing: nCities=", nCities, ", nItems=", nItems,
         ", capacity=", capacity, ", minSpeed=", minSpeed,
         ", maxSpeed=", maxSpeed);

    // build city-ID map
    for (long i = 0; i < nCities; ++i) {
        cityIdToNodeIdx[nodes[i].id] = (int)i;
    }

    // build itemsAtCity (CSR): count per city, prefix-sum, fill
    static int count[MAX_CITIES];
    for (long i = 0; i < nCities; ++i) count[i] = 0;
    for (long k = 0; k < nItems; ++k) {
        int nodeIdx = cityIdToNodeIdx[items[k].city];
        if (nodeIdx != -1) count[nodeIdx]++;
    }
    cityItemStart[0] = 0;
    for (long i = 0; i < nCities; ++i)
        cityItemStart[i + 1] = cityItemStart[i] + count[i];

    for (long i = 0; i < nCities; ++i) count[i] = cityItemStart[i];
    for (long k = 0; k < nItems; ++k) {
        int nodeIdx = cityIdToNodeIdx[items[k].city];
        if (nodeIdx != -1) itemsByCity[count[nodeIdx]++] = (int)k;
    }
    // per-city totals for the all-items fast path. Same mapping as the item
    // collection in pack_full() (cityIdToNodeIdx[items[j].city]).
    for (long i = 0; i < nCities; ++i) { cityW[i] = 0; cityP[i] = 0; }
    for (long k = 0; k < nItems; ++k) {
        int nodeIdx = cityIdToNodeIdx[items[k].city];
        if (nodeIdx < 0) continue;
        cityW[nodeIdx] += items[k].weight;
        cityP[nodeIdx] += items[k].profit;
    }
    for (long i = 0; i < nCities; ++i) { shW[i] = cityW[i]; shP[i] = cityP[i]; }
    g_rwt_capped = params.rwt_theta || params.rwt_adapt > 0;
    g_rwt_b_eff = params.rwt_adapt > 0 ? 0.0 : params.rwt_b;   // adaptive: off until the first ant incumbent

    // --- speed / capacity constants for evaluate() ---
    nu = (maxSpeed - minSpeed) / capacity;   // ν = speed decay per unit weight

    // Log-score is only order-equivalent when profit > 0 and weight > 0.
    useLogScore = (packParams.logscore != 0);
    for (long k = 0; useLogScore && k < nItems; ++k)
        if (items[k].profit <= 0 || items[k].weight <= 0) useLogScore = false;
    if (useLogScore)
        for (long k = 0; k < nItems; ++k) {
            logProfit[k] = log((double)items[k].profit);
            logWeight[k] = log((double)items[k].weight);
        }
    log_debug("packing: initialized city map and item buckets, logscore=", (int)useLogScore);
}

// opt-ver-2 §3: item order.
//   default      : stable LSD radix sort on the score (§3.2). item_scores is built in
//                  increasing idx, so a stable sort == total order (score, idx).
//   -DSTD_SORT_IDX: std::sort with idx as tie-break (§3.1) -> same order as the default.
//   -DOLD_SORT   : original std::sort on score only (ties in libstdc++ order).
struct ItemScore {
    double score;
    int idx;
    bool operator<(const ItemScore& other) const {
#ifdef OLD_SORT
        return score < other.score;
#else
        return score < other.score || (score == other.score && idx < other.idx);
#endif
    }
};

#if !defined(OLD_SORT) && !defined(STD_SORT_IDX)
// order-preserving double -> uint64 (no NaN in scores; -0.0 is folded to +0.0 so that
// it ties with +0.0 exactly as operator< does)
static inline uint64_t radix_key(double s) {
    if (s == 0.0) s = 0.0;
    uint64_t b; memcpy(&b, &s, sizeof b);
    return (b >> 63) ? ~b : (b | 0x8000000000000000ULL);
}
static inline double radix_unkey(uint64_t k) {
    uint64_t b = (k >> 63) ? (k & 0x7FFFFFFFFFFFFFFFULL) : ~k;
    double s; memcpy(&s, &b, sizeof s);
    return s;
}
static uint64_t rk_a[MAX_ITEMS], rk_b[MAX_ITEMS];
static int ri_a[MAX_ITEMS], ri_b[MAX_ITEMS];
// stable LSD radix, 11-bit digits (6 passes cover 64 bits); a pass whose digit is the
// same for every key is skipped, so in practice only the varying low/mid digits run.
static void radix_sort_scores(ItemScore* a, int n) {
    constexpr int B = 11, R = 1 << B, P = 6;
    static int cnt[P][R];
    memset(cnt, 0, sizeof cnt);
    for (int i = 0; i < n; ++i) {
        uint64_t k = radix_key(a[i].score);
        rk_a[i] = k; ri_a[i] = a[i].idx;
        for (int d = 0; d < P; ++d) cnt[d][(k >> (d * B)) & (R - 1)]++;
    }
    uint64_t *src = rk_a, *dst = rk_b;
    int *si = ri_a, *di = ri_b;
    for (int d = 0; d < P; ++d) {
        int* c = cnt[d];
        bool trivial = false;
        for (int r = 0; r < R; ++r) if (c[r]) { trivial = (c[r] == n); break; }
        if (trivial) continue;
        int sum = 0;
        for (int r = 0; r < R; ++r) { int t = c[r]; c[r] = sum; sum += t; }
        const int sh = d * B;
        for (int i = 0; i < n; ++i) {
            int pos = c[(src[i] >> sh) & (R - 1)]++;
            dst[pos] = src[i]; di[pos] = si[i];
        }
        swap(src, dst); swap(si, di);
    }
    for (int i = 0; i < n; ++i) { a[i].score = radix_unkey(src[i]); a[i].idx = si[i]; }
}
#endif

// Static working buffers for O(N) pack
static bool in_tour[MAX_CITIES];
static int tour_pos[MAX_CITIES];
static double distance_accumulated[MAX_CITIES];
static double pow_d_end[MAX_CITIES];
static int dist_to_dest[MAX_CITIES];
static int tour_items[MAX_ITEMS];
static ItemScore item_scores[MAX_ITEMS];
static long weight_accumulated[MAX_CITIES];
static bool tmp_packing[MAX_ITEMS];
static int picked_items[MAX_ITEMS];
static int active_indices[MAX_CITIES];
static int station_active_pos[MAX_CITIES];
static int seg_d[MAX_CITIES + 1];
static long long fen[MAX_CITIES + 2];
static long long fwt[MAX_CITIES + 2];   // Fenwick of station weights by tour position   // seg_d[s] = distance(station s-1 (or start 0), station s)
static double prefix_time[MAX_CITIES];
static long prefix_weight[MAX_CITIES];
static double temp_prefix_time[MAX_CITIES];
// position-indexed station state (opt-time.md 2.2)
static int st_prev[MAX_CITIES], st_next[MAX_CITIES], segd_at[MAX_CITIES];
static int fcnt[MAX_CITIES + 2];
// opt-ver-2 §2.2: per-station speed / d/s^2 at the last exact state, Fenwick of d/s^2 by position
static double spd_at[MAX_CITIES], aval_at[MAX_CITIES], fA[MAX_CITIES + 2];
static double ptime_at[MAX_CITIES], temp_ptime_at[MAX_CITIES];
static long pweight_at[MAX_CITIES], temp_pweight_at[MAX_CITIES];
static long temp_prefix_weight[MAX_CITIES];

// O(N) Knapsack packing evaluation with bit-for-bit equivalence to original.
long long g_pack_calls = 0;
bool g_pack_approx = false;   // probe only: reject every item that needs the exact sweep
#ifdef PACK_PROF
struct PackProf {
    double t_prep = 0, t_score = 0, t_sort = 0, t_greedy = 0;
    long long items = 0, cap_skip = 0, lb_skip = 0, tried = 0, newst = 0, shift = 0,
              unshift = 0, fast = 0, recomp = 0, recomp_len = 0, exact = 0, exact_len = 0,
              accepted = 0, rejected = 0, ties = 0, stations = 0,
              exact_acc = 0, exact_rej = 0, exact_acc_len = 0, exact_rej_len = 0,
              early_rej = 0, lb2_skip = 0, rebuilds = 0;
} pp;
#define PP(x) (x)
static inline double pp_now() { return chrono::duration<double>(chrono::steady_clock::now().time_since_epoch()).count(); }
#else
#define PP(x) ((void)0)
#endif
#ifdef STAT_PROF
#define PK_INC(f) (++pk.f)
#else
#define PK_INC(f) ((void)0)
#endif
static Packing pack_full(const int* tour, int tourLen) {
    ++g_pack_calls;
#ifdef PACK_PROF
    double pt0 = pp_now();
#endif
#ifdef STAT_PROF
    const unsigned long long k0 = pk_tsc(); pk.calls++;
#endif
    Packing best;
    memset(best.picked, 0, nItems);
#ifdef STAT_PROF
    const unsigned long long k1 = pk_tsc(); pk.c_memset += k1 - k0;
#endif

    int dest_node = tour[tourLen - 1];
    for (int i = 0; i < tourLen; ++i) {
        int u = tour[i];
        in_tour[u] = true;
        tour_pos[u] = i;
        dist_to_dest[u] = distance(u, dest_node);
    }

    double total_distance = 0.0;
    for (int i = 0; i < tourLen - 1; ++i) {
        distance_accumulated[tour[i]] = total_distance;
        total_distance += distance(tour[i], tour[i + 1]);
    }
    distance_accumulated[tour[tourLen - 1]] = total_distance;
    const double end_dist = total_distance;

    // Tour-Items Pre-filtering: filter once per pack() in increasing j order
    int tour_items_count = 0;
    for (int j = 0; j < nItems; ++j) {
        int node = cityIdToNodeIdx[items[j].city];
        if (in_tour[node]) {
            tour_items[tour_items_count++] = j;
        }
    }
#ifdef STAT_PROF
    const unsigned long long k2 = pk_tsc(); pk.c_collect += k2 - k1;
    pk.items_avail += tour_items_count; g_pk_last_avail = tour_items_count; g_pk_last_sel = 0;
#endif

    // log(d_end) is constant for the whole pack() call (tour fixed here).
    if (useLogScore)
        for (int i = 0; i < tourLen; ++i) {
            int u = tour[i];
            log_d_end[u] = log(max(end_dist - distance_accumulated[u], 1e-12));
        }
#ifdef STAT_PROF
    const unsigned long long k3 = pk_tsc(); pk.c_logd += k3 - k2;
#endif

#ifdef PACK_PROF
    pp.t_prep += pp_now() - pt0;
#endif
    long best_profit = 0;
    int best_picked_cnt = 0;
    long best_total_weight = 0;
    const double EPSILON = 1e-9;
    const double inv_vmax = 1.0 / maxSpeed;
    const double inv_vmax_sq = nu / (maxSpeed * maxSpeed);

    for (int attempt = 0; attempt < packParams.ptries; attempt++) {
#ifdef STAT_PROF
        const unsigned long long ka0 = pk_tsc(); pk.attempts++;
#endif
        // random θ δ γ (identical RNG sequence)
        double theta = ran01(&seed);
        double delta = ran01(&seed);
        double gamma = ran01(&seed);
#ifdef PACK_PROF
        double pt1 = pp_now();
#endif
#ifdef STAT_PROF
        const unsigned long long ka = pk_tsc(); pk.c_rng += ka - ka0;
#endif
        double sum = theta + delta + gamma;
        theta /= sum; delta /= sum; gamma /= sum;

        int valid_items_count = tour_items_count;
        if (useLogScore) {
            // key = δ·log w + γ·log D − θ·log p; ascending key == ascending
            // -p^θ/(w^δ·D^γ) (the pow score below), without 3 pow per item.
            for (int it = 0; it < tour_items_count; ++it) {
                int j = tour_items[it];
                int node = cityIdToNodeIdx[items[j].city];
                double s = delta * logWeight[j] + gamma * log_d_end[node] - theta * logProfit[j];
                item_scores[it] = {s, j};
            }
        } else {
            // Precompute pow(d_end, gamma) once per tour city
            for (int i = 0; i < tourLen; ++i) {
                int u = tour[i];
                double d_end = max(end_dist - distance_accumulated[u], 1e-12);
                pow_d_end[u] = pow(d_end, gamma);
            }
            for (int it = 0; it < tour_items_count; ++it) {
                int j = tour_items[it];
                int node = cityIdToNodeIdx[items[j].city];
                double s = -pow((double)items[j].profit, theta) /
                           (pow((double)items[j].weight, delta) * pow_d_end[node]);
                item_scores[it] = {s, j};
            }
        }
#ifdef PACK_PROF
        double pt2 = pp_now();
#endif
#ifdef STAT_PROF
        const unsigned long long kb = pk_tsc(); pk.c_score += kb - ka;
#endif
#if defined(OLD_SORT) || defined(STD_SORT_IDX)
        sort(item_scores, item_scores + valid_items_count);
#else
        radix_sort_scores(item_scores, valid_items_count);
#endif
#ifdef STAT_PROF
        const unsigned long long kc = pk_tsc(); pk.c_sort += kc - kb;
#endif
#ifdef PACK_PROF
        double pt3 = pp_now();
        pp.t_score += pt2 - pt1; pp.t_sort += pt3 - pt2;
        pp.items += valid_items_count;
        for (int q = 1; q < valid_items_count; ++q) if (item_scores[q].score == item_scores[q-1].score) pp.ties++;
#endif

        long total_weight = 0, total_profit = 0;
        int num_picked = 0;

#ifndef PACK_RANK
        // ---- Active stations indexed by TOUR POSITION (opt-time.md §2.2) ----
        // Instead of the compact rank arrays (active_indices / seg_d / prefix_*),
        // which needed an O(k) shift on every new-station insert/removal, every
        // per-station value lives at the station's tour position q:
        //   st_prev/st_next : doubly linked list of active stations in tour order
        //   segd_at[q]      : distance from the previous station (or city 0) to q
        //   ptime_at[q], pweight_at[q] : prefix time / weight after leaving q
        //   fcnt            : Fenwick count of stations by position -> prev/next in O(log L)
        // Every float operation is the same, in the same order, as the rank version.
        const int L = tourLen;
        int st_head = L - 1;
        st_prev[L - 1] = -1; st_next[L - 1] = -1;
        segd_at[L - 1] = distance(0, dest_node);
        ptime_at[L - 1] = distance(0, dest_node) * inv_vmax;
        pweight_at[L - 1] = 0;
        double current_total_time = ptime_at[L - 1];

        auto fen_add = [&](int pos, long long v) { for (int i = pos + 1; i <= L; i += i & -i) fen[i] += v; };
        auto fen_pre = [&](int pos) { long long r = 0; for (int i = pos + 1; i > 0; i -= i & -i) r += fen[i]; return r; };
        auto fw_add = [&](int pos, long long v) { for (int i = pos + 1; i <= L; i += i & -i) fwt[i] += v; };
        auto fw_pre = [&](int pos) { long long r = 0; for (int i = pos + 1; i > 0; i -= i & -i) r += fwt[i]; return r; };
        auto fc_add = [&](int pos, int v) { for (int i = pos + 1; i <= L; i += i & -i) fcnt[i] += v; };
        auto fc_pre = [&](int pos) { int r = 0; for (int i = pos + 1; i > 0; i -= i & -i) r += fcnt[i]; return r; };
        int fc_log = 1; while ((fc_log << 1) <= L) fc_log <<= 1;
        auto fc_kth = [&](int k) {   // tour position of the k-th station (1-based k)
            int idx = 0;
            for (int b = fc_log; b > 0; b >>= 1)
                if (idx + b <= L && fcnt[idx + b] < k) { idx += b; k -= fcnt[idx]; }
            return idx;                // Fenwick index idx+1 == position idx
        };
        fen_add(L - 1, segd_at[L - 1]);
        fc_add(L - 1, 1);
        long long fen_total = segd_at[L - 1];
        int dirty = INT_MAX;                 // ptime/pweight valid only for stations at positions < dirty
        double t_ub = current_total_time;    // upper bound on the true total time
        double t_lb = current_total_time;    // lower bound on the true total time
        const double SAFE = maxTime * (1.0 - 1e-9);
#ifndef NO_SDS
        // ---- opt-ver-2 §2.2: tighter bounds from A = sum d_q / s_q^2 ----
        // spd_at[q]: speed on the segment into station q at the last exact state
        // (the "A build"); aval_at[q] = segd_at[q] / spd_at[q]^2; fA = Fenwick of aval
        // by tour position; dW = weight accepted since the build, so every true speed
        // s'_q lies in [spd_at[q] - nu*dW, spd_at[q]]. Adding w at p changes the total by
        //   dt = sum_{q after p} d_q*nu*w / (s'_q (s'_q - nu*w))
        // => nu*w*A(after p) <= dt <= nu*w*A(after p) * s_end^2/((s_end-nu dW)(s_end-nu(dW+w)))
        // (s_end = slowest speed at the build). A bound is only used when it decides
        // accept/reject with a margin, so every decision equals the exact sweep's.
        const double REJ = maxTime * (1.0 + 1e-9) + EPSILON;   // reject margin for the new bounds
        auto fA_add = [&](int pos, double v) { for (int i = pos + 1; i <= L; i += i & -i) fA[i] += v; };
        auto fA_pre = [&](int pos) { double r = 0; for (int i = pos + 1; i > 0; i -= i & -i) r += fA[i]; return r; };
        double A_total = 0, s_end = maxSpeed;
        long dW = 0;
        auto rebuildA = [&]() {             // O(L); only called when the state is exact
            PP(pp.rebuilds++);
#ifdef STAT_PROF
            const unsigned long long r0 = pk_tsc(); pk.rebuild_n++;
#endif
            for (int i = 1; i <= L; ++i) fA[i] = 0.0;
            long wsf = 0; A_total = 0;
            for (int q = st_head; q >= 0; q = st_next[q]) {
                double sp = maxSpeed - nu * wsf;
                spd_at[q] = sp; aval_at[q] = segd_at[q] / (sp * sp);
                fA[q + 1] = aval_at[q]; A_total += aval_at[q];
                wsf += weight_accumulated[tour[q]];
            }
            for (int i = 1; i <= L; ++i) { int jj = i + (i & -i); if (jj <= L) fA[jj] += fA[i]; }
            s_end = maxSpeed - nu * wsf; dW = 0;
#ifdef STAT_PROF
            pk.rebuild_len += L; pk.c_rebuild += pk_tsc() - r0;
#endif
        };
        rebuildA();
#endif

        auto recompute = [&]() {
#ifdef STAT_PROF
            const unsigned long long r0 = pk_tsc(); pk.recomp_n++;
#endif
            int d = dirty, pv = st_prev[d];
            double t = (pv < 0) ? 0.0 : ptime_at[pv];
            long wsf = (pv < 0) ? 0 : pweight_at[pv];
            for (int q = d; q >= 0; q = st_next[q]) {
                PP(pp.recomp_len++); PK_INC(recomp_len);
                double speed = maxSpeed - nu * wsf;
                t += segd_at[q] / speed;
                wsf += weight_accumulated[tour[q]];
                ptime_at[q] = t;
                pweight_at[q] = wsf;
            }
            current_total_time = t;
            t_ub = t; t_lb = t;
            dirty = INT_MAX;
#ifdef STAT_PROF
            pk.c_recomp += pk_tsc() - r0;
#endif
        };

        for (int k = 0; k < valid_items_count; ++k) {
#ifdef STAT_PROF
            pk_sample_tick(k);
#endif
            int j = item_scores[k].idx;
            long w = items[j].weight;
            if (total_weight + w > capacity) { PP(pp.cap_skip++); PK_INC(cap_skip); continue; }
            PP(pp.tried++); PK_INC(tried);

            int node = cityIdToNodeIdx[items[j].city];
            int p = tour_pos[node];
            bool is_new_station = (weight_accumulated[node] == 0 && node != dest_node);
            int prev_pos = -1, next_pos = -1, d_in = 0, d_out = 0, old_seg = 0, geom_detour = 0;
            long long d_after;
            if (is_new_station) {
                int c = fc_pre(p - 1);                 // stations before p
                prev_pos = (c == 0) ? -1 : fc_kth(c);
                next_pos = fc_kth(c + 1);              // exists: the destination sits at L-1 > p
                int prev_st = (prev_pos < 0) ? 0 : tour[prev_pos];
                int next_st = tour[next_pos];
                d_in = distance(prev_st, node); d_out = distance(node, next_st);
                old_seg = segd_at[next_pos];
                geom_detour = d_in + d_out - old_seg;
                d_after = fen_total - fen_pre(p) - old_seg + d_out;
            } else {
                d_after = fen_total - fen_pre(p);
            }
            // tight lower bound: speed on/after the node is at most s1 (true weight before the change)
            double s1 = maxSpeed - nu * (double)(is_new_station ? fw_pre(p - 1) : fw_pre(p));
            double dlb = geom_detour / s1 + nu * (double)w * (double)d_after / (s1 * s1);
            if (t_lb + dlb > maxTime + EPSILON) { PP(pp.lb_skip++); PK_INC(lb_skip); continue; }   // exact sweep would reject too
            double smin = maxSpeed - nu * (double)(total_weight + w);
            double dub = geom_detour / smin + nu * (double)w * (double)d_after / (smin * smin);
#ifndef NO_SDS
            const double dub_old = dub;
            double dlb2 = 0, dub2 = 0;
            auto sds = [&]() {
                PK_INC(sds_n);
                double Awt;
                if (is_new_station) {
                    double sn = spd_at[next_pos];
                    Awt = A_total - fA_pre(next_pos - 1) - aval_at[next_pos] + d_out / (sn * sn);
                } else {
                    Awt = A_total - fA_pre(p);                 // segments into stations after p
                }
                double errA = 1e-12 * A_total;                 // Fenwick / cancellation slack
                double lo = s_end - nu * (double)dW, lo2 = s_end - nu * (double)(dW + w);
                double F = (s_end * s_end) / (lo * lo2);
                double g_lo = 0, g_hi = 0;
                if (is_new_station) {
                    double sn = spd_at[next_pos], sl = sn - nu * (double)dW;
                    if (geom_detour >= 0) { g_lo = geom_detour / sn; g_hi = geom_detour / sl; }
                    else                  { g_lo = geom_detour / sl; g_hi = geom_detour / sn; }
                }
                double nw = nu * (double)w;
                dlb2 = g_lo + nw * max(0.0, Awt - errA);
                dub2 = (g_hi + nw * (Awt + errA) * F) * (1.0 + 1e-12) + 1e-12;
            };
            // only pay for the Fenwick query when the cheap bounds cannot decide
            if (t_ub + dub_old > SAFE) {
                sds();
                if (t_lb + dlb2 > REJ) { PP(pp.lb2_skip++); PK_INC(lb2_skip); continue; }
                dub = min(dub_old, dub2); dlb = max(dlb, dlb2);
            }
#endif

            bool fast = (t_ub + dub <= SAFE);
            if (!fast) {
                if (dirty != INT_MAX) {
                    PP(pp.recomp++);
                    recompute();
#ifndef NO_SDS
                    // A stays valid while stale (dW counts every weight since its build),
                    // it is just looser: rebuild it only if the stale one cannot decide.
                    sds();
                    if (t_lb + dlb2 > REJ) { PP(pp.lb2_skip++); PK_INC(lb2_skip); continue; }
                    dub = min(dub_old, dub2); dlb = max(dlb, dlb2);
                    if (t_ub + dub > SAFE && dW > 0) {
                        rebuildA();
                        sds();
                        if (t_lb + dlb2 > REJ) { PP(pp.lb2_skip++); PK_INC(lb2_skip); continue; }
                        dub = min(dub_old, dub2); dlb = max(dlb, dlb2);
                    }
#endif
                    fast = (t_ub + dub <= SAFE);
                }
            }
            if (!fast) {
                // exact path: original lower-bound prune, then suffix sweep
                double slack = maxTime - current_total_time;
                double min_dt = geom_detour * inv_vmax + (w * dist_to_dest[node]) * inv_vmax_sq;
                if (min_dt > slack + EPSILON) { PK_INC(mindt_skip); continue; }
                if (g_pack_approx) continue;
            }

            if (is_new_station) {               // O(1) link instead of an O(k) shift
                PP(pp.newst++); PK_INC(newst);
                st_prev[p] = prev_pos; st_next[p] = next_pos;
                st_prev[next_pos] = p;
                if (prev_pos < 0) st_head = p; else st_next[prev_pos] = p;
                segd_at[p] = d_in;
                segd_at[next_pos] = d_out;
                fc_add(p, 1);
            }
            weight_accumulated[node] += w;

            bool accept = true;
            if (fast) {
                PP(pp.fast++); PK_INC(fast);
                t_ub += dub; t_lb += dlb;
                // ptime/pweight from this station on are now stale
                if (p < dirty) dirty = p;
            } else {
#ifdef STAT_PROF
                const unsigned long long x0 = pk_tsc(); pk.exact_n++;
#endif
                // exact suffix sweep (same arithmetic as the rank version)
                double t_time; long weight_so_far; int start_q;
                if (is_new_station) {
                    if (prev_pos < 0) { t_time = 0.0; weight_so_far = 0; }
                    else { t_time = ptime_at[prev_pos]; weight_so_far = pweight_at[prev_pos]; }
                    start_q = p;
                } else {
                    t_time = ptime_at[p];
                    weight_so_far = pweight_at[p] + w;
                    start_q = st_next[p];
                }
                PP(pp.exact++);
#ifdef PACK_PROF
                long long len0 = pp.exact_len;
#endif
                for (int q = start_q; q >= 0; q = st_next[q]) {
                    PP(pp.exact_len++); PK_INC(exact_len);
                    double speed = maxSpeed - nu * weight_so_far;
                    t_time += segd_at[q] / speed;
                    if (t_time - EPSILON > maxTime) { accept = false; break; }
#ifndef NO_SDS
                    // §2.3: the state is exact here, and the delay over the old schedule
                    // only grows along the tour, so the final time is >= this.
                    if (q != p && current_total_time + (t_time - ptime_at[q]) > REJ) {
                        PP(pp.early_rej++); accept = false; break;
                    }
#endif
                    weight_so_far += weight_accumulated[tour[q]];
                    temp_ptime_at[q] = t_time;
                    temp_pweight_at[q] = weight_so_far;
                }
#ifdef PACK_PROF
                if (accept) { pp.exact_acc++; pp.exact_acc_len += pp.exact_len - len0; }
                else        { pp.exact_rej++; pp.exact_rej_len += pp.exact_len - len0; }
#endif
                if (accept) {
                    current_total_time = t_time; t_ub = t_time; t_lb = t_time;
                    if (!is_new_station) pweight_at[p] += w;
                    for (int q = start_q; q >= 0; q = st_next[q]) {
                        ptime_at[q] = temp_ptime_at[q];
                        pweight_at[q] = temp_pweight_at[q];
                    }
                }
#ifdef STAT_PROF
                if (accept) pk.exact_acc++; else pk.exact_rej++;
                pk.c_exact += pk_tsc() - x0;
#endif
            }

            if (accept) PP(pp.accepted++); else PP(pp.rejected++);
            if (accept) {
                PK_INC(accepted);
                total_profit += items[j].profit;
                total_weight += w;
                tmp_packing[j] = true;
                picked_items[num_picked++] = j;
                fw_add(p, w);
#ifndef NO_SDS
                if (is_new_station) {   // split segment into next_pos; both parts keep its build speed
                    double sn = spd_at[next_pos], na = d_out / (sn * sn);
                    spd_at[p] = sn; aval_at[p] = d_in / (sn * sn);
                    fA_add(p, aval_at[p]);
                    fA_add(next_pos, na - aval_at[next_pos]);
                    A_total += aval_at[p] + na - aval_at[next_pos];
                    aval_at[next_pos] = na;
                }
                dW += w;
#endif
                if (is_new_station) {
                    fen_add(p, d_in);
                    fen_add(next_pos, (long long)d_out - old_seg);
                    fen_total += d_in + d_out - old_seg;
                }
            } else {
                weight_accumulated[node] -= w;
                if (is_new_station) {           // unlink p
                    st_prev[next_pos] = prev_pos;
                    if (prev_pos < 0) st_head = next_pos; else st_next[prev_pos] = next_pos;
                    segd_at[next_pos] = old_seg;
                    fc_add(p, -1);
                }
            }
        }
#ifdef PACK_PROF
        pp.t_greedy += pp_now() - pt3;
        for (int q = st_head; q >= 0; q = st_next[q]) pp.stations++;
#endif
#ifdef STAT_PROF
        pk_sample_tick(-1);
        const unsigned long long kd = pk_tsc(); pk.c_greedy += kd - kc;
#endif
        // clear Fenwicks (sparse)
        for (int q = st_head; q >= 0; q = st_next[q]) {
            fen_add(q, -(long long)segd_at[q]);
            fw_add(q, -(long long)weight_accumulated[tour[q]]);
            fc_add(q, -1);
        }

        if (total_profit > best_profit) {
            best_profit = total_profit;
            best_picked_cnt = num_picked;   // sparse snapshot instead of memcpy(nItems)
            memcpy(best_picked_idx, picked_items, num_picked * sizeof(int));
            best_total_weight = total_weight;
        }

        // Sparse reset
        for (int p = 0; p < num_picked; ++p) {
            tmp_packing[picked_items[p]] = false;
        }
        for (int q = st_head; q >= 0; q = st_next[q]) {
            weight_accumulated[tour[q]] = 0;
        }
#ifdef STAT_PROF
        pk.c_cleanup += pk_tsc() - kd;
#endif
#else  // PACK_RANK: original compact-rank implementation (reference)
        // Active stations tracking
        int num_active = 1;
        active_indices[0] = tourLen - 1;
        station_active_pos[dest_node] = 0;
        prefix_time[0] = distance(0, dest_node) * inv_vmax;
        prefix_weight[0] = 0;
        seg_d[0] = distance(0, dest_node);
        double current_total_time = prefix_time[0];

        // ---- Bound-accelerated greedy (decisions identical to the exact sweep) ----
        // fen: Fenwick tree over TOUR positions holding seg_d of active stations,
        // so D_after(p) = sum of segment lengths after tour position p in O(log L).
        auto fen_add = [&](int pos, long long v) { for (int i = pos + 1; i <= tourLen; i += i & -i) fen[i] += v; };
        auto fen_pre = [&](int pos) { long long r = 0; for (int i = pos + 1; i > 0; i -= i & -i) r += fen[i]; return r; };
        auto fw_add = [&](int pos, long long v) { for (int i = pos + 1; i <= tourLen; i += i & -i) fwt[i] += v; };
        auto fw_pre = [&](int pos) { long long r = 0; for (int i = pos + 1; i > 0; i -= i & -i) r += fwt[i]; return r; };
        fen_add(tourLen - 1, seg_d[0]);
        long long fen_total = seg_d[0];
        int dirty = INT_MAX;                 // prefix_* valid only for s < dirty
        double t_ub = current_total_time;    // upper bound on the true total time
        double t_lb = current_total_time;    // lower bound on the true total time
        const double SAFE = maxTime * (1.0 - 1e-9);

        auto recompute = [&]() {
            int d = dirty;
            double t = (d == 0) ? 0.0 : prefix_time[d - 1];
            long wsf = (d == 0) ? 0 : prefix_weight[d - 1];
            for (int s2 = d; s2 < num_active; ++s2) {
                int curr = tour[active_indices[s2]];
                double speed = maxSpeed - nu * wsf;
                t += seg_d[s2] / speed;
                wsf += weight_accumulated[curr];
                prefix_time[s2] = t;
                prefix_weight[s2] = wsf;
            }
            current_total_time = t;
            t_ub = t; t_lb = t;
            dirty = INT_MAX;
        };

        for (int k = 0; k < valid_items_count; ++k) {
            int j = item_scores[k].idx;
            long w = items[j].weight;
            if (total_weight + w > capacity) { PP(pp.cap_skip++); continue; }
            PP(pp.tried++);

            int node = cityIdToNodeIdx[items[j].city];
            int p = tour_pos[node];
            bool is_new_station = (weight_accumulated[node] == 0 && node != dest_node);
            int insert_pos = 0, d_in = 0, d_out = 0, old_seg = 0, geom_detour = 0;
            long long d_after;
            if (is_new_station) {
                insert_pos = (int)(lower_bound(active_indices, active_indices + num_active - 1, p) - active_indices);
                int prev_st = (insert_pos == 0) ? 0 : tour[active_indices[insert_pos - 1]];
                int next_st = tour[active_indices[insert_pos]];
                d_in = distance(prev_st, node); d_out = distance(node, next_st);
                old_seg = seg_d[insert_pos];
                geom_detour = d_in + d_out - old_seg;
                d_after = fen_total - fen_pre(p) - old_seg + d_out;
            } else {
                insert_pos = station_active_pos[node];
                d_after = fen_total - fen_pre(p);
            }
            // tight lower bound: speed on/after the node is at most s1 (true weight before the change)
            double s1 = maxSpeed - nu * (double)(is_new_station ? fw_pre(p - 1) : fw_pre(p));
            double dlb = geom_detour / s1 + nu * (double)w * (double)d_after / (s1 * s1);
            if (t_lb + dlb > maxTime + EPSILON) { PP(pp.lb_skip++); continue; }   // exact sweep would reject too
            double smin = maxSpeed - nu * (double)(total_weight + w);
            double dub = geom_detour / smin + nu * (double)w * (double)d_after / (smin * smin);

            bool fast = (t_ub + dub <= SAFE);
            if (!fast) {
                if (dirty != INT_MAX) {
                    PP(pp.recomp++); PP(pp.recomp_len += num_active - dirty);
                    recompute();
                    fast = (t_ub + dub <= SAFE);
                }
            }
            if (!fast) {
                // exact path: original lower-bound prune, then suffix sweep
                double slack = maxTime - current_total_time;
                double min_dt = geom_detour * inv_vmax + (w * dist_to_dest[node]) * inv_vmax_sq;
                if (min_dt > slack + EPSILON) continue;
            }

            if (is_new_station) {
                PP(pp.newst++); PP(pp.shift += num_active - insert_pos);
                for (int s2 = num_active; s2 > insert_pos; --s2) {
                    active_indices[s2] = active_indices[s2 - 1];
                    seg_d[s2] = seg_d[s2 - 1];
                    station_active_pos[tour[active_indices[s2]]] = s2;
                }
                active_indices[insert_pos] = p;
                station_active_pos[node] = insert_pos;
                seg_d[insert_pos] = d_in;
                seg_d[insert_pos + 1] = d_out;
                num_active++;
            }
            weight_accumulated[node] += w;

            bool accept = true;
            if (fast) {
                PP(pp.fast++);
                t_ub += dub; t_lb += dlb;
                // prefix_time/prefix_weight from station insert_pos on are now stale
                if (insert_pos < dirty) dirty = insert_pos;
            } else {
                // exact suffix sweep (unchanged)
                double t_time; long weight_so_far; int start_s;
                if (is_new_station) {
                    if (insert_pos == 0) { t_time = 0.0; weight_so_far = 0; }
                    else { t_time = prefix_time[insert_pos - 1]; weight_so_far = prefix_weight[insert_pos - 1]; }
                    start_s = insert_pos;
                } else {
                    t_time = prefix_time[insert_pos];
                    weight_so_far = prefix_weight[insert_pos] + w;
                    start_s = insert_pos + 1;
                }
                PP(pp.exact++); PP(pp.exact_len += num_active - start_s);
                for (int s2 = start_s; s2 < num_active; ++s2) {
                    int curr = tour[active_indices[s2]];
                    double speed = maxSpeed - nu * weight_so_far;
                    t_time += seg_d[s2] / speed;
                    if (t_time - EPSILON > maxTime) { accept = false; break; }
                    weight_so_far += weight_accumulated[curr];
                    temp_prefix_time[s2] = t_time;
                    temp_prefix_weight[s2] = weight_so_far;
                }
                if (accept) {
                    current_total_time = t_time; t_ub = t_time; t_lb = t_time;
                    if (!is_new_station) prefix_weight[insert_pos] += w;
                    for (int s2 = start_s; s2 < num_active; ++s2) {
                        prefix_time[s2] = temp_prefix_time[s2];
                        prefix_weight[s2] = temp_prefix_weight[s2];
                    }
                }
            }

            if (accept) PP(pp.accepted++); else PP(pp.rejected++);
            if (accept) {
                total_profit += items[j].profit;
                total_weight += w;
                tmp_packing[j] = true;
                picked_items[num_picked++] = j;
                fw_add(p, w);
                if (is_new_station) {
                    fen_add(p, d_in);
                    fen_add(tour_pos[tour[active_indices[insert_pos + 1]]], (long long)d_out - old_seg);
                    fen_total += d_in + d_out - old_seg;
                }
            } else {
                weight_accumulated[node] -= w;
                if (is_new_station) {
                    for (int s2 = insert_pos; s2 < num_active - 1; ++s2) {
                        active_indices[s2] = active_indices[s2 + 1];
                        seg_d[s2] = seg_d[s2 + 1];
                        station_active_pos[tour[active_indices[s2]]] = s2;
                    }
                    seg_d[insert_pos] = old_seg;
                    PP(pp.unshift += num_active - 1 - insert_pos);
                    num_active--;
                }
            }
        }
#ifdef PACK_PROF
        pp.t_greedy += pp_now() - pt3; pp.stations += num_active;
#endif
        // clear Fenwick (sparse)
        for (int s2 = 0; s2 < num_active; ++s2) {
            fen_add(active_indices[s2], -(long long)seg_d[s2]);
            fw_add(active_indices[s2], -(long long)weight_accumulated[tour[active_indices[s2]]]);
        }

        if (total_profit > best_profit) {
            best_profit = total_profit;
            best_picked_cnt = num_picked;   // sparse snapshot instead of memcpy(nItems)
            memcpy(best_picked_idx, picked_items, num_picked * sizeof(int));
            best_total_weight = total_weight;
        }

        // Sparse reset
        for (int p = 0; p < num_picked; ++p) {
            tmp_packing[picked_items[p]] = false;
        }
        for (int s = 0; s < num_active; ++s) {
            weight_accumulated[tour[active_indices[s]]] = 0;
        }
#endif
    }

#ifdef STAT_PROF
    const unsigned long long kl = pk_tsc();
#endif
    // Reset in_tour
    for (int i = 0; i < tourLen; ++i) in_tour[tour[i]] = false;

    best.totalProfit = best_profit;
    for (int p = 0; p < best_picked_cnt; ++p) best.picked[best_picked_idx[p]] = true;
    best.totalWeight = best_total_weight;
#ifdef STAT_PROF
    g_pk_last_sel = best_picked_cnt;
    g_pk_end_tsc = pk_tsc(); pk.c_final += g_pk_end_tsc - kl; pk.c_total += g_pk_end_tsc - k0;
#endif
    return best;
}

// =====================================================================================
// All-items fast path (branch optv2-allitems-fastpath)
//   If the plan "take every item of every city on the route" satisfies capacity and the
//   time limit, it is optimal for this route, and pack_full() returns exactly this plan
//   (every subset of a feasible set is feasible; checked with -DFP_VERIFY). The plan is
//   then returned without item collection / scoring / radix sort / greedy.
//   Feasibility uses the same model and arithmetic as pack_full():
//     stations = cities with item weight > 0, plus the destination;
//     segment  = distance(previous station (or city 0), station);
//     speed    = maxSpeed - nu * (long weight picked before the segment);
//     time     : accept iff !(t - EPSILON > maxTime)   (the exact-sweep rule);
//     capacity : W <= capacity.
//   RNG: the 3 * ptries ran01() draws of pack_full() are consumed, so the seed stream
//   does not change.
//   -DNO_FASTPATH : same wrapper, counters and timers, always pack_full() (A/B baseline)
//   -DFP_VERIFY   : on every hit, also run pack_full() from the same seed and compare
// =====================================================================================
struct FastPathStat {
    long long calls = 0, hits = 0, fallback = 0, fb_cap = 0, fb_time = 0;
    long long hit_items = 0, check_cities = 0;
    double t_check_hit = 0, t_check_fb = 0, t_fill = 0, t_full_fb = 0, t_total = 0;
    // FP_VERIFY
    long long v_cmp = 0, v_mismatch_plan = 0, v_mismatch_profit = 0, v_mismatch_weight = 0,
              v_mismatch_seed = 0, v_mismatch_eval = 0, v_fb_allpicked = 0;
    double t_full_on_hits = 0, v_max_dt = 0;
} fp;
static inline double fp_now() { return chrono::duration<double>(chrono::steady_clock::now().time_since_epoch()).count(); }

// returns 0 = feasible, 1 = capacity exceeded, 2 = time exceeded
static int allitems_check(const int* tour, int tourLen, long long& W, long long& P, double& t) {
    const double EPSILON = 1e-9;
    const int dest_node = tour[tourLen - 1];
    int prev_st = 0;
    long wsf = 0;
    W = 0; P = 0; t = 0.0;
    for (int i = 0; i < tourLen; ++i) {
        int u = tour[i];
        long long cw = cityW[u];
        if (cw == 0 && u != dest_node) continue;          // not a station
        double speed = maxSpeed - nu * wsf;
        t += distance(prev_st, u) / speed;
        if (t - EPSILON > maxTime) { fp.check_cities += i + 1; return 2; }   // t only grows
        W += cw; P += cityP[u];
        if (W > capacity) { fp.check_cities += i + 1; return 1; }
        wsf = (long)W;
        prev_st = u;
    }
    fp.check_cities += tourLen;
    return 0;
}

#ifdef FP_VERIFY
// independent evaluation of a plan: per-city weight from picked[], station model
static long long fpv_w[MAX_CITIES];
static double plan_time(const int* tour, int tourLen, const bool* picked, long long& W, long long& P) {
    for (int i = 0; i < tourLen; ++i) fpv_w[tour[i]] = 0;
    W = 0; P = 0;
    for (int i = 0; i < tourLen; ++i) {
        int u = tour[i];
        for (int k = cityItemStart[u]; k < cityItemStart[u + 1]; ++k) {
            int j = itemsByCity[k];
            if (picked[j]) { fpv_w[u] += items[j].weight; W += items[j].weight; P += items[j].profit; }
        }
    }
    const int dest_node = tour[tourLen - 1];
    int prev_st = 0; long wsf = 0; double t = 0.0;
    for (int i = 0; i < tourLen; ++i) {
        int u = tour[i];
        if (fpv_w[u] == 0 && u != dest_node) continue;
        t += distance(prev_st, u) / (maxSpeed - nu * wsf);
        wsf += (long)fpv_w[u];
        prev_st = u;
    }
    return t;
}
static Packing fpv_ref;
#endif

Packing pack(const int* tour, int tourLen) {
    const double t0 = fp_now();
    fp.calls++;
#ifndef NO_FASTPATH
    long long W, P; double t_all;
#ifdef FP_VERIFY
    const long seed_in = seed;
#endif
    const int r = allitems_check(tour, tourLen, W, P, t_all);
    const double t1 = fp_now();
    if (r == 0) {
        fp.hits++; fp.t_check_hit += t1 - t0;
        ++g_pack_calls;
        Packing best;
        memset(best.picked, 0, nItems);
        long long n = 0;
        for (int i = 0; i < tourLen; ++i) {
            int u = tour[i];
            for (int k = cityItemStart[u]; k < cityItemStart[u + 1]; ++k) best.picked[itemsByCity[k]] = true;
            n += cityItemStart[u + 1] - cityItemStart[u];
        }
        best.totalProfit = (long)P;
        best.totalWeight = (long)W;
        for (int a = 0; a < packParams.ptries; ++a) { ran01(&seed); ran01(&seed); ran01(&seed); }
        fp.hit_items += n;
#ifdef STAT_PROF
        pk.calls++; pk.items_avail += n; g_pk_last_avail = (int)n; g_pk_last_sel = (int)n; g_pk_end_tsc = pk_tsc();
#endif
        const double t2 = fp_now();
        fp.t_fill += t2 - t1; fp.t_total += t2 - t0;
#ifdef FP_VERIFY
        {
            const long seed_fast = seed;
            seed = seed_in;
            const double v0 = fp_now();
            fpv_ref = pack_full(tour, tourLen);
            fp.t_full_on_hits += fp_now() - v0;
            --g_pack_calls;                      // the reference call is not a solver call
            fp.v_cmp++;
            if (seed != seed_fast) fp.v_mismatch_seed++;
            if (fpv_ref.totalProfit != best.totalProfit) fp.v_mismatch_profit++;
            if (fpv_ref.totalWeight != best.totalWeight) fp.v_mismatch_weight++;
            if (memcmp(fpv_ref.picked, best.picked, nItems) != 0) fp.v_mismatch_plan++;
            long long Wr, Pr, Wf, Pf;
            const double tr = plan_time(tour, tourLen, fpv_ref.picked, Wr, Pr);
            const double tf = plan_time(tour, tourLen, best.picked, Wf, Pf);
            fp.v_max_dt = max(fp.v_max_dt, max(fabs(tr - tf), fabs(tf - t_all)));
            if (Wf != W || Pf != P || Wr != fpv_ref.totalWeight || Pr != fpv_ref.totalProfit ||
                Wf > capacity || tf - 1e-9 > maxTime)
                fp.v_mismatch_eval++;
            seed = seed_fast;
        }
#endif
        return best;
    }
    fp.fallback++; (r == 1 ? fp.fb_cap : fp.fb_time)++;
    fp.t_check_fb += t1 - t0;
#else
    const double t1 = t0;
#endif
    Packing res = pack_full(tour, tourLen);
    const double t2 = fp_now();
    fp.t_full_fb += t2 - t1; fp.t_total += t2 - t0;
#if defined(FP_VERIFY) && !defined(NO_FASTPATH)
    {   // a fallback where the greedy still took every item = a missed hit
        long long n = 0, sel = 0;
        for (int i = 0; i < tourLen; ++i)
            for (int k = cityItemStart[tour[i]]; k < cityItemStart[tour[i] + 1]; ++k) { n++; sel += res.picked[itemsByCity[k]]; }
        if (sel == n) fp.v_fb_allpicked++;
    }
#endif
    return res;
}

#ifdef SHADOW_VERIFY
struct ShadowVerify {
    long long ants = 0, step_checks = 0, step_mismatch = 0, wp_mismatch = 0, t_mismatch = 0,
              rend_mismatch = 0, check_mismatch = 0, feas_mismatch = 0, cap_invalid = 0;
} g_shv;
#endif
// RWT per-run counters (filled in optional.cpp after construction, before LS)
struct RwtStat {
    long long ants = 0, stop[4] = {0, 0, 0, 0}, mask_steps = 0;
    long long rbin[7] = {0, 0, 0, 0, 0, 0, 0};   // r_end <0.8 | 0.8-1.0 | 1.0-1.05 | 1.05-1.2 | 1.2-1.4 | >=1.4 | cap-invalid
} g_rwt;
void fp_report() {
    printf("[rwt] a=%.3f b=%.3f cap=%d | ants=%lld stop: natural=%lld upper=%lld capacity=%lld mask-exhausted=%lld | "
           "masked kNN steps=%lld | r_end bins <0.8:%lld 0.8-1:%lld 1-1.05:%lld 1.05-1.2:%lld 1.2-1.4:%lld >=1.4:%lld cap-invalid:%lld\n",
           params.rwt_a, params.rwt_b, params.rwt_cap, g_rwt.ants, g_rwt.stop[0], g_rwt.stop[1], g_rwt.stop[2],
           g_rwt.stop[3], g_rwt.mask_steps, g_rwt.rbin[0], g_rwt.rbin[1], g_rwt.rbin[2], g_rwt.rbin[3],
           g_rwt.rbin[4], g_rwt.rbin[5], g_rwt.rbin[6]);
    printf("[rwt-gen] theta=%d adapt=%.3f | final theta*=%.6g b_eff=%.6f updates=%lld\n",
           params.rwt_theta, params.rwt_adapt, g_rwt_theta, g_rwt_b_eff, g_rwt_updates);
#ifdef SHADOW_VERIFY
    printf("[sh] verify: ants=%lld | mid-construction checks=%lld mismatch=%lld | end: W/P mismatch=%lld "
           "t mismatch=%lld r_end mismatch=%lld | vs allitems_check: value mismatch=%lld feasibility mismatch=%lld | "
           "capacity-invalid shadows=%lld\n",
           g_shv.ants, g_shv.step_checks, g_shv.step_mismatch, g_shv.wp_mismatch, g_shv.t_mismatch,
           g_shv.rend_mismatch, g_shv.check_mismatch, g_shv.feas_mismatch, g_shv.cap_invalid);
#endif
#ifdef NO_FASTPATH
    printf("[fp] mode=OFF (baseline: pack_full only)\n");
#elif defined(FP_VERIFY)
    printf("[fp] mode=ON+VERIFY\n");
#else
    printf("[fp] mode=ON\n");
#endif
    printf("[fp] pack() calls=%lld hits=%lld (%.1f %%) fallback=%lld (capacity=%lld time=%lld)\n",
           fp.calls, fp.hits, fp.calls ? 100.0 * fp.hits / fp.calls : 0.0, fp.fallback, fp.fb_cap, fp.fb_time);
    printf("[fp] check time: hits %.4f s, fallbacks %.4f s, cities scanned %lld\n",
           fp.t_check_hit, fp.t_check_fb, fp.check_cities);
    printf("[fp] fill (all-items plan + RNG skip): %.4f s for %lld items\n", fp.t_fill, fp.hit_items);
    printf("[fp] pack_full() time on fallback (or all, if OFF) calls: %.3f s\n", fp.t_full_fb);
    printf("[fp] total pack() time: %.3f s\n", fp.t_total);
#ifdef FP_VERIFY
    printf("[fp] verify: compared=%lld plan_mismatch=%lld profit_mismatch=%lld weight_mismatch=%lld seed_mismatch=%lld "
           "eval_mismatch=%lld max|dt|=%.3g; fallback calls where the greedy still took all items=%lld\n",
           fp.v_cmp, fp.v_mismatch_plan, fp.v_mismatch_profit, fp.v_mismatch_weight, fp.v_mismatch_seed,
           fp.v_mismatch_eval, fp.v_max_dt, fp.v_fb_allpicked);
    printf("[fp] verify: pack_full() on hit routes %.3f s vs fast path (check+fill) %.4f s -> saved on hits %.3f s; "
           "check cost on fallbacks %.4f s; net saved %.3f s\n",
           fp.t_full_on_hits, fp.t_check_hit + fp.t_fill, fp.t_full_on_hits - fp.t_check_hit - fp.t_fill,
           fp.t_check_fb, fp.t_full_on_hits - fp.t_check_hit - fp.t_fill - fp.t_check_fb);
#endif
}
