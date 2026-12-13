// Items for a fixed route: ptries randomized greedy passes (score p^θ / (w^δ D^γ), Polyakovskiy et al. 2015),
// each item kept iff W <= C and T <= maxTime still hold; bit-identical to reference/pack_reference.cpp.
// Speed-ups (README §3–§8): take-everything shortcut; Δt bounds (cheap and Σd/s²) before any exact sweep;
// Fenwick trees over tour positions; O(n) radix sort of the scores.
template <class T> struct Fenwick {
    T* f = nullptr;
    int n = 0, top = 1;   // top = largest power of 2 <= n
    void init(T* storage, int size) { f = storage; n = size; for (top = 1; top * 2 <= n; top *= 2) {} }
    void add(int i, T v) { for (int j = i + 1; j <= n; j += j & -j) f[j] += v; }
    T prefix(int i) const { T s = 0; for (int j = i + 1; j > 0; j -= j & -j) s += f[j]; return s; }
    int kth_one(int k) const {   // 0/1 entries: the position whose prefix count is k
        int j = 0;
        for (int step = top; step > 0; step /= 2)
            if (j + step <= n && f[j + step] < k) k -= f[j += step];
        return j;
    }
};

struct ItemScore {
    double score; int idx;
    bool operator<(const ItemScore& o) const { return score < o.score || (score == o.score && idx < o.idx); }
};

// Order-preserving double -> uint64 (−0.0 becomes +0.0); LSD radix sort, 6 passes of 11 bits, stable,
// skipping passes where every key has the same digit. Same order as std::sort on (score, idx).
static void radix_sort_scores(ItemScore* a, int n) {
    if (n == 0) return;
    constexpr int B = 11, R = 1 << B, P = 6;
    static uint64_t ka[MAX_ITEMS], kb[MAX_ITEMS];
    static int ia[MAX_ITEMS], ib[MAX_ITEMS], count[P][R];
    memset(count, 0, sizeof count);
    for (int i = 0; i < n; ++i) {
        double s = a[i].score == 0.0 ? 0.0 : a[i].score;
        uint64_t b;
        memcpy(&b, &s, 8);
        ka[i] = (b >> 63) ? ~b : (b | 0x8000000000000000ULL);
        ia[i] = a[i].idx;
        for (int p = 0; p < P; ++p) count[p][(ka[i] >> (p * B)) & (R - 1)]++;
    }
    uint64_t *sk = ka, *dk = kb;
    int *si = ia, *di = ib;
    for (int p = 0; p < P; ++p) {
        int* start = count[p];
        int r = 0;
        while (!start[r]) ++r;
        if (start[r] == n) continue;
        for (int q = 0, sum = 0; q < R; ++q) { const int c = start[q]; start[q] = sum; sum += c; }
        for (int i = 0; i < n; ++i) {
            const int pos = start[(sk[i] >> (p * B)) & (R - 1)]++;
            dk[pos] = sk[i]; di[pos] = si[i];
        }
        swap(sk, dk); swap(si, di);
    }
    for (int i = 0; i < n; ++i) {
        uint64_t b = (sk[i] >> 63) ? (sk[i] & 0x7FFFFFFFFFFFFFFFULL) : ~sk[i];
        memcpy(&a[i].score, &b, 8);
        a[i].idx = si[i];
    }
}

struct Packing {
    bool picked[MAX_ITEMS];
    long totalWeight = 0, totalProfit = 0;
};
int pack_ptries = 20;   // --ptries (ACOinit)

int itemsByCity[MAX_ITEMS], cityItemStart[MAX_CITIES + 1];   // items of city c: itemsByCity[cityItemStart[c] .. [c+1])
int cityIdToNodeIdx[MAX_CITIES];
long long cityW[MAX_CITIES], cityP[MAX_CITIES];
double nu;                                                    // speed loss per unit of weight
static bool useLogScore = false;                              // all p, w > 0: compare log-scores (no pow)
static double logProfit[MAX_ITEMS], logWeight[MAX_ITEMS];

