// LÀM GÌ:   mọi thứ in ra chỉ để đo: dòng [prof] mỗi generation (luôn bật, các script phân tích
//           cũ đọc chúng), thống kê từng ant và báo cáo cuối cho -DSTAT_PROF.
// ĐẦU VÀO:  bộ đếm trong diagnostics/profiler.cpp, trạng thái solver được truyền vào.
// ĐẦU RA:   chỉ stderr/stdout; không đổi trạng thái thuật toán, không rút RNG.
// GỌI TỪ:   main.cpp (vòng lặp chính, cuối run) và Solver::evaluate_ants (core/solver.cpp).
// Được include trong main.cpp, sau core/two_opt.cpp, trước core/solver.cpp.

// ---- per-generation lines (always on) ----
void log_generation_construction(int iteration, double construction_ms) {
    fprintf(stderr, "[prof] it=%d construction=%.1fms\n", iteration, construction_ms);
    NGP(ngp.ms_construction += construction_ms; ngp.generations = iteration);
    fprintf(stderr, "[prof] it=%d best_next calls=%lld backup_hit=%lld ring=%lld ring_cells=%lld none=%lld\n",
            iteration, nextGrid.calls, nextGrid.hit_backup, nextGrid.ring_calls, nextGrid.ring_cells, nextGrid.none);
    nextGrid.calls = nextGrid.hit_backup = nextGrid.ring_calls = nextGrid.ring_cells = nextGrid.none = 0;
}
void log_generation_pack_ls(int iteration, double pack_us, double ls_us) {
    fprintf(stderr, "[prof] it=%d pack=%.1fms ls=%.1fms\n", iteration, pack_us / 1000.0, ls_us / 1000.0);
    NGP(ngp.ms_pack += pack_us / 1000.0; ngp.ms_ls += ls_us / 1000.0);
}

#ifdef STAT_PROF
// ---- per-ant statistics: before LS, LS start, after LS + repack ----
struct AntStatScratch { double st_pre = 0, st_len0 = 0; PackStat pk_b; } g_sa;

// Tour length before LS and the profit before LS. With --prepack 0 there is no pre-LS
// pack, so a shadow pack is run (RNG and counters restored, time removed from the clock).
void stat_ant_before_ls(const Ant& ant, double pre_ls_cost, bool do_prepack) {
    g_sa.st_pre = pre_ls_cost; g_sa.st_len0 = 0;
    double o0 = sp_now();
    for (int i = 0; i + 1 < ant.state.sequenceSize; ++i)
        g_sa.st_len0 += distance(ant.state.sequence[i], ant.state.sequence[i + 1]);
    if (!do_prepack && params.local_search_flag > 0) {
        static Packing shadow;
        long saved_seed = seed;
        PackStat pk_save = pk;   // shadow call is excluded from the pack_items() profile
        shadow = pack_items(ant.state.sequence, ant.state.sequenceSize);
        seed = saved_seed; --g_pack_calls;
        pk = pk_save;
        g_sa.st_pre = (double)shadow.totalProfit;
    }
    sp_shift_clock(sp_now() - o0);
}
void stat_ant_ls_start() { g_sa.pk_b = pk; }

