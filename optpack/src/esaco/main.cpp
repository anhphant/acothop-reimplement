#include <bits/stdc++.h>
#include "helper/helper.cpp"
#include "helper/prof.cpp"
#include "problem/thopproblem.cpp"
#include "packing/packing.cpp"
#include "aco.cpp"
using namespace std;

int main(int argc, char* argv[]) {
    if (argc < 2) {
        log_debug("Usage: ", argv[0],
             " <input> [--ants N] [--time-limit T] [--local-search N]",
             " [--alpha A] [--beta B] [--rho R] [--delta D]",
             " [--seed S] [--output FILE] [--log FILE] [--ptries N]",
             " [--nnants N] [--nnls N]");
        return 1;
    }

    Parameter p;
    p.number_of_ants = 500;
    p.time_limit = 100.0;
    p.local_search_flag = 1;
    p.alpha1 = 1.0;
    p.alpha2 = 1.0;
    p.alpha3 = 0.0;
    p.alpha4 = 0.0;
    p.eps1 = 0.1;
    p.eps2 = 0.1;
    p.rho = 0.1;
    p.delta = 1.0;
    p.seed = 1910;
    p.ptries = 1;
    p.nn_ants = 20;
    p.nn_ls = 20;

    int i = 1;
    if (argc > 1 && argv[1][0] != '-') {
        p.inputfile = argv[1];
        i = 2;
    }

    for (; i < argc; i++) {
        string a = argv[i];
        string v = "";
        if (i + 1 < argc && argv[i + 1][0] != '-') {
            v = argv[++i];
        }
        if      (a == "--inputfile")                             p.inputfile = v;
        else if (a == "--output" || a == "--outputfile")         p.outputfile = v;
        else if (a == "--log" || a == "--logfile")               p.logfile = v;
        else if (a == "--ants")                                  p.number_of_ants = stoi(v);
        else if (a == "--time" || a == "--time-limit")           p.time_limit = stold(v);
        else if (a == "--localsearch" || a == "--local-search")  p.local_search_flag = stoi(v);
        else if (a == "--alpha" || a == "--alpha1")              p.alpha1 = stold(v);
        else if (a == "--beta" || a == "--alpha2")               p.alpha2 = stold(v);
        else if (a == "--alpha3")                                p.alpha3 = stold(v);
        else if (a == "--alpha4")                                p.alpha4 = stold(v);
        else if (a == "--eps1")                                  p.eps1 = stold(v);
        else if (a == "--eps2")                                  p.eps2 = stold(v);
        else if (a == "--rho")                                   p.rho = stold(v);
        else if (a == "--delta")                                 p.delta = stold(v);
        else if (a == "--seed")                                  p.seed = stoi(v);
        else if (a == "--ptries")                                p.ptries = stoi(v);
        else if (a == "--logscore")                              p.logscore = stoi(v);
        else if (a == "--sparse")                                p.sparse = stoi(v);
        else if (a == "--edgecache")                             p.edgecache = stoi(v);
        else if (a == "--csr")                              p.csr = stoi(v);
        else if (a == "--bounds")                           p.bounds = stoi(v);
        else if (a == "--interval")                         p.interval = stoi(v);
        else if (a == "--lazy-suffix")                      p.lazySuffix = stoi(v);
        else if (a == "--fenwick-distance")                 p.fenwickDistance = stoi(v);
        else if (a == "--topl")                             p.topL = stod(v);
        else if (a == "--max-generations")                       p.max_generations = stoi(v);
        else if (a == "--nnants")                                p.nn_ants = stoi(v);
        else if (a == "--nnls")                                  p.nn_ls = stoi(v);
        else if (a == "--esaco")                                 p.esaco = stoi(v);
        else if (a == "--esaco2")                                p.esaco2 = stoi(v);
        else if (a == "--esaco3")                                p.esaco3 = stoi(v);
        else if (a == "--lag")                                   p.lag = stoi(v);
        else if (a == "--lag-alpha")                             p.lag_alpha = stod(v);
        else if (a == "--lag-mode")                              p.lag_mode = stoi(v);
        else if (a == "--lag-q")                                 p.lag_q = stoi(v);
        else if (a == "--lag-beta")                              p.lag_beta = stod(v);
        else if (a == "--lag-detour")                            p.lag_detour = stoi(v);
        else if (a == "--lag-period")                            p.lag_period = stoi(v);
        else if (a == "--lag-src")                               p.lag_src = stoi(v);
        else if (a == "--lag-slack-zero")                        p.lag_slack_zero = stoi(v);
        else if (a == "--lag-fmax")                              p.lag_fmax = stod(v);
        else if (a == "--step-online")                          p.flag_online_step_by_step_pheromone_update = stoi(v);
        else if (a == "--delayed-online")                        p.flag_online_delayed_pheromone_update = stoi(v);
        else if (a == "--tries" || a == "--tours" || a == "--optimum" ||
                 a == "--q0" || a == "--elitistants" || a == "--rasranks" ||
                 a == "--dlb" || a == "--mmas" || a == "--as" || a == "--eas" ||
                 a == "--ras" || a == "--bwas" || a == "--acs") {
            // benign flags from aco++, ignore
        } else {
            log_debug("Unknown option: ", a);
            return 1;
        }
    }

    if (p.inputfile.empty()) {
        log_debug("main: error: input file not specified.");
        return 1;
    }
    if (p.ptries < 1) {
        log_debug("main: error: ptries must be >= 1.");
        return 1;
    }

    if (p.number_of_ants < 1 || p.number_of_ants > MAX_ANTS ||
        p.time_limit <= 0.0 || p.rho <= 0.0 || p.rho >= 1.0 ||
        p.eps1 <= 0.0 || p.eps2 <= 0.0 ||
        p.nn_ants < 1 || p.nn_ants > MAX_KN ||
        p.nn_ls < 1 || p.nn_ls > MAX_KN ||
        p.local_search_flag < 0 || p.local_search_flag > 3) {
        log_debug("main: error: invalid parameter range (ants/time/rho/eps/nnants/nnls/local-search).");
        return 1;
    }

    if (p.lag < 0 || p.lag > 1 || p.lag_mode < 0 || p.lag_mode > 1 ||
        p.lag_q < 1 || !(p.lag_beta > 0.0 && p.lag_beta <= 1.0) ||
        p.lag_period < 1 || !(p.lag_alpha >= 0.0) || !(p.lag_fmax >= 1.0) ||
        p.lag_src < 0 || p.lag_src > 1) {
        log_debug("main: error: invalid --lag* parameter (lag/mode/q/beta/period/alpha/fmax/src).");
        return 1;
    }

    log_debug("main: parsed arguments");
    log_debug("main: input file = ", p.inputfile);
    log_debug("main: ants = ", p.number_of_ants,
         ", time-limit = ", p.time_limit,
         ", local-search = ", p.local_search_flag);
    log_debug("main: alpha1 = ", p.alpha1, ", alpha2 = ", p.alpha2,
         ", alpha3 = ", p.alpha3, ", alpha4 = ", p.alpha4);
    log_debug("main: eps1 = ", p.eps1, ", eps2 = ", p.eps2,
         ", rho = ", p.rho, ", delta = ", p.delta);
    log_debug("main: seed = ", p.seed,
         ", output = ", p.outputfile,
         ", nnants = ", p.nn_ants, ", nnls = ", p.nn_ls);
    log_debug("main: ptries = ", p.ptries);

    params = p;
    packParams.ptries = params.ptries;
    packParams.logscore = params.logscore;
    packParams.sparse = params.sparse;
    packParams.edgecache = params.edgecache;
    packParams.csr = params.csr;
    packParams.bounds = params.bounds;
    packParams.interval = params.interval;
    packParams.lazySuffix = params.lazySuffix;
    packParams.topL = params.topL;
    packParams.fenwickDistance = params.fenwickDistance;

    if (!p.logfile.empty()) {
        if (freopen(p.logfile.c_str(), "w", stderr) == NULL) {
            log_debug("Cannot create/open log file: ", p.logfile);
            return 1;
        }
        log_debug("Log started");
    }

    string report_filename = "";
    if (!p.outputfile.empty()) {
        report_filename = p.outputfile + ".log";
    }
    if (!report_filename.empty()) {
        log_report_file = fopen(report_filename.c_str(), "w");
        if (log_report_file) {
            fprintf(log_report_file, "Parameter-settings: \n\n");
            fprintf(log_report_file, "--inputfile          %s\n", p.inputfile.c_str());
            fprintf(log_report_file, "--outputfile         %s\n", p.outputfile.c_str());
            fprintf(log_report_file, "--tries              1\n");
            fprintf(log_report_file, "--tours              0\n");
            fprintf(log_report_file, "--ptries             %d\n", p.ptries);
            fprintf(log_report_file, "--bounds             %d\n", p.bounds);
            fprintf(log_report_file, "--interval           %d\n", p.interval);
            fprintf(log_report_file, "--lazy-suffix        %d\n", p.lazySuffix);
            fprintf(log_report_file, "--topl               %g\n", p.topL);
            fprintf(log_report_file, "--fenwick-distance   %d\n", p.fenwickDistance);
            if (p.lag) {   // printed only when on, so --lag 0 logs stay byte-identical
                fprintf(log_report_file, "--lag                %d\n", p.lag);
                fprintf(log_report_file, "--lag-alpha          %g\n", p.lag_alpha);
                fprintf(log_report_file, "--lag-mode           %d\n", p.lag_mode);
                fprintf(log_report_file, "--lag-q              %d\n", p.lag_q);
                fprintf(log_report_file, "--lag-beta           %g\n", p.lag_beta);
                fprintf(log_report_file, "--lag-detour         %d\n", p.lag_detour);
                fprintf(log_report_file, "--lag-period         %d\n", p.lag_period);
                fprintf(log_report_file, "--lag-src            %d\n", p.lag_src);
                fprintf(log_report_file, "--lag-slack-zero     %d\n", p.lag_slack_zero);
                fprintf(log_report_file, "--lag-fmax           %g\n", p.lag_fmax);
            }
            fprintf(log_report_file, "--time               %.2f\n", p.time_limit);
            fprintf(log_report_file, "--seed               %d\n", p.seed);
            fprintf(log_report_file, "--optimum            1\n");
            fprintf(log_report_file, "--ants               %d\n", p.number_of_ants);
            fprintf(log_report_file, "--nnants             %d\n", p.nn_ants);
            fprintf(log_report_file, "--alpha              %.2f\n", p.alpha1);
            fprintf(log_report_file, "--beta               %.2f\n", p.alpha2);
            fprintf(log_report_file, "--rho                %.2f\n", p.rho);
            fprintf(log_report_file, "--q0                 0.00\n");
            fprintf(log_report_file, "--elitistants        0\n");
            fprintf(log_report_file, "--rasranks           0\n");
            fprintf(log_report_file, "--localsearch        %d\n", p.local_search_flag);
            fprintf(log_report_file, "--nnls               %d\n", p.nn_ls);
            fprintf(log_report_file, "--dlb                1\n");
            fprintf(log_report_file, "--as                 0\n");
            fprintf(log_report_file, "--eas                0\n");
            fprintf(log_report_file, "--ras                0\n");
            fprintf(log_report_file, "--mmas               1\n");
            fprintf(log_report_file, "--bwas               0\n");
            fprintf(log_report_file, "--acs                0\n\n\n");
            fprintf(log_report_file, "begin try 0 \n");
            fflush(log_report_file);
        }
    }

    PROF_START(tRead);
    if (!readData(p.inputfile)) {
        log_debug("Cannot read: ", p.inputfile);
        return 1;
    }

    PROF_STOP(tRead, P_INIT_READ);
    log_debug("main: input loaded (", nCities, " cities, ", nItems, " items)");

    { PROF_START(t); packInit(); PROF_STOP(t, P_INIT_PACKINIT); }
    log_debug("main: PackingPlan initialized");
    ACOinit();
    log_debug("main: AntColonyOptimization initialized");

    // Precompute top-8 p/w ratio aggregation per city (used by heuristic).
    { PROF_START(t); compute_city_topk(8); PROF_STOP(t, P_INIT_TOPK); }
    log_debug("main: top-K city aggregation computed (K=8)");

    // Precompute static heuristic (distance + item) factors — done once, reused each iteration.
    { PROF_START(t); Pheromone.compute_heuristic(); PROF_STOP(t, P_INIT_HEUR); }
    log_debug("main: heuristic precomputed");

    if (params.lag) {
        Lagrange.init();
        Lagrange.update(0);
        log_debug("main: Lagrangian potential initialized");
    }

    start_time = chrono::steady_clock::now();

    // Initial total information (matches realbench init_try: compute_total_information).
    { PROF_START(t); Pheromone.compute_total_information(); PROF_STOP(t, P_INIT_TOTAL0); }

    cout << "begin try 0 \n";
    cout.flush();

    int iteration = 1;   // matches realbench init_try (iteration starts at 1)
    PROF_START(tLoop);
    while(!termination_criterion() &&
          (params.max_generations == 0 || iteration <= params.max_generations)) {
        log_debug("aco: generation ", iteration, " start");
        auto ct1 = chrono::high_resolution_clock::now();
        PROF_START(tCons);
        Colony.ants_generation_and_activity();
        PROF_STOP(tCons, P_CONS);
        auto ct2 = chrono::high_resolution_clock::now();
        fprintf(stderr, "[prof] it=%d construction=%.1fms\n", iteration,
                chrono::duration_cast<chrono::microseconds>(ct2 - ct1).count() / 1000.0);
        { PROF_START(t); Optional.update_statistics(iteration); PROF_STOP(t, P_STAT); }
        { PROF_START(t); Pheromone.pheromone_evaporation(); PROF_STOP(t, P_EVAP); }
        { PROF_START(t); Optional.daemon_actions(iteration); PROF_STOP(t, P_DAEMON); }
        { PROF_START(t); Optional.search_control_and_statistics(iteration); PROF_STOP(t, P_SEARCHCTL); }
        // Compute total for the next generation (matches realbench pheromone_trail_update).
        {
            PROF_START(t);
            if (params.local_search_flag > 0)
                Pheromone.compute_nn_list_total_information();
            else
                Pheromone.compute_total_information();
            PROF_STOP(t, P_TOTALINFO);
        }
#ifdef LAG_REFRESH_TEST
        // Test-only (implement_lagrangian.md, Buoc 1): refreshing with an
        // unchanged city_factor[] must be a bit-exact no-op.
        Pheromone.refresh_heuristic();
#endif
        if (params.lag && iteration % params.lag_period == 0)
            Lagrange.update(iteration);
        PROF_ADD(C_GENS, 1);
        iteration++;
    }
    PROF_STOP(tLoop, P_LOOP);
    log_debug("aco: stopping after ", iteration, " generations");
    if (params.lag) Lagrange.report();
#ifdef ESACO_PROF
    prof_report(stderr);
    if (log_report_file) prof_report(log_report_file);
#endif

    cout << "end try 0 \n\n";
    printf("try          0,        best %10ld,        found at iteration %10d,        found at time %10.2f\n\n",
           (long int)Optional.best_cost, Optional.restart_found_best, elapsed_time());
    cout.flush();

    if (log_report_file) {
        fprintf(log_report_file, "end try 0 \n\n\n");
        fprintf(log_report_file, "[pack] bound_accepts=%lld bound_rejects=%lld "
                "exact_evals=%lld skipped_new_station=%lld suffix_rebuilds=%lld\n",
                (long long)cntBoundAccept, (long long)cntBoundReject,
                (long long)cntExactEval, (long long)cntSkippedNew,
                (long long)cntSuffixRebuild);
        fprintf(log_report_file, "[pack] topl_sorts=%lld topl_truncated_items=%lld\n",
                (long long)cntTopLSorts, (long long)cntTopLTruncated);
        fprintf(log_report_file, "[pack] fenwick_updates=%lld fenwick_queries=%lld "
                "new_station_accepts=%lld new_station_rejects=%lld "
                "existing_station_attempts=%lld\n",
                (long long)cntFenwickUpdates, (long long)cntFenwickQueries,
                (long long)cntNewStationAccept, (long long)cntNewStationReject,
                (long long)cntExistingAttempts);
#if defined(PACK_OPTIMER) || defined(PACK_OPTIMER_TOTAL)
        {   // calibrate TSC against steady_clock (~50 ms) to report ms
            auto c0 = chrono::steady_clock::now(); uint64_t r0 = __rdtsc();
            while (chrono::steady_clock::now() - c0 < chrono::milliseconds(50)) {}
            auto c1 = chrono::steady_clock::now(); uint64_t r1 = __rdtsc();
            double cyclesPerMs = (double)(r1 - r0) /
                chrono::duration<double, milli>(c1 - c0).count();
            fprintf(log_report_file, "[packtime] packing_ms=%.3f suffix_rebuild_ms=%.3f "
                    "fenwick_update_ms=%.3f fenwick_query_ms=%.3f\n",
                    tPackCycles / cyclesPerMs, tSuffixRebuildCycles / cyclesPerMs,
                    tFenwickUpdateCycles / cyclesPerMs, tFenwickQueryCycles / cyclesPerMs);
        }
#endif
        fprintf(log_report_file, "try          0,        best %10ld,        found at iteration %10d,        found at time %10.2f\n\n",
                (long int)Optional.best_cost, Optional.restart_found_best, elapsed_time());
        fflush(log_report_file);
        fclose(log_report_file);
        log_report_file = nullptr;
    }

    cout << fixed << setprecision(10)
         << "Best objective: " << Optional.best_cost << '\n'
         << "Runtime: " << elapsed_time() << " s\n";

    if (!p.outputfile.empty()) {
        ofstream out(p.outputfile);
        if (out.is_open()) {
            int tour[MAX_CITIES];
            int tourLen = Optional.best_solution.sequenceSize;
            for (int i = 0; i < tourLen; ++i) tour[i] = Optional.best_solution.sequence[i];
            Packing ultimate_packing = Optional.best_solution.packing;

            int output_cities[MAX_CITIES];
            int outCount = 0;
            for (int i = 1; i + 1 < tourLen; ++i) {
                int city = tour[i];
                bool hasPicked = false;
                for (int idx = cityItemStart[city]; idx < cityItemStart[city + 1]; ++idx) {
                    if (ultimate_packing.picked[itemsByCity[idx]]) {
                        hasPicked = true;
                        break;
                    }
                }
                if (hasPicked) {
                    output_cities[outCount++] = city;
                }
            }

            out << "[";
            for (int i = 0; i < outCount; ++i) {
                out << (output_cities[i] + 1);
                if (i + 1 < outCount) out << ", ";
            }
            out << "]\n";

            // items: list ALL picked items (checker reconstructs tour[1..n] and
            // sums collected items; dropping start/destination items under-reports)
            out << "[";
            bool first = true;
            for (int j = 0; j < nItems; ++j) {
                if (ultimate_packing.picked[j]) {
                    if (!first) out << ", ";
                    out << (items[j].id + 1);
                    first = false;
                }
            }
            out << "]\n";
            out.close();
            log_debug("main: saved best solution to ", p.outputfile);
        } else {
            log_debug("main: failed to open output file: ", p.outputfile);
        }
    }

    return 0;
}

