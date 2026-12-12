// LÀM GÌ:   mọi bộ đếm và đồng hồ CHỈ dùng để đo (không ảnh hưởng lựa chọn nào, không rút RNG).
//           Thuật toán chỉ gọi các macro dưới đây; khi không bật cờ, chúng biến thành rỗng.
//             -DSTAT_PROF : phân rã runtime + counter từng ant + nội bộ pack_items() (in ở diagnostics/report.cpp)
// ĐẦU VÀO:  không. ĐẦU RA: các biến toàn cục sp, pk và các macro dưới đây.
// GỌI TỪ:   core/common.cpp include file này; mọi file thuật toán dùng macro.
//
// Macro:
//   SP(stmt...)          câu lệnh chỉ chạy khi STAT_PROF
//   SP_TSC(v)            const unsigned long long v = rdtsc
//   SP_T(v)              const double v = đồng hồ (s)
//   SP_DECL(decl)        khai báo chỉ có khi STAT_PROF
//   SP_TIMED(acc, stmt)  chạy stmt, cộng thời gian vào sp.acc
//   PK_INC(f)            ++pk.f
//   PK_TIMER(f)          đo từ chỗ này đến hết khối { }, cộng vào pk.f (chu kỳ TSC)
#pragma once

#ifdef STAT_PROF
// -DSTAT_PROF: runtime split + per-ant effectiveness counters (see core/solver.cpp, diagnostics/report.cpp).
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

// ---- pack_items() internals (cycle counter; converted to seconds with a TSC rate calibrated
// against steady_clock over the whole run). Only counters/timers, no decision changes.
#include <x86intrin.h>
struct PackStat {
    unsigned long long c_collect = 0, c_score = 0, c_sort = 0,
        c_greedy = 0, c_recomp = 0, c_rebuild = 0, c_exact = 0, c_copy = 0, c_total = 0;
    long long calls = 0, attempts = 0, items_avail = 0, accepted = 0, tried = 0,
        cap_skip = 0, lb_skip = 0, lb2_skip = 0, mindt_skip = 0, fast = 0,
        exact_n = 0, exact_len = 0, exact_acc = 0, exact_rej = 0,
        recomp_n = 0, recomp_len = 0, rebuild_n = 0, rebuild_len = 0, sds_n = 0, tsc_reads = 0,
        newst = 0;
} pk;
inline unsigned long long pk_tsc() { ++pk.tsc_reads; return __rdtsc(); }
struct PkTimer {   // PK_TIMER: cộng số chu kỳ từ lúc tạo đến lúc ra khỏi khối
    unsigned long long& acc; unsigned long long t0;
    explicit PkTimer(unsigned long long& a) : acc(a), t0(pk_tsc()) {}
    ~PkTimer() { acc += pk_tsc() - t0; }
};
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

#define SP(...) do { __VA_ARGS__; } while (0)
#define SP_TSC(v) const unsigned long long v = pk_tsc()
#define SP_T(v) const double v = sp_now()
#define SP_DECL(...) __VA_ARGS__
#define SP_TIMED(acc, ...) do { const double sp_t0_ = sp_now(); __VA_ARGS__; sp.acc += sp_now() - sp_t0_; } while (0)
#define PK_TIMER(f) PkTimer pk_timer_##f(pk.f)
#else
#define SP(...) ((void)0)
#define SP_TSC(v) ((void)0)
#define SP_T(v) ((void)0)
#define SP_DECL(...)
#define SP_TIMED(acc, ...) do { __VA_ARGS__; } while (0)
#define PK_TIMER(f) ((void)0)
#endif
#define PK_INC(f) SP(++pk.f)


// Construction trace of one ant (STAT_PROF only; an empty struct otherwise).
// path of a selection: 0 start, 1 kNN roulette, 2 ESACO tier-2 roulette,
// 3 kNN argmax (rounding case), 4 global best_next (all kNN visited)
struct AntTrace {
#ifdef STAT_PROF
    int cs_path = 0, cs_rank = -1, cs_free = -1;
    double cs_prob = -1;
    int cs_cnt[5] = {0, 0, 0, 0, 0};
    int ce_path = -1, ce_rank = -1, ce_free = -1, ce_step = -1;   // the choice that closed the route
    double ce_prob = -1;
    void reset() { *this = AntTrace{}; }
    void choice(int path, int rank = -1, int free_ = -1, double prob = -1) {
        cs_path = path; cs_rank = rank; cs_free = free_; cs_prob = prob;
    }
    void visited(bool is_destination, int step) {
        cs_cnt[cs_path]++;
        if (is_destination) { ce_path = cs_path; ce_rank = cs_rank; ce_free = cs_free; ce_prob = cs_prob; ce_step = step; }
        cs_rank = -1; cs_free = -1; cs_prob = -1;
    }
#endif
};
