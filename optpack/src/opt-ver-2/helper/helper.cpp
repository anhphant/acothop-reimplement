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
} sp;
long long g_ls_last_exch = 0;
inline void sp_shift_clock(double sec) {   // exclude measurement time from the budget
    start_time += chrono::duration_cast<chrono::steady_clock::duration>(chrono::duration<double>(sec));
    sp.t_overhead += sec;
}
inline double sp_now() { return chrono::duration<double>(chrono::steady_clock::now().time_since_epoch()).count(); }
#endif
