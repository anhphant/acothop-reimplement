// End of run: measurement report, summary ("found at" = when the ACO found the best; polish is reported
// in [polish] lines), and the .sol file for thop_check.py: stations in route order, then all picked items.
void print_run_summary(int generations) {
    const PackStats& s = pack_stats;
    auto avg = [](long long sum, long long n) { return n ? (double)sum / n : 0.0; };
    printf("Generations: %d\nPacking calls: %lld\n", generations, s.calls);
    printf("[fp] pack() calls=%lld hits=%lld (%.1f %%) fallback=%lld (capacity=%lld time=%lld)\n", s.calls, s.fp_hits,
           100 * avg(s.fp_hits, s.calls), s.fp_fallback, s.fp_fb_cap, s.fp_fb_time);
    printf("[fp] cities scanned by the check %lld, items taken by hits %lld\n", s.fp_check_cities, s.fp_hit_items);
    printf("[pack] greedy calls=%lld attempts=%lld items avail=%lld tried=%lld cap_skip=%lld | time rejects: lb=%lld (static %lld) lb2=%lld "
           "mindt=%lld exact_rej=%lld | accepted=%lld (fast=%lld exact_acc=%lld) new_stations=%lld\n", s.greedy_calls, s.attempts,
           s.items_avail, s.tried, s.cap_skip, s.lb_skip, s.static_skip, s.lb2_skip, s.mindt_skip, s.exact_rej, s.accepted, s.fast, s.exact_acc, s.new_station);
    printf("[pack] exact sweeps=%lld (avg len %.1f) recompute=%lld (avg len %.1f) rebuildA=%lld (avg len %.1f) sds queries=%lld\n",
           s.exact_n, avg(s.exact_len, s.exact_n), s.recomp_n, avg(s.recomp_len, s.recomp_n), s.rebuild_n, avg(s.rebuild_len, s.rebuild_n), s.sds_n);
    const auto& t = phase_times;
    const double loop = elapsed_time();
    printf("[stat] loop_wall=%.2f s\n", loop);
    for (auto [label, sec] : vector<pair<const char*, double>>{{"tour_construction", t.construction}, {"2opt", t.ls}, {"pack", t.pack},
             {"pheromone_update", t.pheromone}, {"polish", g_pol.secs}, {"other", loop - t.construction - t.ls - t.pack - t.pheromone - g_pol.secs}})
        printf("[stat] %-20s %9.2f s %6.2f %%\n", label, sec, loop > 0 ? 100 * sec / loop : 0.0);

    char tried[160];
    snprintf(tried, sizeof tried, "try          0,        best %10ld,        found at iteration %10d,        found at time %10.2f\n\n",
             (long)solver.best_cost, solver.best_found_iteration, solver.best_found_time);
    printf("end try 0 \n\n%s", tried);
    if (log_report_file) fprintf(log_report_file, "end try 0 \n\n\n%s", tried), fclose(log_report_file), log_report_file = nullptr;
    printf("Best objective: %.10f\nRuntime: %.10f s\n", solver.best_cost, elapsed_time());
}

void write_solution(const string& path, const State& best) {
    if (path.empty()) return;
    ofstream out(path);
    if (!out) { log_debug("main: cannot open ", path); return; }
    auto list = [&](auto&& keep, int from, int to, auto&& id) {
        out << "[";
        for (int i = from, first = 1; i < to; ++i) if (keep(i)) out << (first ? "" : ", ") << id(i) + 1, first = 0;
        out << "]\n";
    };
    list([&](int q) { const int c = best.sequence[q];
                      return any_of(itemsByCity + cityItemStart[c], itemsByCity + cityItemStart[c + 1], [&](int j) { return best.packing.picked[j]; }); },
         1, best.sequenceSize - 1, [&](int q) { return (long)best.sequence[q]; });
    list([&](int j) { return best.packing.picked[j]; }, 0, (int)nItems, [&](int j) { return items[j].id; });
}
