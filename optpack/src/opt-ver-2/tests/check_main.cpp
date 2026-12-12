// LÀM GÌ:   kiểm chứng "bản nhanh == bản định nghĩa" (conventional.md R6) trên các lộ trình do chính
//           solver sinh ra. Thay cho các cờ -D*_VERIFY cũ; lõi không còn dòng nào về kiểm tra.
//             pack      pack_items()              == reference/pack_reference.cpp (plan, profit, weight, RNG)
//                       và kế hoạch khả thi theo một phép tính thời gian độc lập
//             fastpath  take_everything()         == greedy_pack() trên mọi tour mà lấy hết vẫn khả thi
//             sds       greedy_pack() có cận Σd/s² == không có cận (--sds 0)
//             best_next Pheromone::best_next()    == reference/best_next_scan.cpp, trên các tiền tố tour kiến
//             pheromone đọc nhanh read_dir()      == tra cứu thẳng (nn_rank hai chiều + map)
//             nn_tour   nearest_neighbor_tour()   == reference/nn_tour_scan.cpp
//             station   station LS: Wb/legT/T/pos cập nhật dần == tính lại từ đầu, sau mỗi bước được nhận;
//                       route_ls không thêm/bớt trạm; refill giữ khả thi và đúng tổng P, W
// DÙNG:     tests/check.sh (build + chạy trên vài instance). Trực tiếp:
//             check <instance> [--gens N] [--pack-checks N] [--prefixes N] [--seed S] [--localsearch 0|1]
//           Lệch ở bất kỳ mục nào: in chi tiết, thoát mã 1. Hết: in "[check] ... 0 mismatches", thoát 0.
// GỌI TỪ:   tests/check.sh. Unity build như main.cpp (cùng danh sách module, khác hàm main).
#include <bits/stdc++.h>
#include "../core/common.cpp"
#include "../core/config.cpp"
#include "../core/instance.cpp"
#include "../core/packing.cpp"
#include "../core/route.cpp"
#include "../core/nextgrid.cpp"
#include "../core/pheromone.cpp"
#include "../core/ant.cpp"
#include "../core/colony.cpp"
#include "../core/two_opt.cpp"
#include "../diagnostics/report.cpp"
#include "../core/solver.cpp"
#include "../core/setup.cpp"
#include "../extensions/polish/polish_aco.cpp"
#include "../core/output.cpp"
#include "../reference/pack_reference.cpp"
#include "../reference/best_next_scan.cpp"
#include "../reference/nn_tour_scan.cpp"
using namespace std;

static map<string, long long> g_count;   // số lần so sánh của mỗi mục
static mt19937_64 g_rng(12345);          // chọn mẫu; không đụng tới seed của solver

[[noreturn]] static void mismatch(const string& what) {
    fprintf(stderr, "[check] MISMATCH %s\n", what.c_str());
    printf("[check] FAILED: %s\n", what.c_str());
    exit(1);
}

// ---- pack ------------------------------------------------------------------------------------

// Đánh giá độc lập một kế hoạch: tổng W, P từ picked[], thời gian theo mô hình trạm (như thop_check.py).
static double plan_time(const int* tour, int L, const bool* picked, long long& W, long long& P) {
    static long long w_city[MAX_CITIES];
    for (int i = 0; i < L; ++i) w_city[tour[i]] = 0;
    W = 0; P = 0;
    for (int i = 0; i < L; ++i) {
        const int u = tour[i];
        for (int k = cityItemStart[u]; k < cityItemStart[u + 1]; ++k) {
            const int j = itemsByCity[k];
            if (picked[j]) { w_city[u] += items[j].weight; W += items[j].weight; P += items[j].profit; }
        }
    }
    const int dest = tour[L - 1];
    int prev = 0; long long load = 0; double t = 0;
    for (int i = 0; i < L; ++i) {
        const int u = tour[i];
        if (w_city[u] == 0 && u != dest) continue;
        t += distance(prev, u) / (maxSpeed - nu * load);
        load += w_city[u];
        prev = u;
    }
    return t;
}

static bool same_plan(const Packing& a, const Packing& b) {
    return a.totalProfit == b.totalProfit && a.totalWeight == b.totalWeight && memcmp(a.picked, b.picked, nItems) == 0;
}

