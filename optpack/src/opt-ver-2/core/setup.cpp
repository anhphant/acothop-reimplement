// LÀM GÌ:   khởi tạo bộ giải: kNN, lưới tìm thành phố kế tiếp, lời giải ban đầu (tour láng giềng
//           gần nhất + 2-opt + chọn đồ), pheromone ban đầu, đàn kiến; và điều kiện dừng theo thời gian.
// ĐẦU VÀO:  instance đã đọc (core/instance.cpp), params.
// GỌI TỪ:   main.cpp (ACOinit, termination_criterion), core/solver.cpp (termination_criterion).
// GỐC:      chuyển thể từ aco++ (realbench) và experiments-esaco-opt/src/esaco/aco.cpp.
//
// ACOinit, theo thứ tự (giữ nguyên thứ tự: nó quyết định chuỗi số ngẫu nhiên):
//   1. thành phần = các thành phố + 1 nút giả (dummy, chỉ số nCities, tọa độ (0,0))
//   2. kNN của mỗi thành phố (nút giả là láng giềng đầu của thành phố 0 và đích)
//   3. lưới tìm thành phố chưa thăm gần nhất (nextGrid)
//   4. lời giải ban đầu = tour láng giềng gần nhất (tìm bằng nextGrid) + 2-opt + chọn đồ -> best-so-far
//   5. pheromone ban đầu trail_0 = 1 / (rho * fitness(lời giải ban đầu))      (MMAS, giống aco++)
//   6. đàn kiến

bool termination_criterion() {
    // --polish: stop the ACO early, the reserve is used by the final polish (extensions/polish/polish_aco.cpp)
    return elapsed_time() >= params.time_limit - (params.polish ? params.polish_reserve : 0.0);
}

#ifdef NG_INIT_SCAN
#include "../reference/nn_tour_scan.cpp"
#else
// Greedy open tour 0 -> ... -> nCities-1: from the current city, go to the nearest unvisited
// city (rounded distance, lowest index on ties); the destination nCities-1 comes last.
// Each step asks nextGrid (the destination is excluded with mark[]; cell_free lets the ring search
// skip cells whose cities are all visited). Same tour as the O(n^2) scan in
// reference/nn_tour_scan.cpp (-DNG_INIT_SCAN), checked on 18 instances (docs/1212report.md, S6).
static void nearest_neighbor_tour(State& s) {
    unique_ptr<bool[]> visited(new bool[nCities]());
    vector<int> mark(nCities, 0);
    vector<int> cell_free = nextGrid.cell_total;
    const int dest = nCities - 1;
    mark[dest] = 1;
    auto visit = [&](int c) { visited[c] = true; --cell_free[nextGrid.cell_of[c]]; };
    int len = 0;
    s.sequence[len++] = 0;
    visit(0);
    long long calls0 = nextGrid.calls, hit0 = nextGrid.hit_backup, ring0 = nextGrid.ring_calls,
              cells0 = nextGrid.ring_cells, none0 = nextGrid.none;
    for (int cur = 0; len < nCities - 1; ) {
        int next = nextGrid.nearest(cur, visited.get(), mark.data(), 1, cell_free.data());
        s.sequence[len++] = next;
        visit(next);
        cur = next;
    }
    s.sequence[len++] = dest;
    s.sequenceSize = len;
    // keep the per-generation [prof] counters for the ants only
    nextGrid.calls = calls0; nextGrid.hit_backup = hit0; nextGrid.ring_calls = ring0;
    nextGrid.ring_cells = cells0; nextGrid.none = none0;
    NGP(ngp = NgProf{}; ngp.hit_pos.assign(max(1, nextGrid.K), 0));
}
#endif

