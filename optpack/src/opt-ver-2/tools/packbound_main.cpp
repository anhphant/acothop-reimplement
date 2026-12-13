// Measures, without changing the solver, how much the static bounds of docs/next_improvement.md §3.1–3.2 would
// catch inside greedy_pack (docs/1312report.md §3).
//   §3.1  c_j = ν w_j d(c_j, dest) / vmax²  <=  the "lo" of try_add (detour >= 0, len_after >= d(c_j, dest),
//         v <= vmax; CEIL_2D keeps the triangle inequality), so time_lo + c_j > maxTime + TIME_EPS => lb_skip.
//   §3.2  break at sorted index k once time_lo + ν/vmax² · min_{k' >= k} w d  > maxTime + TIME_EPS.
// The greedy loop is replayed item by item with the same θ, δ, γ; the replayed plan and RNG state must equal
// greedy_pack's (else exit 1), every static catch must also be an lb_skip of try_add (else exit 1).
// usage: packbound <instance> [--gens N] [--seed S] [--every K]   (replays every K-th generation, all ants)
#include "../core/common.cpp"
#include "../core/config.cpp"
#include "../core/instance.cpp"
#include "../core/packing.cpp"
#include "../core/nextgrid.cpp"
#include "../core/pheromone.cpp"
#include "../core/ant.cpp"
#include "../core/two_opt.cpp"
#include "../core/solver.cpp"
#include "../core/setup.cpp"
#include "../extensions/polish/polish_aco.cpp"
#include "../core/output.cpp"
using namespace std;

struct Count {
    long long calls = 0, attempts = 0, items = 0, cap_skip = 0, tried = 0, lb_skip = 0, static_catch = 0, accepted = 0;
    long long after_last_live = 0;   // items after the last item that is neither cap-skipped nor statically caught
    long long after_break = 0;       // items after the §3.2 break index
    long long break_fired = 0, dest_items_block = 0;
} cnt;

[[noreturn]] static void fail(const string& what) { printf("[packbound] FAILED: %s\n", what.c_str()); exit(1); }

static Packing replay(const int* tour, int L) {
    static StationRoute route;
    static double wd[MAX_ITEMS], sufmin[MAX_ITEMS + 1];
    double len;
    const int n = prepare_route(tour, L, len);
    const double k2 = nu / (maxSpeed * maxSpeed), LIM = maxTime + TIME_EPS;
    long best_p = 0, best_w = 0;
    int best_n = 0;
    ++cnt.calls;
    for (int attempt = 0; attempt < pack_ptries; attempt++) {
        ++cnt.attempts;
        double th = ran01(&seed), de = ran01(&seed), ga = ran01(&seed);
        const double sum = th + de + ga;
        score_and_sort_items(tour, L, n, len, th / sum, de / sum, ga / sum);
        for (int k = 0; k < n; ++k) {
            const int j = item_scores[k].idx;
            wd[k] = (double)items[j].weight * (double)dist_to_dest[cityIdToNodeIdx[items[j].city]];
        }
        sufmin[n] = INF;
        for (int k = n - 1; k >= 0; --k) sufmin[k] = min(sufmin[k + 1], wd[k]);
        route.start(tour, L);
        long P = 0, W = 0;
        int np = 0, last_live = -1, brk = -1;
        for (int k = 0; k < n; ++k) {
            const int j = item_scores[k].idx;
            if (brk < 0 && route.time_lo + k2 * sufmin[k] > LIM) brk = k;
            ++cnt.items;
            if (W + items[j].weight > capacity) { ++cnt.cap_skip; continue; }
            ++cnt.tried;
            const double c = nu * (double)items[j].weight * (double)dist_to_dest[cityIdToNodeIdx[items[j].city]] / (maxSpeed * maxSpeed);
            const bool caught = route.time_lo + c > LIM;
            const long long lb0 = pack_stats.lb_skip;
            const bool ok = route.try_add(j, W);
            const bool was_lb = pack_stats.lb_skip != lb0;
            if (caught) {
                ++cnt.static_catch;
                if (!was_lb) fail("static bound caught item " + to_string(j) + " that try_add did not lb_skip");
            } else last_live = k;
            if (was_lb) ++cnt.lb_skip;
            if (brk >= 0 && ok) fail("§3.2 break index passed but item " + to_string(j) + " was accepted");
            if (!ok) continue;
            ++cnt.accepted;
            P += items[j].profit; W += items[j].weight; picked_items[np++] = j;
        }
        route.finish();
        cnt.after_last_live += n - 1 - last_live;
        if (brk >= 0) ++cnt.break_fired, cnt.after_break += n - brk;
        else if (n > 0 && sufmin[n - 1] == 0) ++cnt.dest_items_block;
        if (P > best_p) best_p = P, best_w = W, best_n = np, memcpy(best_picked_items, picked_items, np * sizeof(int));
    }
    for (int i = 0; i < L; ++i) in_tour[tour[i]] = false;
    Packing plan;
    memset(plan.picked, 0, nItems);
    for (int q = 0; q < best_n; ++q) plan.picked[best_picked_items[q]] = true;
    plan.totalProfit = best_p; plan.totalWeight = best_w;
    return plan;
}

