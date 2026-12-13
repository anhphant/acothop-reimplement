// ACOinit (order fixes the RNG stream): grid, kNN (dummy first for 0 and destination), NN tour + 2-opt + pack
// as best-so-far, trail_0 = 1 / (rho · fitness), ants. Time limit with the --polish reserve.
bool termination_criterion() { return elapsed_time() >= params.time_limit - (params.polish ? params.polish_reserve : 0.0); }

// Greedy open tour 0 -> ... -> destination by (d, id) via nextGrid (== reference/nn_tour_scan.cpp)
static void nearest_neighbor_tour(State& s) {
    unique_ptr<bool[]> visited(new bool[nCities]());
    vector<int> mark(nCities, 0), cell_free = nextGrid.cell_total;
    mark[nCities - 1] = 1;
    const auto stats0 = nextGrid.st;
    s.sequenceSize = 0;
    for (int cur = 0; cur >= 0; cur = s.sequenceSize < nCities - 1 ? nextGrid.nearest(cur, visited.get(), mark.data(), 1, cell_free.data()) : -1) {
        s.sequence[s.sequenceSize++] = cur;
        visited[cur] = true;
        --cell_free[nextGrid.cell_of[cur]];
    }
    s.sequence[s.sequenceSize++] = nCities - 1;
    nextGrid.st = stats0;   // the [prof] counters are for the ants
}

void ACOinit() {
    const int n = (int)nCities + 1;   // + dummy
    pack_ptries = params.ptries;
    seed = params.seed;
    solver.UB = compute_upper_bound();
    nn_ants = NN_ANTS = min(params.nn_ants, min(n - 1, MAX_KN));
    nn_ls = min(params.nn_ls, n - 1);

    const auto t0 = chrono::steady_clock::now();
    nextGrid.build();
    fprintf(stderr, "[prof] nextgrid build K=%d grid=%dx%d %.1fms\n", nextGrid.K, nextGrid.gx, nextGrid.gy,
            chrono::duration<double, milli>(chrono::steady_clock::now() - t0).count());
    const int dummy = (int)nCities, K = nextGrid.K;
    auto g = [&](int i, int j) { return j < K ? nextGrid.backup[(size_t)i * K + j] : 0; };   // tiny instance: pad with 0
    for (int i = 0; i < nCities; ++i) {
        int off = 0;
        if (i == 0 || i == nCities - 1) knn[i][off++] = dummy;
        knn_backup_prefix[i] = min(K, NN_ANTS - off);   // knn[i][off..] = backup[i][0..]
        for (int j = 0; off < NN_ANTS; ++j) knn[i][off++] = g(i, j);
    }
    for (int j = 0; j < NN_ANTS; ++j) knn[dummy][j] = j == 0 ? 0 : g(0, j - 1);

    State& s = solver.best_solution;
    nearest_neighbor_tour(s);
    if (params.local_search_flag > 0) solver.ls_run(s);
    s.packing = pack_items(s.sequence, s.sequenceSize);
    solver.best_cost = s.packing.totalProfit;
    solver.has_best_solution = true;
    Pheromone.init(n, 1.0 / (params.rho * solver.fitness(s.packing.totalProfit)));

    delete[] Colony.ants;
    Colony.ants = new Ant[Colony.antsCount = params.number_of_ants];
    log_debug("aco: initialized ", n, " nodes, ", Colony.antsCount, " ants");
}