void packInit() {
    static int count[MAX_CITIES];
    for (long i = 0; i < nCities; ++i) cityIdToNodeIdx[nodes[i].id] = (int)i, count[i] = 0, cityW[i] = cityP[i] = 0;
    for (long k = 0; k < nItems; ++k) {
        const int c = cityIdToNodeIdx[items[k].city];
        count[c]++; cityW[c] += items[k].weight; cityP[c] += items[k].profit;
    }
    for (long i = 0; i < nCities; ++i) cityItemStart[i + 1] = cityItemStart[i] + count[i], count[i] = cityItemStart[i];
    for (long k = 0; k < nItems; ++k) itemsByCity[count[cityIdToNodeIdx[items[k].city]]++] = (int)k;
    nu = (maxSpeed - minSpeed) / capacity;
    useLogScore = all_of(items, items + nItems, [](const Item& it) { return it.profit > 0 && it.weight > 0; });
    if (useLogScore)
        for (long k = 0; k < nItems; ++k) logProfit[k] = log((double)items[k].profit), logWeight[k] = log((double)items[k].weight);
}

// ---- route data (one pack call) and item scores ----
static bool in_tour[MAX_CITIES];
static int tour_pos[MAX_CITIES], dist_to_dest[MAX_CITIES], tour_items[MAX_ITEMS];
static double dist_along[MAX_CITIES], log_d_end[MAX_CITIES], pow_d_end[MAX_CITIES];
static ItemScore item_scores[MAX_ITEMS];

// E13b (--pack-ref): when pack_ref_mark is set, item j is scored with p~ = p + mu (in the reference plan) or
// p - mu (not in it), and items with p~ <= 0 are not tried; the reported profit stays p. Off: unchanged.
const bool* pack_ref_mark = nullptr;
double pack_ref_mu = 0;

static int prepare_route(const int* tour, int L, double& route_length) {
    double along = 0.0;
    for (int i = 0; i < L; ++i) {
        const int u = tour[i];
        in_tour[u] = true; tour_pos[u] = i; dist_to_dest[u] = distance(u, tour[L - 1]);
        dist_along[u] = along;
        if (i + 1 < L) along += distance(u, tour[i + 1]);
    }
    route_length = along;
    int n = 0;
    for (int j = 0; j < nItems; ++j) if (in_tour[cityIdToNodeIdx[items[j].city]]) tour_items[n++] = j;
    if (useLogScore) for (int i = 0; i < L; ++i) log_d_end[tour[i]] = log(max(route_length - dist_along[tour[i]], 1e-12));
    return n;
}

static void score_and_sort_items(const int* tour, int L, int n, double len, double th, double de, double ga) {
    if (!useLogScore) for (int i = 0; i < L; ++i) pow_d_end[tour[i]] = pow(max(len - dist_along[tour[i]], 1e-12), ga);
    if (pack_ref_mark) {
        for (int it = 0; it < n; ++it) {
            const int j = tour_items[it], c = cityIdToNodeIdx[items[j].city];
            const double pt = (double)items[j].profit + (pack_ref_mark[j] ? pack_ref_mu : -pack_ref_mu);
            const double ld = log(max(len - dist_along[c], 1e-12));
            item_scores[it] = {de * log(max((double)items[j].weight, 1e-12)) + ga * ld - th * log(pt), j};
        }
        radix_sort_scores(item_scores, n);
        return;
    }
    for (int it = 0; it < n; ++it) {
        const int j = tour_items[it], c = cityIdToNodeIdx[items[j].city];
        item_scores[it] = {useLogScore ? de * logWeight[j] + ga * log_d_end[c] - th * logProfit[j]
                                       : -pow((double)items[j].profit, th) / (pow((double)items[j].weight, de) * pow_d_end[c]), j};
    }
    radix_sort_scores(item_scores, n);
}

