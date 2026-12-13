// A solution (route + plan) and the colony: each ant walks 0 -> destination (realbench ants.c, same RNG draws).
bool termination_criterion();   // core/setup.cpp

struct State {
    int sequence[MAX_CITIES];
    int sequenceSize = 0;
    Packing packing;
    double solution_cost() { packing = pack_items(sequence, sequenceSize); return packing.totalProfit; }
};

struct Ant {
    State state;
    bool visited[MAX_CITIES];

    bool done() const {
        const int len = state.sequenceSize;
        return len >= nCities || (len > 0 && state.sequence[len - 1] == nCities - 1);
    }
    void visit(int c) { state.sequence[state.sequenceSize++] = c; visited[c] = true; }
    void choose_best_next(int cur) {   // realbench choose_best_next, via Pheromone::best_next
        const int next = Pheromone.best_next(cur, visited);
        if (next < 0) { log_debug("ant: no unvisited city left (cannot happen)"); abort(); }
        visit(next);
    }
    // realbench neighbour_choose_and_move_to_next (q_0 = 0 for MMAS)
    void move_next() {
        if (state.sequenceSize == 0) return visit(0);
        const int cur = state.sequence[state.sequenceSize - 1];
        static double prob[MAX_KN + 1];
        double sum = 0.0;
        for (int k = 0; k < NN_ANTS; ++k) sum += prob[k] = visited[knn[cur][k]] ? 0.0 : Pheromone.getTotal_nn(cur, k);
        if (sum <= 0.0) return choose_best_next(cur);
        const double rnd = ran01(&seed) * sum;
        prob[NN_ANTS] = HUGE_VAL;
        int k = 0;
        for (double partial = prob[0]; partial <= rnd; partial += prob[++k]) {}
        if (k < NN_ANTS) return visit(knn[cur][k]);
        int best = -1;   // rounding case: realbench neighbour_choose_best_next
        double bv = -1.0;
        for (int q = 0; q < NN_ANTS; ++q) {
            const int j = knn[cur][q];
            if (!visited[j] && Pheromone.getTotal(cur, j) > bv) bv = Pheromone.getTotal(cur, j), best = j;
        }
        best < 0 ? choose_best_next(cur) : visit(best);
    }
};

struct Colony {
    Ant* ants = nullptr;
    int antsCount = 0;
    // every ant one step per round. hard_deadline: check the clock every 256 rounds and give up (false) when over.
    bool ants_build_routes(bool hard_deadline = false) {
        for (int a = 0; a < antsCount; ++a) {
            ants[a].state.sequenceSize = 0;
            memset(ants[a].visited, 0, nCities + 1);
            ants[a].visited[nCities] = true;   // dummy
        }
        for (long round = 1; ; ++round) {
            if (hard_deadline && (round & 255) == 0 && termination_criterion()) return false;
            bool moved = false;
            for (int a = 0; a < antsCount; ++a) if (!ants[a].done()) ants[a].move_next(), moved = true;
            if (!moved) return true;
        }
    }
} Colony;