// Everything about the kept tour/packing of one ant; prints one [ant] line.
void stat_ant_after_ls(int iteration, int a, const Ant& ant, double post_ls_cost, double cost, bool reverted,
                       double ls_sec, double pack_sec, bool has_best_solution, double best_cost) {
    sp.t_ls += ls_sec;
    // timer reads inside pack_items(): estimated cost is removed from the pack time
    // and from the budget clock (reported separately as tsc overhead)
    double tsc_ovh = (double)(pk.tsc_reads - g_sa.pk_b.tsc_reads) * g_tsc_read_cost;
    sp.t_postpack += pack_sec - tsc_ovh;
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
    double wcap = (double)W / capacity, tT = tt / maxTime;
    sp.ants++;
    sp.ls_exch += g_ls_last_exch;
    if (g_ls_last_exch > 0) sp.ls_changed++;
    if (post_ls_cost > g_sa.st_pre) { sp.prof_up++; sp.sum_gain_up += post_ls_cost - g_sa.st_pre; }
    else if (post_ls_cost < g_sa.st_pre) { sp.prof_down++; sp.sum_loss_down += g_sa.st_pre - post_ls_cost; }
    else sp.prof_eq++;
    if (reverted) sp.reverts++;
    if (cost > best_cost) sp.pack_global_best++;
    if (cost <= 0) sp.pack_zero++;
    sp.sum_len0 += g_sa.st_len0; sp.sum_len1 += len1;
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
    double est0 = g_sa.st_len0 / maxSpeed / maxTime, est1 = len1 / maxSpeed / maxTime;
    sp.allfeas += allfeas; sp.allsel += (seln == avn);
    sp.hopeless += hopeless; sp.sum_selratio += avn ? (double)seln / avn : 0.0;
    if (A_.tr.ce_path >= 0 && A_.tr.ce_path < 5) sp.end_path[A_.tr.ce_path]++; else sp.end_path[5]++;
    if (tT < 0.1) { sp.short_ants++; if (A_.tr.ce_path >= 0 && A_.tr.ce_path < 5) sp.short_end_path[A_.tr.ce_path]++; else sp.short_end_path[5]++; }
    long long d_cap = pk.cap_skip - g_sa.pk_b.cap_skip;
    long long d_time = (pk.lb_skip - g_sa.pk_b.lb_skip) + (pk.lb2_skip - g_sa.pk_b.lb2_skip)
                     + (pk.mindt_skip - g_sa.pk_b.mindt_skip) + (pk.exact_rej - g_sa.pk_b.exact_rej);
    fprintf(stderr, "[ant] it=%d a=%d exch=%lld len0=%.0f len1=%.0f n=%d st=%d pre=%.0f post=%.0f kept=%.0f rev=%d wcap=%.6f tT=%.9f"
            " ce=%d crank=%d cprob=%.6g cfree=%d c1=%d c2=%d c3=%d c4=%d est0=%.6f est1=%.6f"
            " avn=%d seln=%d avp=%.0f avw=%ld tfull=%.6f allfeas=%d hopeless=%d gb=%.0f"
            " rcap=%lld rtime=%lld pk_ms=%.3f ls_ms=%.3f\n",
            iteration, a, g_ls_last_exch, g_sa.st_len0, len1, S.sequenceSize, stations,
            g_sa.st_pre, post_ls_cost, cost, (int)reverted, wcap, tT,
            A_.tr.ce_path, A_.tr.ce_rank, A_.tr.ce_prob, A_.tr.ce_free, A_.tr.cs_cnt[1], A_.tr.cs_cnt[2], A_.tr.cs_cnt[3], A_.tr.cs_cnt[4],
            est0, est1, avn, seln, avp, avw, tfull / maxTime, (int)allfeas, (int)hopeless,
            has_best_solution ? best_cost : -1.0, d_cap, d_time,
            1000 * (pack_sec - tsc_ovh),
            1000 * ls_sec);
    sp_shift_clock(sp_now() - o0);
}

void stat_print_report() {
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
    prow("route prep + item collection", pk.c_collect, pk.calls);
    prow("scoring", pk.c_score, pk.attempts);
    prow("sorting (radix)", pk.c_sort, pk.attempts);
    prow("greedy (whole)", pk.c_greedy, pk.attempts);
    prow("  tt eval: exact sweep", pk.c_exact, pk.exact_n);
    prow("  tt eval: recompute", pk.c_recomp, pk.recomp_n);
    prow("  tt eval: rebuild A", pk.c_rebuild, pk.rebuild_n);
    unsigned long long rest = pk.c_greedy - pk.c_exact - pk.c_recomp - pk.c_rebuild;
    prow("  bounds/decisions/updates", rest, pk.tried);
    printf("[pack] %-30s %9.2f s (outside pack(): by-value return + copy-assign of Packing, %zu bytes)  calls=%lld\n",
           "result copy", S_(pk.c_copy), sizeof(Packing), pk.calls);
    printf("[pack] PackIterative: 0 calls, BitFlip: 0 calls (not implemented in opt-ver-2 pack(); ptries=%d greedy only)\n", packParams.ptries);
    printf("[pack] heap allocation inside pack(): none (all buffers static); local Packing on stack\n");
    printf("[pack] items avail=%lld tried=%lld cap_skip=%lld | time rejects: lb=%lld lb2=%lld mindt=%lld exact_rej=%lld | accepted=%lld (fast=%lld exact_acc=%lld)\n",
           pk.items_avail, pk.tried, pk.cap_skip, pk.lb_skip, pk.lb2_skip, pk.mindt_skip, pk.exact_rej, pk.accepted, pk.fast, pk.exact_acc);
    printf("[pack] exact sweeps=%lld (avg len %.1f) recompute=%lld (avg len %.1f) rebuildA=%lld (avg len %.1f) sds queries=%lld\n",
           pk.exact_n, pk.exact_n ? (double)pk.exact_len / pk.exact_n : 0.0, pk.recomp_n, pk.recomp_n ? (double)pk.recomp_len / pk.recomp_n : 0.0,
           pk.rebuild_n, pk.rebuild_n ? (double)pk.rebuild_len / pk.rebuild_n : 0.0, pk.sds_n);
    printf("[ovh] measurement excluded from clock: shadow-pack+per-ant eval=%.2f s, pack timer reads=%.2f s\n", sp.t_overhead, sp.t_tsc_overhead);
}
#endif
