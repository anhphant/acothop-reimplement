// LÀM GÌ:   mọi thứ in ra chỉ để đo:
//             [prof] mỗi generation (stderr; các script phân tích cũ đọc chúng, định dạng giữ nguyên);
//             cuối run (stdout): [fp] lối tắt "lấy hết", [pack] quyết định trong pack_items(), [stat] thời gian từng pha.
// ĐẦU VÀO:  pack_stats, phase_times (diagnostics/profiler.cpp), bộ đếm của nextGrid.
// ĐẦU RA:   chỉ stderr/stdout; không đổi trạng thái thuật toán, không rút RNG.
// GỌI TỪ:   core/solver.cpp (mỗi generation), core/output.cpp (cuối run).
// Được include trong main.cpp, sau core/two_opt.cpp, trước core/solver.cpp.

// ---- per-generation lines ----
void log_generation_construction(int iteration, double construction_ms) {
    phase_times.construction += construction_ms / 1000.0;
    fprintf(stderr, "[prof] it=%d construction=%.1fms\n", iteration, construction_ms);
    fprintf(stderr, "[prof] it=%d best_next calls=%lld backup_hit=%lld ring=%lld ring_cells=%lld none=%lld\n",
            iteration, nextGrid.calls, nextGrid.hit_backup, nextGrid.ring_calls, nextGrid.ring_cells, nextGrid.none);
    nextGrid.calls = nextGrid.hit_backup = nextGrid.ring_calls = nextGrid.ring_cells = nextGrid.none = 0;
}
void log_generation_pack_ls(int iteration, double pack_us, double ls_us) {
    phase_times.pack += pack_us / 1e6;
    phase_times.ls += ls_us / 1e6;
    fprintf(stderr, "[prof] it=%d pack=%.1fms ls=%.1fms\n", iteration, pack_us / 1000.0, ls_us / 1000.0);
}

// ---- end of run ----
void print_pack_report() {
    const PackStats& s = pack_stats;
    printf(packParams.fastpath ? "[fp] mode=ON\n" : "[fp] mode=OFF (baseline: pack_full only)\n");
    printf("[fp] pack() calls=%lld hits=%lld (%.1f %%) fallback=%lld (capacity=%lld time=%lld)\n",
           s.calls, s.fp_hits, s.calls ? 100.0 * s.fp_hits / s.calls : 0.0, s.fp_fallback, s.fp_fb_cap, s.fp_fb_time);
    printf("[fp] cities scanned by the check %lld, items taken by hits %lld\n", s.fp_check_cities, s.fp_hit_items);
    auto avg = [](long long sum, long long n) { return n ? (double)sum / n : 0.0; };
    printf("[pack] greedy calls=%lld attempts=%lld sds=%d items avail=%lld tried=%lld cap_skip=%lld | time rejects: "
           "lb=%lld lb2=%lld mindt=%lld exact_rej=%lld | accepted=%lld (fast=%lld exact_acc=%lld) new_stations=%lld\n",
           s.greedy_calls, s.attempts, (int)packParams.sds, s.items_avail, s.tried, s.cap_skip, s.lb_skip, s.lb2_skip,
           s.mindt_skip, s.exact_rej, s.accepted, s.fast, s.exact_acc, s.new_station);
    printf("[pack] exact sweeps=%lld (avg len %.1f) recompute=%lld (avg len %.1f) rebuildA=%lld (avg len %.1f) "
           "sds queries=%lld\n", s.exact_n, avg(s.exact_len, s.exact_n), s.recomp_n, avg(s.recomp_len, s.recomp_n),
           s.rebuild_n, avg(s.rebuild_len, s.rebuild_n), s.sds_n);
}

// polish_s: time spent in --polish (extensions/polish), reported by the caller.
void print_phase_report(double polish_s) {
    const PhaseTimes& t = phase_times;
    const double loop = elapsed_time();
    const double other = loop - t.construction - t.ls - t.pack - t.pheromone - polish_s;
    auto row = [&](const char* label, double sec) {
        printf("[stat] %-20s %9.2f s %6.2f %%\n", label, sec, loop > 0 ? 100 * sec / loop : 0.0);
    };
    printf("[stat] loop_wall=%.2f s\n", loop);
    row("tour_construction", t.construction);
    row("2opt", t.ls);
    row("pack", t.pack);
    row("pheromone_update", t.pheromone);
    row("polish", polish_s);
    row("other", other);
}