// ---- station route: everything is stored at the tour position q of a station ----
static int station_prev[MAX_CITIES], station_next[MAX_CITIES], seg_len[MAX_CITIES], fen_count_arr[MAX_CITIES + 2];
static long load_at[MAX_CITIES], load_after[MAX_CITIES], new_load_after[MAX_CITIES];
static double time_after[MAX_CITIES], new_time_after[MAX_CITIES], seg_speed[MAX_CITIES], seg_A[MAX_CITIES], fen_A_arr[MAX_CITIES + 2];
static long long fen_len_arr[MAX_CITIES + 2], fen_load_arr[MAX_CITIES + 2];
const double TIME_EPS = 1e-9;

struct Candidate {
    int item, city, pos;
    long w;
    bool new_station;
    int prev_pos = -1, next_pos = -1, d_in = 0, d_out = 0, d_old = 0, detour = 0;
    long long len_after = 0;   // total length after pos
};

struct StationRoute {
    const int* tour = nullptr;
    int L = 0, dest = 0, head = 0, first_stale = INT_MAX;   // time_after/load_after valid only before first_stale
    Fenwick<long long> fen_len, fen_load;
    Fenwick<int> fen_count;
    Fenwick<double> fen_A;                                  // Σ d/v² at the last rebuild_A
    long long len_total = 0;
    long load_since_A = 0;
    double time_exact = 0, time_lo = 0, time_hi = 0, SAFE = 0, REJ = 0, A_total = 0, slowest = 0;

    void start(const int* t, int L_) {
        tour = t; L = L_; dest = tour[L - 1]; head = L - 1;
        fen_len.init(fen_len_arr, L); fen_load.init(fen_load_arr, L); fen_count.init(fen_count_arr, L); fen_A.init(fen_A_arr, L);
        station_prev[head] = station_next[head] = -1;
        seg_len[head] = distance(0, dest);
        time_exact = time_hi = time_lo = time_after[head] = distance(0, dest) * (1.0 / maxSpeed);
        load_after[head] = 0;
        fen_len.add(head, seg_len[head]); fen_count.add(head, 1);
        len_total = seg_len[head];
        first_stale = INT_MAX;
        SAFE = maxTime * (1.0 - 1e-9); REJ = maxTime * (1.0 + 1e-9) + TIME_EPS;
        A_total = 0; slowest = maxSpeed; load_since_A = 0;
        rebuild_A();
    }
    void finish() {   // zero the Fenwicks and load_at at the stations only
        for (int q = head; q >= 0; q = station_next[q]) {
            fen_len.add(q, -(long long)seg_len[q]); fen_load.add(q, -(long long)load_at[tour[q]]); fen_count.add(q, -1);
        }
        for (int q = head; q >= 0; q = station_next[q]) load_at[tour[q]] = 0;
    }

