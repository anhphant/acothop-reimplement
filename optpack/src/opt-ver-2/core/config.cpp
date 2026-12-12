// LÀM GÌ:   tham số chạy (Parameter params) và đọc chúng từ dòng lệnh; mở file log và ghi phần
//           đầu của <output>.log (định dạng giống aco++ để các script phân tích cũ đọc được).
// ĐẦU VÀO:  argv, ví dụ: optv2 --inputfile x.thop --ants 10 --beta 2 --rho 0.5 --time 600 --seed 1
// GỌI TỪ:   main.cpp.
//
// parse_arguments = với mỗi cặp (tên, giá trị): set_option  ->  check_ranges  ->  log_parameters.

class Parameter {
public:
    double alpha1 = 1.0;
    double alpha2 = 1.0;
    // alpha3/alpha4/eps2 (item-based city factor in the heuristic) were removed:
    // heuristic_ij = (1/(d+eps1))^alpha2 only.
    double eps1 = 0.1;
    double rho = 0.1;
    string inputfile = "";
    string outputfile = "";
    int number_of_ants = 500;
    int ptries = 1;
    int local_search_flag = 1; // 0: no local search   1: 2-opt
    double time_limit = 100.0;
    int seed = 1910;
    int nn_ants = 20;
    int nn_ls = 20;
    int max_generations = 0; // testing only: 0 = use time limit, N = stop after N gens
    int prepack = 0;         // 1 = also pack every ant BEFORE LS (old behaviour, enables LS revert); 0 = pack only after LS
    int sds = 1;             // 0 = pack without the Σd/s² bound (ablation: same solutions, slower)
    int fastpath = 1;        // 0 = pack without the take-everything shortcut (ablation: same solutions)
    // station-route polish of the best solution (extensions/polish/). Default = configuration P2 of E8/E10.
    int polish = 2;              // 0 = off, 1 = once at the end, 2 = also every polish_every generations
    int polish_every = 100;      // --polish 2: period in generations (only if the best changed)
    double polish_reserve = 60;  // seconds at the end of the time limit kept for the final polish
    double polish_max_s = 30;    // --polish 2: time cap of one periodic polish
    string logfile = "";
} params;

// Options that no longer exist (CHANGELOG.md), with the only value still accepted: their old "off"
// value, so existing run scripts keep working. Any other value is an error.
static const map<string, double> removed_options = {
    {"--delta", 1}, {"--esaco", 0}, {"--esaco2", 0}, {"--esaco3", 0}, {"--logscore", 1},
    {"--step-online", 0}, {"--delayed-online", 0},
    {"--rwt-a", 0}, {"--rwt-b", 0}, {"--rwt-cap", 0}, {"--rwt-theta", 0},
    {"--rwt-adapt", 0}, {"--rwt-mono", 0}, {"--ft", 0},
    {"--alpha3", 0}, {"--alpha4", 0}};   // item factor of the heuristic

// aco++ options that this solver does not use; accepted and ignored.
static const set<string> ignored_options = {
    "--eps2", "--tries", "--tours", "--optimum", "--q0", "--elitistants", "--rasranks",
    "--dlb", "--mmas", "--as", "--eas", "--ras", "--bwas", "--acs"};

