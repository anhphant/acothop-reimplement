// Run parameters from the command line; <output>.log header in aco++ format (analysis scripts parse it).
struct Parameter {
    string inputfile, outputfile, logfile;
    int number_of_ants = 500, ptries = 1, local_search_flag = 1, seed = 1910, nn_ants = 20, nn_ls = 20;
    int max_generations = 0;                  // 0 = stop on time only
    int polish = 2, polish_every = 100;       // extensions/polish: 0 off, 1 at the end, 2 also every polish_every gens
    double alpha1 = 1, alpha2 = 1, eps1 = 0.1, rho = 0.1, time_limit = 100, polish_reserve = 60, polish_max_s = 30;
    int hard_deadline = 0;                    // 1: clock checked inside construction and before each ant's 2-opt + pack
    int polish_ls_filter = 1;                 // S2 filter in the polish route-LS (exact: same moves, faster)
    int polish_swap = 0;                      // 1: refill (iii) swap/drop after each polish round
    // MMAS restart (core/solver.cpp): every restart_every gens, if no restart-best for restart_stag gens and the
    // restart_lambda-branching factor < restart_bf. mmas_time = G > 0: count "generations" as G · (time / budget).
    int restart_every = 100, restart_stag = 250, mmas_time = 0;
    double restart_lambda = 0.05, restart_bf = 1.00001;
    double pack_ref = 0;                      // E13b: kappa > 0 = ants' pack prefers the best plan (profit p +- kappa * median)
} params;

bool parse_arguments(int argc, char* argv[]) {
    Parameter p;
    auto I = [](int& x) { return function<void(const string&)>([&x](const string& v) { x = stoi(v); }); };
    auto D = [](double& x) { return function<void(const string&)>([&x](const string& v) { x = (double)stold(v); }); };
    auto S = [](string& x) { return function<void(const string&)>([&x](const string& v) { x = v; }); };
    const map<string, function<void(const string&)>> opt = {
        {"--inputfile", S(p.inputfile)}, {"--output", S(p.outputfile)}, {"--outputfile", S(p.outputfile)},
        {"--log", S(p.logfile)}, {"--logfile", S(p.logfile)}, {"--ants", I(p.number_of_ants)},
        {"--time", D(p.time_limit)}, {"--time-limit", D(p.time_limit)}, {"--localsearch", I(p.local_search_flag)},
        {"--local-search", I(p.local_search_flag)}, {"--alpha", D(p.alpha1)}, {"--alpha1", D(p.alpha1)},
        {"--beta", D(p.alpha2)}, {"--alpha2", D(p.alpha2)}, {"--eps1", D(p.eps1)}, {"--rho", D(p.rho)},
        {"--seed", I(p.seed)}, {"--ptries", I(p.ptries)}, {"--nnants", I(p.nn_ants)}, {"--nnls", I(p.nn_ls)},
        {"--max-generations", I(p.max_generations)}, {"--polish", I(p.polish)}, {"--polish-every", I(p.polish_every)},
        {"--polish-reserve", D(p.polish_reserve)}, {"--polish-max", D(p.polish_max_s)}, {"--polish-swap", I(p.polish_swap)}, {"--polish-ls-filter", I(p.polish_ls_filter)}, {"--hard-deadline", I(p.hard_deadline)},
        {"--restart-every", I(p.restart_every)}, {"--restart-stag", I(p.restart_stag)}, {"--restart-lambda", D(p.restart_lambda)},
        {"--restart-bf", D(p.restart_bf)}, {"--mmas-time", I(p.mmas_time)}, {"--pack-ref", D(p.pack_ref)}};
    int i = 1;
    if (argc > 1 && argv[1][0] != '-') p.inputfile = argv[i++];
    for (; i < argc; i++) {
        const string a = argv[i];   // the value is the next argument unless it starts with "--" (negatives reach the range check)
        const string v = (i + 1 < argc && string(argv[i + 1]).rfind("--", 0) != 0) ? argv[++i] : "";
        if (!opt.count(a)) { log_debug("Unknown option: ", a); return false; }
        try { opt.at(a)(v); } catch (const exception&) { log_debug("option ", a, " needs a numeric value, got '", v, "'"); return false; }
    }
    if (p.inputfile.empty() || p.ptries < 1 || p.number_of_ants < 1 || p.number_of_ants > MAX_ANTS || p.time_limit <= 0 ||
        p.rho <= 0 || p.rho >= 1 || p.eps1 <= 0 || p.nn_ants < 1 || p.nn_ants > MAX_KN || p.nn_ls < 1 || p.nn_ls > MAX_KN ||
        p.local_search_flag < 0 || p.local_search_flag > 1 || p.alpha1 < 0 || p.alpha2 < 0 || p.max_generations < 0 ||
        p.polish < 0 || p.polish > 2 || p.polish_every < 1 || p.polish_reserve < 0 || p.polish_max_s <= 0 ||
        p.polish_swap < 0 || p.polish_swap > 1 || p.polish_ls_filter < 0 || p.polish_ls_filter > 1 || p.hard_deadline < 0 || p.hard_deadline > 1 || p.restart_every < 1 || p.restart_stag < 0 || p.restart_lambda < 0 ||
        p.restart_lambda > 1 || p.restart_bf < 0 || p.mmas_time < 0 || p.pack_ref < 0) {
        log_debug("usage: ", argv[0], " <input> [--ants 1..", MAX_ANTS, "] [--time T>0] [--localsearch 0|1] [--alpha A>=0] "
                  "[--beta B>=0] [--rho 0<R<1] [--eps1 E>0] [--seed S] [--output F] [--log F] [--ptries N>=1] [--nnants 1..",
                  MAX_KN, "] [--nnls 1..", MAX_KN, "] [--max-generations N>=0] [--polish 0..2] [--polish-every N>=1] "
                  "[--polish-reserve S>=0] [--polish-max S>0] [--polish-swap 0|1] [--polish-ls-filter 0|1] [--hard-deadline 0|1] [--restart-every N>=1] [--restart-stag N>=0] "
                  "[--restart-lambda 0..1] [--restart-bf B>=0] [--mmas-time G>=0]");
        return false;
    }
    log_debug("main: input ", p.inputfile, ", ants ", p.number_of_ants, ", time ", p.time_limit, ", ls ", p.local_search_flag,
              ", alpha ", p.alpha1, ", beta ", p.alpha2, ", eps1 ", p.eps1, ", rho ", p.rho, ", seed ", p.seed,
              ", nnants ", p.nn_ants, ", nnls ", p.nn_ls, ", output ", p.outputfile);
    params = p;
    return true;
}

