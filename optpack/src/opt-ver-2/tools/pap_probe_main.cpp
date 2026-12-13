// C4 pre-implementation probe (docs/pap_probe.md): is PAP + item pheromone + entropy worth building?
// Runs the normal ACO loop (same flags and order as main.cpp). At ~--probe-n points of the ACO budget it
// re-packs every ant's route with a PRIVATE RNG stream (the global seed is saved and restored), so the
// ACO's decisions are those of main.cpp; only the number of generations in the time budget drops.
// PAP is approximated through its exact reformulation (pap_design.md §4.2): pack() with shifted profits
// p~ = p + mu (k in ref) / p - mu (k not in ref), items with p~ <= 0 dropped. Item pheromone phi is the
// cross-entropy form (§13.4) phi <- (1-rho) phi + rho 1[z^u], deposited from the same solution as tau.
// build: g++ -std=c++17 -O2 -o build/papprobe src/opt-ver-2/tools/pap_probe_main.cpp
// usage: papprobe <main.cpp flags> --probe-out F [--probe-n 60] [--probe-noise 4] [--probe-seed 777]
#include "../core/common.cpp"
#include "../core/config.cpp"
#include "../core/instance.cpp"
#include "../core/packing.cpp"
#include "../core/nextgrid.cpp"
#include "../core/pheromone.cpp"
#include "../core/ant.cpp"
#include "../core/two_opt.cpp"
#include "../core/solver.cpp"
#include "../core/setup.cpp"
#include "../extensions/polish/polish_aco.cpp"
#include "../core/output.cpp"

