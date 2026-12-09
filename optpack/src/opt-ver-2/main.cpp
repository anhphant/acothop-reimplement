#include <bits/stdc++.h>
#include "helper/helper.cpp"
#include "problem/thopproblem.cpp"
#include "packing/packing.cpp"
#include "aco.cpp"
#include "ls/polish_aco.cpp"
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
    p.eps1 = 0.1;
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
        else if (a == "--alpha3" || a == "--alpha4") {
            // removed from the heuristic; accept 0 so existing run scripts keep working
            if (v.empty() || stold(v) != 0.0) {
                log_debug("main: error: ", a, " was removed (heuristic has no item factor); only 0 is accepted.");
                return 1;
            }
        }
        else if (a == "--eps1")                                  p.eps1 = stold(v);
        else if (a == "--eps2")                                  { /* removed with alpha3, ignored */ }
        else if (a == "--rho")                                   p.rho = stold(v);
        else if (a == "--delta")                                 p.delta = stold(v);
        else if (a == "--seed")                                  p.seed = stoi(v);
        else if (a == "--ptries")                                p.ptries = stoi(v);
        else if (a == "--nnants")                                p.nn_ants = stoi(v);
        else if (a == "--nnls")                                  p.nn_ls = stoi(v);
        else if (a == "--esaco")                                 p.esaco = stoi(v);
        else if (a == "--esaco2")                                p.esaco2 = stoi(v);
        else if (a == "--esaco3")                                p.esaco3 = stoi(v);
        else if (a == "--step-online")                           p.flag_online_step_by_step_pheromone_update = stoi(v);
        else if (a == "--delayed-online")                        p.flag_online_delayed_pheromone_update = stoi(v);
        else if (a == "--logscore")                              p.logscore = stoi(v);
        else if (a == "--max-generations")                       p.max_generations = stoi(v);
        else if (a == "--prepack")                               p.prepack = stoi(v);
        else if (a == "--rwt-a")                                 p.rwt_a = stod(v);
        else if (a == "--rwt-b")                                 p.rwt_b = stod(v);
        else if (a == "--rwt-cap")                               p.rwt_cap = stoi(v);
        else if (a == "--rwt-theta")                             p.rwt_theta = stoi(v);
        else if (a == "--rwt-adapt")                             p.rwt_adapt = stod(v);
        else if (a == "--rwt-mono")                              p.rwt_mono = stoi(v);
        else if (a == "--polish")                                p.polish = stoi(v);
        else if (a == "--polish-every")                          p.polish_every = stoi(v);
        else if (a == "--polish-reserve")                        p.polish_reserve = stod(v);
        else if (a == "--polish-max")                            p.polish_max_s = stod(v);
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
        p.eps1 <= 0.0 ||
        p.nn_ants < 1 || p.nn_ants > MAX_KN ||
        p.nn_ls < 1 || p.nn_ls > MAX_KN ||
        p.local_search_flag < 0 || p.local_search_flag > 3) {
        log_debug("main: error: invalid parameter range (ants/time/rho/eps/nnants/nnls/local-search).");
        return 1;
    }

    log_debug("main: parsed arguments");
    log_debug("main: input file = ", p.inputfile);
    log_debug("main: ants = ", p.number_of_ants,
         ", time-limit = ", p.time_limit,
         ", local-search = ", p.local_search_flag);
    log_debug("main: alpha1 = ", p.alpha1, ", alpha2 = ", p.alpha2);
    log_debug("main: eps1 = ", p.eps1,
         ", rho = ", p.rho, ", delta = ", p.delta);
    log_debug("main: seed = ", p.seed,
         ", output = ", p.outputfile,
         ", nnants = ", p.nn_ants, ", nnls = ", p.nn_ls);

    params = p;
    packParams.ptries = params.ptries;
    packParams.logscore = params.logscore;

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
            fprintf(log_report_file, "--prepack            %d\n", p.prepack);
            fprintf(log_report_file, "--rwt-a              %.4f\n", p.rwt_a);
            fprintf(log_report_file, "--rwt-b              %.4f\n", p.rwt_b);
            fprintf(log_report_file, "--rwt-cap            %d\n", p.rwt_cap);
            fprintf(log_report_file, "--rwt-theta          %d\n", p.rwt_theta);
            fprintf(log_report_file, "--rwt-adapt          %.4f\n", p.rwt_adapt);
            if (p.rwt_mono)   // printed only when on, so the default .sol.log stays unchanged (E0)
                fprintf(log_report_file, "--rwt-mono           %d\n", p.rwt_mono);
            if (p.polish)   // printed only when on, so --polish 0 keeps the .sol.log unchanged
                fprintf(log_report_file, "--polish             %d (every %d, reserve %.1f s, max %.1f s)\n",
                        p.polish, p.polish_every, p.polish_reserve, p.polish_max_s);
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

    if (!readData(p.inputfile)) {
        log_debug("Cannot read: ", p.inputfile);
        return 1;
    }

    log_debug("main: input loaded (", nCities, " cities, ", nItems, " items)");

    packInit();
    log_debug("main: PackingPlan initialized");
    ACOinit();
    log_debug("main: AntColonyOptimization initialized");

    // Precompute the static (distance-only) heuristic for kNN arcs, done once.
    Pheromone.compute_heuristic();
    log_debug("main: heuristic precomputed");