// Port of aco++ nn_tour(): nearest-neighbor tour + 2-opt + packing. Seeds the best-so-far
// with it and returns its fitness (UB + 1 - profit), used for trail_0.
double init_from_nn_tour() {
    State s;
    NGP(auto t_init = chrono::steady_clock::now(); double build_ms = ngp.build_ms);
    nearest_neighbor_tour(s);
    NGP(ngp.build_ms = build_ms; ngp.init_ms = ng_ns_since(t_init) / 1e6);
#ifdef NG_DUMP_INIT
    { FILE* f = fopen((params.outputfile + ".init").c_str(), "w");
      for (int t = 0; t < s.sequenceSize; ++t) fprintf(f, "%d\n", (int)s.sequence[t]);
      fclose(f); }
#endif
    log_debug("aco: NN tour greedy done");
    if (params.local_search_flag > 0) solver.ls_run(s, params.local_search_flag);
    log_debug("aco: NN tour LS done");
    s.packing = pack_items(s.sequence, s.sequenceSize);
    log_debug("aco: NN tour pack done");

    solver.best_solution = s;
    solver.best_cost = s.packing.totalProfit;
    solver.has_best_solution = true;
    return compute_upper_bound() + 1.0 - s.packing.totalProfit;
}

// Step 1: one component per city, plus the dummy node nCities at (0,0).
static void build_components() {
    for (int i = 0; i < nCities; ++i) {
        componentList[i].id = i;
        componentList[i].x = nodes[i].x;
        componentList[i].y = nodes[i].y;
    }
    componentList[nCities].id = nCities;
    componentList[nCities].x = 0;
    componentList[nCities].y = 0;
}

// Step 2: knn[i][0..NN_ANTS-1]. The dummy is at distance 0 from city 0 and from the
// destination, so it comes first in their lists; the dummy's own list is 0 then city 0's list.
static void build_knn() {
    static int g[MAX_CITIES][MAX_KN];   // geometric kNN of the real cities
    grid_knn(NN_ANTS, g);
    const int dummy = (int)nCities;
    for (int i = 0; i < nCities; ++i) {
        int off = 0;
        if (i == 0 || i == nCities - 1) knn[i][off++] = dummy;
        for (int j = 0; off < NN_ANTS; ++j) knn[i][off++] = g[i][j];
    }
    for (int j = 0; j < NN_ANTS; ++j) knn[dummy][j] = (j == 0) ? 0 : g[0][j - 1];
}

// Step 3.
static void build_next_grid() {
    auto t0 = chrono::steady_clock::now();
    nextGrid.build();
    fprintf(stderr, "[prof] nextgrid build K=%d grid=%dx%d %.1fms\n", nextGrid.K, nextGrid.gx, nextGrid.gy,
            chrono::duration_cast<chrono::microseconds>(chrono::steady_clock::now() - t0).count() / 1000.0);
}

// Step 6.
static void create_colony(int n) {
    Colony.antsCount = params.number_of_ants;
    delete[] Colony.ants;              // release previous colony if ACOinit re-runs
    Colony.ants = new Ant[Colony.antsCount];
    for (int a = 0; a < Colony.antsCount; ++a) Colony.ants[a].initialize(n);
}

void ACOinit() {
    log_debug("aco: initializing ACO solver");
    const int n = static_cast<int>(nCities) + 1;   // cities + dummy node (as in realbench)
    assert(n <= MAX_CITIES && nItems <= MAX_ITEMS);
    assert(params.number_of_ants > 0 && params.number_of_ants <= MAX_ANTS && params.time_limit > 0.0);

    packParams.ptries = params.ptries;
    ls_init();
    seed = params.seed;
    solver.init_upper_bound();   // MMAS: UB = sum of all item profits (fitness = UB + 1 - profit)

    build_components();
    NN_ANTS = min(params.nn_ants, min(n - 1, MAX_KN));
    nn_ants = NN_ANTS;
    nn_ls = min(params.nn_ls, n - 1);
    build_knn();
    log_debug("aco: grid kNN done");
    build_next_grid();

    double trail_0 = 1.0 / (params.rho * init_from_nn_tour());
    Pheromone.init(n, trail_0);
    log_debug("aco: pheromone init (incl. reverse kNN index) done");

    create_colony(n);
    log_debug("aco: initialized ", n, " components and ", Colony.antsCount, " ants");
}
