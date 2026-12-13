// E3 (docs/E3.md): offline station-route polish of a ThOP .sol.
// build: g++ -std=c++17 -O2 -Wl,--stack,1073741824 -o build/polish src/opt-ver-2/tools/polish_main.cpp
// usage: polish <instance.thop> <in.sol> <out.sol> [--rounds 3] [--k 16] [--L 1000]
//               [--no-ls] [--no-items] [--no-cities] [--ls-time 600] [--swap] [--drop-trials 20] [--ls-filter | --no-ls-filter (default: filter on)]
// stdout (one CSV line, prefixed "RESULT,"):
//   P0,P1,gain%,T0,T_afterLS1,T1,maxTime,a0,a1,W1,cap,dP_items,dP_cities,oropt,twoopt,items_added,cities_added,ms,
//   swaps,dP_swap,drops,dP_drop,swap_checks,drop_trials,ls_evals,ls_filtered   (--swap: refill (iii) after each round)
#include "../core/common.cpp"
#include "../core/instance.cpp"
#include "../core/nextgrid.cpp"

#include "../core/packing.cpp"
#include "../extensions/polish/station_ls.cpp"
using namespace std;

static int knn_tab[MAX_CITIES][MAX_KN];

static vector<long> parse_list(const string& s) {
    vector<long> v; long cur = 0; bool in = false;
    for (char ch : s) {
        if (isdigit((unsigned char)ch)) { cur = cur * 10 + (ch - '0'); in = true; }
        else if (in) { v.push_back(cur); cur = 0; in = false; }
    }
    if (in) v.push_back(cur);
    return v;
}