namespace probe {
string out_path;
int n_probe = 60, n_noise = 4;
long prng = 777;
FILE* fo = nullptr;
const double RHOS[3] = {0.02, 0.1, 0.3};
const double MUS[3] = {0.1, 0.5, 1.0};
vector<float> phi[3];                      // phi-hat in [0,1], one model per rho
vector<int> zb;                            // best plan (sparse) at the start of the probed generation
vector<int> mark, mref;                    // stamps: item on route / item in ref
int ep_route = 0, ep_ref = 0;
// snapshots at 25/50/75 % of the ACO budget
struct Snap { double frac; bool taken = false; vector<float> phi[3]; vector<char> zb; vector<char> station; double t = 0; int it = 0; };
Snap snaps[3] = {{0.25}, {0.5}, {0.75}};

inline double hbin(double x) {
    if (x <= 0 || x >= 1) return 0;
    return (-x * log(x) - (1 - x) * log(1 - x)) / log(2.0);
}
double aco_budget() { return params.time_limit - (params.polish ? params.polish_reserve : 0.0); }

// run f with the global RNG swapped for the probe stream
template <class F> auto with_probe_rng(F&& f) {
    const long s0 = seed;
    seed = prng;
    auto r = f();
    prng = seed;
    seed = s0;
    return r;
}

void route_items(const State& s, vector<int>& M) {
    M.clear();
    for (int i = 0; i < s.sequenceSize; ++i) {
        const int c = s.sequence[i];
        for (int q = cityItemStart[c]; q < cityItemStart[c + 1]; ++q) M.push_back(itemsByCity[q]);
    }
}

// pack() of a route with shifted profits (PAP §4.2); ptries attempts like greedy_pack; RNG = global seed
long pap_proxy(const int* tour, int L, double mu, vector<int>& z) {
    static StationRoute route;
    static vector<double> logD(MAX_CITIES);
    static int cand[MAX_ITEMS];
    static double lpt[MAX_ITEMS];
    double len;
    const int n0 = prepare_route(tour, L, len);
    for (int i = 0; i < L; ++i) logD[tour[i]] = log(max(len - dist_along[tour[i]], 1e-12));
    int n = 0;
    for (int i = 0; i < n0; ++i) {
        const int j = tour_items[i];
        const double pt = (double)items[j].profit + (mref[j] == ep_ref ? mu : -mu);
        if (pt > 0) cand[n] = j, lpt[n++] = log(pt);
    }
    long best_p = -1;
    z.clear();
    static vector<int> cur;
    for (int attempt = 0; attempt < pack_ptries; ++attempt) {
        double th = ran01(&seed), de = ran01(&seed), ga = ran01(&seed);
        const double sum = th + de + ga;
        th /= sum; de /= sum; ga /= sum;
        for (int i = 0; i < n; ++i) {
            const int j = cand[i];
            item_scores[i] = {de * log(max((double)items[j].weight, 1e-12)) + ga * logD[cityIdToNodeIdx[items[j].city]] - th * lpt[i], j};
        }
        radix_sort_scores(item_scores, n);
        route.start(tour, L);
        long P = 0, W = 0;
        cur.clear();
        for (int k = 0; k < n; ++k) {
            const int j = item_scores[k].idx;
            if (W + items[j].weight > capacity) continue;
            if (!route.try_add(j, W)) continue;
            P += items[j].profit; W += items[j].weight; cur.push_back(j);
        }
        route.finish();
        if (P > best_p) best_p = P, z = cur;
    }
    for (int i = 0; i < L; ++i) in_tour[tour[i]] = false;
    return max(best_p, 0L);
}

double since_ms(chrono::steady_clock::time_point t0) {
    return chrono::duration<double, milli>(chrono::steady_clock::now() - t0).count();
}

// entropy of the kNN transition probabilities (E2), mean over cities, normalized to [0,1]
double H_tau() {
    double tot = 0;
    for (int i = 0; i < nCities; ++i) {
        double s = 0, e = 0;
        for (int k = 0; k < NN_ANTS; ++k) s += Pheromone.getTotal_nn(i, k);
        if (s <= 0) continue;
        for (int k = 0; k < NN_ANTS; ++k) {
            const double p = Pheromone.getTotal_nn(i, k) / s;
            if (p > 0) e -= p * log(p);
        }
        tot += e / log((double)NN_ANTS);
    }
    return tot / nCities;
}

void start_generation_snapshot() {   // best plan before this generation's ants
    zb.clear();
    const State& b = solver.best_solution;
    for (int i = 0; i < b.sequenceSize; ++i) {
        const int c = b.sequence[i];
        for (int q = cityItemStart[c]; q < cityItemStart[c + 1]; ++q) if (b.packing.picked[itemsByCity[q]]) zb.push_back(itemsByCity[q]);
    }
}

void probe_generation(int it) {
    const auto tg = chrono::steady_clock::now();
    ++ep_ref;
    for (int k : zb) mref[k] = ep_ref;
    vector<long> pz;
    for (int k : zb) pz.push_back(items[k].profit);
    double pmed = 0;
    if (!pz.empty()) { nth_element(pz.begin(), pz.begin() + pz.size() / 2, pz.end()); pmed = (double)pz[pz.size() / 2]; }
    // generation line (E2): tau entropy, phi entropy on the best route, lambda-branching factor
    {
        vector<int> M;
        route_items(solver.best_solution, M);
        double hp[3] = {0, 0, 0};
        for (int r = 0; r < 3; ++r) { for (int k : M) hp[r] += hbin(phi[r][k]); hp[r] /= max<size_t>(1, M.size()); }
        fprintf(fo, "G,%d,%.2f,%.0f,%.5f,%.5f,%.5f,%.5f,%.5f,%zu,%.0f,%d\n", it, elapsed_time(), solver.best_cost, H_tau(), hp[0], hp[1],
                hp[2], solver.node_branching(params.restart_lambda), zb.size(), pmed, solver.restart_iteration);
    }
    static vector<int> M, z;
    static Packing tmp;
    for (int a = 0; a < Colony.antsCount; ++a) {
        State& s = Colony.ants[a].state;
        if (s.sequenceSize == 0) continue;
        route_items(s, M);
        ++ep_route;
        for (int k : M) mark[k] = ep_route;
        long zA = 0, Hon = 0, Hadd = 0, Hdrop = 0, zBon = 0, Hcons = 0, consOn = 0;
        long dlow[3] = {0, 0, 0}, baseM[3] = {0, 0, 0}, baseU[3] = {0, 0, 0}, nU = 0;
        for (int k : M) {
            const bool A = s.packing.picked[k], B = mref[k] == ep_ref, C = phi[1][k] > 0.5f;
            zA += A; zBon += B; consOn += C; Hcons += A != C;
            if (A || B) ++nU;
            for (int r = 0; r < 3; ++r) {
                const bool low = 1.0 - hbin(phi[r][k]) < 0.5;
                baseM[r] += low;
                if (A || B) baseU[r] += low;
                if (A != B) dlow[r] += low;
            }
            if (A != B) { ++Hon; A ? ++Hadd : ++Hdrop; }
        }
        const long H0 = (long)zb.size() - zBon;
        // evaluation noise: independent pack() draws of the same route
        vector<long> Pn;
        auto t0 = chrono::steady_clock::now();
        for (int r = 0; r < n_noise; ++r)
            Pn.push_back(with_probe_rng([&] { tmp = pack_items(s.sequence, s.sequenceSize); return tmp.totalProfit; }));
        const double ms_pack = since_ms(t0) / max(1, n_noise);
        fprintf(fo, "A,%d,%d,%d,%d,%zu,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%.2f", it, a,
                Colony.ants + a == solver.iter_best_ant, s.sequenceSize, M.size(), (long)s.packing.totalProfit, zA, zBon, H0, Hon,
                Hadd, Hdrop, consOn, Hcons, dlow[0], dlow[1], dlow[2], baseM[0], baseM[1], baseM[2], baseU[0], baseU[1], baseU[2], nU,
                ms_pack);
        for (long p : Pn) fprintf(fo, ",%ld", p);
        // PAP proxy for each mu (kappa * median profit of the best plan); the middle one twice (PAP noise)
        for (int m = 0; m < 3; ++m) {
            const int reps = m == 1 ? 2 : 1;
            for (int rep = 0; rep < reps; ++rep) {
                auto t1 = chrono::steady_clock::now();
                const long P = with_probe_rng([&] { return pap_proxy(s.sequence, s.sequenceSize, MUS[m] * pmed, z); });
                const double ms = since_ms(t1);
                long Hp = 0, inB = 0;
                for (int k : z) inB += mref[k] == ep_ref;
                Hp = (long)z.size() - inB + (zBon - inB);   // on-route Hamming to the ref
                fprintf(fo, ",%ld,%ld,%zu,%.2f", P, Hp, z.size(), ms);
            }
        }
        fprintf(fo, "\n");
    }
    fprintf(fo, "T,%d,%.1f\n", it, since_ms(tg));
    fflush(fo);
}

// phi deposit: the same solution update_pheromone() will deposit on tau (call before it)
const State* deposit_source(int it) {
    const double u = solver.gen_units(it);
    if (it % solver.u_gb) return solver.iter_best_ant ? &solver.iter_best_ant->state : nullptr;
    if (solver.u_gb == 1 && u - solver.restart_found_u > 50) return &solver.best_solution;
    if (solver.has_restart_best) return &solver.restart_best_solution;
    return nullptr;
}
void phi_update(const State* src) {
    if (!src) return;
    for (int r = 0; r < 3; ++r) {
        const float a = (float)(1 - RHOS[r]), b = (float)RHOS[r];
        float* f = phi[r].data();
        const bool* z = src->packing.picked;
        for (long k = 0; k < nItems; ++k) f[k] = a * f[k] + (z[k] ? b : 0.f);
    }
}

void take_snapshots() {
    const double f = elapsed_time() / max(aco_budget(), 1e-9);
    for (auto& S : snaps) {
        if (S.taken || f < S.frac) continue;
        S.taken = true; S.t = elapsed_time();
        for (int r = 0; r < 3; ++r) S.phi[r] = phi[r];
        S.zb.assign(nItems, 0); S.station.assign(nCities, 0);
        const State& b = solver.best_solution;
        for (long k = 0; k < nItems; ++k) if (b.packing.picked[k]) S.zb[k] = 1, S.station[cityIdToNodeIdx[items[k].city]] = 1;
    }
}

double auc(const vector<double>& sc, const vector<char>& y) {   // rank-sum AUC with ties averaged
    const size_t n = sc.size();
    vector<int> o(n);
    iota(o.begin(), o.end(), 0);
    sort(o.begin(), o.end(), [&](int a, int b) { return sc[a] < sc[b]; });
    double rs = 0; long long np = 0;
    for (size_t i = 0; i < n;) {
        size_t j = i;
        while (j < n && sc[o[j]] == sc[o[i]]) ++j;
        const double r = (i + 1 + j) / 2.0;
        for (size_t q = i; q < j; ++q) if (y[o[q]]) rs += r, ++np;
        i = j;
    }
    const long long nn = (long long)n - np;
    if (np == 0 || nn == 0) return NAN;
    return (rs - np * (np + 1) / 2.0) / ((double)np * nn);
}

// end of the ACO (before polish_final): how well did each snapshot predict the final best?
void final_report() {
    const State& b = solver.best_solution;
    vector<int> M;
    route_items(b, M);
    double len = 0;
    vector<double> dend(nCities, 1);
    {
        vector<double> along(b.sequenceSize, 0);
        for (int i = 0; i + 1 < b.sequenceSize; ++i) along[i + 1] = along[i] + distance(b.sequence[i], b.sequence[i + 1]);
        len = along.back();
        for (int i = 0; i < b.sequenceSize; ++i) dend[b.sequence[i]] = max(len - along[i], 1.0);
    }
    vector<char> y(M.size());
    for (size_t i = 0; i < M.size(); ++i) y[i] = b.packing.picked[M[i]];
    vector<char> fstation(nCities, 0);
    for (long k = 0; k < nItems; ++k) if (b.packing.picked[k]) fstation[cityIdToNodeIdx[items[k].city]] = 1;
    vector<double> eff(M.size()), effD(M.size());
    for (size_t i = 0; i < M.size(); ++i) {
        const Item& t = items[M[i]];
        eff[i] = log((double)max(t.profit, 1L)) - log((double)max(t.weight, 1L));
        effD[i] = eff[i] - log(dend[cityIdToNodeIdx[t.city]]);
    }
    long zst = 0;
    for (char c : y) zst += c;
    for (auto& S : snaps) {
        if (!S.taken) continue;
        vector<double> sc(M.size());
        double A_phi[3];
        for (int r = 0; r < 3; ++r) { for (size_t i = 0; i < M.size(); ++i) sc[i] = S.phi[r][M[i]]; A_phi[r] = auc(sc, y); }
        for (size_t i = 0; i < M.size(); ++i) sc[i] = S.zb[M[i]];
        const double A_zb = auc(sc, y);
        // phi as a tie-breaker inside z_best (z_best + phi/2): does phi add anything to z_best?
        for (size_t i = 0; i < M.size(); ++i) sc[i] = S.zb[M[i]] + 0.5 * S.phi[1][M[i]];
        const double A_zbphi = auc(sc, y);
        long Hzb = 0, Hcons = 0;
        for (size_t i = 0; i < M.size(); ++i) Hzb += S.zb[M[i]] != y[i], Hcons += (S.phi[1][M[i]] > 0.5f) != (bool)y[i];
        // city level (route potential R_j, §2.3): all item cities except 0 and dest; and only non-stations of the snapshot
        vector<double> R, Pc, St, R2, Pc2;
        vector<char> yc, yc2;
        for (int c = 1; c < nCities - 1; ++c) {
            if (cityItemStart[c + 1] == cityItemStart[c]) continue;
            double r = 0;
            for (int q = cityItemStart[c]; q < cityItemStart[c + 1]; ++q) r += S.phi[1][itemsByCity[q]] * items[itemsByCity[q]].profit;
            R.push_back(r); Pc.push_back((double)cityP[c]); St.push_back(S.station[c]); yc.push_back(fstation[c]);
            if (!S.station[c]) R2.push_back(r), Pc2.push_back((double)cityP[c]), yc2.push_back(fstation[c]);
        }
        fprintf(fo, "S,%.2f,%d,%.2f,%zu,%ld,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%.5f,%ld,%ld,%.5f,%.5f,%.5f,%.5f,%.5f,%zu,%ld\n", S.frac,
                S.it, S.t, M.size(), zst, A_phi[0], A_phi[1], A_phi[2], A_zb, A_zbphi, auc(eff, y), auc(effD, y), Hzb, Hcons,
                auc(R, yc), auc(Pc, yc), auc(St, yc), auc(R2, yc2), auc(Pc2, yc2), yc2.size(),
                (long)count(yc2.begin(), yc2.end(), 1));
    }
    fflush(fo);
}
}  // namespace probe

