/*
 * File goc: experiments-esaco-opt/src/esaco/aco.cpp
 * Thay doi (large-scale speedup):
 *   - ACOinit: dung grid_knn(); dat dummy dung dau danh sach cua thanh pho 0 va dich (khoang cach 0)
 */
#include <bits/stdc++.h>
using namespace std;

struct Component {
    int id;
    int x, y;
};
Component componentList[MAX_CITIES];
int knn[MAX_CITIES][MAX_KN];
int NN_ANTS = 0;
long esaco3_tier2 = 0;   // ESACO S3: tier-2 (active-list) found the next node
long esaco3_tier3 = 0;   // ESACO S3: tier-3 (full scan) used
long long next_verify_calls = 0;   // NEXT_VERIFY: choose_best_next checks

struct Connections {
    double distance(Component i, Component j) {
        return ::distance(i.id, j.id);
    }
    double get_cost(Component i, Component j, double vmax, double vmin, double w, double W) {
        auto d = distance(i, j);
        auto v = vmax - w * (vmax - vmin) / W;
        return d / v;
    }
} connections;

struct State {
    int sequence[MAX_CITIES];   // component ids (holds only city ids)
    int sequenceSize = 0;
    Packing packing;

    double solution_cost() {
        packing = pack(sequence, sequenceSize);
#ifdef STAT_PROF
        pk.c_copy += pk_tsc() - g_pk_end_tsc;
#endif
        return packing.totalProfit;
    }
    void restart() {
        sequenceSize = 0;
    }
};

bool termination_criterion();

#include "pheromone/nextgrid.cpp"
#include "pheromone/pheromone.cpp"
#include "colony/ant.cpp"
#include "colony/colony.cpp"
void fill_best_tour_succ(long int* succ, long int size);   // defined in daemon_actions/optional.cpp
#include "ls/ls.cpp"
#include "daemon_actions/optional.cpp"

bool termination_criterion() {
    // --polish: stop the ACO early, the reserve is used by the final polish (ls/polish_aco.cpp)
    return elapsed_time() >= params.time_limit - (params.polish ? params.polish_reserve : 0.0);
}

// Port of aco++ nn_tour(): greedy nearest-neighbor tour + LS, then seed the
// best-so-far with it (copy_from_to(&ant[0], best_so_far_ant)) and return its
// FITNESS for trail_0 = 1/(rho * fitness).
double init_from_nn_tour() {
    int tour[MAX_CITIES];
    bool visited[MAX_CITIES];
    memset(visited, 0, nCities);
    int cur = 0;
    visited[cur] = true;
    int len = 0;
    tour[len++] = 0;
    for (int step = 0; step < nCities - 2; ++step) {
        int next = -1;
        long int best = numeric_limits<long int>::max();
        for (int j = 0; j < nCities; ++j) {
            if (visited[j] || j == nCities - 1) continue;   // destination last
            long int d = (long int)(distance(cur, j) + 0.5);
            if (d < best) { best = d; next = j; }
        }
        tour[len++] = next;
        visited[next] = true;
        cur = next;
    }
    tour[len++] = nCities - 1;
    log_debug("aco: NN tour greedy done");
    // Open tour (0..nCities-1); ls_run()/pack() add the dummy+wrap like the main loop.

    // apply LS (aco++ nn_tour applies two_opt/two_h_opt/three_opt per ls_flag)
    State s;
    for (int i = 0; i < len; ++i) s.sequence[i] = tour[i];
    s.sequenceSize = len;
    if (params.local_search_flag > 0) {
        Optional.ls_run(s, params.local_search_flag);
    }

    log_debug("aco: NN tour LS done");
    Packing p = pack(s.sequence, s.sequenceSize);
    s.packing = p;
    log_debug("aco: NN tour pack done");

    // seed the best-so-far with the NN tour (like aco++ nn_tour)
    Optional.best_solution = s;
    Optional.best_cost = p.totalProfit;
    Optional.has_best_solution = true;

    double UB = compute_upper_bound();
    return UB + 1.0 - p.totalProfit;   // fitness
}

void ACOinit() {
    log_debug("aco: initializing ACO solver");
    const int n = static_cast<int>(nCities) + 1; // +1 for the uninitialized dummy node matching realbench

    ls_init();
    seed = params.seed;

    assert(n > 0);
    assert(params.number_of_ants > 0);
    assert(params.time_limit > 0.0);
    assert(n <= MAX_CITIES);
    assert(params.number_of_ants <= MAX_ANTS);
    assert(nItems <= MAX_ITEMS);

    // MMAS: upper bound = sum of all item profits (fitness = UB + 1 - profit)
    Optional.init_upper_bound();

    // 1. Build components from THOP cities
    for (int i = 0; i < nCities; ++i) {
        componentList[i].id = i;
        componentList[i].x = nodes[i].x;
        componentList[i].y = nodes[i].y;
    }
    // Add dummy node with (0,0)
    componentList[nCities].id = nCities;
    componentList[nCities].x = 0;
    componentList[nCities].y = 0;

    // Initialize k-nearest neighbors for local search
    NN_ANTS = min(params.nn_ants, min(n - 1, MAX_KN));
    nn_ants = NN_ANTS;
    nn_ls = min(params.nn_ls, n - 1);
    auto swap2 = [](long int* v, long int* v2, long int i, long int j) {
        long int tmp = v[i]; v[i] = v[j]; v[j] = tmp;
        tmp = v2[i]; v2[i] = v2[j]; v2[j] = tmp;
    };
    auto sort2 = [&swap2](auto& self, long int* v, long int* v2, long int left, long int right) -> void {
        long int k, last;
        if (left >= right) return;
        swap2(v, v2, left, (left + right)/2);
        last = left;
        for (k=left+1; k <= right; k++) {
            if (v[k] < v[left]) swap2(v, v2, ++last, k);
        }
        swap2(v, v2, left, last);
        self(self, v, v2, left, last);
        self(self, v, v2, last+1, right);
    };

    {
        static int g[MAX_CITIES][MAX_KN];
        grid_knn(NN_ANTS, g);
        const int dummy = (int)nCities;
        for (int i = 0; i < nCities; ++i) {
            int off = 0;
            if (i == 0 || i == nCities - 1) knn[i][off++] = dummy;   // distance 0 to dummy
            for (int j = 0; off < NN_ANTS; ++j) knn[i][off++] = g[i][j];
        }
        for (int j = 0; j < NN_ANTS; ++j) knn[dummy][j] = (j == 0) ? 0 : g[0][j - 1];
    }
    log_debug("aco: grid kNN done");
    {
        auto t0 = chrono::steady_clock::now();
        nextGrid.build();
        fprintf(stderr, "[prof] nextgrid build K=%d grid=%dx%d %.1fms\n", nextGrid.K, nextGrid.gx, nextGrid.gy,
                chrono::duration_cast<chrono::microseconds>(chrono::steady_clock::now() - t0).count() / 1000.0);
    }

    // 2. Initialize pheromone matrix + best-so-far from the NN tour (like aco++)
    double trail_0 = 1.0 / (params.rho * init_from_nn_tour());
    Pheromone.init(n, trail_0);
    log_debug("aco: pheromone init (incl. reverse kNN index) done");

    // 3. Create colony
    Colony.antsCount = params.number_of_ants;
    delete[] Colony.ants;              // release previous colony if ACOinit re-runs
    Colony.ants = new Ant[Colony.antsCount];

    for (int a = 0; a < Colony.antsCount; ++a) {
        Colony.ants[a].initialize(n);
    }

    log_debug("aco: initialized ", n, " components and ",
         Colony.antsCount, " ants");
}