int main(int argc, char** argv) {
    if (argc < 4) { fprintf(stderr, "usage: polish <instance> <in.sol> <out.sol> [opts]\n"); return 1; }
    int rounds = 3, K = 16, L = 1000, drop_trials = 20; bool do_ls = true, do_items = true, do_cities = true, do_swap = false;
    double ls_time = 600;
    for (int i = 4; i < argc; ++i) {
        string a = argv[i];
        if (a == "--rounds") rounds = atoi(argv[++i]);
        else if (a == "--k") K = atoi(argv[++i]);
        else if (a == "--L") L = atoi(argv[++i]);
        else if (a == "--ls-time") ls_time = atof(argv[++i]);
        else if (a == "--no-ls") do_ls = false;
        else if (a == "--no-items") do_items = false;
        else if (a == "--no-cities") do_cities = false;
        else if (a == "--swap") do_swap = true;
        else if (a == "--ls-filter") sls::ls_filter = true;
        else if (a == "--no-ls-filter") sls::ls_filter = false;
        else if (a == "--drop-trials") drop_trials = atoi(argv[++i]);
    }
    auto t0 = chrono::steady_clock::now();
    if (!readData(argv[1])) return 2;
    packInit();
    grid_knn(K, knn_tab);
    const int dest = (int)nCities - 1;

    ifstream fin(argv[2]);
    string l1, l2; getline(fin, l1); getline(fin, l2);
    vector<long> cities = parse_list(l1), its = parse_list(l2);

    vector<int> id2idx;
    for (long k = 0; k < nItems; ++k) {
        if (items[k].id >= (long)id2idx.size()) id2idx.resize(items[k].id + 1, -1);
        id2idx[items[k].id] = (int)k;
    }

    sls::Route R;
    R.pos.assign(nCities + 1, -1);
    R.picked.assign(nItems, 0);
    R.wst.assign(nCities + 1, 0); R.pst.assign(nCities + 1, 0);
    R.A.push_back(0);
    for (long c : cities) { int u = cityIdToNodeIdx[c - 1]; if (u != 0 && u != dest) R.A.push_back(u); }
    R.A.push_back(dest);
    for (long id : its) {
        if (id - 1 < 0 || id - 1 >= (long)id2idx.size() || id2idx[id - 1] < 0) { fprintf(stderr, "unknown item id %ld\n", id); return 3; }
        int j = id2idx[id - 1];
        R.picked[j] = 1;
        int u = cityIdToNodeIdx[items[j].city];
        R.wst[u] += items[j].weight; R.pst[u] += items[j].profit;
        if (R.pos[u] < 0) { /* filled by rebuild */ }
    }
    sls::rebuild(R);
    for (long id : its) { int u = cityIdToNodeIdx[items[id2idx[id - 1]].city]; if (R.pos[u] < 0) { fprintf(stderr, "item %ld off route\n", id); return 3; } }
    const long long P0 = R.P; const double T0 = R.T; const int a0 = R.m();
    fprintf(stderr, "[polish] read: P=%lld T=%.3f maxTime=%.0f W=%lld cap=%ld stations=%d\n", R.P, R.T, maxTime, R.W, capacity, a0);
    if (R.T > maxTime || R.W > capacity) fprintf(stderr, "[polish] WARNING: input infeasible\n");

    sls::LSStats ls; sls::RefillStats rf; sls::SwapStats sw;
    double T_after_ls1 = R.T;
    for (int r = 0; r < rounds; ++r) {
        long long Pb = R.P; double Tb = R.T;
        if (do_ls) {
            sls::route_ls(R, knn_tab, K, L, ls, ls_time);
            if (r == 0) T_after_ls1 = R.T;
            fprintf(stderr, "[polish] r%d LS: T %.3f -> %.3f (oropt=%lld 2opt=%lld evals=%lld)\n", r, Tb, R.T, ls.oropt, ls.twoopt, ls.evals);
        }
        if (do_items) { sls::refill_items(R, rf); fprintf(stderr, "[polish] r%d items: P=%lld T=%.3f added=%lld\n", r, R.P, R.T, rf.items_added); }
        if (do_cities) { sls::refill_cities(R, knn_tab, K, rf); fprintf(stderr, "[polish] r%d cities: P=%lld T=%.3f added=%lld\n", r, R.P, R.T, rf.cities_added); }
        if (do_items && do_cities) sls::refill_items(R, rf);
        if (do_swap) {
            sls::swap_items(R, sw);
            sls::drop_stations(R, knn_tab, K, sw, drop_trials);
            if (do_items) sls::refill_items(R, rf);
            fprintf(stderr, "[polish] r%d swap: P=%lld T=%.3f swaps=%lld drops=%lld\n", r, R.P, R.T, sw.swaps, sw.drops);
        }
        if (R.P == Pb && R.T >= Tb - 1e-6) break;
    }
    sls::rebuild(R);

    {
        ofstream fo(argv[3]);
        fo << "[";
        bool first = true;
        for (int k = 1; k <= R.m(); ++k) { int u = R.A[k]; if (R.wst[u] == 0) continue; fo << (first ? "" : ", ") << nodes[u].id + 1; first = false; }
        fo << "]\n[";
        first = true;
        vector<long> out_ids;
        for (long j = 0; j < nItems; ++j) if (R.picked[j]) out_ids.push_back(items[j].id + 1);
        sort(out_ids.begin(), out_ids.end());
        for (long id : out_ids) { fo << (first ? "" : ", ") << id; first = false; }
        fo << "]\n";
    }
    double ms = chrono::duration<double, milli>(chrono::steady_clock::now() - t0).count();
    printf("RESULT,%lld,%lld,%.4f,%.3f,%.3f,%.3f,%.0f,%d,%d,%lld,%ld,%lld,%lld,%lld,%lld,%lld,%lld,%.0f,%lld,%lld,%lld,%lld,%lld,%lld,%lld,%lld\n",
           P0, R.P, 100.0 * (R.P - P0) / max(1LL, P0), T0, T_after_ls1, R.T, maxTime, a0, R.m(), R.W, capacity,
           rf.dP_items, rf.dP_cities, ls.oropt, ls.twoopt, rf.items_added, rf.cities_added, ms,
           sw.swaps, sw.dP_swap, sw.drops, sw.dP_drop, sw.swap_checks, sw.drop_trials, ls.evals, ls.filtered);
    return 0;
}
