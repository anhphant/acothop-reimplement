// LÀM GÌ:   một con kiến vẽ một lộ trình từ thành phố 0 đến đích (thành phố n-1): mỗi bước chọn ngẫu
//           nhiên trong k láng giềng gần chưa đi, xác suất tỉ lệ pheromone × heuristic; nếu cả k đều đã
//           đi thì lấy thành phố tốt nhất trên toàn bộ (choose_best_next).
// ĐẦU VÀO:  Pheromone, knn[], RNG.  ĐẦU RA: state.sequence (lộ trình).
// GỌI TỪ:   core/colony.cpp.  GỐC: bản chép trung thành ants.c của aco++ (realbench).

#ifdef NG_SCAN
#include "../reference/best_next_scan.cpp"
#endif

struct Ant {
    struct Memory {
        bool visited_components[MAX_CITIES];
#ifdef NG_COUNTGRID
        vector<int> cell_free;   // unvisited cities per nextGrid cell, for this ant
#endif

        void reset(int n) {
            memset(visited_components, 0, n);
#ifdef NG_COUNTGRID
            cell_free = nextGrid.cell_total;
#endif
        }

        bool visited(int id) const {
            return visited_components[id];
        }

        void visit(int id) {
            visited_components[id] = true;
#ifdef NG_COUNTGRID
            if (id < nCities) --cell_free[nextGrid.cell_of[id]];
#endif
        }
    };

    State state;
    Memory memory;

    AntTrace tr;   // construction trace for -DSTAT_PROF (empty otherwise); no effect on choices or RNG

    /*------------------------------------------------------------*/

    void initialize(int numberOfComponents) {
        state.sequenceSize = 0;
        memory.reset(numberOfComponents);
        memory.visit(nCities);   // dummy node (id == nCities) is never a candidate
        SP(tr.reset());
    }

    bool termination_condition() const {
        if (state.sequenceSize >= nCities) return true;
        if (state.sequenceSize > 0 && state.sequence[state.sequenceSize - 1] == nCities - 1) return true;
        return false;
    }

    /*------------------------------------------------------------*/

    void visit_component(const Component& component) {
        state.sequence[state.sequenceSize++] = component.id;
        memory.visit(component.id);
        NGP(ngp.steps++; if (component.id == nCities - 1) { ngp.tours++; ngp.tour_len += state.sequenceSize; });
        SP(tr.visited(component.id == nCities - 1, state.sequenceSize));
    }

    double transition_score(const Component& from, const Component& to) const {
        return Pheromone.getTotal(from.id, to.id);
    }

    /*------------------------------------------------------------*/

    // Faithful port of realbench choose_best_next (ants.c:302): pick the
    // unvisited city with maximal total[pheromone*heuristic].
    void choose_best_next() {
        const Component& current = componentList[state.sequence[state.sequenceSize - 1]];
        // Special arcs + nearest base arc instead of the O(n) scan (opt-time.md §1.1).
        NGP(ngp.on_fallback(state.sequenceSize, nCities));
#ifdef NG_COUNTGRID
        ng_cell_free = memory.cell_free.data();
#endif
#ifdef NG_SCAN
        int next_city = best_next_scan(current.id, memory.visited_components);   // survey: the old O(n) scan
        if (next_city == nCities + 1) next_city = -1;
#else
        int next_city = Pheromone.best_next(current.id, memory.visited_components);
#endif
        if (next_city < 0) {
            // every real city is visited, the destination included: the route would have ended
            // before this step (termination_condition), so this cannot happen. The old code indexed
            // componentList[nCities + 1] here, i.e. silently revisited city 0.
            log_debug("ant: no unvisited city left at step ", state.sequenceSize, " (cannot happen)");
            abort();
        }
        VERIFY_NEXT(current.id, memory.visited_components, next_city);   // -DNEXT_VERIFY: vs the O(n) scan
        SP(tr.choice(4));
        visit_component(componentList[next_city]);
    }

    /*------------------------------------------------------------*/

    // Faithful port of realbench neighbour_choose_best_next (ants.c:335).
    void neighbour_choose_best_next() {
        const Component& current = componentList[state.sequence[state.sequenceSize - 1]];
        int next_city = nCities + 1;
        double value_best = -1.0;
        for (int i = 0; i < NN_ANTS; ++i) {
            int help_city = knn[current.id][i];
            if (memory.visited(help_city)) continue;
            double help = transition_score(current, componentList[help_city]);
            if (help > value_best) { value_best = help; next_city = help_city; }
        }
        if (next_city == nCities + 1)
            choose_best_next();
        else {
            SP(tr.choice(3));
            visit_component(componentList[next_city]);
        }
    }

    /*------------------------------------------------------------*/

    // Faithful port of realbench neighbour_choose_and_move_to_next (ants.c:405).
    // q_0 == 0.0 for MMAS, so the ACS exploitation branch never consumes RNG.
    void move_next() {
        if (nCities == 0)
            return;

        if (termination_condition())
            return;

        // Start node
        if (state.sequenceSize == 0) {
            SP(tr.choice(0));
            visit_component(componentList[0]);
            return;
        }

        const Component& current = componentList[state.sequence[state.sequenceSize - 1]];

        static double prob_ptr[MAX_CITIES + 1];
        double sum_prob = 0.0;
        for (int i = 0; i < NN_ANTS; ++i) {
            int help_city = knn[current.id][i];
            if (memory.visited(help_city)) {
                prob_ptr[i] = 0.0;
            } else {
                prob_ptr[i] = Pheromone.getTotal_nn(current.id, i);
                sum_prob += prob_ptr[i];
            }
        }

        if (sum_prob <= 0.0) {
            /* all cities in candidate set are tabu */
            choose_best_next();
            return;
        }

        double rnd = ran01(&seed);
        rnd *= sum_prob;
        int i = 0;
        double partial_sum = prob_ptr[i];
        prob_ptr[NN_ANTS] = HUGE_VAL;   /* sentinel: loop always stops */
        while (partial_sum <= rnd) {
            i++;
            partial_sum += prob_ptr[i];
        }
        if (i == NN_ANTS) {
            /* very rare rounding case (rnd close to 1) */
            neighbour_choose_best_next();
            return;
        }
        int help = knn[current.id][i];
        SP(int nfree = 0;
           for (int k = 0; k < NN_ANTS; ++k) if (!memory.visited(knn[current.id][k])) nfree++;
           tr.choice(1, i, nfree, prob_ptr[i] / sum_prob));
        visit_component(componentList[help]);
    }
};