int main(int argc, char* argv[]) {
    vector<char*> rest = {argv[0]};
    for (int i = 1; i < argc; ++i) {
        const string a = argv[i];
        if (i + 1 < argc && a == "--probe-out") probe::out_path = argv[++i];
        else if (i + 1 < argc && a == "--probe-n") probe::n_probe = stoi(argv[++i]);
        else if (i + 1 < argc && a == "--probe-noise") probe::n_noise = stoi(argv[++i]);
        else if (i + 1 < argc && a == "--probe-seed") probe::prng = stol(argv[++i]);
        else rest.push_back(argv[i]);
    }
    if (probe::out_path.empty() || !(probe::fo = fopen(probe::out_path.c_str(), "w"))) { fprintf(stderr, "need --probe-out FILE\n"); return 1; }
    if (!parse_arguments((int)rest.size(), rest.data()) || !open_run_logs() || !readData(params.inputfile)) return 1;
    packInit();
    ACOinit();
    Pheromone.compute_heuristic();
    for (int r = 0; r < 3; ++r) probe::phi[r].assign(nItems, 0.5f);
    probe::mark.assign(nItems, 0); probe::mref.assign(nItems, 0);
    fprintf(probe::fo, "#H,%s,nCities=%ld,nItems=%ld,cap=%ld,maxTime=%.3f,ptries=%d,seed=%d,noise=%d\n", params.inputfile.c_str(), nCities,
            nItems, capacity, maxTime, params.ptries, params.seed, probe::n_noise);
    start_time = chrono::steady_clock::now();
    printf("begin try 0 \n");
    fflush(stdout);
    int it = 1, probes = 0;
    for (; !termination_criterion() && (params.max_generations == 0 || it <= params.max_generations); it++) {
        const bool pr = elapsed_time() >= probe::aco_budget() * probes / probe::n_probe;
        if (pr) probe::start_generation_snapshot();
        if (!solver.build_routes(it)) break;
        solver.evaluate_ants(it);
        if (pr) probe::probe_generation(it), ++probes;
        if (params.polish == 2) polish_periodic(it);
        const State* src = probe::deposit_source(it);
        probe::phi_update(src);
        const int r0 = solver.restart_iteration;
        solver.update_pheromone(it);
        if (solver.restart_iteration != r0) for (int r = 0; r < 3; ++r) fill(probe::phi[r].begin(), probe::phi[r].end(), 0.5f);
        for (auto& S : probe::snaps) if (!S.taken) S.it = it;
        probe::take_snapshots();
    }
    probe::final_report();
    fprintf(probe::fo, "E,%d,%.0f\n", it - 1, solver.best_cost);
    fclose(probe::fo);
    if (params.polish) polish_final(it - 1);
    print_run_summary(it - 1);
    write_solution(params.outputfile, solver.best_solution);
}
