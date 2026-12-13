// Exact ThOP optimum by exhaustive search, for TINY instances only. Used to validate upper bounds (docs/ub_validation.md).
// Deliberately independent of the solver: own reader, own distance, and the time model of verification/thop_check.py
// (tour = start, cities..., dest; speed = vmax - (vmax - vmin) * W / C; leg time added in tour order; feasible iff
// W <= C and t <= maxTime). Nothing is assumed about which cities an optimal route visits: cities without picked
// items may be visited too (no triangle-inequality lemma).
//   --mode dp   (default) for every item subset within capacity: DP over (visited set, last city) of the minimal
//               time; the load after a visited set is fixed by the item subset, so the DP is exact.
//   --mode perm every item subset x every subset of intermediate cities x every order: the plain definition.
// The two modes share only the reader; tests/ub_check.py compares them.
// build: g++ -std=c++17 -O2 -o build/brute src/opt-ver-2/tools/brute_main.cpp
// usage: brute <instance.thop> [--mode dp|perm] [--sol out.sol]
// stdout: RESULT_OPT,opt=<profit>,feasible=<0|1>,time=<t>,maxTime=<T>,mode=<m>
//         feasible=0 means no feasible solution at all (even the empty route is too slow); opt is then 0.
#include <bits/stdc++.h>
using namespace std;

struct Inst {
    int n = 0;                       // cities 0..n-1 (file ids 1..n); start 0, dest n-1
    long long C = 0;
    double T = 0, vmin = 0, vmax = 0;
    vector<double> x, y;
    vector<long long> ip, iw;        // item profit, weight
    vector<int> ic, iid;             // item city (0-based), item id (file id)
};

static string trim(const string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == string::npos ? string() : s.substr(a, b - a + 1);
}

static Inst read_inst(const string& path) {
    ifstream f(path);
    if (!f) { fprintf(stderr, "cannot open %s\n", path.c_str()); exit(2); }
    Inst I; map<string, string> hdr; string line; int sec = 0; long nitems = -1;
    while (getline(f, line)) {
        string s = trim(line);
        if (s.empty()) continue;
        if (s.rfind("NODE_COORD_SECTION", 0) == 0) { sec = 1; continue; }
        if (s.rfind("ITEMS SECTION", 0) == 0) { sec = 2; continue; }
        if (sec == 0) { size_t c = s.find(':'); if (c != string::npos) hdr[trim(s.substr(0, c))] = trim(s.substr(c + 1)); continue; }
        istringstream is(s);
        if (sec == 1) {
            if (I.n == 0) { I.n = stoi(hdr["DIMENSION"]); I.x.assign(I.n, 0); I.y.assign(I.n, 0); }
            int id; double a, b; is >> id >> a >> b; I.x[id - 1] = a; I.y[id - 1] = b;
        } else {
            long id, p, w, c; is >> id >> p >> w >> c;
            I.iid.push_back((int)id); I.ip.push_back(p); I.iw.push_back(w); I.ic.push_back((int)c - 1);
        }
    }
    nitems = stol(hdr["NUMBER OF ITEMS"]);
    I.C = stoll(hdr["CAPACITY OF KNAPSACK"]); I.T = stod(hdr["MAX TIME"]);
    I.vmin = stod(hdr["MIN SPEED"]); I.vmax = stod(hdr["MAX SPEED"]);
    if (hdr["EDGE_WEIGHT_TYPE"].find("CEIL_2D") == string::npos) { fprintf(stderr, "need CEIL_2D\n"); exit(2); }
    if ((long)I.ip.size() != nitems) { fprintf(stderr, "item count mismatch\n"); exit(2); }
    return I;
}

static Inst I;
static vector<vector<double>> D;
static double speed(long long W) { return I.vmax - (I.vmax - I.vmin) * (double)W / (double)I.C; }   // as thop_check

struct Best { long long P = -1; double t = 0; vector<int> route; unsigned long long items = 0; };

