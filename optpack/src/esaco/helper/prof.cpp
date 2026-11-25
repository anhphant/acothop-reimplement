// Opt-in section profiler (compile with -DESACO_PROF). Without the macro every
// PROF_* expands to nothing, so the production binary is unchanged.
// Timers use rdtsc (calibrated against steady_clock at report time); each
// START/STOP pair costs ~20-40 cycles, so only fairly coarse sections are timed
// and the hot per-step construction path is measured by subtraction + counters.
#pragma once
#ifdef ESACO_PROF
#include <x86intrin.h>

enum ProfId {
    // initialisation (before the time limit starts)
    P_INIT_READ, P_INIT_PACKINIT, P_INIT_KNN, P_INIT_NNT_GREEDY, P_INIT_NNT_LS,
    P_INIT_NNT_PACK, P_INIT_PHER, P_INIT_TOPK, P_INIT_HEUR, P_INIT_TOTAL0,
    // main loop
    P_LOOP,
    P_CONS, P_CONS_INITANTS, P_CONS_STEPS, P_CONS_FULLSCAN, P_CONS_TIER2, P_CONS_DELAYED,
    P_STAT, P_STAT_PACK_PRE, P_STAT_LS, P_STAT_PACK_POST, P_STAT_BEST,
    P_LS_NNLIST, P_LS_CITYNN,
    P_EVAP, P_DAEMON, P_SEARCHCTL, P_TOTALINFO,
    // inside pack()
    P_PK_SETUP, P_PK_SCORE, P_PK_SORT, P_PK_GREEDY, P_PK_SHIFT, P_PK_SWEEP, P_PK_BEST, P_PK_FINAL,
    P_COUNT
};
enum ProfCnt {
    C_GENS, C_STEPS, C_FULLSCAN, C_FULLSCAN_CITIES, C_TIER2, C_PACK_CALLS, C_PACK_TOURLEN,
    C_PACK_TOURITEMS, C_PACK_ITEMS_TRIED, C_PACK_NEWSTATION, C_PACK_SWEEP_STEPS,
    C_PACK_SHIFT_STEPS, C_PACK_ACCEPT, C_LS_CALLS, C_LS_N, C_CNT
};

static uint64_t profCycles[P_COUNT];
static uint64_t profCalls[P_COUNT];
static int64_t profCnt[C_CNT];

#define PROF_START(v) const uint64_t v = __rdtsc()
#define PROF_STOP(v, id) (profCycles[id] += __rdtsc() - (v), ++profCalls[id])
#define PROF_ADD(c, n) (profCnt[c] += (n))

