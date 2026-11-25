#include <bits/stdc++.h>
using namespace std;

// Testing-only hooks. With PACK_TRACE undefined every macro expands to nothing,
// so production code and RNG consumption are unchanged.
#ifdef PACK_TRACE
void packTraceAttempt(int attempt, double theta, double delta, double gamma);
void packTraceDecision(int attempt, int item, int rank, double score,
                       int accepted, int reason, int oracleFeasible,
                       double totalWeight, double totalProfit,
                       double totalTime, int numActive,
                       const int* tour, const int* activeIdx);
void packTraceEnd(int64_t profit, int64_t weight, int pickedCount);
#define PACK_ATTEMPT(a,t,d,g) packTraceAttempt(a,t,d,g)
#define PACK_DECISION(a,j,k,s,acc,r,of,tw,tp,tt,na,tour,act) \
        packTraceDecision(a,j,k,s,acc,r,of,tw,tp,tt,na,tour,act)
#define PACK_END(p,w,c) packTraceEnd(p,w,c)
#else
#define PACK_ATTEMPT(a,t,d,g) ((void)0)
#define PACK_DECISION(a,j,k,s,acc,r,of,tw,tp,tt,na,tour,act) ((void)0)
#define PACK_END(p,w,c) ((void)0)
#endif

// reference to https://cs.adelaide.edu.au/~optlog/research/ttp/2015gecco-ttp.pdf

struct Packing {
    bool picked[MAX_ITEMS];
    int64_t totalWeight = 0, totalProfit = 0;
#ifdef LAG_CHECK
    // Test oracle (implement_lagrangian.md, test R3): route time of the
    // returned packing as measured by pack()'s own sweep (default flags).
    double totalTime = 0.0;
#endif
};

struct PackParameter {
    int ptries = 20;
    int logscore = 1;  // 0 = baseline pow score, 1 = log-space score
    int sparse = 1;    // 0 = memcpy nItems, 1 = store picked indices only
    int edgecache = 1; // 0 = distance() in sweep, 1 = cached active-station gaps
    int csr = 0;       // 0 = scan all nItems, 1 = walk CSR buckets per tour city
    int bounds = 0;    // 0 = off, 1 = LB/UB filtering for already-active stations
    int interval = 0;  // 0 = reject-only (A1); 1 = accept-by-bound (A2)
    int lazySuffix = 0;// 0 = rebuild suffix after accepted insertion, 1 = on demand
    // Phase B (changes the heuristic): consider only the top-L items by score.
    // 0 = full sort (baseline); >= 1 = absolute L; (0,1) = fraction of tour items.
    double topL = 0.0;
    // Active-route suffix distance for LB/UB: 0 = suffixActive array (eager or
    // lazy rebuild), 1 = Fenwick tree over original tour positions. Only has an
    // effect when bounds && edgecache; same decisions either way.
    int fenwickDistance = 0;
} packParams;

// itemsAtCity via CSR (sorted-by-city flat layout)
int itemsByCity[MAX_ITEMS];          // item indices, grouped by city
int cityItemStart[MAX_CITIES + 1];   // start offset per city (exclusive end at +1)
// City IDs are 1-based; size the map by the ID domain, NOT by the node count.
vector<int> cityIdToNodeIdx;
static bool itemCityValid[MAX_ITEMS];

double nu;
static bool useLogScore = false;
static double logProfit[MAX_ITEMS], logWeight[MAX_ITEMS];
static double log_d_end[MAX_CITIES];
static int best_picked_idx[MAX_ITEMS];

// Active-station edge cache. gap[s] = d(A[s], A[s+1]); the edge entering A[s]
// is (s == 0) ? head_gap : gap[s-1]. active_indices has K entries, gap has K-1.
static int active_gap[MAX_CITIES];
static int head_gap = 0, d_prev_node = 0, d_node_next = 0,
           d_prev_next = 0, oldK = 0;
static bool station_active[MAX_CITIES];

#ifdef PACK_DEBUG
static void assert_gaps(const int* tour, int num_active,
                        const int* active_indices,
                        const int* active_gap, int head_gap) {
    assert(head_gap == distance(0, tour[active_indices[0]]));
    for (int s = 0; s < num_active - 1; ++s)
        assert(active_gap[s] == distance(tour[active_indices[s]],
                                         tour[active_indices[s + 1]]));
}
#endif