// Stores the value v of option a in p. Returns false (after printing why) if a is unknown
// or removed. stoi/stod throw on a missing or non-numeric v; the caller reports that.
static bool set_option(Parameter& p, const string& a, const string& v) {
    if      (a == "--inputfile")                             p.inputfile = v;
    else if (a == "--output" || a == "--outputfile")         p.outputfile = v;
    else if (a == "--log" || a == "--logfile")               p.logfile = v;
    else if (a == "--ants")                                  p.number_of_ants = stoi(v);
    else if (a == "--time" || a == "--time-limit")           p.time_limit = stold(v);
    else if (a == "--localsearch" || a == "--local-search")  p.local_search_flag = stoi(v);
    else if (a == "--alpha" || a == "--alpha1")              p.alpha1 = stold(v);
    else if (a == "--beta" || a == "--alpha2")               p.alpha2 = stold(v);
    else if (a == "--eps1")                                  p.eps1 = stold(v);
    else if (a == "--rho")                                   p.rho = stold(v);
    else if (a == "--seed")                                  p.seed = stoi(v);
    else if (a == "--ptries")                                p.ptries = stoi(v);
    else if (a == "--nnants")                                p.nn_ants = stoi(v);
    else if (a == "--nnls")                                  p.nn_ls = stoi(v);
    else if (a == "--max-generations")                       p.max_generations = stoi(v);
    else if (a == "--prepack")                               p.prepack = stoi(v);
    else if (a == "--sds")                                   p.sds = stoi(v);
    else if (a == "--fastpath")                              p.fastpath = stoi(v);
    else if (a == "--polish")                                p.polish = stoi(v);
    else if (a == "--polish-every")                          p.polish_every = stoi(v);
    else if (a == "--polish-reserve")                        p.polish_reserve = stod(v);
    else if (a == "--polish-max")                            p.polish_max_s = stod(v);
    else if (ignored_options.count(a))                       { }
    else if (removed_options.count(a)) {
        if (v.empty() || stod(v) != removed_options.at(a)) {
            log_debug("main: error: ", a, " was removed; only its old default ", removed_options.at(a), " is accepted.");
            return false;
        }
    } else {
        log_debug("Unknown option: ", a);
        return false;
    }
    return true;
}

// Returns false (after printing why) if a parameter is out of its range.
static bool check_ranges(const Parameter& p) {
    if (p.inputfile.empty()) {
        log_debug("main: error: input file not specified.");
        return false;
    }
    if (p.ptries < 1) {
        log_debug("main: error: ptries must be >= 1.");
        return false;
    }
    if (p.number_of_ants < 1 || p.number_of_ants > MAX_ANTS ||
        p.time_limit <= 0.0 || p.rho <= 0.0 || p.rho >= 1.0 ||
        p.eps1 <= 0.0 ||
        p.nn_ants < 1 || p.nn_ants > MAX_KN ||
        p.nn_ls < 1 || p.nn_ls > MAX_KN ||
        p.local_search_flag < 0 || p.local_search_flag > 1) {
        log_debug("main: error: invalid parameter range (ants/time/rho/eps/nnants/nnls/local-search).");
        return false;
    }
    if (p.alpha1 < 0 || p.alpha2 < 0 || p.max_generations < 0 || (p.prepack != 0 && p.prepack != 1) ||
        (p.sds != 0 && p.sds != 1) || (p.fastpath != 0 && p.fastpath != 1) ||
        p.polish < 0 || p.polish > 2 || p.polish_every < 1 || p.polish_reserve < 0 || p.polish_max_s <= 0) {
        log_debug("main: error: invalid parameter range (alpha/beta >= 0, max-generations >= 0, prepack 0|1, sds 0|1, fastpath 0|1, "
                  "polish 0..2, polish-every >= 1, polish-reserve >= 0, polish-max > 0).");
        return false;
    }
    return true;
}

static void log_parameters(const Parameter& p) {
    log_debug("main: parsed arguments");
    log_debug("main: input file = ", p.inputfile);
    log_debug("main: ants = ", p.number_of_ants, ", time-limit = ", p.time_limit,
              ", local-search = ", p.local_search_flag);
    log_debug("main: alpha1 = ", p.alpha1, ", alpha2 = ", p.alpha2);
    log_debug("main: eps1 = ", p.eps1, ", rho = ", p.rho);
    log_debug("main: seed = ", p.seed, ", output = ", p.outputfile,
              ", nnants = ", p.nn_ants, ", nnls = ", p.nn_ls);
}

