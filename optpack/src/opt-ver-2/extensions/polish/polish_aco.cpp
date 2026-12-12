// LÀM GÌ:   chạy station_ls.cpp (sắp lại trạm, nhặt thêm đồ, ghé thêm thành phố) trên lời giải tốt nhất
//           của ACO, ngay trong solver. Mặc định --polish 2 (cấu hình P2, GO ở E8 và E10).
//             --polish 1   ACO dừng ở time_limit − polish_reserve, rồi polish best một lần.
//             --polish 2   như 1, và cứ --polish-every generation polish best nếu nó đổi từ lần trước.
//             --polish 0   tắt; termination_criterion() không chừa thời gian.
// ĐẦU VÀO:  solver.best_solution.  ĐẦU RA: best_solution đã polish; dòng [polish] (stdout).
// GỌI TỪ:   main.cpp (polish_periodic sau evaluate_ants, polish_final cuối run).
//
// Ở --polish 2, lộ trình đã polish THAY best_solution (và restart_best_solution nếu đó là cùng lời giải),
// nên pheromone được rải trên lộ trình đã polish. best_cost vẫn giữ profit CHƯA polish, để kiến được so
// với cái ACO tự tìm ra (lấy mức đã polish làm ngưỡng thì không kiến nào thắng được và run bị kẹt, thấy
// trong smoke test). Lời giải polish tốt nhất được giữ riêng (g_out) và ghi ra cuối run nếu nó tốt hơn
// lần polish cuối. Polish không rút RNG. Kết quả là lộ trình theo trạm: sequence = 0, các trạm, đích.
#include "station_ls.cpp"

struct PolishStat {
    int calls = 0, improved = 0;
    long long dP = 0;
    double secs = 0, last_dpct = 0;
} g_pol;
static int g_pknn[MAX_CITIES][MAX_KN];
static bool g_pknn_ready = false;
static double g_polished_cost = -1;         // best_cost right after the last polish

// station route of s: 0, the cities with picked items in tour order, the destination
static sls::Route route_from_state(const State& s) {
    const int dest = (int)nCities - 1;
    sls::Route R;
    R.pos.assign(nCities + 1, -1);
    R.picked.assign(nItems, 0);
    R.wst.assign(nCities + 1, 0); R.pst.assign(nCities + 1, 0);
    for (long j = 0; j < nItems; ++j)
        if (s.packing.picked[j]) {
            R.picked[j] = 1;
            const int u = cityIdToNodeIdx[items[j].city];
            R.wst[u] += items[j].weight; R.pst[u] += items[j].profit;
        }
    R.A.push_back(0);
    for (int i = 0; i < s.sequenceSize; ++i) {
        const int u = s.sequence[i];
        if (u != 0 && u != dest && u < (int)nCities && R.wst[u] > 0) R.A.push_back(u);
    }
    R.A.push_back(dest);
    sls::rebuild(R);
    return R;
}

// polish s in place within budget_s seconds; returns the new profit
static long long polish_state(State& s, double budget_s, int iteration, const char* tag) {
    const int K = 16, L = 1000;
    const auto t0 = chrono::steady_clock::now();
    auto left = [&]() { return budget_s - chrono::duration<double>(chrono::steady_clock::now() - t0).count(); };
    if (!g_pknn_ready) { grid_knn(K, g_pknn); g_pknn_ready = true; }
    sls::Route R = route_from_state(s);
    const long long P0 = R.P; const double T0 = R.T; const int a0 = R.m();
    if (P0 != s.packing.totalProfit || R.T > maxTime || R.W > capacity) {
        fprintf(stderr, "[polish] it=%d %s: input mismatch P=%lld/%ld T=%.3f W=%lld, skipped\n",
                iteration, tag, P0, s.packing.totalProfit, R.T, R.W);
        return s.packing.totalProfit;
    }
    sls::LSStats ls; sls::RefillStats rf;
    for (int r = 0; r < 3 && left() > 0; ++r) {
        const long long Pb = R.P; const double Tb = R.T;
        sls::route_ls(R, g_pknn, K, L, ls, max(0.0, left()));
        if (left() <= 0) break;
        sls::refill_items(R, rf);
        if (left() <= 0) break;
        sls::refill_cities(R, g_pknn, K, rf);
        sls::refill_items(R, rf);
        if (R.P == Pb && R.T >= Tb - 1e-6) break;
    }
    sls::rebuild(R);
    const double secs = chrono::duration<double>(chrono::steady_clock::now() - t0).count();
    g_pol.calls++; g_pol.secs += secs;
    if (R.P > P0 && R.T <= maxTime && R.W <= capacity) {
        g_pol.improved++; g_pol.dP += R.P - P0;
        g_pol.last_dpct = 100.0 * (R.P - P0) / (double)P0;
        s.sequenceSize = 0;
        for (int u : R.A) s.sequence[s.sequenceSize++] = u;
        for (long j = 0; j < nItems; ++j) s.packing.picked[j] = R.picked[j];
        s.packing.totalProfit = (long)R.P;
        s.packing.totalWeight = (long)R.W;
    }
    printf("[polish] it=%d %s P %lld -> %lld (%+.4f %%) T %.3f -> %.3f / %.3f stations %d -> %d "
           "oropt=%lld 2opt=%lld items+=%lld cities+=%lld %.2f s (budget %.1f) elapsed %.2f\n",
           iteration, tag, P0, R.P, 100.0 * (R.P - P0) / (double)max(1LL, P0), T0, R.T, maxTime, a0, R.m(),
           ls.oropt, ls.twoopt, rf.items_added, rf.cities_added, secs, budget_s, elapsed_time());
    fflush(stdout);
    return s.packing.totalProfit;
}

static State g_out;                         // --polish 2: best polished solution so far
static long long g_out_cost = -1;

// --polish 2: called after evaluate_ants(), before the MMAS deposit
static void polish_periodic(int iteration) {
    if (params.polish != 2 || params.polish_every <= 0 || iteration % params.polish_every) return;
    if (!solver.has_best_solution || solver.best_cost == g_polished_cost) return;
    const double budget = min(params.polish_max_s, params.time_limit - params.polish_reserve - elapsed_time());
    if (budget <= 0) return;
    const double unpolished = solver.best_cost;
    const bool same_restart = solver.has_restart_best && solver.restart_best_cost == unpolished;
    const long long P = polish_state(solver.best_solution, budget, iteration, "periodic");
    if (same_restart) solver.restart_best_solution = solver.best_solution;   // cost stays unpolished
    if (P > g_out_cost) { g_out = solver.best_solution; g_out_cost = P; }
    g_polished_cost = unpolished;
}

// end of run: polish the best within what is left of the time limit, then report/write the
// better of it and the best periodic polish (best_cost becomes the real profit of best_solution)
static void polish_final(int iteration) {
    if (params.polish == 0) return;
    if (solver.has_best_solution && solver.best_cost != g_polished_cost)
        polish_state(solver.best_solution, max(1.0, params.time_limit - elapsed_time()), iteration, "final");
    if (solver.has_best_solution) {
        if (g_out_cost > solver.best_solution.packing.totalProfit) solver.best_solution = g_out;
        solver.best_cost = (double)solver.best_solution.packing.totalProfit;
    }
    printf("[polish] summary calls=%d improved=%d dP=%lld time=%.2f s\n", g_pol.calls, g_pol.improved, g_pol.dP, g_pol.secs);
}
