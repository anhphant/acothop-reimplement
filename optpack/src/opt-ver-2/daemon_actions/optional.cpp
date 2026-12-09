// Generic RWT recalibration on a new incumbent (results/rwt_generic).
// A (--rwt-theta 1): theta* = p/w ratio such that, on the incumbent's tour, the items with
//   p/w >= theta* weigh as much as what the incumbent actually packed; the shadow then counts
//   only those items on every route (shW/shP).
// B (--rwt-adapt d): b_eff = r_end * (1 + d), r_end = shadow r when the incumbent's ant closed
//   its route during construction (same quantity RWT tests, before LS).
void rwt_update_from_best(const State& s, double r_end, int iteration) {
    if (!params.rwt_theta && params.rwt_adapt <= 0) return;
    if (params.rwt_theta) {
        static vector<pair<double, long>> v;
        v.clear();
        for (int i = 0; i < s.sequenceSize; ++i) {
            int c = s.sequence[i];
            if (c >= nCities) continue;
            for (int k = cityItemStart[c]; k < cityItemStart[c + 1]; ++k) {
                int it = itemsByCity[k];
                if (items[it].weight > 0) v.push_back({(double)items[it].profit / items[it].weight, (long)items[it].weight});
            }
        }
        sort(v.begin(), v.end(), [](const pair<double, long>& a, const pair<double, long>& b) { return a.first > b.first; });
        const long long Wp = s.packing.totalWeight;
        double th = v.empty() ? 0.0 : v.back().first;   // packs everything -> all items
        long long acc = 0;
        for (auto& pr : v) { acc += pr.second; if (acc >= Wp) { th = pr.first; break; } }
        g_rwt_theta = th;
        for (long i = 0; i < nCities; ++i) { shW[i] = 0; shP[i] = 0; }
        for (long k = 0; k < nItems; ++k) {
            int node = cityIdToNodeIdx[items[k].city];
            if (node < 0 || items[k].weight <= 0) continue;
            if ((double)items[k].profit / items[k].weight >= th) { shW[node] += items[k].weight; shP[node] += items[k].profit; }
        }
    }
    if (params.rwt_adapt > 0 && r_end > 0) {
        // --rwt-mono 1: never lower the bound. Without it b_eff follows the incumbent's construction
        // r_end both ways; a new best can only come from a route with r <= b_eff, so the bound can
        // grow by at most a factor (1 + d) per update but shrink arbitrarily -> downward drift over
        // many updates (E2 small instances, docs/experiment_plan.md).
        const double b = r_end * (1.0 + params.rwt_adapt);
        g_rwt_b_eff = (params.rwt_mono && g_rwt_b_eff > 0) ? max(g_rwt_b_eff, b) : b;
    }
    g_rwt_updates++;
    fprintf(stderr, "[rwt-upd] it=%d best=%ld W=%ld theta*=%.6g r_end=%.6f b_eff=%.6f\n", iteration,
            (long)s.packing.totalProfit, (long)s.packing.totalWeight, g_rwt_theta, r_end, g_rwt_b_eff);
}

class Optional {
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
    int restart_found_best = 0;           // iteration when restart-best was found/improved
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