static string where(const char* what, int gen, int ant) {
    return string(what) + " gen=" + to_string(gen) + " ant=" + to_string(ant);
}

static void check_feasible(const int* tour, int L, const Packing& p, const string& at) {
    long long W, P;
    const double t = plan_time(tour, L, p.picked, W, P);
    if (W != p.totalWeight || P != p.totalProfit) mismatch(at + ": totals differ from picked[]");
    // the empty plan is the solver's answer even when 0 -> destination alone is too slow (some edge instances)
    if (W > 0 && (W > capacity || t > maxTime))
        mismatch(at + ": plan infeasible W=" + to_string(W) + " t=" + to_string(t) + " maxTime=" + to_string(maxTime));
}

// pack_items() so với bản định nghĩa; cùng trạng thái RNG vào, phải cùng trạng thái ra.
static void check_pack(const int* tour, int L, const string& at) {
    static Packing got, ref;
    const long seed_in = seed;
    got = pack_items(tour, L);
    const long seed_got = seed;
    seed = seed_in;
    ref = pack_reference(tour, L);
    if (seed != seed_got) mismatch(at + ": pack: RNG state differs from the reference");
    if (!same_plan(got, ref))
        mismatch(at + ": pack: profit " + to_string(got.totalProfit) + " vs reference " + to_string(ref.totalProfit));
    check_feasible(tour, L, got, at + " pack");
    g_count["pack"]++;
}

// Lối tắt "lấy hết" so với greedy_pack; và greedy_pack có / không có cận Σd/s².
static void check_fastpath_and_sds(const int* tour, int L, const string& at) {
    static Packing a, b;
    const long seed_in = seed;
    a = greedy_pack(tour, L);
    const long seed_greedy = seed;
    long long W, P; double t_all;
    if (fits_if_take_everything(tour, L, W, P, t_all) == 0) {
        seed = seed_in;
        b = take_everything(tour, L, W, P);
        if (seed != seed_greedy) mismatch(at + ": fastpath: RNG state differs from greedy_pack");
        if (!same_plan(a, b)) mismatch(at + ": fastpath: plan differs from greedy_pack");
        long long W2, P2;
        const double t = plan_time(tour, L, b.picked, W2, P2);
        if (W2 != W || P2 != P || fabs(t - t_all) > 1e-9 * maxTime) mismatch(at + ": fastpath: W/P/t of the check");
        g_count["fastpath"]++;
    }
    seed = seed_in;
    packParams.sds = false;
    b = greedy_pack(tour, L);
    packParams.sds = true;
    if (seed != seed_greedy) mismatch(at + ": sds: RNG state differs");
    if (!same_plan(a, b)) mismatch(at + ": sds: plan with the bound differs from the plan without it");
    g_count["sds"]++;
}

// ---- best_next ---------------------------------------------------------------------------------

// Tiền tố k của tour kiến: visited = k thành phố đầu (+ nút giả), current = tour[k−1].
static void check_best_next(const int* tour, int L, int n_prefix, const string& at) {
    static bool visited[MAX_CITIES];
    for (int c = 0; c <= nCities; ++c) visited[c] = false;
    visited[nCities] = true;   // the ant marks the dummy node as visited
    vector<char> take(L, 0);
    if (L <= 2 * n_prefix) fill(take.begin(), take.end(), 1);
    else {
        for (int r = 0; r < n_prefix; ++r) take[1 + g_rng() % (L - 1)] = 1;
        for (int k = max(1, L - n_prefix / 2); k < L; ++k) take[k] = 1;   // the end: kNN mostly visited
    }
    for (int k = 1; k < L; ++k) {
        visited[tour[k - 1]] = true;
        if (!take[k]) continue;
        const int cur = tour[k - 1];
        const int fast = Pheromone.best_next(cur, visited);
        int ref = best_next_scan(cur, visited);
        if (ref == nCities + 1) ref = -1;
        if (fast != ref)
            mismatch(at + ": best_next k=" + to_string(k) + " city=" + to_string(cur) + " fast=" + to_string(fast) +
                     " scan=" + to_string(ref));
        g_count["best_next"]++;
    }
}

// ---- pheromone ---------------------------------------------------------------------------------