void packInit() {
    log_debug("packing: initializing packing structures");
    log_debug("packing: nCities=", nCities, ", nItems=", nItems,
         ", capacity=", capacity, ", minSpeed=", minSpeed,
         ", maxSpeed=", maxSpeed);

    // ---- city-ID map: domain comes ONLY from nodes[] ----
    int maxCityId = 0;
    for (long i = 0; i < nCities; ++i) {
        if (nodes[i].id < 0)
            throw runtime_error("packInit: negative city ID in nodes[]");
        maxCityId = max(maxCityId, (int)nodes[i].id);
    }
    cityIdToNodeIdx.assign((size_t)maxCityId + 1, -1);
    for (long i = 0; i < nCities; ++i) {
        int id = (int)nodes[i].id;
        if (cityIdToNodeIdx[id] != -1)
            throw runtime_error("packInit: duplicate city ID in nodes[]");
        cityIdToNodeIdx[id] = (int)i;
    }
    // Items referencing a non-existent city are skipped (never index the map
    // with an out-of-domain ID — that would allocate/read far out of bounds).
    int skipped = 0;
    for (long k = 0; k < nItems; ++k) {
        int id = (int)items[k].city;
        itemCityValid[k] = (id >= 0 && id < (int)cityIdToNodeIdx.size()
                           && cityIdToNodeIdx[id] != -1);
        if (!itemCityValid[k]) skipped++;
    }
    if (skipped) log_debug("packing: skipped ", skipped,
                           " items with invalid city ID");

    // build itemsAtCity (CSR): count per city, prefix-sum, fill
    static int count[MAX_CITIES];
    for (long i = 0; i < nCities; ++i) count[i] = 0;
    for (long k = 0; k < nItems; ++k) {
        if (!itemCityValid[k]) continue;
        int nodeIdx = cityIdToNodeIdx[(int)items[k].city];
        count[nodeIdx]++;
    }
    cityItemStart[0] = 0;
    for (long i = 0; i < nCities; ++i)
        cityItemStart[i + 1] = cityItemStart[i] + count[i];

    for (long i = 0; i < nCities; ++i) count[i] = cityItemStart[i];
    for (long k = 0; k < nItems; ++k) {
        if (!itemCityValid[k]) continue;
        int nodeIdx = cityIdToNodeIdx[(int)items[k].city];
        itemsByCity[count[nodeIdx]++] = (int)k;
    }

    // --- speed / capacity constants for evaluate() ---
    nu = (maxSpeed - minSpeed) / capacity;   // ν = speed decay per unit weight

    // Log-score is only equivalent when profit > 0 and weight > 0.
    useLogScore = (packParams.logscore != 0);
    if (useLogScore) {
        for (long k = 0; k < nItems; ++k) {
            if (items[k].profit <= 0 || items[k].weight <= 0) {
                useLogScore = false;
                log_debug("packing: zero profit/weight found -> log-score disabled");
                break;
            }
        }
    }
    if (useLogScore) {
        for (long k = 0; k < nItems; ++k) {
            logProfit[k] = log((double)items[k].profit);
            logWeight[k] = log((double)items[k].weight);
        }
    }
    log_debug("packing: initialized city map and item buckets, logscore=",
              (int)useLogScore);
}

struct ItemScore {
    double score;
    int idx;
    bool operator<(const ItemScore& other) const {
        if (score != other.score) return score < other.score;
        return packParams.csr != 0 ? (idx < other.idx) : false;
    }
};

// Static working buffers for O(N) pack
static bool in_tour[MAX_CITIES];
static int tour_pos[MAX_CITIES];
static double distance_accumulated[MAX_CITIES];
static double pow_d_end[MAX_CITIES];
static int tour_items[MAX_ITEMS];
static ItemScore item_scores[MAX_ITEMS];
static int64_t weight_accumulated[MAX_CITIES];
static bool tmp_packing[MAX_ITEMS];
static int picked_items[MAX_ITEMS];
static int active_indices[MAX_CITIES];
static int station_active_pos[MAX_CITIES];
static double prefix_time[MAX_CITIES];
static int64_t prefix_weight[MAX_CITIES];
static double temp_prefix_time[MAX_CITIES];
static int64_t temp_prefix_weight[MAX_CITIES];

// --- A1/A2 bound-filtering state (all disabled by default) ---
static int64_t suffixActive[MAX_CITIES];
static double epsBound = 0.0, T_lower = 0.0, T_upper = 0.0, T_exact = 0.0;
static bool prefixDirty = false, geometryDirty = false;
static int earliestDirty = MAX_CITIES;
static int64_t cntBoundAccept = 0, cntBoundReject = 0, cntExactEval = 0,
               cntSkippedNew = 0, cntSuffixRebuild = 0;
static int64_t cntTopLSorts = 0, cntTopLTruncated = 0;
static int64_t cntFenwickUpdates = 0, cntFenwickQueries = 0,
               cntNewStationAccept = 0, cntNewStationReject = 0,
               cntExistingAttempts = 0;