#ifdef STAT_PROF
    pk_calibrate();
    pk = PackStat{};   // profile only the main loop (drop the ACOinit pack)
#endif
    start_time = chrono::steady_clock::now();

    // Initial total information (matches realbench init_try: compute_total_information).
    Pheromone.compute_total_information();

    cout << "begin try 0 \n";
    cout.flush();

    int iteration = 1;   // matches realbench init_try (iteration starts at 1)
    while(!termination_criterion() &&
          (params.max_generations == 0 || iteration <= params.max_generations)) {
        log_debug("aco: generation ", iteration, " start");
        auto ct1 = chrono::high_resolution_clock::now();
        Colony.ants_generation_and_activity();
        auto ct2 = chrono::high_resolution_clock::now();
        fprintf(stderr, "[prof] it=%d construction=%.1fms\n", iteration,
                chrono::duration_cast<chrono::microseconds>(ct2 - ct1).count() / 1000.0);
        fprintf(stderr, "[prof] it=%d best_next calls=%lld backup_hit=%lld ring=%lld ring_cells=%lld none=%lld\n",
                iteration, nextGrid.calls, nextGrid.hit_backup, nextGrid.ring_calls, nextGrid.ring_cells, nextGrid.none);
        nextGrid.calls = nextGrid.hit_backup = nextGrid.ring_calls = nextGrid.ring_cells = nextGrid.none = 0;
#ifdef STAT_PROF
        sp.t_cons += chrono::duration<double>(ct2 - ct1).count();
#endif
        Optional.update_statistics(iteration);
        if (params.polish == 2) polish_periodic(iteration);
#ifdef STAT_PROF
        double q1 = sp_now();
#endif
        Pheromone.pheromone_evaporation();
#ifdef STAT_PROF
        double q2 = sp_now();
#endif
        Optional.daemon_actions(iteration);
#ifdef STAT_PROF
        double q3 = sp_now();
#endif
        Optional.search_control_and_statistics(iteration);
#ifdef STAT_PROF
        double q4 = sp_now();
#endif
        // Compute total for the next generation (matches realbench pheromone_trail_update).
        if (params.local_search_flag > 0)
            Pheromone.compute_nn_list_total_information();
        else
            Pheromone.compute_total_information();
#ifdef STAT_PROF
        double q5 = sp_now();
        sp.t_evap += q2 - q1; sp.t_daemon += q3 - q2; sp.t_search_ctl += q4 - q3; sp.t_total_info += q5 - q4;
#endif
        iteration++;
    }
    log_debug("aco: stopping after ", iteration, " generations");
    if (params.polish) polish_final(iteration - 1);
    printf("Generations: %d\nPacking calls: %lld\n", iteration - 1, g_pack_calls);
    fp_report();