struct PheromoneCheck {
    using Store = decltype(Pheromone);
    // tra cứu thẳng: cung kNN theo chiều i→j, rồi chiều j→i, rồi map
    static float read_dir_plain(const Store& S, int i, int j) {
        int k = S.nn_rank(i, j);
        if (k >= 0) return S.phe_nn[i][k];
        k = S.nn_rank(j, i);
        if (k >= 0) return S.rev_phe[j][k];
        auto it = S.nn.find(Store::key(i, j));
        if (it != S.nn.end()) return Store::dir(i, j, it->second);
        return S.base;
    }
    static void pair(int i, int j, int gen) {
        const Store& S = Pheromone;
        const float fast = S.read_dir(i, j), ref = read_dir_plain(S, i, j);
        if (memcmp(&fast, &ref, sizeof fast) != 0 || S.rev_rank(i, j) != S.nn_rank(j, i))
            mismatch("pheromone gen=" + to_string(gen) + " i=" + to_string(i) + " j=" + to_string(j));
        g_count["pheromone"]++;
    }
    static void sample(int gen) {
        const int n = (int)nCities + 1;   // + dummy
        for (int r = 0; r < min(n, 200); ++r) {
            const int i = (n <= 200) ? r : (int)(g_rng() % n);
            for (int k = 0; k < NN_ANTS; ++k) { pair(i, knn[i][k], gen); pair(knn[i][k], i, gen); }
            for (int j : Pheromone.map_adj[i]) { pair(i, j, gen); pair(j, i, gen); }
            for (int t = 0; t < 5; ++t) { const int j = (int)(g_rng() % n); pair(i, j, gen); pair(j, i, gen); }
        }
    }
};

// ---- nn tour -----------------------------------------------------------------------------------

static void check_nn_tour() {
    static State a, b;
    nearest_neighbor_tour(a);
    nearest_neighbor_tour_scan(b);
    if (a.sequenceSize != b.sequenceSize || !equal(a.sequence, a.sequence + a.sequenceSize, b.sequence))
        mismatch("nn_tour: nextGrid tour differs from the O(n^2) scan");
    g_count["nn_tour"]++;
}

// ---- station LS (extensions/polish) ------------------------------------------------------------

// Sau mỗi bước route_ls được nhận: so giá trị cập nhật dần với giá trị tính lại từ đầu.
static void station_step(const sls::Route& R) {
    const int n = (int)R.A.size();
    long long w = R.wst[R.A[0]];
    double T = 0, T_legs = 0;
    for (int k = 1; k < n; ++k) {
        if (R.Wb[k] != w) mismatch("station: load Wb[" + to_string(k) + "]");
        T += distance(R.A[k - 1], R.A[k]) / sls::speed(w);
        T_legs += R.legT[k];
        w += R.wst[R.A[k]];
    }
    for (int k = 0; k < n; ++k)
        if (R.pos[R.A[k]] != k) mismatch("station: pos of city " + to_string(R.A[k]));
    if (fabs(T - R.T) > 1e-9 * max(1.0, T) || fabs(T - T_legs) > 1e-9 * max(1.0, T))
        mismatch("station: incremental T " + to_string(R.T) + " vs recomputed " + to_string(T));
    g_count["station_step"]++;
}

// Route hợp lệ: picked[] khớp wst/pst, P và W đúng, khả thi với biên SAFETY.
static void check_route(const sls::Route& R, const char* phase) {
    vector<long long> w(nCities + 1, 0), p(nCities + 1, 0);
    for (long j = 0; j < nItems; ++j)
        if (R.picked[j]) { const int u = cityIdToNodeIdx[items[j].city]; w[u] += items[j].weight; p[u] += items[j].profit; }
    long long W = 0, P = 0;
    for (int u : R.A) { W += w[u]; P += p[u]; }
    long long W_all = accumulate(w.begin(), w.end(), 0LL);
    if (W != W_all) mismatch(string("station ") + phase + ": an item is picked at a city off the route");
    for (int u : R.A) if (w[u] != R.wst[u] || p[u] != R.pst[u]) mismatch(string("station ") + phase + ": wst/pst");
    sls::Route C = R;
    sls::rebuild(C);
    if (C.P != P || C.W != W || R.P != P || R.W != W || fabs(C.T - R.T) > 1e-9 * max(1.0, C.T))
        mismatch(string("station ") + phase + ": P/W/T differ from a rebuild");
    if (!sls::feasible(C) && string(phase) != "input") mismatch(string("station ") + phase + ": infeasible");
}

