// Lagrangian packing potential R_j for tour construction
// (docs/implement_lagrangian.md). R_j only steers the transition rule through
// city_factor[j] = base_factor[j] * f_j; pack() and the objective are untouched.
//
// Static preprocessing (dT, detour), potential R_j / factor f_j / heuristic
// refresh. --lag-mode 0 (A1): multipliers fixed from the NN tour
// (lamT = p(z_NN) / maxTime, lamW = 0, gamma = gamma0), applied once.
// --lag-mode 1 (A2): every time the source solution changes, extract() its
// route and re-derive gamma (median G/d) and lamT/lamW (marginal prices of
// the q least efficient picked items, smoothed), then re-apply f.
//
// Invariant: nothing here consumes RNG, and with f == 1 every city_factor is
// written back bit-identical (base * 1.0), so --lag 1 --lag-alpha 0 must
// reproduce --lag 0 exactly (test R2).
#include <bits/stdc++.h>
using namespace std;

class Lagrange {
public:
    // multipliers / calibration
    double lamT = 0.0, lamW = 0.0;
    double gamma = 0.0, kappa = 1.0, Wbar = 0.0, Rbar = 0.0;
    double last_src_cost = -INF;     // best cost the multipliers were derived from
    bool initialized = false;
    int updates = 0;

    // per city (size MAX_CITIES)
    double dT[MAX_CITIES];           // distance(j, destination)
    double detour[MAX_CITIES];       // fixed insertion detour between 2 nearest neighbours
    double R[MAX_CITIES];            // packing potential
    double f[MAX_CITIES];            // city multiplier applied to base_factor

    // stats of the last potential computation (for the log line)
    int npos = 0;
    double fmax_seen = 1.0;

    // --- marginal prices (§2.4, mode A2) ---
    bool lamT_set = false, lamW_set = false;   // first marginal update assigns directly
    double lamT_new = 0.0, lamW_new = 0.0;     // last raw estimates (log)
    int nrhoT = 0, nrhoW = 0;
    char tight = '-';                           // T, W, B(oth), - (none)
    double rhoT[MAX_ITEMS], rhoW[MAX_ITEMS];

    // --- extract(): active route of the source solution (§2.1-2.3) ---
    // A[s]: stations in tour order = cities with >= 1 picked item, plus the
    // destination (always last). Weight is loaded on arrival, so the edge
    // leaving s is driven with Wcum[s].
    int na = 0;                      // number of stations
    int A[MAX_CITIES];
    int64_t wst[MAX_CITIES];         // picked weight at A[s]
    int64_t Wcum[MAX_CITIES];        // load after A[s]
    double gap[MAX_CITIES];          // distance(A[s], A[s+1])
    double G[MAX_CITIES];            // dT/dw at A[s] (exact gradient at z*)
    double D[MAX_CITIES];            // remaining route distance from A[s]
    double T = 0.0;                  // route time of the source solution
    double head = 0.0;               // distance(0, A[0])
    double uT = 0.0, uW = 0.0;
    double gamma_obs = 0.0;          // median G_s / dT(A[s]) (used from step 4)
    double kappa_obs = 1.0;          // median D_s / dT(A[s]) (log only)
    double Wbar_obs = 0.0;           // mean Wcum over stations (log only)
    bool calib_ok = false;           // >= 3 stations with dT > 0
    double ratio_buf[MAX_CITIES];
    // sanity / R3 counters
    long extracts = 0, time_violations = 0;
#ifdef LAG_CHECK
    long oracle_checks = 0, oracle_mismatches = 0;
    double oracle_max_abs = 0.0;
#endif

    static double median_inplace(double* v, int m) {
        nth_element(v, v + m / 2, v + m);
        double hi = v[m / 2];
        if (m % 2) return hi;
        double lo = *max_element(v, v + m / 2);
        return 0.5 * (lo + hi);
    }

