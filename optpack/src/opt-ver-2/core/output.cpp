// LÀM GÌ:   cuối run: in tóm tắt (số generation, đo đạc của pack và thời gian từng pha, lời giải tốt nhất)
//           và ghi lời giải ra file .sol theo định dạng của checker (thop_check.py):
//           dòng 1 = các thành phố có nhặt đồ theo thứ tự đi, dòng 2 = mọi món đồ được nhặt (id từ 1).
// GỌI TỪ:   main.cpp.

// "found at": iteration and time when the ACO found the reported best. A final --polish
// improvement is not a new "found" event: it is reported in the [polish] lines.
void print_run_summary(int generations) {
    printf("Generations: %d\nPacking calls: %lld\n", generations, g_pack_calls);
    print_pack_report();
    print_phase_report(g_pol.secs);

    cout << "end try 0 \n\n";
    printf("try          0,        best %10ld,        found at iteration %10d,        found at time %10.2f\n\n",
           (long int)solver.best_cost, solver.best_found_iteration, solver.best_found_time);
    cout.flush();

    if (log_report_file) {
        fprintf(log_report_file, "end try 0 \n\n\n");
        fprintf(log_report_file, "try          0,        best %10ld,        found at iteration %10d,        found at time %10.2f\n\n",
                (long int)solver.best_cost, solver.best_found_iteration, solver.best_found_time);
        fflush(log_report_file);
        fclose(log_report_file);
        log_report_file = nullptr;
    }

    cout << fixed << setprecision(10)
         << "Best objective: " << solver.best_cost << '\n'
         << "Runtime: " << elapsed_time() << " s\n";
}

void write_solution(const string& path, const State& best) {
    if (path.empty()) return;
    ofstream out(path);
    if (!out.is_open()) { log_debug("main: failed to open output file: ", path); return; }
    auto has_picked = [&](int city) {
        for (int idx = cityItemStart[city]; idx < cityItemStart[city + 1]; ++idx)
            if (best.packing.picked[itemsByCity[idx]]) return true;
        return false;
    };
    // stations in route order (start and destination excluded), ids from 1
    out << "[";
    bool first = true;
    for (int q = 1; q + 1 < best.sequenceSize; ++q) {
        const int city = best.sequence[q];
        if (!has_picked(city)) continue;
        out << (first ? "" : ", ") << (city + 1);
        first = false;
    }
    out << "]\n";
    // ALL picked items, start and destination included (the checker sums every collected item)
    out << "[";
    first = true;
    for (int j = 0; j < nItems; ++j) {
        if (!best.packing.picked[j]) continue;
        out << (first ? "" : ", ") << (items[j].id + 1);
        first = false;
    }
    out << "]\n";
    out.close();
    log_debug("main: saved best solution to ", path);
}
