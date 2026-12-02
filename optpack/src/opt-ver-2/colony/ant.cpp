struct Ant {
    struct Memory {
        bool visited_components[MAX_CITIES];

        void reset(int n) {
            memset(visited_components, 0, n);
        }

        bool visited(int id) const {
            return visited_components[id];
        }

        void visit(int id) {
            visited_components[id] = true;
        }
    };

    State state;
    Memory memory;

    // ---- shadow all-items state of the prefix (next_improvement.md §2.1) ----
    // Same station model and arithmetic as pack()/allitems_check(): stations are the
    // cities with cityW > 0 plus the destination; segment = distance(previous station
    // (or city 0), station); speed = maxSpeed - nu * (long) weight before the segment.
    // Measurement only so far: no effect on choices or RNG.
    long long sh_q = 0;     // weight if every item of the prefix is picked
    long long sh_P = 0;     // profit of every item of the prefix
    double sh_t = 0.0;      // all-items travel time of the prefix (start -> last station)
    long long sh_L = 0;     // prefix length over all visited cities (for r_empty)
    int sh_prev = 0;        // last station (city 0 at start)
    bool sh_cap_ok = true;  // sh_q <= capacity
    double sh_r_end = -1;   // r_close() just before the destination was appended
    // RWT (§2.2): stop reason 0 natural choice, 1 r >= b, 2 capacity, 3 mask left no candidate
    int rwt_stop = 0;
    long rwt_mask_steps = 0;  // steps where the masked destination was in kNN(current)
#ifdef SHADOW_VERIFY
    long long shv_checks = 0, shv_mismatch = 0;
#endif

    // T_close / maxTime: all-items time if the route were closed now (direct to the
    // destination). Exactly the all-items time of (prefix, dest) when sh_cap_ok.
    // Fallback when the all-items plan exceeds capacity: empty-load time
    // (L + d(last, dest)) / vmax / maxTime.
    double r_close() const {
        const int e = nCities - 1;
        const int last = state.sequence[state.sequenceSize - 1];
        if (!sh_cap_ok && g_rwt_capped) return (sh_t + distance(sh_prev, e) / (maxSpeed - nu * (long)capacity)) / maxTime;
        if (!sh_cap_ok) return (double)(sh_L + distance(last, e)) / maxSpeed / maxTime;
        return (sh_t + distance(sh_prev, e) / (maxSpeed - nu * (long)sh_q)) / maxTime;
    }
#ifdef STAT_PROF
    // construction trace (measurement only; no effect on choices or RNG)
    // path of a selection: 0 start, 1 kNN roulette, 2 ESACO tier-2 roulette,
    // 3 kNN argmax (rounding case), 4 global best_next (all kNN visited)
    int cs_path = 0, cs_rank = -1, cs_free = -1;
    double cs_prob = -1;
    int cs_cnt[5] = {0, 0, 0, 0, 0};
    int ce_path = -1, ce_rank = -1, ce_free = -1, ce_step = -1;
    double ce_prob = -1;
#endif

    /*------------------------------------------------------------*/

    void initialize(int numberOfComponents) {
        state.sequenceSize = 0;
        memory.reset(numberOfComponents);
        memory.visit(nCities);   // dummy node (id == nCities) is never a candidate
        sh_q = 0; sh_P = 0; sh_t = 0.0; sh_L = 0; sh_prev = 0; sh_cap_ok = true; sh_r_end = -1;
        rwt_stop = 0; rwt_mask_steps = 0;
#ifdef STAT_PROF
        cs_path = 0; cs_rank = -1; cs_free = -1; cs_prob = -1;
        for (int k = 0; k < 5; ++k) cs_cnt[k] = 0;
        ce_path = ce_rank = ce_free = ce_step = -1; ce_prob = -1;
#endif
    }

    bool termination_condition() const {
        if (state.sequenceSize >= nCities) return true;
        if (state.sequenceSize > 0 && state.sequence[state.sequenceSize - 1] == nCities - 1) return true;
        return false;
    }

    /*------------------------------------------------------------*/

    void visit_component(const Component& component) {
        {   // shadow update, O(1)
            const int u = component.id, e = nCities - 1;
            if (state.sequenceSize > 0) {
                if (u == e) sh_r_end = r_close();
                sh_L += distance(state.sequence[state.sequenceSize - 1], u);
            }
            if (shW[u] != 0 || u == e) {
                if (sh_cap_ok) sh_t += distance(sh_prev, u) / (maxSpeed - nu * (long)sh_q);
                else if (g_rwt_capped) sh_t += distance(sh_prev, u) / (maxSpeed - nu * (long)capacity);
                sh_q += shW[u]; sh_P += shP[u];
                if (sh_q > capacity) sh_cap_ok = false;
                sh_prev = u;
            }
        }
        state.sequence[state.sequenceSize++] = component.id;
        memory.visit(component.id);
#ifdef SHADOW_VERIFY
        // every 4096 steps: brute-force all-items time of (prefix, dest) vs r_close()
        if (sh_cap_ok && (state.sequenceSize & 4095) == 0 && component.id != nCities - 1) {
            const int e = nCities - 1;
            int pv = 0; long w = 0; double t = 0.0;
            for (int i = 0; i <= state.sequenceSize; ++i) {
                int c = (i < state.sequenceSize) ? state.sequence[i] : e;
                if (cityW[c] == 0 && c != e) continue;
                t += distance(pv, c) / (maxSpeed - nu * w);
                w += (long)cityW[c]; pv = c;
            }
            shv_checks++;
            if (t / maxTime != r_close()) shv_mismatch++;
        }
#endif
#ifdef STAT_PROF
        cs_cnt[cs_path]++;
        if (component.id == nCities - 1) {
            ce_path = cs_path; ce_rank = cs_rank; ce_free = cs_free; ce_prob = cs_prob;
            ce_step = state.sequenceSize;
        }
        cs_rank = -1; cs_free = -1; cs_prob = -1;
#endif
    }

    double transition_score(const Component& from, const Component& to) const {
        return Pheromone.getTotal(from.id, to.id);
    }

    /*------------------------------------------------------------*/

    // Faithful port of realbench choose_best_next (ants.c:302): pick the
    // unvisited city with maximal total[pheromone*heuristic].
    void choose_best_next() {
        if (params.esaco3) esaco3_tier3++;
        const Component& current = componentList[state.sequence[state.sequenceSize - 1]];
        // Special arcs + nearest base arc instead of the O(n) scan (opt-time.md §1.1).
        int next_city = Pheromone.best_next(current.id, memory.visited_components);
        if (next_city < 0 && params.rwt_a > 0 && state.sequence[state.sequenceSize - 1] != nCities - 1) {
            // the RWT mask on the destination left no candidate: close the route
            memory.visited_components[nCities - 1] = false;
            rwt_stop = 3;
            next_city = nCities - 1;
        }
        if (next_city < 0) next_city = nCities + 1;   // sentinel == instance.n
#ifdef NEXT_VERIFY
        int ref = choose_best_next_scan(current);
        ++next_verify_calls;
        if (ref != next_city) {
            fprintf(stderr, "NEXT_VERIFY mismatch i=%d fast=%d ref=%d\n", current.id, next_city, ref);
            abort();
        }
#endif
#ifdef STAT_PROF
        cs_path = 4;
#endif
        visit_component(componentList[next_city]);
    }

    // Original O(n) scan (realbench ants.c:302), kept as reference.
    int choose_best_next_scan(const Component& current) const {
        int next_city = nCities + 1;   // sentinel == instance.n
        double value_best = -1.0;      // total matrix values are always >= 0
        for (int city = 0; city < nCities; ++city) {
            if (memory.visited(city)) continue;
            double help = transition_score(current, componentList[city]);
            if (help > value_best) { value_best = help; next_city = city; }
        }
        return next_city;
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
        // ESACO S3 tier-2: probe arcs previously selected (pheromone != tau_0)
        if (next_city == nCities + 1 && params.esaco3) {
            for (int i = 0; i < Pheromone.active_count[current.id]; ++i) {
                int help_city = Pheromone.active[current.id][i];
                if (help_city >= nCities || memory.visited(help_city)) continue;
                double help = Pheromone.get_total_direct(current.id, help_city);
                if (help > value_best) { value_best = help; next_city = help_city; }
            }
            if (next_city != nCities + 1) esaco3_tier2++;
        }
        if (next_city == nCities + 1)
            choose_best_next();
        else {
#ifdef STAT_PROF
            cs_path = 3;
#endif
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
#ifdef STAT_PROF
            cs_path = 0;
#endif
            visit_component(componentList[0]);
            return;
        }

        const int phase = state.sequenceSize;
        const Component& current = componentList[state.sequence[state.sequenceSize - 1]];

        // ---- RWT (§2.2). Off (all params 0) => no extra work, no RNG change. ----
        // The destination is not visited here (otherwise termination_condition()).
        // Lower bound: mask the destination through its visited flag, which removes it
        // from all four selection paths (kNN roulette, tier-2, kNN argmax, best_next).
        // Upper bound / capacity: append the destination now, without an RNG draw.
        if (params.rwt_a > 0 || g_rwt_b_eff > 0 || params.rwt_cap) {
            const int e = nCities - 1;
            if (!sh_cap_ok && params.rwt_cap) {
                memory.visited_components[e] = false;
                rwt_stop = 2;
                visit_component(componentList[e]);
                return;
            }
            const double r = r_close();
            if (g_rwt_b_eff > 0 && r >= g_rwt_b_eff) {
                memory.visited_components[e] = false;
                rwt_stop = 1;
                visit_component(componentList[e]);
                return;
            }
            const bool mask = params.rwt_a > 0 && r < params.rwt_a;
            memory.visited_components[e] = mask;
            if (mask)
                for (int k = 0; k < NN_ANTS; ++k)
                    if (knn[current.id][k] == e) { ++rwt_mask_steps; break; }
        }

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

#if 0
        if (phase == 1) {
            cerr << "ANT_STEP1|sum_prob=" << fixed << setprecision(10) << sum_prob
                 << "|city0=" << knn[current.id][0]
                 << "|prob0=" << prob_ptr[0] << "\n";
        }
#endif

        if (sum_prob <= 0.0) {
            /* all cities in candidate set are tabu */
            if (params.esaco3) {
                // ESACO S3 tier-2: roulette over previously-selected arcs
                static int city2[MAX_KS];
                double sum2 = 0.0;
                int cnt = 0;
                for (int k = 0; k < Pheromone.active_count[current.id]; ++k) {
                    int hc = Pheromone.active[current.id][k];
                    if (hc >= nCities || memory.visited(hc)) continue;
                    city2[cnt] = hc;
                    prob_ptr[cnt] = Pheromone.get_total_direct(current.id, hc);
                    sum2 += prob_ptr[cnt];
                    cnt++;
                }
                if (sum2 > 0.0) {
                    double rnd2 = ran01(&seed);
                    rnd2 *= sum2;
                    int idx = 0;
                    double ps = prob_ptr[idx];
                    while (idx < cnt - 1 && ps <= rnd2) { idx++; ps += prob_ptr[idx]; }
                    esaco3_tier2++;
#ifdef STAT_PROF
                    cs_path = 2; cs_rank = idx; cs_free = cnt; cs_prob = prob_ptr[idx] / sum2;
#endif
                    visit_component(componentList[city2[idx]]);
                    return;
                }
            }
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
#ifdef STAT_PROF
        cs_path = 1; cs_rank = i; cs_prob = prob_ptr[i] / sum_prob; cs_free = 0;
        for (int k = 0; k < NN_ANTS; ++k) if (!memory.visited(knn[current.id][k])) cs_free++;
#endif
        visit_component(componentList[help]);
    }

    /*------------------------------------------------------------*/

    void online_delayed_pheromone_update() {

        for (int i = 0;
             i + 1 < state.sequenceSize;
             ++i)
        {
            Pheromone.deposit_pheromone_on_the_visited_arc(
                state.sequence[i],
                state.sequence[i + 1]);
        }
    }

    void die() {}
};