    // Rebuild the route time from (sequence, picked) with one deterministic
    // pass; never calls pack() (pack() consumes RNG). O(L + items on tour).
    void extract(const State& st) {
        const int L = st.sequenceSize;
        if (L <= 0) { na = 0; return; }
        const int dest = st.sequence[L - 1];
        const bool* picked = st.packing.picked;
        na = 0;
        for (int i = 0; i < L; ++i) {
            const int c = st.sequence[i];
            int64_t ws = 0;
            bool any = false;
            for (int t = cityItemStart[c]; t < cityItemStart[c + 1]; ++t) {
                const int k = itemsByCity[t];
                if (picked[k]) { ws += items[k].weight; any = true; }
            }
            if (any || c == dest) { A[na] = c; wst[na] = ws; ++na; }
        }
        // forward: load and time (same operation order as pack()'s sweep)
        head = (double)distance(0, A[0]);
        int64_t cw = 0;
        for (int s = 0; s < na; ++s) { cw += wst[s]; Wcum[s] = cw; }
        for (int s = 0; s + 1 < na; ++s) gap[s] = (double)distance(A[s], A[s + 1]);
        gap[na - 1] = 0.0;
        double t = head * (1.0 / maxSpeed);
        for (int s = 0; s + 1 < na; ++s) t += gap[s] / (maxSpeed - nu * (double)Wcum[s]);
        T = t;
        // backward: remaining distance and exact weight gradient of T
        D[na - 1] = 0.0;
        G[na - 1] = 0.0;
        for (int s = na - 2; s >= 0; --s) {
            const double v = maxSpeed - nu * (double)Wcum[s];
            D[s] = gap[s] + D[s + 1];
            G[s] = nu * gap[s] / (v * v) + G[s + 1];
        }
        uT = maxTime > 0.0 ? T / maxTime : 0.0;
        uW = capacity > 0 ? (double)Wcum[na - 1] / (double)capacity : 0.0;

        // calibration gamma = median G/dT, kappa = median D/dT (stations before dest)
        int m = 0;
        for (int s = 0; s + 1 < na; ++s) {
            const double d = (double)distance(A[s], dest);
            if (d > 0.0) ratio_buf[m++] = G[s] / d;
        }
        calib_ok = m >= 3;
        if (calib_ok) {
            gamma_obs = median_inplace(ratio_buf, m);
            m = 0;
            for (int s = 0; s + 1 < na; ++s) {
                const double d = (double)distance(A[s], dest);
                if (d > 0.0) ratio_buf[m++] = D[s] / d;
            }
            kappa_obs = median_inplace(ratio_buf, m);
        }
        double sw = 0.0;
        for (int s = 0; s < na; ++s) sw += (double)Wcum[s];
        Wbar_obs = sw / na;

        ++extracts;
        const double epsBoundL = 1e-7 * max(1.0, maxTime);
        if (T > maxTime + epsBoundL) {
            ++time_violations;
            fprintf(stderr, "[lag] WARNING: extracted T=%.6f > maxTime=%.6f\n", T, maxTime);
        }
#ifdef LAG_CHECK
        ++oracle_checks;
        const double diff = fabs(T - st.packing.totalTime);
        if (diff > oracle_max_abs) oracle_max_abs = diff;
        if (diff > 1e-6 * maxTime || Wcum[na - 1] != st.packing.totalWeight) {
            ++oracle_mismatches;
            fprintf(stderr, "[lag-check] MISMATCH T=%.9f oracle=%.9f W=%lld oracleW=%lld\n",
                    T, st.packing.totalTime, (long long)Wcum[na - 1],
                    (long long)st.packing.totalWeight);
        }
#endif
    }

    // Source solution for the multipliers (--lag-src).
    bool source(const State*& st, double& cost) const {
        if (params.lag_src == 1) {
            if (!Optional.has_restart_best) return false;
            st = &Optional.restart_best_solution; cost = Optional.restart_best_cost;
        } else {
            if (!Optional.has_best_solution) return false;
            st = &Optional.best_solution; cost = Optional.best_cost;
        }
        return true;
    }

    // median of the q smallest values of v[0..m) (v is reordered)
    static double median_of_smallest(double* v, int m, int q) {
        const int k = min(q, m);
        if (k < m) nth_element(v, v + (k - 1), v + m);
        return median_inplace(v, k);
    }