// --log FILE redirects stderr; --output FILE also writes FILE.log (parameters + best trajectory).
bool open_run_logs() {
    const Parameter& p = params;
    if (!p.logfile.empty() && !freopen(p.logfile.c_str(), "w", stderr)) { log_debug("Cannot open log file: ", p.logfile); return false; }
    if (p.outputfile.empty() || !(log_report_file = fopen((p.outputfile + ".log").c_str(), "w"))) return true;
    char b[96];
    auto f2 = [&](double x) { snprintf(b, sizeof b, "%.2f", x); return string(b); };
    vector<pair<string, string>> rows = {
        {"--inputfile", p.inputfile}, {"--outputfile", p.outputfile}, {"--tries", "1"}, {"--tours", "0"},
        {"--ptries", to_string(p.ptries)}, {"--time", f2(p.time_limit)}, {"--seed", to_string(p.seed)}, {"--optimum", "1"},
        {"--ants", to_string(p.number_of_ants)}, {"--nnants", to_string(p.nn_ants)}, {"--alpha", f2(p.alpha1)},
        {"--beta", f2(p.alpha2)}, {"--rho", f2(p.rho)}, {"--q0", "0.00"}, {"--elitistants", "0"}, {"--rasranks", "0"},
        {"--localsearch", to_string(p.local_search_flag)}, {"--nnls", to_string(p.nn_ls)}};
    if (p.polish) {
        snprintf(b, sizeof b, "%d (every %d, reserve %.1f s, max %.1f s)", p.polish, p.polish_every, p.polish_reserve, p.polish_max_s);
        rows.push_back({"--polish", b});
    }
    if (p.polish_swap) rows.push_back({"--polish-swap", "1"});
    if (p.pack_ref > 0) rows.push_back({"--pack-ref", f2(p.pack_ref)});
    if (p.hard_deadline) rows.push_back({"--hard-deadline", "1"});
    if (p.restart_every != 100 || p.restart_stag != 250 || p.restart_lambda != 0.05 || p.restart_bf != 1.00001 || p.mmas_time) {
        snprintf(b, sizeof b, "every %d stag %d lambda %.3f bf %.5f mmas-time %d", p.restart_every, p.restart_stag, p.restart_lambda,
                 p.restart_bf, p.mmas_time);
        rows.push_back({"--restart", b});
    }
    for (string k : {"--dlb", "--as", "--eas", "--ras", "--mmas", "--bwas", "--acs"}) rows.push_back({k, k == "--dlb" || k == "--mmas" ? "1" : "0"});
    fprintf(log_report_file, "Parameter-settings: \n\n");
    for (auto& [k, v] : rows) fprintf(log_report_file, "%-21s%s\n", k.c_str(), v.c_str());
    fprintf(log_report_file, "\n\nbegin try 0 \n");
    fflush(log_report_file);
    return true;
}