int main(int argc, char** argv) {
    if (argc < 2) { fprintf(stderr, "usage: brute <instance.thop> [--mode dp|perm] [--sol out.sol]\n"); return 2; }
    string mode = "dp", solpath;
    for (int a = 2; a < argc; ++a) {
        string s = argv[a];
        if (s == "--mode" && a + 1 < argc) mode = argv[++a];
        else if (s == "--sol" && a + 1 < argc) solpath = argv[++a];
        else { fprintf(stderr, "unknown argument %s\n", s.c_str()); return 2; }
    }
    I = read_inst(argv[1]);
    const int n = I.n, K = (int)I.ip.size(), m = n - 2;   // m intermediate cities 1..n-2
    if (n < 2 || n > 12 || K > 20 || (mode == "perm" && m > 6)) { fprintf(stderr, "instance too large for brute force\n"); return 2; }
    D.assign(n, vector<double>(n, 0));
    for (int a = 0; a < n; ++a)
        for (int b = 0; b < n; ++b) D[a][b] = ceil(sqrt((I.x[a] - I.x[b]) * (I.x[a] - I.x[b]) + (I.y[a] - I.y[b]) * (I.y[a] - I.y[b])));

    Best best;
    const int S = 1 << m;                                  // bit i <-> city i+1
    vector<long long> wc(n);
    vector<double> f((size_t)S * max(m, 1));
    vector<int> par((size_t)S * max(m, 1));
    for (unsigned long long mask = 0; mask < (1ULL << K); ++mask) {
        long long P = 0, W = 0;
        fill(wc.begin(), wc.end(), 0);
        for (int j = 0; j < K; ++j) if (mask >> j & 1) { P += I.ip[j]; W += I.iw[j]; wc[I.ic[j]] += I.iw[j]; }
        if (W > I.C || P <= best.P) continue;              // only strictly better profits matter
        int req = 0;                                       // intermediate cities that must be visited
        for (int c = 1; c <= m; ++c) if (wc[c] > 0) req |= 1 << (c - 1);
        vector<long long> WV(S);                           // load after start + visited set
        for (int V = 0; V < S; ++V) { long long s = wc[0]; for (int c = 1; c <= m; ++c) if (V >> (c - 1) & 1) s += wc[c]; WV[V] = s; }

        double bt = numeric_limits<double>::infinity(); vector<int> br;
        if (mode == "dp") {
            fill(f.begin(), f.end(), numeric_limits<double>::infinity());
            auto F = [&](int V, int l) -> double& { return f[(size_t)V * m + l]; };
            for (int l = 0; l < m; ++l) { F(1 << l, l) = 0.0 + D[0][l + 1] / speed(WV[0]); par[(size_t)(1 << l) * m + l] = -1; }
            for (int V = 1; V < S; ++V)
                for (int l = 0; l < m; ++l) {
                    if (!(V >> l & 1)) continue;
                    const double cur = F(V, l);
                    if (cur == numeric_limits<double>::infinity()) continue;
                    for (int q = 0; q < m; ++q) {
                        if (V >> q & 1) continue;
                        const int V2 = V | 1 << q;
                        const double t = cur + D[l + 1][q + 1] / speed(WV[V]);
                        if (t < F(V2, q)) { F(V2, q) = t; par[(size_t)V2 * m + q] = l; }
                    }
                }
            if (req == 0) { bt = 0.0 + D[0][n - 1] / speed(WV[0]); br.clear(); }
            for (int V = 1; V < S; ++V) {
                if ((V & req) != req) continue;
                for (int l = 0; l < m; ++l) {
                    if (!(V >> l & 1)) continue;
                    const double t = F(V, l) + D[l + 1][n - 1] / speed(WV[V]);
                    if (t < bt) {
                        bt = t; br.clear();
                        for (int VV = V, ll = l; ll >= 0;) { br.push_back(ll + 1); int p = par[(size_t)VV * m + ll]; VV ^= 1 << ll; ll = p; }
                        reverse(br.begin(), br.end());
                    }
                }
            }
        } else {                                           // perm: plain enumeration
            for (int V = 0; V < S; ++V) {
                if ((V & req) != req) continue;
                vector<int> cs; for (int c = 1; c <= m; ++c) if (V >> (c - 1) & 1) cs.push_back(c);
                do {
                    double t = 0; long long Wc = wc[0]; int prev = 0;
                    for (int c : cs) { t += D[prev][c] / speed(Wc); Wc += wc[c]; prev = c; }
                    t += D[prev][n - 1] / speed(Wc);
                    if (t < bt) { bt = t; br = cs; }
                } while (next_permutation(cs.begin(), cs.end()));
            }
        }
        if (bt <= I.T) { best.P = P; best.t = bt; best.route = br; best.items = mask; }
    }

    const bool feas = best.P >= 0;
    printf("RESULT_OPT,opt=%lld,feasible=%d,time=%.17g,maxTime=%.17g,mode=%s\n", feas ? best.P : 0LL, feas ? 1 : 0, best.t, I.T, mode.c_str());
    if (!solpath.empty() && feas) {
        ofstream o(solpath);
        o << "[";
        for (size_t k = 0; k < best.route.size(); ++k) o << (k ? ", " : "") << best.route[k] + 1;
        o << "]\n[";
        bool first = true;
        for (int j = 0; j < K; ++j) if (best.items >> j & 1) { o << (first ? "" : ", ") << I.iid[j]; first = false; }
        o << "]\n";
    }
    return 0;
}
