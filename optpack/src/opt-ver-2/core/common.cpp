// Array limits, RNG, run clock, log, measurement counters (pack_stats, phase_times: never affect the search).
#include <bits/stdc++.h>
using namespace std;

constexpr int MAX_CITIES = 86000, MAX_ITEMS = 860000, MAX_ANTS = 500, MAX_KN = 100;   // pla85900_10 fits
const double INF = numeric_limits<double>::infinity();
long seed = 1910;
FILE* log_report_file = nullptr;

// Park–Miller minimal standard generator (Schrage), as in aco++: uniform in (0, 1).
double ran01(long* idum) {
    constexpr long IA = 16807, IM = 2147483647, IQ = 127773, IR = 2836;
    const long k = *idum / IQ;
    long t = IA * (*idum - k * IQ) - IR * k;
    if (t < 0) t += IM;
    return (1.0 / IM) * (*idum = t);
}

auto start_time = chrono::steady_clock::now();
double elapsed_time() { return chrono::duration<double>(chrono::steady_clock::now() - start_time).count(); }

template <typename... Args> void log_debug(Args&&... args) {
    char t[32];
    snprintf(t, sizeof t, "[%.3fs] ", elapsed_time());
    ((cerr << t) << ... << args) << '\n';
}

struct PackStats {
    long long calls = 0, fp_hits = 0, fp_fallback = 0, fp_fb_cap = 0, fp_fb_time = 0, fp_hit_items = 0, fp_check_cities = 0;
    long long greedy_calls = 0, attempts = 0, items_avail = 0, tried = 0, cap_skip = 0, accepted = 0;
    long long lb_skip = 0, static_skip = 0, lb2_skip = 0, mindt_skip = 0, fast = 0, new_station = 0, sds_n = 0;
    long long exact_n = 0, exact_len = 0, exact_acc = 0, exact_rej = 0, recomp_n = 0, recomp_len = 0, rebuild_n = 0, rebuild_len = 0;
} pack_stats;
struct { double construction = 0, ls = 0, pack = 0, pheromone = 0; } phase_times;

struct ScopedTimer {   // adds the seconds spent in the enclosing block to acc
    double& acc;
    chrono::steady_clock::time_point t0 = chrono::steady_clock::now();
    ~ScopedTimer() { acc += chrono::duration<double>(chrono::steady_clock::now() - t0).count(); }
};
