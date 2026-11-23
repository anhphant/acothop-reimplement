// Fixed-tour differential harness for packing.cpp.
// Compile once with -DPACK_SRC=...instrumented_baseline_packing.cpp -DVERIFY_BASELINE
// and once with the current production packing.cpp.
#include <bits/stdc++.h>
using namespace std;

#define MAX_CITIES 64
#define MAX_ITEMS 256

struct Point { int id; double x, y; };
struct Item { long int id, profit, weight, city; };

long nCities = 0, nItems = 0, capacity = 0;
double maxTime = 0, minSpeed = 0, maxSpeed = 0;
Point nodes[MAX_CITIES];
Item items[MAX_ITEMS];
bool is_ceil_2d = false;
long seed = 1910;
const double EPSILON_T = 1e-6;

template <typename... T> void log_debug(T&&...) {}

static double pointDistance(Point i, Point j) {
    double xd = i.x - j.x, yd = i.y - j.y;
    return sqrt(xd * xd + yd * yd);
}
inline int distance(int i, int j) {
    if (i == j) return 0;
    return (int)lround(pointDistance(nodes[i], nodes[j]));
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

// --- trace collection ---
struct AttemptRow { int attempt; double theta, delta, gamma; };
struct DecisionRow {
    int attempt, rank, item, accepted, reason, oracleFeasible, numActive;
    double score, totalWeight, totalProfit, totalTime;
    string stations;
};
struct OracleRow {
    int attempt, item, reason;
    double lowerBound, slack, oracleTime;
    int predictedReject, oracleFeasible;
};
static int g_tour = -1, g_attempt = -1, g_tourLen = 0;
static double g_currentTime = 0.0;
static vector<AttemptRow> g_attempts;
static vector<DecisionRow> g_decisions;
static vector<OracleRow> g_oracles;
static int g_oracleOK = 0;
static double g_oracleTime = 0.0;

void packTraceAttempt(int attempt, double theta, double delta, double gamma) {
    g_attempt = attempt;
    g_attempts.push_back({attempt, theta, delta, gamma});
}
void packTraceDecision(int attempt, int item, int rank, double score,
                       int accepted, int reason, int oracleFeasible,
                       double totalWeight, double totalProfit, double totalTime,
                       int numActive, const int* tour, const int* activeIdx) {
    g_currentTime = totalTime;
    string st;
    for (int i = 0; i < min(numActive, 16); ++i) {
        st += to_string(tour[activeIdx[i]]);
        if (i + 1 < min(numActive, 16)) st += '|';
    }
    g_decisions.push_back({attempt, rank, item, accepted, reason, oracleFeasible,
                           numActive, score, totalWeight, totalProfit, totalTime, st});
}
#ifdef VERIFY_BASELINE
void packTraceEnd(long profit, long weight, int) { (void)profit; (void)weight; }
#else
void packTraceEnd(int64_t profit, int64_t weight, int) { (void)profit; (void)weight; }
#endif

// Full recomputation of travel time without caches or pruning.
template <class W>
static double fullTime(const int* tour, int na, const int* ai,
                       const W* wa, int node, int64_t w, int ip, bool isNew,
                       int destNode, int tourLen) {
    vector<int> pos;
    vector<int64_t> weight;
    for (int s = 0; s < na; ++s) {
        pos.push_back(ai[s]);
        weight.push_back((int64_t)wa[tour[ai[s]]]);
    }
    if (isNew) {
        pos.insert(pos.begin() + min(ip, (int)pos.size()), -1); // sentinel, replaced below
        // node's tour position is not available here; reconstruct from tour.
        int p = -1;
        for (int i = 0; i < tourLen; ++i) if (tour[i] == node) { p = i; break; }
        pos[min(ip, (int)pos.size() - 1)] = p;
        weight.insert(weight.begin() + min(ip, (int)weight.size()), w);
    } else {
        for (size_t s = 0; s < pos.size(); ++s)
            if (tour[pos[s]] == node) weight[s] += w;
    }
    if (pos.empty()) return 0.0;
    // Ensure destination is last (baseline always keeps it active).
    if (pos.back() != tourLen - 1) { pos.push_back(tourLen - 1); weight.push_back(0); }
    double t = 0.0, cum = 0.0;
    int prev = 0;
    const double nu = (maxSpeed - minSpeed) / capacity;
    for (size_t s = 0; s < pos.size(); ++s) {
        double speed = maxSpeed - nu * cum;
        if (speed <= 0) return numeric_limits<double>::infinity();
        t += distance(prev, tour[pos[s]]) / speed;
        cum += (double)weight[s];
        prev = tour[pos[s]];
    }
    (void)destNode;
    return t;
}

#ifdef VERIFY_BASELINE
bool packTraceOracle(const int* tour, int na, const int* ai,
                     const long* wa, const double*, const long*,
                     int node, long w, int ip, bool isNew, double mt, double lb) {
#else
bool packTraceOracle(const int* tour, int na, const int* ai,
                     const int64_t* wa, const double*, const int64_t*,
                     int node, int64_t w, int ip, bool isNew, double mt, double lb) {
#endif
    g_oracleTime = fullTime(tour, na, ai, wa, node, w, ip, isNew,
                            tour[na ? ai[na - 1] : 0], g_tourLen);
    g_oracleOK = (g_oracleTime <= mt + EPSILON_T) ? 1 : 0;
    g_oracles.push_back({g_attempt, -1, 2, lb, mt - g_currentTime,
                         g_oracleTime, 1, g_oracleOK});
    return g_oracleOK != 0;
}

#ifndef PACK_SRC
#define PACK_SRC "../src/esaco/packing/packing.cpp"
#endif
#include PACK_SRC

struct Eval {
    int64_t profit = 0, weight = 0;
    double time = 0;
    bool capOK = false, timeOK = false;
};
static Eval evaluate(const int* tour, int len, const bool* picked) {
    Eval e;
    vector<int64_t> sw(nCities, 0);
    for (long k = 0; k < nItems; ++k) if (picked[k]) {
        e.profit += items[k].profit;
        e.weight += items[k].weight;
        int node = cityIdToNodeIdx[(int)items[k].city];
        sw[node] += items[k].weight;
    }
    e.capOK = (e.weight <= capacity);
    if (e.profit == 0) { e.time = distance(0, tour[len - 1]) / maxSpeed; }
    else {
        double cum = 0.0, t = 0.0;
        int prev = 0;
        const double nu = (maxSpeed - minSpeed) / capacity;
        for (int i = 0; i < len; ++i) {
            int u = tour[i];
            if (sw[u] == 0 && u != tour[len - 1]) continue;
            double speed = maxSpeed - nu * cum;
            t += distance(prev, u) / speed;
            cum += (double)sw[u];
            prev = u;
        }
        e.time = t;
    }
    e.timeOK = (e.time <= maxTime + EPSILON_T);
    return e;
}

static int g_degenerate = 0, g_zero = 0;
static void makeInstance() {
    nCities = 16; nItems = 32;
    if (capacity == 0) capacity = 400;
    minSpeed = 0.5; maxSpeed = 1.5;
    if (maxTime == 0) maxTime = 3000;
    for (int i = 0; i < nCities; ++i) {
        if (g_degenerate) nodes[i] = {i + 1, (double)i, (double)i};  // lround breaks triangle inequality
        else nodes[i] = {i + 1, (double)((i * 37) % 101), (double)((i * 61) % 97)};
    }
    for (int i = 0; i < nCities; ++i) for (int t = 0; t < 2; ++t) {
        long k = i * 2 + t;
        items[k] = {k, 50 + (i * 13 + t * 7) % 200,
                    10 + (i * 11 + t * 5) % 60, i + 1};
    }
    if (g_zero) {
        items[0].profit = 0;
        items[1].weight = 0;
        items[2].profit = 0;
        items[2].weight = 0;
    }
    is_ceil_2d = false;
}

int main(int argc, char** argv) {
    int nTours = 6, ptries = 3, flagPrune = 0, flagLog = 1,
        flagSparse = 1, flagEdge = 1, flagCsr = 0,
        flagBounds = 0, flagInterval = 0, flagLazy = 0;
    double flagTopL = 0.0;
    long baseSeed = 1910;
    string out;
    for (int i = 1; i < argc; ++i) {
        string a = argv[i];
        if (a == "--tours" && i + 1 < argc) nTours = stoi(argv[++i]);
        else if (a == "--ptries" && i + 1 < argc) ptries = stoi(argv[++i]);
        else if (a == "--seed" && i + 1 < argc) baseSeed = stol(argv[++i]);
        else if (a == "--prune" && i + 1 < argc) flagPrune = stoi(argv[++i]);
        else if (a == "--logscore" && i + 1 < argc) flagLog = stoi(argv[++i]);
        else if (a == "--sparse" && i + 1 < argc) flagSparse = stoi(argv[++i]);
        else if (a == "--edgecache" && i + 1 < argc) flagEdge = stoi(argv[++i]);
        else if (a == "--csr" && i + 1 < argc) flagCsr = stoi(argv[++i]);
        else if (a == "--bounds" && i + 1 < argc) flagBounds = stoi(argv[++i]);
        else if (a == "--interval" && i + 1 < argc) flagInterval = stoi(argv[++i]);
        else if (a == "--lazy-suffix" && i + 1 < argc) flagLazy = stoi(argv[++i]);
        else if (a == "--topl" && i + 1 < argc) flagTopL = stod(argv[++i]);
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--max-time" && i + 1 < argc) maxTime = stod(argv[++i]);
        else if (a == "--capacity" && i + 1 < argc) capacity = stol(argv[++i]);
        else if (a == "--degenerate" && i + 1 < argc) g_degenerate = stoi(argv[++i]);
        else if (a == "--zero" && i + 1 < argc) g_zero = stoi(argv[++i]);
    }
#ifndef VERIFY_BASELINE
    (void)flagPrune;   // pruning removed from production code; flag kept only for old commands
    packParams.logscore = flagLog;
    packParams.sparse = flagSparse;
    packParams.edgecache = flagEdge;
    packParams.csr = flagCsr;
    packParams.bounds = flagBounds;
    packParams.interval = flagInterval;
    packParams.lazySuffix = flagLazy;
    packParams.topL = flagTopL;
    packParams.ptries = ptries;
#else
    (void)flagTopL;
    packParams.ptries = ptries;
#endif
    makeInstance();
    packInit();

#ifndef VERIFY_BASELINE
    ofstream bnd(out + ".bound.csv");
    bnd << "variant,tour,bound_accepts,bound_rejects,exact_evals,"
           "skipped_new_station,suffix_rebuilds\n";
#endif
    ofstream dec(out + ".decisions.csv"), att(out + ".attempts.csv");
    ofstream orc(out + ".oracle.csv"), sum(out + ".summary.csv");
    dec << "variant,tour,attempt,rank,item,score,accepted,reason,oracle,numActive,weight,profit,time,stations\n";
    att << "variant,tour,attempt,theta,delta,gamma\n";
    orc << "variant,tour,attempt,item,lowerBound,slack,oracleTime,predictedReject,oracleFeasible\n";
    sum << "variant,tour,seed,reportedProfit,reportedWeight,evalProfit,evalWeight,evalTime,capOK,timeOK\n";
    string variant =
#ifdef VERIFY_BASELINE
        "A";
#else
        "C";
#endif
    for (int ti = 0; ti < nTours; ++ti) {
        int tour[MAX_CITIES], len = nCities;
        for (int i = 0; i < len; ++i) tour[i] = (i + ti * 5) % len;
        g_tour = ti; g_tourLen = len;
        seed = baseSeed + ti;
        g_attempts.clear(); g_decisions.clear(); g_oracles.clear();
        int64_t prevAccept = cntBoundAccept, prevReject = cntBoundReject,
                prevExact = cntExactEval, prevSkip = cntSkippedNew,
                prevRebuild = cntSuffixRebuild;
        Packing p = pack(tour, len);
#ifndef VERIFY_BASELINE
        bnd << variant << ',' << ti << ','
            << (cntBoundAccept - prevAccept) << ',' << (cntBoundReject - prevReject)
            << ',' << (cntExactEval - prevExact) << ',' << (cntSkippedNew - prevSkip)
            << ',' << (cntSuffixRebuild - prevRebuild) << '\n';
#endif
        for (auto& r : g_attempts)
            att << variant << ',' << ti << ',' << r.attempt << ',' << setprecision(17)
                << r.theta << ',' << r.delta << ',' << r.gamma << '\n';
        for (auto& r : g_decisions)
            dec << variant << ',' << ti << ',' << r.attempt << ',' << r.rank << ','
                << r.item << ',' << setprecision(17) << r.score << ',' << r.accepted
                << ',' << r.reason << ',' << r.oracleFeasible << ',' << r.numActive << ','
                << r.totalWeight << ',' << r.totalProfit << ',' << r.totalTime << ','
                << r.stations << '\n';
        for (auto& r : g_oracles)
            orc << variant << ',' << ti << ',' << r.attempt << ',' << r.item << ','
                << setprecision(17) << r.lowerBound << ',' << r.slack << ','
                << r.oracleTime << ',' << r.predictedReject << ',' << r.oracleFeasible << '\n';
        Eval e = evaluate(tour, len, p.picked);
        sum << variant << ',' << ti << ',' << seed << ',' << p.totalProfit << ','
            << p.totalWeight << ',' << e.profit << ',' << e.weight << ','
            << setprecision(17) << e.time << ',' << e.capOK << ',' << e.timeOK << '\n';
    }
    return 0;
}
