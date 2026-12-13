// One generation (realbench update_statistics / daemon_actions / search_control): 2-opt + pack per ant,
// iteration / restart / global best, MMAS deposit schedule, restart on stagnation.
bool termination_criterion();

struct Solver {
    State best_solution, restart_best_solution;
    double best_cost = -INF, restart_best_cost = -INF, iter_best_cost = -INF, UB = 0, best_found_time = 0;
    bool has_best_solution = false, has_restart_best = false;
    int u_gb = 25, restart_iteration = 1, restart_found_best = 0, best_found_iteration = 0;
    double restart_u = 1, restart_found_u = 0, last_u = 0;   // the same in "generation units" (gen_units)
    Ant* iter_best_ant = nullptr;

    double fitness(double cost) const { return UB + 1.0 - cost; }   // MMAS minimizes
    // clock of the MMAS schedule: the iteration, or with --mmas-time G, G · elapsed / ACO budget (so the schedule
    // does not depend on how many generations an instance gets). Default: exactly the iteration (same decisions).
    double gen_units(int iteration) const {
        if (!params.mmas_time) return iteration;
        const double budget = params.time_limit - (params.polish ? params.polish_reserve : 0.0);
        return params.mmas_time * elapsed_time() / max(budget, 1e-9);
    }

    bool build_routes(int iteration) {   // false: --hard-deadline hit during construction (generation dropped)
        double s = 0;
        bool complete;
        { ScopedTimer t{s}; complete = Colony.ants_build_routes(params.hard_deadline); }
        phase_times.construction += s;
        const auto& g = nextGrid.st;
        fprintf(stderr, "[prof] it=%d construction=%.1fms\n[prof] it=%d best_next calls=%lld backup_hit=%lld ring=%lld "
                "ring_cells=%lld none=%lld\n", iteration, s * 1000, iteration, g.calls, g.hit_backup, g.ring_calls, g.ring_cells, g.none);
        nextGrid.st = {};
        return complete;
    }
    void evaluate_ants(int iteration) {
        double pack_s = 0, ls_s = 0;
        const bool ls = params.local_search_flag > 0;
        iter_best_cost = -INF; iter_best_ant = nullptr;
        if (params.pack_ref > 0 && has_best_solution) {
            static vector<long> pz;
            pz.clear();
            for (long k = 0; k < nItems; ++k) if (best_solution.packing.picked[k]) pz.push_back(items[k].profit);
            if (!pz.empty()) {
                nth_element(pz.begin(), pz.begin() + pz.size() / 2, pz.end());
                pack_ref_mu = params.pack_ref * (double)pz[pz.size() / 2];
                pack_ref_mark = best_solution.packing.picked;
            }
        }
        for (int a = 0; a < Colony.antsCount; ++a) {
            State& s = Colony.ants[a].state;
            if (s.sequenceSize == 0) continue;
            if (params.hard_deadline && termination_criterion()) break;   // do not start an ant after the deadline
            if (ls) { ScopedTimer t{ls_s}; ls_run(s); }
            double cost;
            { ScopedTimer t{pack_s}; cost = s.solution_cost(); }
            if (cost > iter_best_cost) iter_best_cost = cost, iter_best_ant = &Colony.ants[a];
            if (ls && termination_criterion()) break;   // realbench local_search() checks the time after every ant
        }
        pack_ref_mark = nullptr;
        phase_times.pack += pack_s; phase_times.ls += ls_s;
        fprintf(stderr, "[prof] it=%d pack=%.1fms ls=%.1fms\n", iteration, pack_s * 1000, ls_s * 1000);
        if (!iter_best_ant) return;
        const State& it = iter_best_ant->state;
        if (!has_best_solution || iter_best_cost > best_cost) {
            best_cost = iter_best_cost; best_solution = it; has_best_solution = true;
            restart_found_best = best_found_iteration = iteration;
            restart_found_u = gen_units(iteration);
            best_found_time = elapsed_time();
            log_debug("aco: new best ", (long)best_cost, " (", it.sequenceSize, " cities)");
        }
        char line[128];
        snprintf(line, sizeof line, "best %10ld,        iteration: %10ld,        time %10.2f\n", (long)best_cost, (long)iteration, elapsed_time());
        fputs(line, stdout); fflush(stdout);
        if (log_report_file) fputs(line, log_report_file), fflush(log_report_file);
        if (!has_restart_best || iter_best_cost > restart_best_cost)
            restart_best_cost = iter_best_cost, restart_best_solution = it, has_restart_best = true, restart_found_best = iteration,
            restart_found_u = gen_units(iteration);
        Pheromone.update_trail_limits(fitness(best_cost));
    }
    void deposit(const State& s, double cost) {   // on the closed tour: ..., dest -> dummy -> start
        if (s.sequenceSize < 2) return;
        const double d_tau = 1.0 / fitness(cost);
        for (int i = 0; i + 1 < s.sequenceSize; ++i) Pheromone.deposit(s.sequence[i], s.sequence[i + 1], d_tau);
        Pheromone.deposit(s.sequence[s.sequenceSize - 1], nCities, d_tau);
        Pheromone.deposit(nCities, s.sequence[0], d_tau);
    }
    void update_pheromone(int iteration) {
        ScopedTimer timer{phase_times.pheromone};
        Pheromone.pheromone_evaporation();
        const double u = gen_units(iteration);
        if (iteration % u_gb) { if (iter_best_ant) deposit(iter_best_ant->state, iter_best_cost); }
        else if (u_gb == 1 && u - restart_found_u > 50) deposit(best_solution, best_cost);
        else if (has_restart_best) deposit(restart_best_solution, restart_best_cost);
        const double since = u - restart_u;
        u_gb = (params.local_search_flag == 0 || since < 25) ? 25 : since < 75 ? 5 : since < 125 ? 3 : since < 250 ? 2 : 1;
        if (params.local_search_flag == 0 && has_best_solution) Pheromone.check_pheromone_trail_limits(fitness(best_cost));
        const int every = params.restart_every;
        const bool check = params.mmas_time ? floor(u / every) > floor(last_u / every) : iteration % every == 0;
        last_u = u;
        if (check && u - restart_found_u > params.restart_stag && node_branching(params.restart_lambda) < params.restart_bf) {
            Pheromone.reset_pheromone();
            restart_iteration = iteration; restart_u = u;
            restart_best_cost = -INF; has_restart_best = false;
            log_debug("aco: stagnation, pheromone re-initialized at iteration ", iteration);
        }
        Pheromone.prepare_next_generation();
    }
    // lambda-branching factor: kNN arcs per city above min + l (max − min), / 2
    double node_branching(double l) const {
        double total = 0.0;
        for (int m = 0; m < nCities; ++m) {
            double lo = Pheromone.read_dir(m, knn[m][0]), hi = lo;
            for (int k = 0; k < NN_ANTS; ++k) hi = max<double>(hi, Pheromone.read_dir(m, knn[m][k])), lo = min<double>(lo, Pheromone.read_dir(m, knn[m][k]));
            for (int k = 0; k < NN_ANTS; ++k) total += Pheromone.read_dir(m, knn[m][k]) > lo + l * (hi - lo);
        }
        return total / (double)(nCities * 2);
    }
    // 2-opt on a complete route 0 -> destination, closed through the dummy node
    void ls_run(State& s) {
        const int len = s.sequenceSize;
        if (len < 2 || s.sequence[len - 1] != nCities - 1) return;
        static long tour[MAX_CITIES + 2];
        copy(s.sequence, s.sequence + len, tour);
        tour[len] = nCities;
        tour[len + 1] = tour[0];
        two_opt_first(tour, len + 2);
        s.sequenceSize = 0;
        for (int i = 0; i < len + 1 && tour[i] != nCities; ++i) s.sequence[s.sequenceSize++] = (int)tour[i];
    }
} solver;