static void prof_report(FILE* f) {
    auto c0 = std::chrono::steady_clock::now(); uint64_t r0 = __rdtsc();
    while (std::chrono::steady_clock::now() - c0 < std::chrono::milliseconds(100)) {}
    auto c1 = std::chrono::steady_clock::now(); uint64_t r1 = __rdtsc();
    const double cpm = (double)(r1 - r0) /
        std::chrono::duration<double, std::milli>(c1 - c0).count();
    auto ms = [&](int id) { return profCycles[id] / cpm; };
    const double loop = ms(P_LOOP) > 0 ? ms(P_LOOP) : 1.0;
    const double gens = profCnt[C_GENS] > 0 ? (double)profCnt[C_GENS] : 1.0;

    struct Row { int id; int depth; const char* name; };
    static const Row init[] = {
        {P_INIT_READ, 1, "readData"}, {P_INIT_PACKINIT, 1, "packInit"},
        {P_INIT_KNN, 1, "kNN lists (O(n^2 log n))"},
        {P_INIT_NNT_GREEDY, 1, "NN tour greedy (O(n^2))"},
        {P_INIT_NNT_LS, 1, "NN tour local search"},
        {P_INIT_NNT_PACK, 1, "NN tour pack"},
        {P_INIT_PHER, 1, "Pheromone.init"}, {P_INIT_TOPK, 1, "compute_city_topk"},
        {P_INIT_HEUR, 1, "compute_heuristic"}, {P_INIT_TOTAL0, 1, "compute_total_information (initial)"},
    };
    static const Row loopRows[] = {
        {P_CONS, 1, "construction (Colony.ants_generation_and_activity)"},
        {P_CONS_INITANTS, 2, "initialize_ants"},
        {P_CONS_STEPS, 2, "step loop (all move_next)"},
        {P_CONS_FULLSCAN, 3, "choose_best_next full scan O(n)"},
        {P_CONS_TIER2, 3, "ESACO S3 tier-2 roulette"},
        {P_CONS_DELAYED, 2, "online_delayed_update"},
        {P_STAT, 1, "update_statistics"},
        {P_STAT_PACK_PRE, 2, "pack (before LS)"},
        {P_STAT_LS, 2, "local search (ls_run)"},
        {P_LS_NNLIST, 3, "compute_local_nn_lists"},
        {P_LS_CITYNN, 4, "build_city_nn (one-off)"},
        {P_STAT_PACK_POST, 2, "pack (after LS)"},
        {P_STAT_BEST, 2, "best/restart-best copy + print"},
        {P_EVAP, 1, "pheromone_evaporation"},
        {P_DAEMON, 1, "daemon_actions (deposit)"},
        {P_SEARCHCTL, 1, "search_control (branching/restart)"},
        {P_TOTALINFO, 1, "compute_(nn_list_)total_information"},
    };
    static const Row packRows[] = {
        {P_PK_SETUP, 1, "setup (prefix dist, item filter)"},
        {P_PK_SCORE, 1, "score items"},
        {P_PK_SORT, 1, "sort / top-L"},
        {P_PK_GREEDY, 1, "greedy loop"},
        {P_PK_SHIFT, 2, "station insert/remove shift O(k)"},
        {P_PK_SWEEP, 2, "exact time sweep O(k)"},
        {P_PK_BEST, 1, "best snapshot + sparse reset"},
        {P_PK_FINAL, 1, "finalize (reset in_tour, totals)"},
    };
    auto pr = [&](const Row& r, double ref, const char* refName) {
        fprintf(f, "[prof] %*s%-*s %12.1f ms %6.2f%% of %s  calls=%llu  per_gen=%.2f ms\n",
                2 * r.depth, "", 52 - 2 * r.depth, r.name, ms(r.id), 100.0 * ms(r.id) / ref,
                refName, (unsigned long long)profCalls[r.id], ms(r.id) / gens);
    };
    double initTot = 0;
    for (auto& r : init) initTot += ms(r.id);
    fprintf(f, "\n[prof] ===== initialisation (not counted in --time-limit) total %.1f ms =====\n", initTot);
    for (auto& r : init) pr(r, initTot, "init");
    fprintf(f, "[prof] ===== main loop %.1f ms, %lld generations (%.1f ms/gen) =====\n",
            loop, (long long)profCnt[C_GENS], loop / gens);
    double sum1 = 0;
    for (auto& r : loopRows) { pr(r, loop, "loop"); if (r.depth == 1) sum1 += ms(r.id); }
    fprintf(f, "[prof]   %-50s %12.1f ms %6.2f%% of loop\n", "(unaccounted)", loop - sum1,
            100.0 * (loop - sum1) / loop);
    const double packTot = ms(P_STAT_PACK_PRE) + ms(P_STAT_PACK_POST);
    fprintf(f, "[prof] ===== inside pack() (all calls incl. init) =====\n");
    for (auto& r : packRows) pr(r, packTot > 0 ? packTot : 1.0, "pack");
    fprintf(f, "[prof] ===== counters =====\n");
    fprintf(f, "[prof] steps=%lld fullscan=%lld (cities scanned %lld) tier2=%lld\n",
            (long long)profCnt[C_STEPS], (long long)profCnt[C_FULLSCAN],
            (long long)profCnt[C_FULLSCAN_CITIES], (long long)profCnt[C_TIER2]);
    const double pc = profCnt[C_PACK_CALLS] > 0 ? (double)profCnt[C_PACK_CALLS] : 1.0;
    fprintf(f, "[prof] pack calls=%lld avg tourLen=%.0f avg tourItems=%.0f avg itemsTried=%.0f "
            "avg newStationTries=%.0f avg accepted=%.0f avg sweepSteps=%.0f avg shiftSteps=%.0f\n",
            (long long)profCnt[C_PACK_CALLS], profCnt[C_PACK_TOURLEN] / pc,
            profCnt[C_PACK_TOURITEMS] / pc, profCnt[C_PACK_ITEMS_TRIED] / pc,
            profCnt[C_PACK_NEWSTATION] / pc, profCnt[C_PACK_ACCEPT] / pc,
            profCnt[C_PACK_SWEEP_STEPS] / pc, profCnt[C_PACK_SHIFT_STEPS] / pc);
    fprintf(f, "[prof] ls calls=%lld avg n=%.0f\n", (long long)profCnt[C_LS_CALLS],
            profCnt[C_LS_CALLS] ? (double)profCnt[C_LS_N] / profCnt[C_LS_CALLS] : 0.0);
    fflush(f);
}
#else
#define PROF_START(v) ((void)0)
#define PROF_STOP(v, id) ((void)0)
#define PROF_ADD(c, n) ((void)0)
#endif
