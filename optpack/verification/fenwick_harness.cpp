// Randomized differential harness for --fenwick-distance.
//
// For every random (instance, tour, seed) case it runs pack() under
//   base        : bounds 0
//   A1 / A2     : bounds 1, interval 0 / 1, each with
//                 E  = suffixActive eager      L  = suffixActive lazy
//                 F  = Fenwick                 FL = Fenwick + --lazy-suffix 1
// for topL in {0, 0.5}, and checks:
//   * E, L, F, FL produce BIT-IDENTICAL decision traces, packings, counters
//     (same int64 suffix distance -> same doubles -> same decisions);
//   * every config agrees with base on item/accept/weight/profit per rank and
//     on the final packing (allowed reason pairs: 3->5 bound-reject,
//     0->6 bound-accept); a 5 on a base-accept or 6 on a base-reject is a
//     bound violation;
//   * independent evaluator: timeOK/capOK identical to base; if the empty
//     route is feasible, timeOK must hold (FEASIBILITY group).
// Built with -DPACK_DEBUG, packing.cpp additionally asserts Fenwick
// invariants 1-5 at every query, accepted insertion, rollback and attempt end.
//
// Build: g++ -std=c++17 -O1 -DPACK_TRACE -DPACK_DEBUG ... fenwick_harness.cpp
// Run  : fenwick_harness.exe [--cases N] [--seed S]
#include <bits/stdc++.h>
using namespace std;

#define MAX_CITIES 1024
#define MAX_ITEMS 16384

struct Point { int id; double x, y; };
struct Item { long int id, profit, weight, city; };

long nCities = 0, nItems = 0, capacity = 0;
double maxTime = 0, minSpeed = 0, maxSpeed = 0;
Point nodes[MAX_CITIES];
Item items[MAX_ITEMS];
bool is_ceil_2d = false;
long seed = 1910;

template <typename... T> void log_debug(T&&...) {}

inline int distance(int i, int j) {
    if (i == j) return 0;
    double xd = nodes[i].x - nodes[j].x, yd = nodes[i].y - nodes[j].y;
    return (int)lround(sqrt(xd * xd + yd * yd));
}

double ran01(long* idum) {
    const long IA = 16807, IM = 2147483647, IQ = 127773, IR = 2836;
    const double AM = 1.0 / IM;
    long k = (*idum) / IQ;
    long temp = IA * (*idum - k * IQ) - IR * k;
    if (temp < 0) temp += IM;
    *idum = temp;
    return AM * (*idum);
}

struct Row {
    int attempt, item, rank, accepted, reason, numActive;
    uint64_t scoreBits, weightBits, profitBits, timeBits;
};
static vector<Row> g_rows;
static int g_attempts = 0;
static uint64_t bits(double d) { uint64_t u; memcpy(&u, &d, 8); return u; }

void packTraceAttempt(int, double, double, double) { ++g_attempts; }
void packTraceDecision(int attempt, int item, int rank, double score,
                       int accepted, int reason, int, double tw, double tp,
                       double tt, int numActive, const int*, const int*) {
    g_rows.push_back({attempt, item, rank, accepted, reason, numActive,
                      bits(score), bits(tw), bits(tp), bits(tt)});
}
void packTraceEnd(int64_t, int64_t, int) {}

#include "../src/esaco/packing/packing.cpp"

// ---------------------------------------------------------------------------
struct Eval { int64_t profit = 0, weight = 0; double time = 0; bool capOK, timeOK; };
static Eval evaluate(const int* tour, int len, const bool* picked) {
    Eval e;
    vector<int64_t> sw(nCities, 0);
    for (long k = 0; k < nItems; ++k) if (picked[k]) {
        e.profit += items[k].profit; e.weight += items[k].weight;
        sw[cityIdToNodeIdx[(int)items[k].city]] += items[k].weight;
    }
    e.capOK = e.weight <= capacity;
    const double nu_ = (maxSpeed - minSpeed) / capacity;
    double cum = 0, t = 0; int prev = 0;
    for (int i = 0; i < len; ++i) {
        int u = tour[i];
        if (sw[u] == 0 && i != len - 1) continue;
        t += distance(prev, u) / (maxSpeed - nu_ * cum);
        cum += (double)sw[u]; prev = u;
    }
    e.time = t;
    e.timeOK = t <= maxTime + 1e-6 * max(1.0, maxTime);
    return e;
}