// ---------------------------------------------------------------------------
// Optional timers. Production builds compile every PACK_T* macro to nothing.
//   -DPACK_OPTIMER_TOTAL : only total pack() time (unbiased wall-clock A/B)
//   -DPACK_OPTIMER       : total + op-level (suffix rebuild, Fenwick
//                          update/query). Op timers add ~20-40 cycles per
//                          timed op, so use them for breakdown, not for A/B.
#if defined(PACK_OPTIMER) || defined(PACK_OPTIMER_TOTAL)
#include <x86intrin.h>
static uint64_t tPackCycles = 0, tSuffixRebuildCycles = 0,
                tFenwickUpdateCycles = 0, tFenwickQueryCycles = 0;
#define PACK_TOTAL_START(v) const uint64_t v = __rdtsc()
#define PACK_TOTAL_STOP(v, acc) (acc += __rdtsc() - (v))
#else
#define PACK_TOTAL_START(v) ((void)0)
#define PACK_TOTAL_STOP(v, acc) ((void)0)
#endif
#ifdef PACK_OPTIMER
#define PACK_TSTART(v) const uint64_t v = __rdtsc()
#define PACK_TSTOP(v, acc) (acc += __rdtsc() - (v))
#else
#define PACK_TSTART(v) ((void)0)
#define PACK_TSTOP(v, acc) ((void)0)
#endif

// ---------------------------------------------------------------------------
// Fenwick tree for active-route distance (--fenwick-distance 1).
//
// Index = ORIGINAL tour position (0-based outside, 1-based inside the tree).
// incomingGap[pos] = length of the active-route edge that ENTERS the active
// station at tour position pos; inactive positions contribute 0:
//   incomingGap[active_indices[0]]   = head_gap        (depot -> A[0])
//   incomingGap[active_indices[s+1]] = active_gap[s]   (A[s]  -> A[s+1])
// active_indices is strictly increasing in tour position, so for active
// station u
//   suffixActive[u] = sum active_gap[u..K-2]
//                   = totalActiveDistance - prefixSum(active_indices[u])
// (prefixSum is inclusive: it removes the edge entering u and all before it).
//
// The tree mirrors the COMMITTED route only: it is updated after a new
// station is accepted, never while an insertion is merely being tried, so a
// rejected insertion needs no rollback. Existing-station items do not change
// geometry and never touch it.
//
// Logical reset per attempt is O(1) via epoch stamping: a node whose stamp is
// not the current epoch reads as 0 and is zeroed on its first write.
static int64_t fwBit[MAX_CITIES + 2];
static uint32_t fwStamp[MAX_CITIES + 2];
static uint32_t fwEpoch = 0;
static int fwN = 0;
static int64_t totalActiveDistance = 0;

static inline void fwResetForAttempt(int n) {
    fwN = n;
    if (++fwEpoch == 0) {               // wrapped: stale stamps could collide
        memset(fwStamp, 0, sizeof(fwStamp));
        fwEpoch = 1;
    }
}

static inline void fwAdd(int pos, int64_t delta) {
    for (int i = pos + 1; i <= fwN; i += i & -i) {
        if (fwStamp[i] != fwEpoch) { fwStamp[i] = fwEpoch; fwBit[i] = 0; }
        fwBit[i] += delta;
    }
}

static inline int64_t fwPrefixSum(int pos) {   // inclusive, 0-based pos
    int64_t s = 0;
    for (int i = pos + 1; i > 0; i -= i & -i)
        if (fwStamp[i] == fwEpoch) s += fwBit[i];
    return s;
}

static inline int64_t fenwickSuffix(int tourPos) {
    return totalActiveDistance - fwPrefixSum(tourPos);
}

#ifdef PACK_DEBUG
// Coverage counters for the verification harness (debug builds only).
static int64_t dbgInsHead = 0, dbgInsMid = 0, dbgInsTail = 0,
               dbgNegDelta = 0, dbgZeroGap = 0, dbgFenwickChecks = 0;
static int64_t dbgMaxTotalDistance = 0;

static int64_t exactActiveSuffix(int u, int num_active) {
    int64_t s = 0;
    for (int i = u; i <= num_active - 2; ++i) s += active_gap[i];
    return s;
}

// Invariants 1-3 against the committed active route.
static void fenwickCheckAll(int num_active, const int* active_indices) {
    int64_t total = head_gap;
    for (int i = 0; i <= num_active - 2; ++i) total += active_gap[i];
    assert(totalActiveDistance == total);                       // Inv. 2
    for (int u = 0; u < num_active; ++u) {
        if (u > 0) assert(active_indices[u - 1] < active_indices[u]);
        assert(fenwickSuffix(active_indices[u])
               == exactActiveSuffix(u, num_active));            // Inv. 1
    }
    assert(fenwickSuffix(active_indices[num_active - 1]) == 0); // Inv. 3
    ++dbgFenwickChecks;
}
#endif

