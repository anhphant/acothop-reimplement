// Fixed-tour packing benchmark on a REAL instance (e.g. pla85900).
// Runs the production pack() under every packing-optimisation config of
// docs/topL.md on the same tours / same RNG seed, and reports per config:
// pack wall time, profit, weight, picked-set hash, independent feasibility.
//
// Build (MAX_CITIES/MAX_ITEMS patched copy of src/esaco in build/src_big):
//   g++ -std=c++17 -O2 -Wl,--stack,268435456 -Ibuild/src_big \
//       verification/pack_bench_real.cpp -o build/pack_bench_real.exe
// Run:
//   build/pack_bench_real.exe <instance.thop> <best.sol> [--reps R] [--only CFG..]
#include <bits/stdc++.h>
#include "helper/helper.cpp"
#include "helper/prof.cpp"
#include "problem/thopproblem.cpp"
#include "packing/packing.cpp"
using namespace std;

struct Cfg { const char* name; int bounds, interval, lazy, fenwick; double topl; };
static const Cfg CFGS[] = {
    {"base",      0, 0, 0, 0, 0.0},
    {"A1-E",      1, 0, 0, 0, 0.0},
    {"A1-L",      1, 0, 1, 0, 0.0},
    {"A1-F",      1, 0, 0, 1, 0.0},
    {"A2-E",      1, 1, 0, 0, 0.0},
    {"A2-L",      1, 1, 1, 0, 0.0},
    {"A2-F",      1, 1, 0, 1, 0.0},
    {"topl0.75",  0, 0, 0, 0, 0.75},
    {"topl0.5",   0, 0, 0, 0, 0.5},
    {"topl0.25",  0, 0, 0, 0, 0.25},
};

struct Eval { int64_t profit = 0, weight = 0; double time = 0; bool capOK = false, timeOK = false; };

// Independent evaluator: route = depot -> cities with picked items (tour order) -> dest.
static Eval evaluate(const vector<int>& tour, const bool* picked) {
    Eval e;
    vector<int64_t> sw(nCities, 0);
    for (long k = 0; k < nItems; ++k) if (picked[k]) {
        e.profit += items[k].profit;
        e.weight += items[k].weight;
        sw[cityIdToNodeIdx[(int)items[k].city]] += items[k].weight;
    }
    e.capOK = e.weight <= capacity;
    const int len = (int)tour.size();
    double cum = 0, t = 0;
    int prev = 0;
    const double nuE = (maxSpeed - minSpeed) / capacity;
    for (int i = 0; i < len; ++i) {
        int u = tour[i];
        if (sw[u] == 0 && u != tour[len - 1]) continue;
        t += distance(prev, u) / (maxSpeed - nuE * cum);
        cum += (double)sw[u];
        prev = u;
    }
    e.time = t;
    e.timeOK = t <= maxTime * (1 + 1e-9) + 1e-6;
    return e;
}

static uint64_t pickedHash(const bool* picked) {
    uint64_t h = 1469598103934665603ULL;
    for (long k = 0; k < nItems; ++k) if (picked[k]) { h ^= (uint64_t)k; h *= 1099511628211ULL; }
    return h;
}

// Hilbert index for space-filling-curve tours.
static uint64_t hilbert(uint32_t x, uint32_t y, int order = 16) {
    uint64_t d = 0;
    for (uint32_t s = 1u << (order - 1); s > 0; s >>= 1) {
        uint32_t rx = (x & s) > 0, ry = (y & s) > 0;
        d += (uint64_t)s * s * ((3 * rx) ^ ry);
        if (ry == 0) { if (rx == 1) { x = s - 1 - x; y = s - 1 - y; } swap(x, y); }
    }
    return d;
}

static vector<int> hilbertTour(double keepFrac, uint64_t rngSeed) {
    double minx = 1e300, miny = 1e300, maxx = -1e300, maxy = -1e300;
    for (int i = 0; i < nCities; ++i) {
        minx = min(minx, nodes[i].x); maxx = max(maxx, nodes[i].x);
        miny = min(miny, nodes[i].y); maxy = max(maxy, nodes[i].y);
    }
    mt19937_64 rng(rngSeed);
    vector<pair<uint64_t, int>> v;
    for (int i = 1; i < nCities - 1; ++i) {
        if (keepFrac < 1.0 && (rng() % 1000000) >= keepFrac * 1e6) continue;
        uint32_t x = (uint32_t)((nodes[i].x - minx) / max(1.0, maxx - minx) * 65535);
        uint32_t y = (uint32_t)((nodes[i].y - miny) / max(1.0, maxy - miny) * 65535);
        v.push_back({hilbert(x, y), i});
    }
    sort(v.begin(), v.end());
    vector<int> t{0};
    for (auto& p : v) t.push_back(p.second);
    t.push_back((int)nCities - 1);
    return t;
}