int main(int argc, char* argv[]) {
    if (argc < 2) { fprintf(stderr, "usage: packbound <instance> [--gens N] [--seed S] [--every K]\n"); return 2; }
    int gens = 10, every = 1;
    string seed_s = "1";
    for (int i = 2; i + 1 < argc; i += 2) {
        const string a = argv[i], v = argv[i + 1];
        if (a == "--gens") gens = stoi(v);
        else if (a == "--seed") seed_s = v;
        else if (a == "--every") every = stoi(v);
        else { fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    vector<string> args = {"packbound", "--inputfile", argv[1], "--ants", "10", "--beta", "2", "--rho", "0.5",
                           "--seed", seed_s, "--localsearch", "1", "--time", "100000", "--polish", "0"};
    vector<char*> av;
    for (auto& s : args) av.push_back(s.data());
    if (!parse_arguments((int)av.size(), av.data()) || !readData(params.inputfile)) return 2;
    packInit();
    ACOinit();
    Pheromone.compute_heuristic();
    static Packing a, b;
    long long greedy_checked = 0;
    for (int gen = 1; gen <= gens; ++gen) {
        solver.build_routes(gen);
        solver.evaluate_ants(gen);
        if (gen % every == 0)
            for (int t = 0; t < Colony.antsCount; ++t) {
                const State& s = Colony.ants[t].state;
                long long W, P;
                if (s.sequenceSize < 2 || fits_if_take_everything(s.sequence, s.sequenceSize, W, P) == 0) continue;
                const long seed_in = seed;
                const PackStats keep = pack_stats;
                a = greedy_pack(s.sequence, s.sequenceSize);
                const long seed_a = seed;
                seed = seed_in;
                b = replay(s.sequence, s.sequenceSize);
                pack_stats = keep;
                if (seed != seed_a) fail("RNG state differs from greedy_pack");
                if (a.totalProfit != b.totalProfit || a.totalWeight != b.totalWeight || memcmp(a.picked, b.picked, nItems) != 0)
                    fail("replayed plan differs from greedy_pack");
                ++greedy_checked;
            }
        solver.update_pheromone(gen);
    }
    auto pct = [](long long x, long long y) { return y ? 100.0 * x / y : 0.0; };
    printf("[packbound] %s gens=%d replays=%lld (all equal to greedy_pack) attempts=%lld items=%lld tried=%lld cap_skip=%lld "
           "accepted=%lld lb_skip=%lld (%.1f%% of tried) static_catch=%lld (%.1f%% of lb_skip) | after_last_live=%.1f%% of items | "
           "break(3.2) fired in %lld/%lld attempts, skips %.1f%% of items; blocked by d=0 items in %lld\n",
           params.inputfile.c_str(), gens, greedy_checked, cnt.attempts, cnt.items, cnt.tried, cnt.cap_skip, cnt.accepted, cnt.lb_skip,
           pct(cnt.lb_skip, cnt.tried), cnt.static_catch, pct(cnt.static_catch, cnt.lb_skip), pct(cnt.after_last_live, cnt.items),
           cnt.break_fired, cnt.attempts, pct(cnt.after_break, cnt.items), cnt.dest_items_block);
    return 0;
}