    Candidate locate(int j) const {
        Candidate c;
        c.item = j; c.w = items[j].weight; c.city = cityIdToNodeIdx[items[j].city]; c.pos = tour_pos[c.city];
        c.new_station = load_at[c.city] == 0 && c.city != dest;
        c.len_after = len_total - fen_len.prefix(c.pos);
        if (c.new_station) {
            const int before = fen_count.prefix(c.pos - 1);
            c.prev_pos = before == 0 ? -1 : fen_count.kth_one(before);
            c.next_pos = fen_count.kth_one(before + 1);
            c.d_in = distance(c.prev_pos < 0 ? 0 : tour[c.prev_pos], c.city);
            c.d_out = distance(c.city, tour[c.next_pos]);
            c.d_old = seg_len[c.next_pos];
            c.detour = c.d_in + c.d_out - c.d_old;
            c.len_after += -c.d_old + c.d_out;
        }
        return c;
    }
    // Δt at constant speed v: detour / v + ν w D_after / v²; lower bound with v at pos, upper with the final load
    static double cheap(const Candidate& c, double load) {
        const double v = maxSpeed - nu * load;
        return c.detour / v + nu * (double)c.w * (double)c.len_after / (v * v);
    }
    void rebuild_A() {
        pack_stats.rebuild_n++; pack_stats.rebuild_len += L;
        fill(fen_A.f + 1, fen_A.f + L + 1, 0.0);
        long load = 0; A_total = 0;
        for (int q = head; q >= 0; q = station_next[q]) {
            const double v = maxSpeed - nu * load;
            seg_speed[q] = v; seg_A[q] = seg_len[q] / (v * v);
            fen_A.f[q + 1] = seg_A[q]; A_total += seg_A[q];
            load += load_at[tour[q]];
        }
        for (int i = 1; i <= L; ++i) if (i + (i & -i) <= L) fen_A.f[i + (i & -i)] += fen_A.f[i];
        slowest = maxSpeed - nu * load; load_since_A = 0;
    }
    // Σd/s² bound: speeds moved by at most ν·load_since_A since rebuild_A. False if the item is rejected.
    bool tighten_with_sds(const Candidate& c, double cheap_hi, double& lo, double& hi) const {
        ++pack_stats.sds_n;
        const double sn = c.new_station ? seg_speed[c.next_pos] : 0;
        const double A_after = c.new_station ? A_total - fen_A.prefix(c.next_pos - 1) - seg_A[c.next_pos] + c.d_out / (sn * sn)
                                             : A_total - fen_A.prefix(c.pos);
        const double errA = 1e-12 * A_total;
        const double lo1 = slowest - nu * (double)load_since_A, lo2 = slowest - nu * (double)(load_since_A + c.w);
        const double F = (slowest * slowest) / (lo1 * lo2);
        double g_lo = 0, g_hi = 0;
        if (c.new_station) {
            const double sl = sn - nu * (double)load_since_A;
            g_lo = c.detour / (c.detour >= 0 ? sn : sl); g_hi = c.detour / (c.detour >= 0 ? sl : sn);
        }
        const double nw = nu * (double)c.w;
        const double lo2b = g_lo + nw * max(0.0, A_after - errA), hi2 = (g_hi + nw * (A_after + errA) * F) * (1.0 + 1e-12) + 1e-12;
        if (time_lo + lo2b > REJ) { ++pack_stats.lb2_skip; return false; }
        hi = min(cheap_hi, hi2); lo = max(lo, lo2b);
        return true;
    }
    void refresh_times() {
        pack_stats.recomp_n++;
        const int pv = station_prev[first_stale];
        double t = pv < 0 ? 0.0 : time_after[pv];
        long load = pv < 0 ? 0 : load_after[pv];
        for (int q = first_stale; q >= 0; q = station_next[q]) {
            ++pack_stats.recomp_len;
            t += seg_len[q] / (maxSpeed - nu * load);
            load += load_at[tour[q]];
            time_after[q] = t; load_after[q] = load;
        }
        time_exact = time_hi = time_lo = t;
        first_stale = INT_MAX;
    }
    void link(const Candidate& c, bool on) {   // insert (on) or remove station c.pos between prev_pos and next_pos
        const int p = on ? c.pos : c.next_pos;
        if (on) station_prev[p] = c.prev_pos, station_next[p] = c.next_pos;
        station_prev[c.next_pos] = on ? p : c.prev_pos;
        if (c.prev_pos < 0) head = p; else station_next[c.prev_pos] = p;
        if (on) seg_len[p] = c.d_in;
        seg_len[c.next_pos] = on ? c.d_out : c.d_old;
        fen_count.add(c.pos, on ? 1 : -1);
    }
    bool exact_check(const Candidate& c) {   // after link + load_at; on success store the new times
        pack_stats.exact_n++;
        const int p = c.pos, pv = c.prev_pos;
        double t = c.new_station ? (pv < 0 ? 0.0 : time_after[pv]) : time_after[p];
        long load = c.new_station ? (pv < 0 ? 0 : load_after[pv]) : load_after[p] + c.w;
        const int s = c.new_station ? p : station_next[p];
        for (int q = s; q >= 0; q = station_next[q]) {
            ++pack_stats.exact_len;
            t += seg_len[q] / (maxSpeed - nu * load);
            // T <= maxTime (thop_check.py); the delay over the old schedule only grows along the tour
            if (t > maxTime || (q != p && time_exact + (t - time_after[q]) > REJ)) { ++pack_stats.exact_rej; return false; }
            load += load_at[tour[q]];
            new_time_after[q] = t; new_load_after[q] = load;
        }
        ++pack_stats.exact_acc;
        time_exact = time_hi = time_lo = t;
        if (!c.new_station) load_after[p] += c.w;
        for (int q = s; q >= 0; q = station_next[q]) time_after[q] = new_time_after[q], load_after[q] = new_load_after[q];
        return true;
    }
    void commit(const Candidate& c) {
        fen_load.add(c.pos, c.w);
        if (c.new_station) {   // the segment into next_pos is split; both halves keep the speed of rebuild_A
            const double sn = seg_speed[c.next_pos], a_out = c.d_out / (sn * sn);
            seg_speed[c.pos] = sn; seg_A[c.pos] = c.d_in / (sn * sn);
            fen_A.add(c.pos, seg_A[c.pos]);
            fen_A.add(c.next_pos, a_out - seg_A[c.next_pos]);
            A_total += seg_A[c.pos] + a_out - seg_A[c.next_pos];
            seg_A[c.next_pos] = a_out;
            fen_len.add(c.pos, c.d_in);
            fen_len.add(c.next_pos, (long long)c.d_out - c.d_old);
            len_total += c.d_in + c.d_out - c.d_old;
        }
        load_since_A += c.w;
    }
    bool try_add(int j, long load) {   // load = weight picked so far
        // Static bound (no Fenwick query): c_j = ν w d(city, dest) / vmax² <= lo below, because detour >= 0 and
        // len_after >= d(city, dest) (triangle inequality, kept by CEIL_2D) and v <= vmax; every step is a
        // monotone floating-point operation in the same order as cheap(), so this rejects only items lo rejects.
        const double c_j = nu * (double)items[j].weight * (double)dist_to_dest[cityIdToNodeIdx[items[j].city]] / (maxSpeed * maxSpeed);
        if (time_lo + c_j > maxTime + TIME_EPS) { ++pack_stats.lb_skip; ++pack_stats.static_skip; return false; }
        const Candidate c = locate(j);
        double lo = cheap(c, (double)fen_load.prefix(c.new_station ? c.pos - 1 : c.pos));
        if (time_lo + lo > maxTime + TIME_EPS) { ++pack_stats.lb_skip; return false; }
        const double cheap_hi = cheap(c, (double)(load + c.w));
        double hi = cheap_hi;
        if (time_hi + cheap_hi > SAFE && !tighten_with_sds(c, cheap_hi, lo, hi)) return false;
        bool sure = time_hi + hi <= SAFE;
        if (!sure && first_stale != INT_MAX) {
            refresh_times();
            if (!tighten_with_sds(c, cheap_hi, lo, hi)) return false;
            if (time_hi + hi > SAFE && load_since_A > 0) { rebuild_A(); if (!tighten_with_sds(c, cheap_hi, lo, hi)) return false; }
            sure = time_hi + hi <= SAFE;
        }
        if (!sure && c.detour * (1.0 / maxSpeed) + (c.w * dist_to_dest[c.city]) * (nu / (maxSpeed * maxSpeed)) > maxTime - time_exact + TIME_EPS) {
            ++pack_stats.mindt_skip; return false;
        }
        if (c.new_station) ++pack_stats.new_station, link(c, true);
        load_at[c.city] += c.w;
        bool ok = true;
        if (sure) {
            ++pack_stats.fast;
            time_hi += hi; time_lo += lo;
            first_stale = min(first_stale, c.pos);
        } else ok = exact_check(c);
        if (ok) { commit(c); return true; }
        load_at[c.city] -= c.w;
        if (c.new_station) link(c, false);
        return false;
    }
};

