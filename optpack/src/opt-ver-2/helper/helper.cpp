#include <bits/stdc++.h>
using namespace std;

// Fixed capacity for static (1-D) arrays. The n x n distance/total/heuristic
// matrices are computed on the fly; phe is a lazy sparse store (uniform base
// value + touched-arc overlay), so memory no longer scales with n^2. Caps are
// driven by per-city/per-item buffers: 35000 covers pla33810 cities, 400000
// covers pla33810_10 338080 items.
constexpr int MAX_CITIES = 86000;
constexpr int MAX_ITEMS = 860000;
constexpr int MAX_ANTS = 500;
constexpr int MAX_KN = 100;
constexpr int MAX_KS = 10;   // ESACO S3: max size of the per-node sparse pheromone list

#define IA 16807
#define IM 2147483647
#define AM (1.0/IM)
#define IQ 127773
#define IR 2836

long seed = 1910;
FILE* log_report_file = nullptr;

double ran01(long *idum) {
    long k;
    double ans;

    k = (*idum)/IQ;
    long temp = IA * (*idum - k * IQ) - IR * k;
    if (temp < 0 ) temp += IM;
    *idum = temp;
    ans = AM * (*idum);
    return ans;
}

chrono::steady_clock::time_point start_time = chrono::steady_clock::now();

const double INF = numeric_limits<double>::infinity();
const double epsilon = 1e-10;

double elapsed_time()  {
    auto now = chrono::steady_clock::now();
    return chrono::duration<double>(now - start_time).count();
}

string log_timestamp() {
    ostringstream oss;
    oss << fixed << setprecision(3) << elapsed_time() << "s";
    return oss.str();
}

template <typename... Args>
void log_debug(Args&&... args) {
    cerr << "[" << log_timestamp() << "] ";
    (cerr << ... << args);
    cerr << '\n';
}

#ifdef STAT_PROF
// -DSTAT_PROF: runtime split + per-ant effectiveness counters (see daemon_actions/optional.cpp).
// Time spent on pure measurement (shadow pre-LS pack, tour/time evaluation) is removed from
// the clock by shifting start_time, so the run gets the same 900 s budget for real work.
struct StatProf {
    double t_cons = 0, t_prepack = 0, t_ls = 0, t_postpack = 0;
    double t_evap = 0, t_daemon = 0, t_total_info = 0, t_search_ctl = 0, t_overhead = 0;
    long long ants = 0, ls_changed = 0, ls_exch = 0;
    long long prof_up = 0, prof_down = 0, prof_eq = 0, reverts = 0;
    long long pack_iter_best = 0, pack_global_best = 0, pack_zero = 0;
    double sum_len0 = 0, sum_len1 = 0, sum_cities = 0, sum_stations = 0;
    double sum_wcap = 0, sum_tT = 0, sum_gain_up = 0, sum_loss_down = 0;
    double min_tT = 1e9, max_tT = 0, min_wcap = 1e9, max_wcap = 0;
    long long time_binding = 0, cap_binding = 0;   // >= 99.9 % of the limit
    // construction end / packing availability (round 2)
    long long end_path[6] = {0, 0, 0, 0, 0, 0}, short_end_path[6] = {0, 0, 0, 0, 0, 0}, short_ants = 0;
    long long allfeas = 0, allsel = 0, hopeless = 0;
    double sum_selratio = 0, t_tsc_overhead = 0;
} sp;
long long g_ls_last_exch = 0;
inline void sp_shift_clock(double sec) {   // exclude measurement time from the budget
    start_time += chrono::duration_cast<chrono::steady_clock::duration>(chrono::duration<double>(sec));
    sp.t_overhead += sec;
}
inline double sp_now() { return chrono::duration<double>(chrono::steady_clock::now().time_since_epoch()).count(); }

// ---- pack() internals (cycle counter; converted to seconds with a TSC rate calibrated
// against steady_clock over the whole run). Only counters/timers, no decision changes.
#include <x86intrin.h>
struct PackStat {
    unsigned long long c_memset = 0, c_collect = 0, c_logd = 0, c_rng = 0, c_score = 0, c_sort = 0,
        c_greedy = 0, c_recomp = 0, c_rebuild = 0, c_exact = 0, c_cleanup = 0, c_final = 0,
        c_copy = 0, c_total = 0;
    long long calls = 0, attempts = 0, items_avail = 0, accepted = 0, tried = 0,
        cap_skip = 0, lb_skip = 0, lb2_skip = 0, mindt_skip = 0, fast = 0,
        exact_n = 0, exact_len = 0, exact_acc = 0, exact_rej = 0,
        recomp_n = 0, recomp_len = 0, rebuild_n = 0, rebuild_len = 0, sds_n = 0, tsc_reads = 0,
        newst = 0;
} pk;
inline unsigned long long pk_tsc() { ++pk.tsc_reads; return __rdtsc(); }
// Sampled per-item cost of the greedy loop: 1 item in 64 is timed from loop top to the
// next loop top and classified by which counter moved.
// classes: 0 cap_skip, 1 lb_skip, 2 lb2_skip, 3 mindt_skip, 4 fast accept new station,
//          5 fast accept existing station, 6 exact sweep (acc/rej), 7 other
struct PkSample { bool on = false; unsigned long long t0 = 0; PackStat s; } pks;
unsigned long long pk_cls_c[8] = {0}; long long pk_cls_n[8] = {0}, pk_cls_sds[8] = {0}, pk_cls_rec[8] = {0};
inline void pk_sample_tick(int k) {
    if (pks.on) {
        unsigned long long dt = pk_tsc() - pks.t0;
        const PackStat& o = pks.s;
        int c = 7;
        if (pk.cap_skip != o.cap_skip) c = 0;
        else if (pk.lb_skip != o.lb_skip) c = 1;
        else if (pk.lb2_skip != o.lb2_skip) c = 2;
        else if (pk.mindt_skip != o.mindt_skip) c = 3;
        else if (pk.exact_n != o.exact_n) c = 6;
        else if (pk.fast != o.fast) c = (pk.newst != o.newst) ? 4 : 5;
        pk_cls_c[c] += dt; pk_cls_n[c]++;
        pk_cls_sds[c] += (pk.sds_n != o.sds_n);
        pk_cls_rec[c] += (pk.recomp_n != o.recomp_n) || (pk.rebuild_n != o.rebuild_n);
        pks.on = false;
    }
    if (k >= 0 && (k & 63) == 0) { pks.on = true; pks.s = pk; pks.t0 = pk_tsc(); }
}
unsigned long long g_pk_end_tsc = 0;
int g_pk_last_avail = 0, g_pk_last_sel = 0;
double g_tsc_read_cost = 0;   // seconds per rdtsc read (+ counter increment), calibrated at start
unsigned long long g_tsc0 = 0; double g_tsc_wall0 = 0;
void pk_calibrate() {
    const int N = 2000000;
    volatile unsigned long long sink = 0;
    double a = sp_now();
    for (int i = 0; i < N; ++i) sink += pk_tsc();
    g_tsc_read_cost = (sp_now() - a) / N;
    pk.tsc_reads = 0;
    g_tsc0 = __rdtsc(); g_tsc_wall0 = sp_now();
}
inline double pk_hz() { return (double)(__rdtsc() - g_tsc0) / (sp_now() - g_tsc_wall0); }
#endif