    // §2.4: marginal prices from the extracted route of st (call after extract).
    // Returns true when lamT / lamW changed.
    bool marginal_update(const State& st) {
        if (na == 0) return false;
        const bool* picked = st.packing.picked;
        nrhoT = nrhoW = 0;
        for (int s = 0; s < na; ++s) {
            const int c = A[s];
            for (int t = cityItemStart[c]; t < cityItemStart[c + 1]; ++t) {
                const int k = itemsByCity[t];
                if (!picked[k] || items[k].weight <= 0) continue;
                const double p = (double)items[k].profit, w = (double)items[k].weight;
                rhoW[nrhoW++] = p / w;
                if (G[s] > 0.0) rhoT[nrhoT++] = p / (w * G[s]);
            }
        }
        const bool tT = uT >= 0.99, tW = uW >= 0.99;
        const bool sT = uT < 0.95, sW = uW < 0.95;
        bool updT = false, updW = false, zeroT = false, zeroW = false;
        if (tT && tW)        { updT = updW = true; tight = 'B'; }
        else if (tT && sW)   { updT = true; zeroW = true; tight = 'T'; }
        else if (tW && sT)   { updW = true; zeroT = true; tight = 'W'; }
        else {
            tight = '-';
            if (params.lag_slack_zero && sT && sW) zeroT = zeroW = true;
            // A multiplier that only carries the NN-tour seed (never estimated
            // on a colony solution) is dropped when its constraint is slack
            // (complementary slackness) instead of being kept indefinitely.
            if (!lamT_set && !tT) zeroT = true;
            if (!lamW_set && !tW) zeroW = true;
        }
        const double b = params.lag_beta;
        const double oldT = lamT, oldW = lamW;
        if (updT && nrhoT > 0) {
            lamT_new = median_of_smallest(rhoT, nrhoT, params.lag_q);
            lamT = lamT_set ? (1.0 - b) * lamT + b * lamT_new : lamT_new;
            lamT_set = true;
        } else if (zeroT) {
            lamT = 0.0;
        }
        if (updW && nrhoW > 0) {
            lamW_new = median_of_smallest(rhoW, nrhoW, params.lag_q);
            lamW = lamW_set ? (1.0 - b) * lamW + b * lamW_new : lamW_new;
            lamW_set = true;
        } else if (zeroW) {
            lamW = 0.0;
        }
        if (!(lamT >= 0.0 && isfinite(lamT))) lamT = oldT;   // never propagate nan/inf
        if (!(lamW >= 0.0 && isfinite(lamW))) lamW = oldW;
        return lamT != oldT || lamW != oldW;
    }

    // Re-extract only when the source solution changed.
    bool refresh_source(int it) {
        const State* st; double cost;
        if (!source(st, cost)) return false;
        if (extracts > 0 && cost == last_src_cost) return false;
        auto t0 = chrono::steady_clock::now();
        extract(*st);
        src_state = st;
        last_src_cost = cost;
        double ms = chrono::duration<double, milli>(chrono::steady_clock::now() - t0).count();
        char buf[512];
        snprintf(buf, sizeof(buf),
                 "[lag-x] it=%d cost=%.0f stations=%d T=%.6g uT=%.6f uW=%.6f "
                 "gamma_obs=%.6g kappa_obs=%.4g Wbar_obs=%.6g calib=%d ms=%.3f\n",
                 it, cost, na, T, uT, uW, gamma_obs, kappa_obs, Wbar_obs,
                 (int)calib_ok, ms);
        fputs(buf, stderr);
        if (log_report_file) fputs(buf, log_report_file);
        return true;
    }

    void report() {
        char buf[512];
        int k = snprintf(buf, sizeof(buf), "[lag] extracts=%ld time_violations=%ld",
                         extracts, time_violations);
#ifdef LAG_CHECK
        snprintf(buf + k, sizeof(buf) - k, " oracle_checks=%ld oracle_mismatches=%ld "
                 "oracle_max_abs=%.3g", oracle_checks, oracle_mismatches, oracle_max_abs);
#endif
        fputs(buf, stderr); fputc('\n', stderr);
        if (log_report_file) { fputs(buf, log_report_file); fputc('\n', log_report_file); }
    }