static vector<int> solTour(const string& path) {
    ifstream f(path);
    string line;
    getline(f, line);
    vector<int> t{0};
    for (char& c : line) if (c == '[' || c == ']' || c == ',') c = ' ';
    istringstream is(line);
    int c;
    while (is >> c) { c -= 1; if (c != 0 && c != nCities - 1) t.push_back(c); }
    t.push_back((int)nCities - 1);
    return t;
}

int main(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s inst.thop best.sol [--reps R] [--only cfg..]\n", argv[0]); return 1; }
    int reps = 1;
    set<string> only;
    for (int i = 3; i < argc; ++i) {
        string a = argv[i];
        if (a == "--reps") reps = stoi(argv[++i]);
        else if (a == "--only") while (i + 1 < argc && argv[i + 1][0] != '-') only.insert(argv[++i]);
    }
    if (!readData(argv[1])) return 1;
    packInit();
    // production defaults (thopproblem.cpp Parameter): logscore 1, sparse 1, edgecache 1, csr 0, ptries 1
    packParams.logscore = 1; packParams.sparse = 1; packParams.edgecache = 1; packParams.csr = 0;
    packParams.ptries = 1;

    struct T { string name; vector<int> tour; long seed; };
    vector<T> tours = {
        {"best_sol", solTour(argv[2]), 1910},
        {"hilbert_50pct", hilbertTour(0.5, 7), 1911},
        {"hilbert_full", hilbertTour(1.0, 0), 1912},
    };
    for (auto& t : tours) fprintf(stderr, "tour %s len=%zu\n", t.name.c_str(), t.tour.size());

    printf("tour,config,rep,pack_s,profit,weight,hash,eval_profit,eval_weight,eval_time,capOK,timeOK,"
           "same_as_base,bound_accepts,bound_rejects,exact_evals,suffix_rebuilds,fenwick_updates,fenwick_queries\n");
    fflush(stdout);
    for (auto& t : tours) {
        uint64_t baseHash = 0; int64_t baseProfit = -1;
        for (int r = 0; r < reps; ++r) {
            for (const Cfg& c : CFGS) {
                if (!only.empty() && !only.count(c.name) && strcmp(c.name, "base") != 0) continue;
                packParams.bounds = c.bounds; packParams.interval = c.interval;
                packParams.lazySuffix = c.lazy; packParams.fenwickDistance = c.fenwick;
                packParams.topL = c.topl;
                seed = t.seed;
                int64_t a0 = cntBoundAccept, r0 = cntBoundReject, e0 = cntExactEval,
                        s0 = cntSuffixRebuild, fu0 = cntFenwickUpdates, fq0 = cntFenwickQueries;
                auto t0 = chrono::steady_clock::now();
                Packing p = pack(t.tour.data(), (int)t.tour.size());
                double secs = chrono::duration<double>(chrono::steady_clock::now() - t0).count();
                uint64_t h = pickedHash(p.picked);
                Eval e = evaluate(t.tour, p.picked);
                if (strcmp(c.name, "base") == 0 && r == 0) { baseHash = h; baseProfit = p.totalProfit; }
                bool same = (h == baseHash && p.totalProfit == baseProfit);
                printf("%s,%s,%d,%.3f,%lld,%lld,%016llx,%lld,%lld,%.6f,%d,%d,%d,%lld,%lld,%lld,%lld,%lld,%lld\n",
                       t.name.c_str(), c.name, r, secs, (long long)p.totalProfit, (long long)p.totalWeight,
                       (unsigned long long)h, (long long)e.profit, (long long)e.weight, e.time,
                       e.capOK, e.timeOK, same,
                       (long long)(cntBoundAccept - a0), (long long)(cntBoundReject - r0),
                       (long long)(cntExactEval - e0), (long long)(cntSuffixRebuild - s0),
                       (long long)(cntFenwickUpdates - fu0), (long long)(cntFenwickQueries - fq0));
                fflush(stdout);
                fprintf(stderr, "%-14s %-9s rep%d %8.2fs profit=%lld same=%d timeOK=%d capOK=%d\n",
                        t.name.c_str(), c.name, r, secs, (long long)p.totalProfit, same, e.timeOK, e.capOK);
            }
        }
    }
    return 0;
}