struct RunResult {
    vector<Row> rows;
    vector<char> picked;
    int64_t profit, weight;
    int64_t bAcc, bRej;
    Eval ev;
};

static RunResult runPack(const int* tour, int len, long runSeed, int bounds,
                         int interval, int lazy, int fenwick, double topl,
                         int ptries) {
    packParams.ptries = ptries;
    packParams.logscore = 1; packParams.sparse = 1;
    packParams.edgecache = 1; packParams.csr = 0;
    packParams.bounds = bounds; packParams.interval = interval;
    packParams.lazySuffix = lazy; packParams.fenwickDistance = fenwick;
    packParams.topL = topl;
    seed = runSeed;
    g_rows.clear();
    int64_t a0 = cntBoundAccept, r0 = cntBoundReject;
    Packing p = pack(tour, len);
    RunResult r;
    r.rows = g_rows;
    r.picked.assign(p.picked, p.picked + nItems);
    r.profit = p.totalProfit; r.weight = p.totalWeight;
    r.bAcc = cntBoundAccept - a0; r.bRej = cntBoundReject - r0;
    r.ev = evaluate(tour, len, p.picked);
    return r;
}

// ---------------------------------------------------------------------------
struct Stats {
    long cases = 0, packRuns = 0, decisions = 0;
    long strictMismatch = 0;          // E/L/F/FL not bit-identical
    long decisionMismatch = 0, profitMismatch = 0, weightMismatch = 0;
    long boundViolation = 0, feasDiff = 0, feasViolation = 0, capViolation = 0;
    long boundAccepts = 0, boundRejects = 0;
    long epochWraps = 0;
    map<string, long> geomCount;
} S;

static bool strictEqual(const RunResult& a, const RunResult& b) {
    if (a.rows.size() != b.rows.size()) return false;
    for (size_t i = 0; i < a.rows.size(); ++i)
        if (memcmp(&a.rows[i], &b.rows[i], sizeof(Row)) != 0) return false;
    return a.picked == b.picked && a.profit == b.profit && a.weight == b.weight
        && a.bAcc == b.bAcc && a.bRej == b.bRej;
}

static void compareToBase(const RunResult& base, const RunResult& r,
                          int interval, const string& tag) {
    bool bad = false;
    size_t badIdx = 0;
    if (base.rows.size() != r.rows.size()) bad = true;
    for (size_t i = 0; !bad && i < base.rows.size(); ++i) {
        badIdx = i;
        const Row &x = base.rows[i], &y = r.rows[i];
        if (y.reason == 5 && x.accepted) ++S.boundViolation;   // count before any break
        if (y.reason == 6 && !x.accepted) ++S.boundViolation;
        if (x.item != y.item || x.rank != y.rank || x.accepted != y.accepted
            || x.numActive != y.numActive || x.weightBits != y.weightBits
            || x.profitBits != y.profitBits) { bad = true; break; }
        bool reasonOK = (x.reason == y.reason)
                     || (x.reason == 3 && y.reason == 5)
                     || (interval && x.reason == 0 && y.reason == 6);
        if (!reasonOK) { bad = true; break; }
        if (y.reason != 6 && !interval && x.timeBits != y.timeBits) { bad = true; break; }
    }
    if (bad) {
        ++S.decisionMismatch;
        if (S.decisionMismatch <= 3) {
            fprintf(stderr, "decision mismatch %s rows=%zu/%zu\n", tag.c_str(),
                    base.rows.size(), r.rows.size());
            {
                size_t i = badIdx;
                const Row &x = base.rows[i], &y = r.rows[i];
                double tx, ty; memcpy(&tx, &x.timeBits, 8); memcpy(&ty, &y.timeBits, 8);
                double wx, wy; memcpy(&wx, &x.weightBits, 8); memcpy(&wy, &y.weightBits, 8);
                fprintf(stderr, "  row %zu: base(att=%d item=%d acc=%d rsn=%d na=%d w=%g t=%.17g) "
                        "cfg(att=%d item=%d acc=%d rsn=%d na=%d w=%g t=%.17g)\n", i,
                        x.attempt, x.item, x.accepted, x.reason, x.numActive, wx, tx,
                        y.attempt, y.item, y.accepted, y.reason, y.numActive, wy, ty);
            }
        }
    }
    if (base.profit != r.profit) ++S.profitMismatch;
    if (base.weight != r.weight || base.picked != r.picked) ++S.weightMismatch;
    if (base.ev.timeOK != r.ev.timeOK || base.ev.capOK != r.ev.capOK) ++S.feasDiff;
}