static int picked_items[MAX_ITEMS], best_picked_items[MAX_ITEMS];

static Packing greedy_pack(const int* tour, int L) {
    static StationRoute route;
    ++pack_stats.greedy_calls;
    double len;
    int n = prepare_route(tour, L, len);
    if (pack_ref_mark) {   // drop items whose shifted profit is not positive
        int m = 0;
        for (int i = 0; i < n; ++i) {
            const int j = tour_items[i];
            if ((double)items[j].profit + (pack_ref_mark[j] ? pack_ref_mu : -pack_ref_mu) > 0) tour_items[m++] = j;
        }
        n = m;
    }
    pack_stats.items_avail += n;
    long best_p = 0, best_w = 0;
    int best_n = 0;
    for (int attempt = 0; attempt < pack_ptries; attempt++) {
        ++pack_stats.attempts;
        double th = ran01(&seed), de = ran01(&seed), ga = ran01(&seed);
        const double sum = th + de + ga;
        score_and_sort_items(tour, L, n, len, th / sum, de / sum, ga / sum);
        route.start(tour, L);
        long P = 0, W = 0;
        int np = 0;
        for (int k = 0; k < n; ++k) {
            const int j = item_scores[k].idx;
            if (W + items[j].weight > capacity) { ++pack_stats.cap_skip; continue; }
            ++pack_stats.tried;
            if (!route.try_add(j, W)) continue;
            ++pack_stats.accepted;
            P += items[j].profit; W += items[j].weight; picked_items[np++] = j;
        }
        route.finish();
        if (P > best_p) best_p = P, best_w = W, best_n = np, memcpy(best_picked_items, picked_items, np * sizeof(int));
    }
    for (int i = 0; i < L; ++i) in_tour[tour[i]] = false;
    Packing plan;
    memset(plan.picked, 0, nItems);
    for (int q = 0; q < best_n; ++q) plan.picked[best_picked_items[q]] = true;
    plan.totalProfit = best_p; plan.totalWeight = best_w;
    return plan;
}