    void init() {
        const int dest = (int)nCities - 1;
        const int dummy = (int)nCities;
        int64_t maxCityW = 0;
        // detour statistics (A3, step 5)
        long dtPos = 0, dtZero = 0, dtNone = 0, dtSkipDummy = 0, dtSkipDest = 0, dtClamped = 0;
        double dtSum = 0.0, dtMax = 0.0;
#ifdef LAG_CHECK
        long dtBadNb = 0, dtBruteMismatch = 0, dtNegOrNan = 0;
#endif
        for (int j = 0; j < (int)nCities; ++j) {
            dT[j] = (double)distance(j, dest);
            detour[j] = 0.0;
            if (params.lag_detour && j != dest) {
                // two nearest neighbours of j in knn order, skipping the dummy
                // node (it sits at "distance 0" next to start/dest) and dest
                int a = -1, b = -1;
                for (int k = 0; k < NN_ANTS && b < 0; ++k) {
                    int c = knn[j][k];
                    if (c == dummy) { ++dtSkipDummy; continue; }
                    if (c == dest) { ++dtSkipDest; continue; }
                    if (c == j) continue;
                    if (a < 0) a = c; else b = c;
                }
                if (b >= 0) {
                    double d = (double)distance(a, j) + (double)distance(j, b)
                             - (double)distance(a, b);
                    if (d < 0.0) ++dtClamped;     // lround/ceil can break the triangle inequality
                    detour[j] = d > 0.0 ? d : 0.0;
                    if (detour[j] > 0.0) ++dtPos; else ++dtZero;
                    dtSum += detour[j];
                    dtMax = max(dtMax, detour[j]);
#ifdef LAG_CHECK
                    if (a == dummy || a == dest || a == j || b == dummy || b == dest ||
                        b == j || a == b || a < 0 || b < 0 || a >= (int)nCities || b >= (int)nCities)
                        ++dtBadNb;
                    if (!(detour[j] >= 0.0) || !isfinite(detour[j])) ++dtNegOrNan;
                    // brute force: the two smallest distances to j over all
                    // valid cities must equal d(j,a) <= d(j,b) (ties may pick
                    // different ids, so compare distances, not ids)
                    long d1 = LONG_MAX, d2 = LONG_MAX;
                    for (int c = 0; c < (int)nCities; ++c) {
                        if (c == j || c == dest) continue;
                        long dc = distance(j, c);
                        if (dc < d1) { d2 = d1; d1 = dc; } else if (dc < d2) d2 = dc;
                    }
                    if ((long)distance(j, a) != d1 || (long)distance(j, b) != d2) {
                        ++dtBruteMismatch;
                        if (dtBruteMismatch <= 5)
                            fprintf(stderr, "[lag-check] detour nb mismatch j=%d a=%d(%d) b=%d(%d) brute=%ld,%ld\n",
                                    j, a, distance(j, a), b, distance(j, b), d1, d2);
                    }
#endif
                } else {
                    ++dtNone;
                }
            }
            int64_t w = 0;
            for (int t = cityItemStart[j]; t < cityItemStart[j + 1]; ++t)
                w += items[itemsByCity[t]].weight;
            maxCityW = max(maxCityW, w);
            R[j] = 0.0;
            f[j] = 1.0;
        }
        dT[dummy] = 0.0; detour[dummy] = 0.0; R[dummy] = 0.0; f[dummy] = 1.0;
        if (params.lag_detour) {
            char buf[512];
            int k = snprintf(buf, sizeof(buf),
                "[lag] detour: cities=%ld pos=%ld zero=%ld none=%ld clamped_neg=%ld "
                "skipped_dummy=%ld skipped_dest=%ld mean=%.6g max=%.6g",
                (long)nCities - 1, dtPos, dtZero, dtNone, dtClamped, dtSkipDummy,
                dtSkipDest, (dtPos + dtZero) ? dtSum / (dtPos + dtZero) : 0.0, dtMax);
#ifdef LAG_CHECK
            snprintf(buf + k, sizeof(buf) - k, " check_bad_nb=%ld check_neg_or_nan=%ld "
                     "check_brute_mismatch=%ld", dtBadNb, dtNegOrNan, dtBruteMismatch);
#else
            (void)k;
#endif
            fputs(buf, stderr); fputc('\n', stderr);
            if (log_report_file) { fputs(buf, log_report_file); fputc('\n', log_report_file); }
        }
        if (maxCityW > capacity)
            log_debug("lag: warning: max city item weight ", maxCityW,
                      " > capacity ", capacity, " (closed-form R_j assumes B >= w(I(j)))");

        // A1 multipliers from the NN tour (best-so-far right after ACOinit).
        gamma = nu / (maxSpeed * maxSpeed);       // kappa = 1, Wbar = 0
        kappa = 1.0;
        Wbar = 0.0;
        lamT = (Optional.has_best_solution && maxTime > 0.0)
                   ? Optional.best_cost / maxTime : 0.0;
        lamW = 0.0;
        last_src_cost = -INF;    // first update() always extracts
        initialized = true;
    }