#ifdef STAT_PROF
    {
        double loop = elapsed_time();   // clock already excludes measurement overhead
        double other = loop - sp.t_cons - sp.t_prepack - sp.t_ls - sp.t_postpack
                       - sp.t_evap - sp.t_daemon - sp.t_total_info;
        auto row = [&](const char* n, double t) { printf("[stat] %-26s %9.2f s %6.2f %%\n", n, t, 100 * t / loop); };
        printf("[stat] loop_wall=%.2f s (measurement overhead excluded: %.2f s)\n", loop, sp.t_overhead);
        row("tour_construction", sp.t_cons);
        row("pack_before_2opt", sp.t_prepack);
        row("2opt", sp.t_ls);
        row("pack_after_2opt", sp.t_postpack);
        row("pheromone_update", sp.t_evap + sp.t_daemon + sp.t_total_info);
        row("  evaporation", sp.t_evap);
        row("  deposit+limits(daemon)", sp.t_daemon);
        row("  total_info(nn_list)", sp.t_total_info);
        row("other", other);
        row("  search_control", sp.t_search_ctl);
        double A = sp.ants ? (double)sp.ants : 1;
        printf("[stat] ants=%lld ls_changed=%lld (%.2f %%) ls_exch_avg=%.1f\n", sp.ants, sp.ls_changed, 100 * sp.ls_changed / A, sp.ls_exch / A);
        printf("[stat] len_before_avg=%.0f len_after_avg=%.0f (%.3f %%)\n", sp.sum_len0 / A, sp.sum_len1 / A, 100 * (sp.sum_len1 - sp.sum_len0) / sp.sum_len0);
        printf("[stat] profit post>pre=%lld (%.2f %%, avg +%.0f) post<pre=%lld (%.2f %%, avg -%.0f) equal=%lld reverts=%lld\n",
               sp.prof_up, 100 * sp.prof_up / A, sp.prof_up ? sp.sum_gain_up / sp.prof_up : 0.0,
               sp.prof_down, 100 * sp.prof_down / A, sp.prof_down ? sp.sum_loss_down / sp.prof_down : 0.0, sp.prof_eq, sp.reverts);
        printf("[stat] ant_beats_best_so_far=%lld zero_profit=%lld\n", sp.pack_global_best, sp.pack_zero);
        printf("[stat] cities_avg=%.1f / %ld stations_avg=%.1f\n", sp.sum_cities / A, nCities, sp.sum_stations / A);
        printf("[stat] W/C avg=%.4f min=%.4f max=%.4f (>=0.999: %lld)\n", sp.sum_wcap / A, sp.min_wcap, sp.max_wcap, sp.cap_binding);
        printf("[stat] t/T avg=%.6f min=%.6f max=%.6f (>=0.999: %lld)\n", sp.sum_tT / A, sp.min_tT, sp.max_tT, sp.time_binding);
        // ---- round 2 ----
        const char* pn[6] = {"start", "knn_roulette", "esaco_tier2", "knn_argmax", "global_best_next", "no_end(all/sentinel)"};
        printf("[stat2] construction end path (all ants / ants with t/T<0.1 = %lld):\n", sp.short_ants);
        for (int k = 0; k < 6; ++k)
            printf("[stat2]   %-22s %8lld %6.2f %% | %8lld\n", pn[k], sp.end_path[k], 100 * sp.end_path[k] / A, sp.short_end_path[k]);
        printf("[stat2] pack: all_items_feasible=%lld (%.2f %%) all_selected=%lld (%.2f %%) sel/avail avg=%.4f avail_profit<=global_best=%lld (%.2f %%)\n",
               sp.allfeas, 100 * sp.allfeas / A, sp.allsel, 100 * sp.allsel / A, sp.sum_selratio / A, sp.hopeless, 100 * sp.hopeless / A);
        double hz = pk_hz();
        auto S_ = [&](unsigned long long c) { return (double)c / hz; };
        double tot = S_(pk.c_total);
        auto prow = [&](const char* n, unsigned long long c, long long calls) {
            printf("[pack] %-30s %9.2f s %6.2f %% of pack  calls=%lld\n", n, S_(c), 100 * S_(c) / tot, calls);
        };
        printf("[pack] pack() calls=%lld attempts(ptries)=%lld  tsc=%.3f GHz  timer reads=%lld (est. cost %.2f s, %.1f ns/read)\n",
               pk.calls, pk.attempts, hz / 1e9, pk.tsc_reads, pk.tsc_reads * g_tsc_read_cost, 1e9 * g_tsc_read_cost);
        prow("total (inside pack)", pk.c_total, pk.calls);
        prow("memset result picked[]", pk.c_memset, pk.calls);
        prow("item collection", pk.c_collect, pk.calls);
        prow("log d_end (score prep)", pk.c_logd, pk.calls);
        prow("RNG theta/delta/gamma", pk.c_rng, pk.attempts);
        prow("scoring", pk.c_score, pk.attempts);
        prow("sorting (radix)", pk.c_sort, pk.attempts);
        prow("greedy (whole)", pk.c_greedy, pk.attempts);
        prow("  tt eval: exact sweep", pk.c_exact, pk.exact_n);
        prow("  tt eval: recompute", pk.c_recomp, pk.recomp_n);
        prow("  tt eval: rebuild A", pk.c_rebuild, pk.rebuild_n);
        unsigned long long rest = pk.c_greedy - pk.c_exact - pk.c_recomp - pk.c_rebuild;
        prow("  bounds/decisions/updates", rest, pk.tried);
        prow("cleanup+best snapshot", pk.c_cleanup, pk.attempts);
        prow("finalize result", pk.c_final, pk.calls);
        printf("[pack] %-30s %9.2f s (outside pack(): by-value return + copy-assign of Packing, %zu bytes)  calls=%lld\n",
               "result copy", S_(pk.c_copy), sizeof(Packing), pk.calls);
        printf("[pack] PackIterative: 0 calls, BitFlip: 0 calls (not implemented in opt-ver-2 pack(); ptries=%d greedy only)\n", packParams.ptries);
        printf("[pack] heap allocation inside pack(): none (all buffers static); local Packing on stack\n");
        printf("[pack] items avail=%lld tried=%lld cap_skip=%lld | time rejects: lb=%lld lb2=%lld mindt=%lld exact_rej=%lld | accepted=%lld (fast=%lld exact_acc=%lld)\n",
               pk.items_avail, pk.tried, pk.cap_skip, pk.lb_skip, pk.lb2_skip, pk.mindt_skip, pk.exact_rej, pk.accepted, pk.fast, pk.exact_acc);
        printf("[pack] exact sweeps=%lld (avg len %.1f) recompute=%lld (avg len %.1f) rebuildA=%lld (avg len %.1f) sds queries=%lld\n",
               pk.exact_n, pk.exact_n ? (double)pk.exact_len / pk.exact_n : 0.0, pk.recomp_n, pk.recomp_n ? (double)pk.recomp_len / pk.recomp_n : 0.0,
               pk.rebuild_n, pk.rebuild_n ? (double)pk.rebuild_len / pk.rebuild_n : 0.0, pk.sds_n);
        {
            const char* cn[8] = {"cap_skip", "lb_skip (time bound)", "lb2_skip (SDS bound)", "mindt_skip",
                                 "fast accept, new station", "fast accept, old station", "exact sweep", "other"};
            double sdt = 0; long long sn = 0;
            for (int c = 0; c < 8; ++c) { sdt += pk_cls_c[c]; sn += pk_cls_n[c]; }
            printf("[item] greedy loop, sampled 1/64 items (n=%lld): share of loop time, ns/item, %% with SDS query, %% with recompute/rebuild\n", sn);
            for (int c = 0; c < 8; ++c)
                if (pk_cls_n[c])
                    printf("[item]   %-26s items=%5.1f %%  time=%5.1f %%  %7.1f ns/item  sds=%5.1f %%  rec=%5.1f %%\n", cn[c],
                           100.0 * pk_cls_n[c] / sn, 100.0 * pk_cls_c[c] / sdt, 1e9 * S_(pk_cls_c[c]) / pk_cls_n[c],
                           100.0 * pk_cls_sds[c] / pk_cls_n[c], 100.0 * pk_cls_rec[c] / pk_cls_n[c]);
        }
        printf("[ovh] measurement excluded from clock: shadow-pack+per-ant eval=%.2f s, pack timer reads=%.2f s\n", sp.t_overhead, sp.t_tsc_overhead);
    }