    // Evaluate every ant with the knapsack, apply LS with revert, track iteration-best.
        void update_statistics(int iteration) {
        double pack_time = 0, ls_time = 0;
        iter_best_cost = -INF; iter_best_ant = nullptr;

        // Phase 1 (matches realbench construct_solutions): pack ALL ants first,
        // so the RNG stream matches realbench (which packs every ant before LS).
        static vector<double> pre_ls_cost;
        static vector<int>    pre_seq;
        static vector<int>    pre_seq_size;
        static vector<uint8_t> pre_picked;
        static vector<int64_t> pre_weight;
        static vector<int64_t> pre_profit;
        pre_ls_cost.assign(Colony.antsCount, 0.0);
        pre_seq_size.assign(Colony.antsCount, 0);
        // --prepack 0 (default): with LS on, skip the pre-LS pack. On pla85900 it
        // never produced the iteration best and triggered an LS revert in only
        // 2.5% of the cases, while costing half of all pack calls. Without it
        // there is no revert: the post-LS tour and packing are always kept.
        const bool do_prepack = (params.prepack != 0 || params.local_search_flag == 0);
        if (do_prepack) pre_seq.assign((size_t)Colony.antsCount * MAX_CITIES, 0);
        if (do_prepack && params.local_search_flag > 0) {
            pre_picked.assign((size_t)Colony.antsCount * nItems, 0);
            pre_weight.assign(Colony.antsCount, 0);
            pre_profit.assign(Colony.antsCount, 0);
        }
        for (int a = 0; a < Colony.antsCount; ++a) {
            Ant& ant = Colony.ants[a];
            if (ant.state.sequenceSize == 0 || !do_prepack) { pre_ls_cost[a] = -INF; pre_seq_size[a] = 0; continue; }
            auto t1 = chrono::high_resolution_clock::now();
            pre_ls_cost[a] = ant.state.solution_cost();
            auto t2 = chrono::high_resolution_clock::now();
            pack_time += chrono::duration_cast<chrono::microseconds>(t2 - t1).count();
#ifdef STAT_PROF
            sp.t_prepack += chrono::duration<double>(t2 - t1).count();
#endif
            pre_seq_size[a] = ant.state.sequenceSize;
            for (int i = 0; i < ant.state.sequenceSize; ++i) pre_seq[(size_t)a * MAX_CITIES + i] = ant.state.sequence[i];
            if (params.local_search_flag > 0) {
                memcpy(&pre_picked[(size_t)a * nItems], ant.state.packing.picked, nItems);
                pre_weight[a] = ant.state.packing.totalWeight;
                pre_profit[a] = ant.state.packing.totalProfit;
            }
        }

        // Phase 2 (matches realbench local_search): LS + repack + revert, per ant.
        // realbench calls termination_condition() after each ant's compute_fitness (pack)
        // inside local_search() — we replicate that here.
        for (int a = 0; a < Colony.antsCount; ++a) {
            Ant& ant = Colony.ants[a];
            if (ant.state.sequenceSize == 0) continue;
            double cost = pre_ls_cost[a];
#ifdef STAT_PROF
            double st_pre = pre_ls_cost[a], st_len0 = 0;
            {
                double o0 = sp_now();
                for (int i = 0; i + 1 < ant.state.sequenceSize; ++i)
                    st_len0 += distance(ant.state.sequence[i], ant.state.sequence[i + 1]);
                if (!do_prepack && params.local_search_flag > 0) {
                    // shadow pre-LS pack: RNG saved/restored, not counted, not timed
                    static Packing shadow;
                    long saved_seed = seed;
                    PackStat pk_save = pk;   // shadow call is excluded from the pack() profile
                    shadow = pack(ant.state.sequence, ant.state.sequenceSize);
                    seed = saved_seed; --g_pack_calls;
                    pk = pk_save;
                    st_pre = (double)shadow.totalProfit;
                }
                sp_shift_clock(sp_now() - o0);
            }
#endif
            {   // RWT counters (construction end, before LS)
                g_rwt.ants++;
                g_rwt.stop[ant.rwt_stop]++;
                g_rwt.mask_steps += ant.rwt_mask_steps;
                const double r = ant.sh_r_end;
                int bin = !ant.sh_cap_ok ? 6 : r < 0.8 ? 0 : r < 1.0 ? 1 : r < 1.05 ? 2 : r < 1.2 ? 3 : r < 1.4 ? 4 : 5;
                g_rwt.rbin[bin]++;
            }
#ifdef SHADOW_VERIFY
            // shadow at the end of construction vs the fast-path check on the same
            // (pre-LS) tour; full all-items time without early exit
            auto all_time = [](const int* s, int n, long long& W, long long& P) {
                int pv = 0; long w = 0; double t = 0.0; W = 0; P = 0;
                for (int i = 0; i < n; ++i) {
                    int c = s[i];
                    if (cityW[c] == 0 && i + 1 != n) continue;
                    if (W <= capacity) t += distance(pv, c) / (maxSpeed - nu * w);
                    W += cityW[c]; P += cityP[c]; w = (long)W; pv = c;
                }
                return t;
            };
            long long shW0, shP0;
            const double sh_t0 = all_time(ant.state.sequence, ant.state.sequenceSize, shW0, shP0);
            {
                long long cW, cP; double ct;
                int rc = allitems_check(ant.state.sequence, ant.state.sequenceSize, cW, cP, ct);
                const bool ended = ant.state.sequence[ant.state.sequenceSize - 1] == nCities - 1;
                g_shv.ants++;
                g_shv.step_checks += ant.shv_checks; g_shv.step_mismatch += ant.shv_mismatch;
                if (ant.sh_q != shW0 || ant.sh_P != shP0) g_shv.wp_mismatch++;
                if (ant.sh_cap_ok && ant.sh_t != sh_t0) g_shv.t_mismatch++;
                if (ant.sh_cap_ok && ended && ant.sh_r_end != sh_t0 / maxTime) g_shv.rend_mismatch++;
                if (rc == 0 && (ct != ant.sh_t || cW != ant.sh_q || cP != ant.sh_P)) g_shv.check_mismatch++;
                if ((rc == 0) != (ant.sh_cap_ok && !(ant.sh_t - 1e-9 > maxTime))) g_shv.feas_mismatch++;
                if (!ant.sh_cap_ok) g_shv.cap_invalid++;
            }
#endif
            if (params.local_search_flag > 0) {
#ifdef STAT_PROF
                const PackStat pk_b = pk;
#endif
                auto t3 = chrono::high_resolution_clock::now();
                ls_run(ant.state, params.local_search_flag);
                auto t4 = chrono::high_resolution_clock::now();
                ls_time += chrono::duration_cast<chrono::microseconds>(t4 - t3).count();
#ifdef TOPK_PROBE
                const long seed_before_pack = seed;   // surrogate replays the same theta/delta/gamma
#endif
                double post_ls_cost = ant.state.solution_cost();
                auto t5 = chrono::high_resolution_clock::now();
#ifdef SHADOW_VERIFY
                {   // calibration: r at construction end vs all-items t/T after 2-opt
                    long long W1, P1;
                    const double t1_ = all_time(ant.state.sequence, ant.state.sequenceSize, W1, P1);
                    long long L0 = ant.sh_L, L1 = 0;
                    for (int i = 0; i + 1 < ant.state.sequenceSize; ++i) L1 += distance(ant.state.sequence[i], ant.state.sequence[i + 1]);
                    fprintf(stderr, "[sh] it=%d a=%d n=%d r0=%.9f r1=%.9f L0=%lld L1=%lld P=%lld W=%lld profit=%.0f gb=%.0f stop=%d cap=%d mk=%ld\n",
                            iteration, a, ant.state.sequenceSize, ant.sh_r_end, t1_ / maxTime, L0, L1,
                            ant.sh_P, ant.sh_q, post_ls_cost, has_best_solution ? best_cost : -1.0,
                            ant.rwt_stop, (int)ant.sh_cap_ok, ant.rwt_mask_steps);
                }
#endif
#ifdef TOPK_PROBE
                {
                    auto tour_len = [](const int* s, int n) {
                        long long d = 0;
                        for (int i = 0; i + 1 < n; ++i) d += distance(s[i], s[i + 1]);
                        return d;
                    };
                    // pre-LS tour only exists with --prepack 1
                    const long long pre_len = do_prepack ? tour_len(&pre_seq[(size_t)a * MAX_CITIES], pre_seq_size[a]) : -1;
                    // surrogate pack of the post-LS tour: same RNG draw as the full pack
                    // (seed_before_pack), state restored afterwards so the run is unchanged
                    long saved_seed = seed;
                    seed = seed_before_pack;
                    g_pack_approx = true;
                    auto ta = chrono::high_resolution_clock::now();
                    static Packing apx;
                    apx = pack(ant.state.sequence, ant.state.sequenceSize);
                    auto tb = chrono::high_resolution_clock::now();
                    g_pack_approx = false;
                    seed = saved_seed;
                    fprintf(stderr, "[topk] it=%d ant=%d pre_len=%lld pre_n=%d pre=%.0f post_len=%lld post_n=%d post=%.0f apx=%ld apx_ms=%.1f full_ms=%.1f\n",
                            iteration, a, pre_len, pre_seq_size[a], pre_ls_cost[a],
                            tour_len(ant.state.sequence, ant.state.sequenceSize), ant.state.sequenceSize, post_ls_cost,
                            apx.totalProfit, chrono::duration_cast<chrono::microseconds>(tb - ta).count() / 1000.0,
                            chrono::duration_cast<chrono::microseconds>(t5 - t4).count() / 1000.0);
                }
#endif
                pack_time += chrono::duration_cast<chrono::microseconds>(t5 - t4).count();
                if (do_prepack && post_ls_cost < pre_ls_cost[a]) {
                    ant.state.sequenceSize = pre_seq_size[a];
                    for (int i = 0; i < pre_seq_size[a]; ++i) ant.state.sequence[i] = pre_seq[(size_t)a * MAX_CITIES + i];
                    memcpy(ant.state.packing.picked, &pre_picked[(size_t)a * nItems], nItems);
                    ant.state.packing.totalWeight = pre_weight[a];
                    ant.state.packing.totalProfit = pre_profit[a];
                } else {
                    cost = post_ls_cost;
                }
#ifdef STAT_PROF
                {
                    sp.t_ls += chrono::duration<double>(t4 - t3).count();
                    // timer reads inside pack(): estimated cost is removed from the pack time
                    // and from the budget clock (reported separately as tsc overhead)
                    double tsc_ovh = (double)(pk.tsc_reads - pk_b.tsc_reads) * g_tsc_read_cost;
                    sp.t_postpack += chrono::duration<double>(t5 - t4).count() - tsc_ovh;
                    sp.t_tsc_overhead += tsc_ovh;
                    start_time += chrono::duration_cast<chrono::steady_clock::duration>(chrono::duration<double>(tsc_ovh));
                    double o0 = sp_now();
                    const State& S = ant.state;          // the tour/packing actually kept
                    // len1 = 2-opt tour length (all visited cities). Travel time follows the
                    // ThOP evaluation (= pack, = thop_check): start -> picked cities -> end,
                    // cities without picked items are skipped.
                    double len1 = 0, tt = 0; long W = 0; int stations = 0;
                    for (int i = 0; i + 1 < S.sequenceSize; ++i) len1 += distance(S.sequence[i], S.sequence[i + 1]);
                    int prev = S.sequence[0];
                    for (int i = 0; i < S.sequenceSize; ++i) {
                        int c = S.sequence[i]; long wc = 0;
                        for (int k = cityItemStart[c]; k < cityItemStart[c + 1]; ++k)
                            if (S.packing.picked[itemsByCity[k]]) wc += items[itemsByCity[k]].weight;
                        bool last = (i + 1 == S.sequenceSize);
                        if (wc) ++stations;
                        if (i > 0 && (wc || last)) {
                            tt += distance(prev, c) / (maxSpeed - nu * W);
                            prev = c;
                        }
                        W += wc;
                    }
                    bool reverted = do_prepack && post_ls_cost < pre_ls_cost[a];
                    double wcap = (double)W / capacity, tT = tt / maxTime;
                    sp.ants++;
                    sp.ls_exch += g_ls_last_exch;
                    if (g_ls_last_exch > 0) sp.ls_changed++;
                    if (post_ls_cost > st_pre) { sp.prof_up++; sp.sum_gain_up += post_ls_cost - st_pre; }
                    else if (post_ls_cost < st_pre) { sp.prof_down++; sp.sum_loss_down += st_pre - post_ls_cost; }
                    else sp.prof_eq++;
                    if (reverted) sp.reverts++;
                    if (cost > best_cost) sp.pack_global_best++;
                    if (cost <= 0) sp.pack_zero++;
                    sp.sum_len0 += st_len0; sp.sum_len1 += len1;
                    sp.sum_cities += S.sequenceSize; sp.sum_stations += stations;
                    sp.sum_wcap += wcap; sp.sum_tT += tT;
                    sp.min_wcap = min(sp.min_wcap, wcap); sp.max_wcap = max(sp.max_wcap, wcap);
                    sp.min_tT = min(sp.min_tT, tT); sp.max_tT = max(sp.max_tT, tT);
                    if (tT >= 0.999) sp.time_binding++;
                    if (wcap >= 0.999) sp.cap_binding++;
                    // ---- packing availability: every item on the tour's cities ----
                    // tfull = ThOP travel time if ALL available items were picked (same
                    // evaluation as tt above: start -> cities with items -> end).
                    long avw = 0; double avp = 0, tfull = 0; int avn = 0, seln = 0;
                    {
                        long Wf = 0; int pv = S.sequence[0];
                        for (int i = 0; i < S.sequenceSize; ++i) {
                            int c = S.sequence[i]; long wc = 0;
                            for (int k = cityItemStart[c]; k < cityItemStart[c + 1]; ++k) {
                                int it = itemsByCity[k];
                                wc += items[it].weight; avp += items[it].profit; ++avn;
                                if (S.packing.picked[it]) ++seln;
                            }
                            bool last = (i + 1 == S.sequenceSize);
                            if (i > 0 && (wc || last)) {
                                double sp_ = maxSpeed - nu * Wf;
                                tfull += (sp_ > 0 ? distance(pv, c) / sp_ : INF);
                                pv = c;
                            }
                            Wf += wc;
                        }
                        avw = Wf;
                    }
                    bool allfeas = (avw <= capacity) && (tfull <= maxTime);
                    bool hopeless = has_best_solution && (avp <= best_cost);
                    const Ant& A_ = ant;
                    double est0 = st_len0 / maxSpeed / maxTime, est1 = len1 / maxSpeed / maxTime;
                    sp.allfeas += allfeas; sp.allsel += (seln == avn);
                    sp.hopeless += hopeless; sp.sum_selratio += avn ? (double)seln / avn : 0.0;
                    if (A_.ce_path >= 0 && A_.ce_path < 5) sp.end_path[A_.ce_path]++; else sp.end_path[5]++;
                    if (tT < 0.1) { sp.short_ants++; if (A_.ce_path >= 0 && A_.ce_path < 5) sp.short_end_path[A_.ce_path]++; else sp.short_end_path[5]++; }
                    long long d_cap = pk.cap_skip - pk_b.cap_skip;
                    long long d_time = (pk.lb_skip - pk_b.lb_skip) + (pk.lb2_skip - pk_b.lb2_skip)
                                     + (pk.mindt_skip - pk_b.mindt_skip) + (pk.exact_rej - pk_b.exact_rej);
                    fprintf(stderr, "[ant] it=%d a=%d exch=%lld len0=%.0f len1=%.0f n=%d st=%d pre=%.0f post=%.0f kept=%.0f rev=%d wcap=%.6f tT=%.9f"
                            " ce=%d crank=%d cprob=%.6g cfree=%d c1=%d c2=%d c3=%d c4=%d est0=%.6f est1=%.6f"
                            " avn=%d seln=%d avp=%.0f avw=%ld tfull=%.6f allfeas=%d hopeless=%d gb=%.0f"
                            " rcap=%lld rtime=%lld pk_ms=%.3f ls_ms=%.3f\n",
                            iteration, a, g_ls_last_exch, st_len0, len1, S.sequenceSize, stations,
                            st_pre, post_ls_cost, cost, (int)reverted, wcap, tT,
                            A_.ce_path, A_.ce_rank, A_.ce_prob, A_.ce_free, A_.cs_cnt[1], A_.cs_cnt[2], A_.cs_cnt[3], A_.cs_cnt[4],
                            est0, est1, avn, seln, avp, avw, tfull / maxTime, (int)allfeas, (int)hopeless,
                            has_best_solution ? best_cost : -1.0, d_cap, d_time,
                            1000 * (chrono::duration<double>(t5 - t4).count() - tsc_ovh),
                            1000 * chrono::duration<double>(t4 - t3).count());
                    sp_shift_clock(sp_now() - o0);
                }
#endif
                // === matches realbench local_search(): if (termination_condition()) return; ===
                if (cost > iter_best_cost) { iter_best_cost = cost; iter_best_ant = &ant; }
                if (termination_criterion()) goto phase2_done;
                continue;   // skip the duplicate iter_best update below when LS is on
            }
            if (cost > iter_best_cost) { iter_best_cost = cost; iter_best_ant = &ant; }
        }
        phase2_done:
        fprintf(stderr, "[prof] it=%d pack=%.1fms ls=%.1fms\n",
                iteration, pack_time / 1000.0, ls_time / 1000.0);

        if (iter_best_ant == nullptr) return;

        // best-so-far
        bool is_new_best = (!has_best_solution || iter_best_cost > best_cost);
        if (is_new_best) {
            best_cost = iter_best_cost;
            best_solution = iter_best_ant->state;
            has_best_solution = true;
            rwt_update_from_best(best_solution, iter_best_ant->sh_r_end, iteration);
            restart_found_best = iteration;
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

        // restart-best
        if (!has_restart_best || iter_best_cost > restart_best_cost) {
            restart_best_cost = iter_best_cost;
            restart_best_solution = iter_best_ant->state;
            has_restart_best = true;
            restart_found_best = iteration;
        }

        // Update MMAS trail limits from best-so-far fitness (realbench update_statistics).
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

    void daemon_actions(int iteration) {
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

    void search_control_and_statistics(int iteration) {
        if (!(iteration % 100)) {
            if (params.esaco3) {
                long t2 = esaco3_tier2, t3 = esaco3_tier3;
                double hit = (t2 + t3 > 0) ? (double)t2 / (double)(t2 + t3) : 0.0;
                log_debug("aco: ESACO S3 tier2=", t2, " tier3(fullscan)=", t3, " hit=", hit);
            }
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

        switch (ls_flag) {
            case 1: two_opt_first(tour, t_size); break;
            case 2: two_h_opt_first(tour, t_size); break;
            case 3: three_opt_first(tour, t_size); break;
            default: return;
        }

        const int n = t_size - 1;
        s.sequenceSize = 0;
        for (int i = 0; i < n; ++i) {
            if (tour[i] == dummy) break;
            s.sequence[s.sequenceSize++] = (int)tour[i];
        }
    }

    void local_search() {
        if (!has_best_solution) {
            return;
        }
        ls_run(best_solution, params.local_search_flag);
    }

    void reset() {
        best_solution.restart();
        best_cost = -INF;
        has_best_solution = false;
        restart_best_solution.restart();
        restart_best_cost = -INF;
        has_restart_best = false;
        u_gb = 25;
        restart_iteration = 1;
        restart_found_best = 0;
    }
} Optional;

// ESACO S1 helper: fill succ[city] = successor of city in the best-so-far
// open tour (or -1). O(n) per LS call instead of O(n) per node (bug 1 fix).
void fill_best_tour_succ(long int* succ, long int size) {
    for (long int i = 0; i < size; ++i) succ[i] = -1;
    if (!Optional.has_best_solution) return;
    int sz = Optional.best_solution.sequenceSize;
    for (int i = 0; i + 1 < sz; ++i)
        succ[Optional.best_solution.sequence[i]] = Optional.best_solution.sequence[i + 1];
}