    // R_j (closed form, LPS §4.2) and f_j (§3.3), then city_factor + refresh.
    void apply() {
        const int dest = (int)nCities - 1;
        const int dummy = (int)nCities;
        const double sbar = maxSpeed - nu * Wbar;
        double sumPos = 0.0;
        npos = 0;
        for (int j = 0; j < (int)nCities; ++j) {
            double sum = 0.0;
            for (int t = cityItemStart[j]; t < cityItemStart[j + 1]; ++t) {
                const Item& it = items[itemsByCity[t]];
                double s = (double)it.profit - lamW * (double)it.weight
                         - lamT * gamma * (double)it.weight * dT[j];
                if (s > 0.0) sum += s;
            }
            double r = sum - (sbar > 0.0 ? lamT * detour[j] / sbar : 0.0);
            R[j] = r > 0.0 ? r : 0.0;
        }
        R[dest] = 0.0;
        R[dummy] = 0.0;
        for (int j = 0; j < (int)nCities; ++j)
            if (R[j] > 0.0) { sumPos += R[j]; ++npos; }
        Rbar = npos > 0 ? sumPos / npos : 0.0;

        fmax_seen = 1.0;
        for (int j = 0; j <= dummy; ++j) {
            double fj = 1.0;
            if (Rbar > 0.0 && j != dest && j != dummy) {
                fj = pow(1.0 + R[j] / Rbar, params.lag_alpha);
                if (!(fj <= params.lag_fmax)) fj = params.lag_fmax;   // also catches nan
            }
            f[j] = fj;
            city_factor[j] = base_factor[j] * fj;
            if (fj > fmax_seen) fmax_seen = fj;
        }
        Pheromone.refresh_heuristic();
        ++updates;
    }

    const State* src_state = nullptr;

    // Called once before the main loop (it = 0) and at the end of every
    // lag_period-th generation. extract() runs whenever the source solution
    // changed (logged + checked). Mode 0 (A1): f applied once at it == 0.
    // Mode 1 (A2): gamma, lamT, lamW re-derived from the new source; f is
    // re-applied when any of them changed (and always at it == 0).
    void update(int it) {
        if (!initialized) return;
        auto t0 = chrono::steady_clock::now();
        const bool fresh = refresh_source(it);
        bool changed = (it == 0);
        if (params.lag_mode == 1 && fresh && src_state) {
            const double oldG = gamma, oldWbar = Wbar;
            if (calib_ok && gamma_obs > 0.0 && isfinite(gamma_obs)) {
                gamma = gamma_obs;
                kappa = kappa_obs;
                Wbar = min(Wbar_obs, (double)capacity);   // keeps sbar > 0
            }
            changed |= marginal_update(*src_state);
            changed |= (gamma != oldG) || (Wbar != oldWbar);
            // The NN tour only seeds the multipliers: it carries few items, so
            // G is tiny and its marginal prices are inflated by orders of
            // magnitude. The first colony solution is assigned directly too.
            if (it == 0) lamT_set = lamW_set = false;
        }
        if (!changed) return;
        apply();
        double ms = chrono::duration<double, milli>(chrono::steady_clock::now() - t0).count();
        log_line(it, ms);
    }

    void log_line(int it, double ms) {
        char buf[640];
        snprintf(buf, sizeof(buf),
                 "[lag] it=%d tight=%c uT=%.6f uW=%.6f lamT=%.6g lamW=%.6g lamT_new=%.6g "
                 "lamW_new=%.6g nrhoT=%d nrhoW=%d gamma=%.6g kappa=%.4g Wbar=%.6g "
                 "Rbar=%.6g npos=%d fmax=%.6g ms=%.3f\n",
                 it, tight, uT, uW, lamT, lamW, lamT_new, lamW_new, nrhoT, nrhoW,
                 gamma, kappa, Wbar, Rbar, npos, fmax_seen, ms);
        fputs(buf, stderr);
        if (log_report_file) fputs(buf, log_report_file);
    }
} Lagrange;
