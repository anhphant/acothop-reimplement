// LÀM GÌ:   phần "não" của một generation: với từng con kiến chạy 2-opt và chọn đồ, giữ lời giải tốt
//           nhất (của vòng, từ lần restart, từ đầu), rải pheromone theo lịch MMAS, restart khi đàn bị kẹt.
// ĐẦU VÀO:  Colony (lộ trình vừa vẽ), Pheromone.  ĐẦU RA: best_solution / best_cost.
// GỌI TỪ:   main.cpp (vòng lặp chính), extensions/polish (đọc và thay best_solution).
// GỐC:      update_statistics / daemon_actions / search_control của aco++ (realbench).

class Solver {
public:
    State best_solution;                  // best-so-far (global best)
    double best_cost = -INF;         // profit of best_solution (maximize)
    bool has_best_solution = false;

    State restart_best_solution;          // best since last restart
    double restart_best_cost = -INF;
    bool has_restart_best = false;

    double UB = 0;                   // sum of all item profits (for fitness)

    int u_gb = 25;                        // update global/restart best every u_gb iterations
    int restart_iteration = 1;            // iteration when last restart happened (realbench init_try)
    int restart_found_best = 0;           // iteration when restart-best was found/improved (MMAS schedule)
    int best_found_iteration = 0;         // iteration when best_solution was found (0 = initial NN tour)
    double best_found_time = 0.0;         // elapsed_time() at that moment (reported as "found at")
    double lambda = 0.05;                 // lambda-branching factor parameter
    double branch_fac = 1.00001;          // stagnation threshold
    double branching_factor = 0.0;

    Ant* iter_best_ant = nullptr;         // iteration-best ant
    double iter_best_cost = -INF;

    // THOP is maximization; convert profit to a minimization fitness
    double fitness(double cost) const { return UB + 1.0 - cost; }

    void init_upper_bound() {
        UB = compute_upper_bound();
    }

    void deposit_solution(State& s, double cost) {
        if (s.sequenceSize < 2) return;
        double d_tau = 1.0 / fitness(cost);
        for (int i = 0; i + 1 < s.sequenceSize; ++i)
            Pheromone.deposit_pheromone_on_the_visited_arc(
                s.sequence[i], s.sequence[i + 1], d_tau);
        // realbench global_update_pheromone deposits on the CLOSED tour, which
        // includes the dummy node arcs: dest -> dummy and dummy -> start.
        const int dummy = nCities;
        Pheromone.deposit_pheromone_on_the_visited_arc(
            s.sequence[s.sequenceSize - 1], dummy, d_tau);
        Pheromone.deposit_pheromone_on_the_visited_arc(
            dummy, s.sequence[0], d_tau);
    }

    /*------------------------------------------------------------*/

    // Step 1: every ant draws a route (core/colony.cpp). Timed for the [prof] line.
    void build_routes(int iteration) {
        auto t1 = chrono::high_resolution_clock::now();
        Colony.ants_build_routes();
        auto t2 = chrono::high_resolution_clock::now();
        log_generation_construction(iteration, chrono::duration_cast<chrono::microseconds>(t2 - t1).count() / 1000.0);
        SP(sp.t_cons += chrono::duration<double>(t2 - t1).count());
    }

    // One generation, steps 2-4: shorten every ant's route with 2-opt, pack its items, keep the
    // iteration best, then the best-so-far. Per ant, LS and pack alternate (RNG order of realbench).
    void evaluate_ants(int iteration) {
        double pack_time = 0, ls_time = 0;   // microseconds, for the [prof] line
        iter_best_cost = -INF; iter_best_ant = nullptr;
        const bool do_prepack = (params.prepack != 0 || params.local_search_flag == 0);
        if (do_prepack) pack_before_2opt(pack_time);
        else pre_ls_cost.assign(Colony.antsCount, -INF);
        for (int a = 0; a < Colony.antsCount; ++a) {
            Ant& ant = Colony.ants[a];
            if (ant.state.sequenceSize == 0) continue;
            SP(stat_ant_before_ls(ant, pre_ls_cost[a], do_prepack));
            const double cost = (params.local_search_flag > 0)
                ? shorten_and_pack_ant(iteration, a, do_prepack, pack_time, ls_time) : pre_ls_cost[a];
            if (cost > iter_best_cost) { iter_best_cost = cost; iter_best_ant = &ant; }
            // realbench local_search() checks the time limit after every ant when LS is on
            if (params.local_search_flag > 0 && termination_criterion()) break;
        }
        log_generation_pack_ls(iteration, pack_time, ls_time);
        if (iter_best_ant != nullptr) remember_best_solution(iteration);
    }