int main(int argc, char** argv) {
    long nCases = 2000; uint64_t masterSeed = 20261123;
    for (int i = 1; i + 1 < argc; ++i) {
        string a = argv[i];
        if (a == "--cases") nCases = stol(argv[++i]);
        else if (a == "--seed") masterSeed = stoull(argv[++i]);
    }
    mt19937_64 rng(masterSeed);
    auto U = [&](long lo, long hi) { return uniform_int_distribution<long>(lo, hi)(rng); };
    auto R = [&](double lo, double hi) { return uniform_real_distribution<double>(lo, hi)(rng); };
    const char* GEOM[] = {"uniform", "collinear", "duplicate", "huge", "tinygrid"};

    for (long c = 0; c < nCases; ++c) {
        // ---------- instance ----------
        int g = (int)U(0, 4);
        nCities = (c % 10 == 0) ? U(2, 4) : U(5, 120);    // tiny routes too
        for (int i = 0; i < nCities; ++i) {
            double x, y;
            switch (g) {
                case 0: x = R(0, 1000); y = R(0, 1000); break;
                case 1: x = i; y = i; break;                 // lround breaks triangle ineq.
                case 2: { int k = (int)U(0, 3); x = 100.0 * k; y = 50.0 * (k % 2); break; }
                case 3: x = R(0, 7e8); y = R(0, 7e8); break; // route sums > INT32_MAX
                default: x = (double)U(0, 6); y = (double)U(0, 6); break;
            }
            nodes[i] = {i + 1, x, y};
        }
        S.geomCount[GEOM[g]]++;
        static const int IPC[] = {1, 3, 5, 10};
        int ipc = IPC[U(0, 3)];
        bool itemsAtDepot = U(0, 4) == 0;
        nItems = 0;
        int64_t totW = 0;
        for (int city = itemsAtDepot ? 0 : 1; city < nCities; ++city)
            for (int t = 0; t < ipc && nItems < MAX_ITEMS; ++t) {
                long w = U(0, 19) == 0 ? 1 : U(1, 100);
                items[nItems] = {nItems, U(1, 200), w, city + 1};
                totW += w; ++nItems;
            }
        capacity = max<int64_t>(1, (int64_t)(totW * R(0.05, 1.2)));
        minSpeed = 0.1; maxSpeed = 1.0;
        packInit();

        // ---------- tours on this instance ----------
        for (int tt = 0; tt < 3; ++tt) {
            static int tour[MAX_CITIES];
            vector<int> mid;
            for (int i = 1; i < nCities - 1; ++i) if (U(0, 3) != 0) mid.push_back(i);
            shuffle(mid.begin(), mid.end(), rng);
            int len = 0;
            tour[len++] = 0;
            for (int v : mid) tour[len++] = v;
            if (nCities > 1) tour[len++] = (int)nCities - 1;
            if (len < 2) continue;
            double full = 0;
            for (int i = 0; i + 1 < len; ++i) full += distance(tour[i], tour[i + 1]);
            double emptyT = distance(0, tour[len - 1]) / maxSpeed;
            if (U(0, 9) == 0) maxTime = emptyT * R(0.3, 0.95);   // degenerate
            else maxTime = max(emptyT, full / maxSpeed) * R(0.2, 2.0) + emptyT * 0.01;
            bool emptyFeasible = emptyT <= maxTime;
            int ptries = (int)U(1, 5);
            long runSeed = (long)U(1, 2000000000);

            // Occasionally push the epoch to the wrap point (test 10).
            if (U(0, 49) == 0) fwEpoch = 0xFFFFFFFFu - (uint32_t)U(0, 3);
            uint32_t epochBefore = fwEpoch;

            for (double topl : {0.0, 0.5}) {
                RunResult base = runPack(tour, len, runSeed, 0, 0, 0, 0, topl, ptries);
                ++S.packRuns;
                S.decisions += (long)base.rows.size();
                if (!base.ev.capOK) ++S.capViolation;
                if (emptyFeasible && !base.ev.timeOK) ++S.feasViolation;
                for (int interval : {0, 1}) {
                    RunResult E  = runPack(tour, len, runSeed, 1, interval, 0, 0, topl, ptries);
                    RunResult L  = runPack(tour, len, runSeed, 1, interval, 1, 0, topl, ptries);
                    RunResult F  = runPack(tour, len, runSeed, 1, interval, 0, 1, topl, ptries);
                    RunResult FL = runPack(tour, len, runSeed, 1, interval, 1, 1, topl, ptries);
                    S.packRuns += 4;
                    S.decisions += 4 * (long)E.rows.size();
                    S.boundAccepts += F.bAcc; S.boundRejects += F.bRej;
                    for (const RunResult* x : {&L, &F, &FL})
                        if (!strictEqual(E, *x)) {
                            ++S.strictMismatch;
                            if (S.strictMismatch <= 5)
                                fprintf(stderr, "strict mismatch case=%ld interval=%d\n", c, interval);
                        }
                    string tag = "case=" + to_string(c) + " A" + to_string(interval + 1);
                    for (const RunResult* x : {&E, &L, &F, &FL}) {
                        compareToBase(base, *x, interval, tag);
                        if (!x->ev.capOK) ++S.capViolation;
                        if (emptyFeasible && !x->ev.timeOK) ++S.feasViolation;
                    }
                }
            }
            if (fwEpoch < epochBefore) ++S.epochWraps;
        }
        ++S.cases;
    }

    printf("cases=%ld pack_runs=%ld decisions=%ld\n", S.cases, S.packRuns, S.decisions);
    printf("geometry:");
    for (auto& kv : S.geomCount) printf(" %s=%ld", kv.first.c_str(), kv.second);
    printf("\nbound_accepts(F)=%ld bound_rejects(F)=%ld\n", S.boundAccepts, S.boundRejects);
    printf("strict_mismatch(E/L/F/FL)=%ld decision_mismatch=%ld profit_mismatch=%ld "
           "weight_mismatch=%ld bound_violation=%ld feasibility_diff=%ld "
           "feasibility_violation=%ld cap_violation=%ld epoch_wraps=%ld\n",
           S.strictMismatch, S.decisionMismatch, S.profitMismatch, S.weightMismatch,
           S.boundViolation, S.feasDiff, S.feasViolation, S.capViolation, S.epochWraps);
#ifdef PACK_DEBUG
    printf("coverage: fenwick_checks=%lld ins_head=%lld ins_mid=%lld ins_tail=%lld "
           "neg_delta=%lld zero_gap=%lld max_total_distance=%lld (INT32_MAX=%d)\n",
           (long long)dbgFenwickChecks, (long long)dbgInsHead, (long long)dbgInsMid,
           (long long)dbgInsTail, (long long)dbgNegDelta, (long long)dbgZeroGap,
           (long long)dbgMaxTotalDistance, INT32_MAX);
#endif
    bool ok = !S.strictMismatch && !S.decisionMismatch && !S.profitMismatch
           && !S.weightMismatch && !S.boundViolation && !S.feasDiff
           && !S.feasViolation && !S.capViolation;
    printf("%s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