static void check_station_ls(const State& best) {
    const int K = 16, L = 1000;
    if (!g_pknn_ready) { grid_knn(K, g_pknn); g_pknn_ready = true; }
    sls::Route R = route_from_state(best);
    check_route(R, "input");
    if (R.P != best.packing.totalProfit) mismatch("station: route profit differs from the solver's plan");
    if (R.T > maxTime || R.W > capacity) { g_count["station_skipped"]++; return; }   // polish_state skips it too
    sls::LSStats ls; sls::RefillStats rf;
    for (int round = 0; round < 3; ++round) {
        vector<int> perm0(R.A.begin(), R.A.end());
        sort(perm0.begin(), perm0.end());
        sls::route_ls(R, g_pknn, K, L, ls, 60.0, station_step);
        vector<int> perm1(R.A.begin(), R.A.end());
        sort(perm1.begin(), perm1.end());
        if (perm0 != perm1) mismatch("station: route_ls added or removed a station");
        check_route(R, "route_ls");
        sls::refill_items(R, rf);
        check_route(R, "refill_items");
        sls::refill_cities(R, g_pknn, K, rf);
        check_route(R, "refill_cities");
    }
    g_count["station_runs"]++;
}

// ---- driver ------------------------------------------------------------------------------------

int main(int argc, char* argv[]) {
    if (argc < 2) { fprintf(stderr, "usage: check <instance> [--gens N] [--pack-checks N] [--prefixes N] [--seed S] [--localsearch 0|1]\n"); return 2; }
    int gens = 20, pack_checks = 1000000, prefixes = 64;
    string seed_s = "1", ls = "1";
    for (int i = 2; i + 1 < argc; i += 2) {
        const string a = argv[i], v = argv[i + 1];
        if (a == "--gens") gens = stoi(v);
        else if (a == "--pack-checks") pack_checks = stoi(v);
        else if (a == "--prefixes") prefixes = stoi(v);
        else if (a == "--seed") seed_s = v;
        else if (a == "--localsearch") ls = v;
        else { fprintf(stderr, "unknown option %s\n", a.c_str()); return 2; }
    }
    vector<string> args = {"check", "--inputfile", argv[1], "--ants", "10", "--beta", "2", "--rho", "0.5",
                           "--seed", seed_s, "--localsearch", ls, "--time", "100000", "--polish", "0"};
    vector<char*> av;
    for (auto& s : args) av.push_back(s.data());
    if (!parse_arguments((int)av.size(), av.data()) || !readData(params.inputfile)) return 2;

    packInit();
    ACOinit();
    Pheromone.compute_heuristic();
    Pheromone.compute_total_information();
    check_nn_tour();

    int packs_left = pack_checks;
    for (int gen = 1; gen <= gens; ++gen) {
        solver.build_routes(gen);
        for (int a = 0; a < Colony.antsCount; ++a) {
            const State& s = Colony.ants[a].state;
            if (s.sequenceSize > 1) check_best_next(s.sequence, s.sequenceSize, prefixes, where("", gen, a));
        }
        solver.evaluate_ants(gen);
        for (int a = 0; a < Colony.antsCount; ++a) {
            const State& s = Colony.ants[a].state;
            if (s.sequenceSize < 2) continue;
            if (packs_left > 0) { --packs_left; check_pack(s.sequence, s.sequenceSize, where("", gen, a)); }
            check_fastpath_and_sds(s.sequence, s.sequenceSize, where("", gen, a));
        }
        Pheromone.pheromone_evaporation();
        solver.deposit_pheromone(gen);
        solver.restart_if_stagnant(gen);
        Pheromone.prepare_next_generation();
        PheromoneCheck::sample(gen);
    }
    check_station_ls(solver.best_solution);

    printf("[check] %s gens=%d:", params.inputfile.c_str(), gens);
    for (auto& [k, v] : g_count) printf(" %s=%lld", k.c_str(), v);
    printf(" -> 0 mismatches\n");
    return 0;
}