    // Kept per ant only when packing before 2-opt (--prepack 1, or no LS): its cost, and with LS
    // also its route and plan, so that a worse post-LS solution can be reverted.
    vector<double> pre_ls_cost;
    vector<int> pre_seq, pre_seq_size;
    vector<uint8_t> pre_picked;
    vector<int64_t> pre_weight, pre_profit;

    // --prepack 0 (default): with LS on, the pre-LS pack is skipped. On pla85900 it never produced
    // the iteration best and triggered an LS revert in only 2.5 % of the cases, while costing half of
    // all pack calls. Without it there is no revert: the post-LS tour and plan are always kept.
    void pack_before_2opt(double& pack_time) {
        const int na = Colony.antsCount;
        const bool keep = params.local_search_flag > 0;
        pre_ls_cost.assign(na, 0.0);
        pre_seq_size.assign(na, 0);
        pre_seq.assign((size_t)na * MAX_CITIES, 0);
        if (keep) { pre_picked.assign((size_t)na * nItems, 0); pre_weight.assign(na, 0); pre_profit.assign(na, 0); }
        for (int a = 0; a < na; ++a) {
            Ant& ant = Colony.ants[a];
            if (ant.state.sequenceSize == 0) { pre_ls_cost[a] = -INF; continue; }
            auto t1 = chrono::high_resolution_clock::now();
            pre_ls_cost[a] = ant.state.solution_cost();
            auto t2 = chrono::high_resolution_clock::now();
            pack_time += chrono::duration_cast<chrono::microseconds>(t2 - t1).count();
            SP(sp.t_prepack += chrono::duration<double>(t2 - t1).count());
            pre_seq_size[a] = ant.state.sequenceSize;
            for (int i = 0; i < ant.state.sequenceSize; ++i) pre_seq[(size_t)a * MAX_CITIES + i] = ant.state.sequence[i];
            if (keep) {
                memcpy(&pre_picked[(size_t)a * nItems], ant.state.packing.picked, nItems);
                pre_weight[a] = ant.state.packing.totalWeight;
                pre_profit[a] = ant.state.packing.totalProfit;
            }
        }
    }

    // 2-opt on ant a's route, then pack it. With --prepack 1 a worse result is reverted.
    double shorten_and_pack_ant([[maybe_unused]] int iteration, int a, bool do_prepack, double& pack_time, double& ls_time) {
        Ant& ant = Colony.ants[a];
        double cost = pre_ls_cost[a];
        SP(stat_ant_ls_start());
        auto t3 = chrono::high_resolution_clock::now();
        ls_run(ant.state, params.local_search_flag);
        auto t4 = chrono::high_resolution_clock::now();
        ls_time += chrono::duration_cast<chrono::microseconds>(t4 - t3).count();
        const double post_ls_cost = ant.state.solution_cost();
        auto t5 = chrono::high_resolution_clock::now();
        pack_time += chrono::duration_cast<chrono::microseconds>(t5 - t4).count();
        const bool revert = do_prepack && post_ls_cost < pre_ls_cost[a];
        if (revert) {
            ant.state.sequenceSize = pre_seq_size[a];
            for (int i = 0; i < pre_seq_size[a]; ++i) ant.state.sequence[i] = pre_seq[(size_t)a * MAX_CITIES + i];
            memcpy(ant.state.packing.picked, &pre_picked[(size_t)a * nItems], nItems);
            ant.state.packing.totalWeight = pre_weight[a];
            ant.state.packing.totalProfit = pre_profit[a];
        } else {
            cost = post_ls_cost;
        }
        SP(stat_ant_after_ls(iteration, a, ant, post_ls_cost, cost, revert,
                             chrono::duration<double>(t4 - t3).count(), chrono::duration<double>(t5 - t4).count(),
                             has_best_solution, best_cost));
        return cost;
    }

    // Step 4: the iteration best may become the best-so-far and the restart best;
    // the MMAS trail limits follow the best-so-far.
    void remember_best_solution(int iteration) {
        bool is_new_best = (!has_best_solution || iter_best_cost > best_cost);
        if (is_new_best) {
            best_cost = iter_best_cost;
            best_solution = iter_best_ant->state;
            has_best_solution = true;
            restart_found_best = iteration;
            best_found_iteration = iteration;
            best_found_time = elapsed_time();
            log_debug("aco: new best solution found with cost ", (long int)best_cost,
                 " and ", best_solution.sequenceSize, " components");
        } else {
            log_debug("aco: generation ", iteration,
                 " iter_best with cost ", (long int)iter_best_cost,
                 " and ", iter_best_ant->state.sequenceSize,
                 " components, best_so_far = ", (long int)best_cost);
        }
        printf("best %10ld,        iteration: %10ld,        time %10.2f\n",
               (long int)best_cost, (long int)iteration, elapsed_time());
        fflush(stdout);
        if (log_report_file) {
            fprintf(log_report_file, "best %10ld,        iteration: %10ld,        time %10.2f\n",
                    (long int)best_cost, (long int)iteration, elapsed_time());
            fflush(log_report_file);
        }
        if (!has_restart_best || iter_best_cost > restart_best_cost) {
            restart_best_cost = iter_best_cost;
            restart_best_solution = iter_best_ant->state;
            has_restart_best = true;
            restart_found_best = iteration;
        }
        if (has_best_solution)
            Pheromone.update_trail_limits(fitness(best_cost));
    }

