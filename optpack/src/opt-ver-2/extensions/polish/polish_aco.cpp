// --polish 1: final polish of the best in the reserved time; 2: also every polish_every generations (if the best
// changed). The polished route replaces best_solution (pheromone follows it) but best_cost stays unpolished so
// ants still compete with the ACO's own best; the best polished solution (g_out) is written if it is better.
#include "station_ls.cpp"

struct { int calls = 0, improved = 0; long long dP = 0; double secs = 0; } g_pol;
static int g_pknn[MAX_CITIES][MAX_KN];
static bool g_pknn_ready = false;
static double g_polished_cost = -1;
static State g_out;
static long long g_out_cost = -1;

static sls::Route route_from_state(const State& s) {   // 0, cities with picked items in tour order, destination
    sls::Route R;
    R.pos.assign(nCities + 1, -1); R.picked.assign(nItems, 0); R.wst.assign(nCities + 1, 0); R.pst.assign(nCities + 1, 0);
    for (long j = 0; j < nItems; ++j)
        if (s.packing.picked[j]) {
            const int u = cityIdToNodeIdx[items[j].city];
            R.picked[j] = 1; R.wst[u] += items[j].weight; R.pst[u] += items[j].profit;
        }
    R.A.push_back(0);
    for (int i = 0; i < s.sequenceSize; ++i) {
        const int u = s.sequence[i];
        if (u != 0 && u < nCities - 1 && R.wst[u] > 0) R.A.push_back(u);
    }
    R.A.push_back(nCities - 1);
    sls::rebuild(R);
    return R;
}

static long long polish_state(State& s, double budget_s, int iteration, const char* tag) {
    const int K = 16, L = 1000;
    const auto t0 = chrono::steady_clock::now();
    auto used = [&] { return chrono::duration<double>(chrono::steady_clock::now() - t0).count(); };
    if (!g_pknn_ready) grid_knn(K, g_pknn), g_pknn_ready = true;
    sls::Route R = route_from_state(s);
    const long long P0 = R.P;
    const double T0 = R.T;
    const int a0 = R.m();
    if (P0 != s.packing.totalProfit || R.T > maxTime || R.W > capacity) {
        fprintf(stderr, "[polish] it=%d %s: input mismatch P=%lld/%ld T=%.3f W=%lld, skipped\n", iteration, tag, P0, s.packing.totalProfit, R.T, R.W);
        return s.packing.totalProfit;
    }
    sls::LSStats ls;
    sls::RefillStats rf;
    sls::SwapStats sw;
    for (int r = 0; r < 3 && used() < budget_s; ++r) {
        const long long Pb = R.P;
        const double Tb = R.T;
        sls::ls_filter = params.polish_ls_filter;
        sls::route_ls(R, g_pknn, K, L, ls, max(0.0, budget_s - used()));
        if (used() >= budget_s) break;
        sls::refill_items(R, rf);
        if (used() >= budget_s) break;
        sls::refill_cities(R, g_pknn, K, rf);
        sls::refill_items(R, rf);
        if (params.polish_swap && used() < budget_s) {   // refill (iii)
            sls::swap_items(R, sw, 4000, budget_s - used());
            if (used() < budget_s) sls::drop_stations(R, g_pknn, K, sw, 20, budget_s - used());
            sls::refill_items(R, rf);
        }
        if (R.P == Pb && R.T >= Tb - 1e-6) break;
    }
    sls::rebuild(R);
    const double secs = used();
    g_pol.calls++; g_pol.secs += secs;
    if (R.P > P0 && R.T <= maxTime && R.W <= capacity) {
        g_pol.improved++; g_pol.dP += R.P - P0;
        s.sequenceSize = 0;
        for (int u : R.A) s.sequence[s.sequenceSize++] = u;
        copy(R.picked.begin(), R.picked.end(), s.packing.picked);
        s.packing.totalProfit = (long)R.P; s.packing.totalWeight = (long)R.W;
    }
    printf("[polish] it=%d %s P %lld -> %lld (%+.4f %%) T %.3f -> %.3f / %.3f stations %d -> %d oropt=%lld 2opt=%lld items+=%lld "
           "cities+=%lld swaps=%lld drops=%lld %.2f s (budget %.1f) elapsed %.2f\n", iteration, tag, P0, R.P, 100.0 * (R.P - P0) / (double)max(1LL, P0),
           T0, R.T, maxTime, a0, R.m(), ls.oropt, ls.twoopt, rf.items_added, rf.cities_added, sw.swaps, sw.drops, secs, budget_s, elapsed_time());
    fflush(stdout);
    return s.packing.totalProfit;
}

void polish_periodic(int iteration) {   // after evaluate_ants, before the deposit
    if (iteration % params.polish_every || !solver.has_best_solution || solver.best_cost == g_polished_cost) return;
    const double budget = min(params.polish_max_s, params.time_limit - params.polish_reserve - elapsed_time());
    if (budget <= 0) return;
    const double unpolished = solver.best_cost;
    const bool same_restart = solver.has_restart_best && solver.restart_best_cost == unpolished;
    const long long P = polish_state(solver.best_solution, budget, iteration, "periodic");
    if (same_restart) solver.restart_best_solution = solver.best_solution;
    if (P > g_out_cost) g_out = solver.best_solution, g_out_cost = P;
    g_polished_cost = unpolished;
}

void polish_final(int iteration) {   // best_cost becomes the real profit of best_solution
    if (solver.has_best_solution) {
        if (solver.best_cost != g_polished_cost) polish_state(solver.best_solution, max(1.0, params.time_limit - elapsed_time()), iteration, "final");
        if (g_out_cost > solver.best_solution.packing.totalProfit) solver.best_solution = g_out;
        solver.best_cost = (double)solver.best_solution.packing.totalProfit;
    }
    printf("[polish] summary calls=%d improved=%d dP=%lld time=%.2f s\n", g_pol.calls, g_pol.improved, g_pol.dP, g_pol.secs);
}