#endif
#ifdef PACK_PROF
    fprintf(stderr, "[packprof] calls=%lld prep=%.2fs score=%.2fs sort=%.2fs greedy=%.2fs\n"
            "[packprof] items=%lld ties=%lld cap_skip=%lld tried=%lld lb_skip=%lld fast=%lld exact=%lld exact_len=%lld recomp=%lld recomp_len=%lld\n"
            "[packprof] newst=%lld shift=%lld unshift=%lld accepted=%lld rejected=%lld stations=%lld\n",
            g_pack_calls, pp.t_prep, pp.t_score, pp.t_sort, pp.t_greedy, pp.items, pp.ties, pp.cap_skip, pp.tried, pp.lb_skip,
            pp.fast, pp.exact, pp.exact_len, pp.recomp, pp.recomp_len, pp.newst, pp.shift, pp.unshift, pp.accepted, pp.rejected, pp.stations);
    fprintf(stderr, "[packprof] exact_acc=%lld (len %.0f) exact_rej=%lld (len %.0f) early_rej=%lld lb2_skip=%lld rebuilds=%lld\n",
            pp.exact_acc, pp.exact_acc ? (double)pp.exact_acc_len / pp.exact_acc : 0.0,
            pp.exact_rej, pp.exact_rej ? (double)pp.exact_rej_len / pp.exact_rej : 0.0,
            pp.early_rej, pp.lb2_skip, pp.rebuilds);
#endif

    cout << "end try 0 \n\n";
    printf("try          0,        best %10ld,        found at iteration %10d,        found at time %10.2f\n\n",
           (long int)Optional.best_cost, Optional.restart_found_best, elapsed_time());
    cout.flush();

    if (log_report_file) {
        fprintf(log_report_file, "end try 0 \n\n\n");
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