// Take-everything shortcut: if all items of the route fit (W <= C, T <= maxTime), that plan is optimal and
// greedy_pack would return it too (subsets of a feasible set are feasible: triangle inequality). The RNG
// still advances by 3·ptries draws. Returns 0 = fits, 1 = over capacity, 2 = too late.
static int fits_if_take_everything(const int* tour, int L, long long& W, long long& P) {
    int prev = 0;
    W = P = 0;
    double t = 0.0;
    for (int i = 0; i < L; ++i) {
        const int u = tour[i];
        if (cityW[u] == 0 && u != tour[L - 1]) continue;
        t += distance(prev, u) / (maxSpeed - nu * (long)W);
        if (t > maxTime) { pack_stats.fp_check_cities += i + 1; return 2; }
        W += cityW[u]; P += cityP[u];
        if (W > capacity) { pack_stats.fp_check_cities += i + 1; return 1; }
        prev = u;
    }
    pack_stats.fp_check_cities += L;
    return 0;
}

static Packing take_everything(const int* tour, int L, long long W, long long P) {
    Packing plan;
    memset(plan.picked, 0, nItems);
    for (int i = 0; i < L; ++i)
        for (int k = cityItemStart[tour[i]]; k < cityItemStart[tour[i] + 1]; ++k) plan.picked[itemsByCity[k]] = true, ++pack_stats.fp_hit_items;
    plan.totalProfit = (long)P; plan.totalWeight = (long)W;
    for (int a = 0; a < 3 * pack_ptries; ++a) ran01(&seed);
    return plan;
}

Packing pack_items(const int* tour, int L) {
    ++pack_stats.calls;
    long long W, P;
    const int r = fits_if_take_everything(tour, L, W, P);
    if (r == 0) { ++pack_stats.fp_hits; return take_everything(tour, L, W, P); }
    ++pack_stats.fp_fallback;
    ++(r == 1 ? pack_stats.fp_fb_cap : pack_stats.fp_fb_time);
    return greedy_pack(tour, L);
}
