// Lagrangian packing potential R_j for tour construction
// (docs/implement_lagrangian.md). R_j only steers the transition rule through
// city_factor[j] = base_factor[j] * f_j; pack() and the objective are untouched.
//
// Step 2 (this file): module skeleton, static preprocessing (dT, detour),
// potential R_j / factor f_j / heuristic refresh with the A1 multipliers taken
// from the NN tour (lamT = p(z_NN) / maxTime, lamW = 0, gamma = gamma0).
// Steps 3-4 add extract() on the best solution and the marginal-price update.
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

    void init() {
        const int dest = (int)nCities - 1;
        const int dummy = (int)nCities;
        int64_t maxCityW = 0;
        for (int j = 0; j < (int)nCities; ++j) {
            dT[j] = (double)distance(j, dest);
            detour[j] = 0.0;
            if (params.lag_detour && j != dest) {
                int a = -1, b = -1;
                for (int k = 0; k < NN_ANTS && b < 0; ++k) {
                    int c = knn[j][k];
                    if (c == dummy || c == dest || c == j) continue;
                    if (a < 0) a = c; else b = c;
                }
                if (b >= 0) {
                    double d = (double)distance(a, j) + (double)distance(j, b)
                             - (double)distance(a, b);
                    detour[j] = d > 0.0 ? d : 0.0;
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
        last_src_cost = Optional.has_best_solution ? Optional.best_cost : -INF;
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

    // Called once before the main loop (it = 0) and at the end of every
    // generation. Step 2: A1 only (multipliers fixed), so only it == 0 acts.
    void update(int it) {
        if (!initialized) return;
        if (it != 0) return;                 // A2 (mode 1) lands in steps 3-4
        auto t0 = chrono::steady_clock::now();
        apply();
        double ms = chrono::duration<double, milli>(chrono::steady_clock::now() - t0).count();
        log_line(it, ms);
    }

    void log_line(int it, double ms) {
        char buf[512];
        snprintf(buf, sizeof(buf),
                 "[lag] it=%d lamT=%.6g lamW=%.6g gamma=%.6g kappa=%.4g Wbar=%.6g "
                 "Rbar=%.6g npos=%d fmax=%.6g ms=%.3f\n",
                 it, lamT, lamW, gamma, kappa, Wbar, Rbar, npos, fmax_seen, ms);
        fputs(buf, stderr);
        if (log_report_file) fputs(buf, log_report_file);
    }
} Lagrange;