// Number of candidates kept by the top-L filter for m scored tour items.
// Returns m when the filter is off or would keep everything.
static inline int topLCount(int m) {
    const double t = packParams.topL;
    if (!(t > 0.0) || m <= 0) return m;
    long long L = (t < 1.0) ? (long long)ceil(t * (double)m) : (long long)t;
    if (L < 1) L = 1;
    return (L < (long long)m) ? (int)L : m;
}

static inline double marginalLB(double q_r, double D, double w) {
    const double loss = nu * w;
    const double a = maxSpeed - nu * q_r;
    const double b = a - loss;
    return loss * D / (a * b);
}

static inline double marginalUB(double q_total, double D, double w) {
    const double loss = nu * w;
    const double a = maxSpeed - nu * q_total;
    const double b = a - loss;
    return loss * D / (a * b);
}

static inline void rebuildSuffixActive(int num_active) {
    PACK_TSTART(t0);
    suffixActive[num_active - 1] = 0;
    for (int i = num_active - 2; i >= 0; --i)
        suffixActive[i] = active_gap[i] + suffixActive[i + 1];
    ++cntSuffixRebuild;
    geometryDirty = false;
    PACK_TSTOP(t0, tSuffixRebuildCycles);
}

static inline void commitExactTime(double newTime) {
    T_exact = newTime;
    T_lower = newTime;
    T_upper = newTime;
    prefixDirty = false;
    earliestDirty = MAX_CITIES;
}

static void rebuildExactPrefixState(const int* tour, int num_active) {
    double tt = head_gap / maxSpeed;
    int64_t cw = 0;
    for (int s = 0; s < num_active; ++s) {
        if (s > 0) tt += active_gap[s - 1] / (maxSpeed - nu * (double)cw);
        cw += weight_accumulated[tour[active_indices[s]]];
        prefix_time[s] = tt;
        prefix_weight[s] = cw;
    }
    commitExactTime(prefix_time[num_active - 1]);
}