    /*------------------------------------------------------------*/

    double node_branching(double l) {
        int n = nCities;
        double total = 0.0;
        for (int m = 0; m < n; ++m) {
            double min = (double)Pheromone.getPheromone(m, knn[m][0]);
            double max = min;
            for (int k = 0; k < NN_ANTS; ++k) {
                double p = (double)Pheromone.getPheromone(m, knn[m][k]);
                if (p > max) max = p;
                if (p < min) min = p;
            }
            double cutoff = min + l * (max - min);
            double count = 0.0;
            for (int k = 0; k < NN_ANTS; ++k) {
                if ((double)Pheromone.getPheromone(m, knn[m][k]) > cutoff)
                    count += 1.0;
            }
            total += count;
        }
        // normalize branching factor to minimal value 1
        return total / (double)(n * 2);
    }

    /*------------------------------------------------------------*/

    void deposit_pheromone(int iteration) {
        // MMAS global pheromone update: iteration-best or best-so-far/restart-best
        if (iteration % u_gb) {
            if (iter_best_ant != nullptr)
                deposit_solution(iter_best_ant->state, iter_best_cost);
        } else {
            if (u_gb == 1 && (iteration - restart_found_best > 50))
                deposit_solution(best_solution, best_cost);
            else if (has_restart_best)
                deposit_solution(restart_best_solution, restart_best_cost);
        }

        // u_gb schedule (only applied when local search is used)
        if (params.local_search_flag > 0) {
            if ((iteration - restart_iteration) < 25)
                u_gb = 25;
            else if ((iteration - restart_iteration) < 75)
                u_gb = 5;
            else if ((iteration - restart_iteration) < 125)
                u_gb = 3;
            else if ((iteration - restart_iteration) < 250)
                u_gb = 2;
            else
                u_gb = 1;
        } else {
            u_gb = 25;
        }

        // realbench: check_pheromone_trail_limits is only called for MMAS WITHOUT local
        // search. With LS, trail_min is enforced inside mmas_evaporation_nn_list.
        if (params.local_search_flag == 0 && has_best_solution)
            Pheromone.check_pheromone_trail_limits(fitness(best_cost));
    }

    /*------------------------------------------------------------*/

    void restart_if_stagnant(int iteration) {
        if (!(iteration % 100)) {
            branching_factor = node_branching(lambda);
            if (branching_factor < branch_fac && (iteration - restart_found_best > 250)) {
                Pheromone.reset_pheromone();
                restart_iteration = iteration;
                restart_best_cost = -INF;
                has_restart_best = false;
                log_debug("aco: stagnation (branching_factor=", branching_factor,
                     "); pheromone re-initialized at iteration ", iteration);
            }
        }
    }

    /*------------------------------------------------------------*/

    // Faithful adapter: run the ported realbench local search on a State tour.
    // Builds a closed tour [sequence..., dummy, wrap], runs the ported LS, then
    // extracts back the open path (walk from 0 until hitting the dummy node).
    void ls_run(State& s, int ls_flag) {
        if (s.sequenceSize < 2) return;
        // realbench only LS on complete 0->destination open tours. Skip partial
        // ones (e.g. ants cut off mid-construction) so two_opt_first never sees
        // an invalid cycle.
        if (s.sequence[s.sequenceSize - 1] != nCities - 1) return;
        const int dummy = nCities;
        static long int tour[MAX_CITIES + 2];
        const int t_size = s.sequenceSize + 2;   // + dummy + wrap
        for (int i = 0; i < s.sequenceSize; ++i) tour[i] = s.sequence[i];
        tour[s.sequenceSize] = dummy;
        tour[s.sequenceSize + 1] = tour[0];

        if (ls_flag != 1) return;
        two_opt_first(tour, t_size);

        const int n = t_size - 1;
        s.sequenceSize = 0;
        for (int i = 0; i < n; ++i) {
            if (tour[i] == dummy) break;
            s.sequence[s.sequenceSize++] = (int)tour[i];
        }
    }
} solver;