// Fills params from the command line. Returns false (after printing why) on any error.
bool parse_arguments(int argc, char* argv[]) {
    if (argc < 2) {
        log_debug("Usage: ", argv[0],
             " <input> [--ants N] [--time-limit T] [--local-search 0|1]",
             " [--alpha A] [--beta B] [--rho R]",
             " [--seed S] [--output FILE] [--log FILE] [--ptries N]",
             " [--nnants N] [--nnls N]");
        return false;
    }

    Parameter p;
    int i = 1;
    if (argv[1][0] != '-') p.inputfile = argv[i++];   // the input file may come first, without --inputfile

    for (; i < argc; i++) {
        string a = argv[i];
        // the next argument is this option's value unless it is itself an option ("--..."),
        // so negative numbers such as "--polish-every -1" reach check_ranges
        string v = (i + 1 < argc && string(argv[i + 1]).rfind("--", 0) != 0) ? argv[++i] : "";
        try {
            if (!set_option(p, a, v)) return false;
        } catch (const exception&) {
            log_debug("main: error: option ", a, " needs a numeric value, got '", v, "'.");
            return false;
        }
    }

    if (!check_ranges(p)) return false;
    log_parameters(p);
    params = p;
    return true;
}

// --log FILE redirects stderr; --output FILE also writes FILE.log (parameter list + best trajectory).
bool open_run_logs() {
    const Parameter& p = params;
    if (!p.logfile.empty()) {
        if (freopen(p.logfile.c_str(), "w", stderr) == NULL) {
            log_debug("Cannot create/open log file: ", p.logfile);
            return false;
        }
        log_debug("Log started");
    }
    if (p.outputfile.empty()) return true;

    log_report_file = fopen((p.outputfile + ".log").c_str(), "w");
    if (!log_report_file) return true;

    // Header in aco++ format. The options this solver does not have are printed with fixed values.
    FILE* f = log_report_file;
    fprintf(f, "Parameter-settings: \n\n");
    fprintf(f, "--inputfile          %s\n", p.inputfile.c_str());
    fprintf(f, "--outputfile         %s\n", p.outputfile.c_str());
    fprintf(f, "--tries              1\n");
    fprintf(f, "--tours              0\n");
    fprintf(f, "--ptries             %d\n", p.ptries);
    fprintf(f, "--time               %.2f\n", p.time_limit);
    fprintf(f, "--seed               %d\n", p.seed);
    fprintf(f, "--optimum            1\n");
    fprintf(f, "--ants               %d\n", p.number_of_ants);
    fprintf(f, "--nnants             %d\n", p.nn_ants);
    fprintf(f, "--alpha              %.2f\n", p.alpha1);
    fprintf(f, "--beta               %.2f\n", p.alpha2);
    fprintf(f, "--rho                %.2f\n", p.rho);
    fprintf(f, "--q0                 0.00\n");
    fprintf(f, "--elitistants        0\n");
    fprintf(f, "--rasranks           0\n");
    fprintf(f, "--localsearch        %d\n", p.local_search_flag);
    fprintf(f, "--nnls               %d\n", p.nn_ls);
    fprintf(f, "--prepack            %d\n", p.prepack);
    if (!p.sds) fprintf(f, "--sds                0\n");
    if (!p.fastpath) fprintf(f, "--fastpath           0\n");
    if (p.polish)
        fprintf(f, "--polish             %d (every %d, reserve %.1f s, max %.1f s)\n",
                p.polish, p.polish_every, p.polish_reserve, p.polish_max_s);
    fprintf(f, "--dlb                1\n");
    fprintf(f, "--as                 0\n");
    fprintf(f, "--eas                0\n");
    fprintf(f, "--ras                0\n");
    fprintf(f, "--mmas               1\n");
    fprintf(f, "--bwas               0\n");
    fprintf(f, "--acs                0\n\n\n");
    fprintf(f, "begin try 0 \n");
    fflush(f);
    return true;
}