// O(N) Knapsack packing evaluation with bit-for-bit equivalence to original.
Packing pack(const int* tour, int tourLen) {
    PACK_TOTAL_START(tPackStart);
    PROF_START(tPkSetup);
    PROF_ADD(C_PACK_CALLS, 1);
    PROF_ADD(C_PACK_TOURLEN, tourLen);
    Packing best;
    memset(best.picked, 0, (size_t)max<long>(0, nItems));

    int dest_node = tour[tourLen - 1];
    for (int i = 0; i < tourLen; ++i) {
        int u = tour[i];
        in_tour[u] = true;
        tour_pos[u] = i;
    }

    double total_distance = 0.0;
    for (int i = 0; i < tourLen - 1; ++i) {
        distance_accumulated[tour[i]] = total_distance;
        total_distance += distance(tour[i], tour[i + 1]);
    }
    distance_accumulated[tour[tourLen - 1]] = total_distance;
    const double end_dist = total_distance;

    int dest_head_gap = 0;
    if (packParams.edgecache != 0) dest_head_gap = distance(0, dest_node);

    // log(d_end) is constant for the whole pack() call (tour fixed here).
    if (useLogScore) {
        for (int i = 0; i < tourLen; ++i) {
            int u = tour[i];
            double d_end = max(end_dist - distance_accumulated[u], 1e-12);
            log_d_end[u] = log(d_end);
        }
    }

    // Tour-Items Pre-filtering
    int tour_items_count = 0;
    if (packParams.csr != 0) {
        // CSR walk: skip duplicate cities (baseline in_tour[] is a boolean).
        static int seen_stamp[MAX_CITIES], cur_stamp = 0;
        if (++cur_stamp == INT_MAX) {
            memset(seen_stamp, 0, sizeof(seen_stamp));
            cur_stamp = 1;
        }
        for (int i = 0; i < tourLen; ++i) {
            int u = tour[i];
            if (seen_stamp[u] == cur_stamp) continue;
            seen_stamp[u] = cur_stamp;
            int b = cityItemStart[u], e = cityItemStart[u + 1];
            for (int t = b; t < e; ++t) tour_items[tour_items_count++] = itemsByCity[t];
        }
    } else {
        for (int j = 0; j < nItems; ++j) {
            if (!itemCityValid[j]) continue;
            int node = cityIdToNodeIdx[(int)items[j].city];
            if (in_tour[node]) {
                tour_items[tour_items_count++] = j;
            }
        }
    }

    int64_t best_profit = 0;
#ifdef LAG_CHECK
    double lagBestTime = (double)distance(0, dest_node) * (1.0 / maxSpeed);   // empty packing
#endif
    int best_picked_cnt = 0;       // reset EVERY call (must not leak between calls)
    int64_t best_total_weight = 0;
    const double EPSILON = 1e-9;
    const double inv_vmax = 1.0 / maxSpeed;
    epsBound = 1e-7 * max(1.0, maxTime);
    // Bound machinery needs the edge cache; Fenwick is only a different index
    // for the bound's suffix distance, so it is maintained only when a
    // consumer (the bound branch) exists.
    const bool bndOn = packParams.bounds != 0 && packParams.edgecache != 0;
    const bool useFenwick = bndOn && packParams.fenwickDistance != 0;

    PROF_STOP(tPkSetup, P_PK_SETUP);
    PROF_ADD(C_PACK_TOURITEMS, tour_items_count);
    for (int attempt = 0; attempt < packParams.ptries; attempt++) {
        PROF_START(tPkScore);
        // random θ δ γ (identical RNG sequence)
        double theta = ran01(&seed);
        double delta = ran01(&seed);
        double gamma = ran01(&seed);
        double sum = theta + delta + gamma;
        if (sum > 0.0) {
            theta /= sum; delta /= sum; gamma /= sum;
        } else {
            theta = delta = gamma = 1.0 / 3.0;
        }
        PACK_ATTEMPT(attempt, theta, delta, gamma);

        // Precompute pow(d_end, gamma) once per tour city (baseline path only)
        if (!useLogScore) {
            for (int i = 0; i < tourLen; ++i) {
                int u = tour[i];
                double d_end = max(end_dist - distance_accumulated[u], 1e-12);
                pow_d_end[u] = pow(d_end, gamma);
            }
        }

        int valid_items_count = tour_items_count;
        for (int it = 0; it < tour_items_count; ++it) {
            int j = tour_items[it];
            if (!itemCityValid[j]) continue;
            int node = cityIdToNodeIdx[(int)items[j].city];
            double s;
            if (useLogScore) {
                // key = δ·log w + γ·log D − θ·log p; sorting key ascending
                // reproduces the baseline sort of s = -exp(-key).
                s = delta * logWeight[j] + gamma * log_d_end[node]
                  - theta * logProfit[j];
            } else {
                if (items[j].profit == 0 && items[j].weight == 0) {
                    s = numeric_limits<double>::infinity();   // deterministic last
                } else {
                    s = -pow((double)items[j].profit, theta) /
                        (pow((double)items[j].weight, delta) * pow_d_end[node]);
                }
                if (std::isnan(s)) s = numeric_limits<double>::infinity();
            }
            item_scores[it] = {s, j};
        }
        // Phase B: with top-L active, select the L best keys in average O(m)
        // and sort only those (O(m + L log L)). Items outside the top-L are
        // never offered to the greedy loop, so this is NOT equivalent to the
        // full greedy. When L >= m the baseline full sort runs unchanged.
        PROF_STOP(tPkScore, P_PK_SCORE);
        PROF_START(tPkSort);
        const int L = topLCount(valid_items_count);
        if (L < valid_items_count) {
            nth_element(item_scores, item_scores + L,
                        item_scores + valid_items_count);
            sort(item_scores, item_scores + L);
            ++cntTopLSorts;
            cntTopLTruncated += valid_items_count - L;
            valid_items_count = L;
        } else {
            sort(item_scores, item_scores + valid_items_count);
        }
        PROF_STOP(tPkSort, P_PK_SORT);
        PROF_START(tPkGreedy);
        PROF_ADD(C_PACK_ITEMS_TRIED, valid_items_count);

        int64_t total_weight = 0, total_profit = 0;
        int num_picked = 0;

        // Active stations tracking
        int num_active = 1;
        active_indices[0] = tourLen - 1;
        station_active_pos[dest_node] = 0;
        if (packParams.edgecache != 0) {
            oldK = 1;
            head_gap = dest_head_gap;   // mutable: MUST be restored every attempt
            station_active[dest_node] = true;
        }
        prefix_time[0] = (packParams.edgecache != 0 ? head_gap
                          : distance(0, dest_node)) * inv_vmax;
        prefix_weight[0] = 0;
        suffixActive[0] = 0;
        geometryDirty = false;
        commitExactTime(prefix_time[0]);
        if (useFenwick) {
            // Route = depot -> destination; its only edge enters tour pos
            // tourLen-1 (= active_indices[0]) and has length head_gap.
            PACK_TSTART(tf);
            fwResetForAttempt(tourLen);
            totalActiveDistance = head_gap;
            if (head_gap != 0) { fwAdd(tourLen - 1, head_gap); ++cntFenwickUpdates; }
            PACK_TSTOP(tf, tFenwickUpdateCycles);
#ifdef PACK_DEBUG
            fenwickCheckAll(num_active, active_indices);
#endif
        }
    #ifdef PACK_TRACE
    double current_total_time = prefix_time[0];
#endif

        for (int k = 0; k < valid_items_count; ++k) {
            int j = item_scores[k].idx;
            int64_t w = items[j].weight;
#ifdef PACK_DEBUG
            // Snapshot for Inv. 4/5: only an accepted NEW station may change
            // the Fenwick tree / totalActiveDistance.
            const int64_t dbgFwUpdatesBefore = cntFenwickUpdates;
            const int64_t dbgTotalBefore = totalActiveDistance;
            if (useFenwick && num_active <= 64) fenwickCheckAll(num_active, active_indices);
#endif
            if (total_weight + w > capacity) {
                PACK_DECISION(attempt, j, k, item_scores[k].score, 0, 1, 0,
                              total_weight, total_profit, current_total_time,
                              num_active, tour, active_indices);
                continue;
            }

            int node = cityIdToNodeIdx[(int)items[j].city];
            int p = tour_pos[node];

            bool is_new_station = (packParams.edgecache != 0)
                ? (node != dest_node && !station_active[node])
                : (weight_accumulated[node] == 0 && node != dest_node);
            int insert_pos = 0;
            oldK = num_active;

            if (packParams.bounds && packParams.edgecache && packParams.interval
                && prefixDirty && is_new_station) {
                rebuildExactPrefixState(tour, num_active);
            }

            if (bndOn && !is_new_station) {
                ++cntExistingAttempts;
                int u = station_active_pos[node];
                int64_t Dint;
                if (useFenwick) {
                    PACK_TSTART(tq);
                    Dint = fenwickSuffix(active_indices[u]);
                    PACK_TSTOP(tq, tFenwickQueryCycles);
                    ++cntFenwickQueries;
                } else {
                    if (geometryDirty) rebuildSuffixActive(num_active);
                    Dint = suffixActive[u];
                }
                double D = static_cast<double>(Dint);
#ifdef PACK_DEBUG
                assert(u >= 0 && u < num_active && tour[active_indices[u]] == node);
                assert(Dint == exactActiveSuffix(u, num_active));   // Inv. 1 at use
                if (u == num_active - 1) assert(Dint == 0);         // Inv. 3
                assert(D >= 0.0 && w <= capacity - total_weight);
                if (!packParams.interval) assert(!prefixDirty);
#endif
                if (D > 0.0) {
                    double q_r = prefix_weight[u];
                    double LB = marginalLB(q_r, D, (double)w);
                    if (!packParams.interval) {
                        if (T_exact + LB > maxTime + epsBound) {
                            ++cntBoundReject;
                            PACK_DECISION(attempt, j, k, item_scores[k].score, 0, 5, 0,
                                          total_weight, total_profit, current_total_time,
                                          num_active, tour, active_indices);
                            continue;
                        }
                    } else {
                        double UB = marginalUB((double)total_weight, D, (double)w);
                        if (T_upper + UB <= maxTime - epsBound) {
                            ++cntBoundAccept;
                            weight_accumulated[node] += w;
                            total_weight += w;
                            total_profit += items[j].profit;
                            tmp_packing[j] = true;
                            picked_items[num_picked++] = j;
                            prefixDirty = true;
                            earliestDirty = min(earliestDirty, u);
                            T_lower += LB;
                            T_upper += UB;
                            PACK_DECISION(attempt, j, k, item_scores[k].score, 1, 6, 0,
                                          total_weight, total_profit, current_total_time,
                                          num_active, tour, active_indices);
                            continue;
                        }
                        if (T_lower + LB > maxTime + epsBound) {
                            ++cntBoundReject;
                            PACK_DECISION(attempt, j, k, item_scores[k].score, 0, 5, 0,
                                          total_weight, total_profit, current_total_time,
                                          num_active, tour, active_indices);
                            continue;
                        }
                    }
                }
                // D == 0 or inconclusive: fall through to baseline exact path,
                // which reads prefix_time/prefix_weight -> materialize first.
                // (Must cover D == 0 too: a destination item after a
                // bound-accept would otherwise commit a stale, too-small
                // T_exact/T_upper and enable false bound-accepts later.)
                if (packParams.interval && prefixDirty)
                    rebuildExactPrefixState(tour, num_active);
            } else if (packParams.bounds && packParams.edgecache) {
                ++cntSkippedNew;
            }

#ifdef ESACO_PROF
            uint64_t tPkShift = __rdtsc();
            if (is_new_station) { PROF_ADD(C_PACK_NEWSTATION, 1); PROF_ADD(C_PACK_SHIFT_STEPS, num_active); }
#endif
            if (is_new_station) {
                while (insert_pos < num_active - 1 && active_indices[insert_pos] < p) {
                    insert_pos++;
                }

                // Neighbour distances are needed only by the edge cache.
                if (packParams.edgecache != 0) {
                    int prev_st = (insert_pos == 0) ? 0 : tour[active_indices[insert_pos - 1]];
                    int next_st = tour[active_indices[insert_pos]];
                    d_prev_node = distance(prev_st, node);
                    d_node_next = distance(node, next_st);
                    d_prev_next = (insert_pos == 0) ? head_gap : active_gap[insert_pos - 1];
                }

                if (packParams.edgecache != 0) {
                    for (int s = oldK - 1; s > insert_pos; --s)
                        active_gap[s] = active_gap[s - 1];
                }
                for (int s = num_active; s > insert_pos; --s) {
                    active_indices[s] = active_indices[s - 1];
                    station_active_pos[tour[active_indices[s]]] = s;
                }
                active_indices[insert_pos] = p;
                station_active_pos[node] = insert_pos;
                if (packParams.edgecache != 0) {
                    station_active[node] = true;
                    active_gap[insert_pos] = d_node_next;
                    if (insert_pos == 0) head_gap = d_prev_node;
                    else active_gap[insert_pos - 1] = d_prev_node;
#ifdef PACK_DEBUG
                    assert_gaps(tour, num_active + 1, active_indices, active_gap, head_gap);
#endif
                }
                num_active++;
            } else {
                insert_pos = station_active_pos[node];
            }
            PROF_STOP(tPkShift, P_PK_SHIFT);

            weight_accumulated[node] += w;

            // Prefix Time & Weight Caching (Suffix Sweep)
#ifdef PACK_DEBUG
            assert(!prefixDirty);   // exact path must never read stale prefix_*
#endif
            if (packParams.bounds && packParams.edgecache) ++cntExactEval;
            bool violate = false;
            double t_time;
            int64_t weight_so_far;
            int prev;
            int start_s;

            if (is_new_station) {
                if (insert_pos == 0) {
                    prev = 0;
                    t_time = 0.0;
                    weight_so_far = 0;
                } else {
                    prev = tour[active_indices[insert_pos - 1]];
                    t_time = prefix_time[insert_pos - 1];
                    weight_so_far = prefix_weight[insert_pos - 1];
                }
                start_s = insert_pos;
            } else {
                prev = node;
                t_time = prefix_time[insert_pos];
                weight_so_far = prefix_weight[insert_pos] + w;
                start_s = insert_pos + 1;
            }

            PROF_START(tPkSweep);
            PROF_ADD(C_PACK_SWEEP_STEPS, num_active - start_s);
            for (int s = start_s; s < num_active; ++s) {
                int curr = tour[active_indices[s]];
                double speed = maxSpeed - nu * weight_so_far;
                double stepDist = (packParams.edgecache != 0)
                                ? (s == 0 ? head_gap : active_gap[s - 1])
                                : distance(prev, curr);
                t_time += stepDist / speed;
                if (t_time - EPSILON > maxTime) { violate = true; break; }
                weight_so_far += weight_accumulated[curr];
                temp_prefix_time[s] = t_time;
                temp_prefix_weight[s] = weight_so_far;
                prev = curr;
            }
            PROF_STOP(tPkSweep, P_PK_SWEEP);

            if (!violate) {
                PROF_ADD(C_PACK_ACCEPT, 1);
                total_profit += items[j].profit;
                total_weight += w;
                tmp_packing[j] = true;
                picked_items[num_picked++] = j;
#ifdef PACK_TRACE
                current_total_time = t_time;
#endif
                if (!is_new_station) {
                    prefix_weight[insert_pos] += w;
                }
                for (int s = start_s; s < num_active; ++s) {
                    prefix_time[s] = temp_prefix_time[s];
                    prefix_weight[s] = temp_prefix_weight[s];
                }
                if (bndOn && is_new_station) {
                    ++cntNewStationAccept;
                    if (useFenwick) {
                        // prev -> node -> next replaced prev -> next. Reuse the
                        // gaps measured at insertion (no extra distance()).
                        // No triangle inequality is assumed: lround(sqrt) can
                        // make delta negative, which the tree handles.
                        PACK_TSTART(tu);
                        const int nextPos = active_indices[insert_pos + 1];
                        const int64_t delta = (int64_t)d_node_next - d_prev_next;
                        if (d_prev_node != 0) { fwAdd(p, d_prev_node); ++cntFenwickUpdates; }
                        if (delta != 0) { fwAdd(nextPos, delta); ++cntFenwickUpdates; }
                        totalActiveDistance += (int64_t)d_prev_node + delta;
                        PACK_TSTOP(tu, tFenwickUpdateCycles);
#ifdef PACK_DEBUG
                        if (insert_pos == 0) ++dbgInsHead;
                        else if (insert_pos == num_active - 2) ++dbgInsTail;
                        else ++dbgInsMid;
                        if ((int64_t)d_prev_node + delta < 0) ++dbgNegDelta;
                        if (d_prev_node == 0 || d_node_next == 0) ++dbgZeroGap;
                        dbgMaxTotalDistance = max(dbgMaxTotalDistance, totalActiveDistance);
                        fenwickCheckAll(num_active, active_indices);
#endif
                    } else if (packParams.lazySuffix) {
                        geometryDirty = true;
                    } else {
                        rebuildSuffixActive(num_active);
                    }
                }
#ifdef PACK_DEBUG
                if (!is_new_station) {                              // Inv. 5
                    assert(cntFenwickUpdates == dbgFwUpdatesBefore);
                    assert(totalActiveDistance == dbgTotalBefore);
                }
#endif
                commitExactTime(t_time);
                PACK_DECISION(attempt, j, k, item_scores[k].score, 1, 0, 0,
                              total_weight, total_profit, t_time, num_active,
                              tour, active_indices);
            } else {
                PACK_DECISION(attempt, j, k, item_scores[k].score, 0, 3, 0,
                              total_weight, total_profit, current_total_time,
                              num_active, tour, active_indices);
                weight_accumulated[node] -= w;
                if (bndOn && is_new_station) ++cntNewStationReject;
#ifdef PACK_DEBUG
                assert(cntFenwickUpdates == dbgFwUpdatesBefore);    // Inv. 4
                assert(totalActiveDistance == dbgTotalBefore);
#endif
                if (is_new_station) {
                    PROF_START(tPkUnshift);
                    PROF_ADD(C_PACK_SHIFT_STEPS, num_active);
                    for (int s = insert_pos; s < num_active - 1; ++s) {
                        active_indices[s] = active_indices[s + 1];
                        station_active_pos[tour[active_indices[s]]] = s;
                    }
                    if (packParams.edgecache != 0) {
                        for (int s = insert_pos; s < oldK - 1; ++s)
                            active_gap[s] = active_gap[s + 1];
                        if (insert_pos == 0) head_gap = d_prev_next;
                        else active_gap[insert_pos - 1] = d_prev_next;
                        station_active[node] = false;
                        station_active_pos[node] = -1;
#ifdef PACK_DEBUG
                        assert_gaps(tour, num_active - 1, active_indices, active_gap, head_gap);
#endif
                    }
                    num_active--;
#ifdef PACK_DEBUG
                    if (useFenwick) fenwickCheckAll(num_active, active_indices);
#endif
                    PROF_STOP(tPkUnshift, P_PK_SHIFT);
                }
            }
        }

        if (packParams.bounds && packParams.edgecache
            && packParams.interval && prefixDirty) {
            rebuildExactPrefixState(tour, num_active);
        }
#ifdef PACK_DEBUG
        if (useFenwick) {
            fenwickCheckAll(num_active, active_indices);
        } else if (bndOn && !geometryDirty) {
            assert(suffixActive[num_active - 1] == 0);
            for (int s = num_active - 2; s >= 0; --s)
                assert(suffixActive[s] == active_gap[s] + suffixActive[s + 1]);
        }
        assert(!prefixDirty);
#endif
        PROF_STOP(tPkGreedy, P_PK_GREEDY);
        PROF_START(tPkBest);

        if (total_profit > best_profit) {
            best_profit = total_profit;
#ifdef LAG_CHECK
            lagBestTime = prefix_time[num_active - 1];
#endif
            if (packParams.sparse != 0) {
                best_picked_cnt = num_picked;
                memcpy(best_picked_idx, picked_items, num_picked * sizeof(int));
                best_total_weight = total_weight;
            } else {
                memcpy(best.picked, tmp_packing, nItems);
            }
        }

        // Sparse reset
        for (int p = 0; p < num_picked; ++p) {
            tmp_packing[picked_items[p]] = false;
        }
        for (int s = 0; s < num_active; ++s) {
            int u = tour[active_indices[s]];
            weight_accumulated[u] = 0;
            if (packParams.edgecache != 0) {
                station_active[u] = false;
                station_active_pos[u] = -1;
            }
        }
        PROF_STOP(tPkBest, P_PK_BEST);
    }

    PROF_START(tPkFinal);
    // Reset in_tour
    for (int i = 0; i < tourLen; ++i) in_tour[tour[i]] = false;

    best.totalProfit = best_profit;
#ifdef LAG_CHECK
    best.totalTime = lagBestTime;
#endif
    if (packParams.sparse != 0) {
        memset(best.picked, 0, (size_t)max<long>(0, nItems));
        for (int p = 0; p < best_picked_cnt; ++p)
            best.picked[best_picked_idx[p]] = true;
        best.totalWeight = best_total_weight;
    } else {
        int64_t tw = 0;
        for (int j = 0; j < nItems; ++j) if (best.picked[j]) tw += items[j].weight;
        best.totalWeight = tw;
    }
    PROF_STOP(tPkFinal, P_PK_FINAL);
    PACK_END(best.totalProfit, best.totalWeight, 0);
    PACK_TOTAL_STOP(tPackStart, tPackCycles);
    return best;
}
