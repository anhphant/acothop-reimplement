"""E6: offline diagnostic of the time price lambda_T and city potential R_j (C2.2),
docs/experiment_plan.md E6, formulas from docs/gecco2027_plan.md C2.2.

For each solution (.sol = station route + picked items):
  route A[0..a-1] = 1 + stations + n, segment r = A[r] -> A[r+1] at load W_r
  G[s]   = nu * sum_{r >= s} d_r / v_r^2           (dT/dw of weight added at station s)
  lamT   = median_{q=50 picked items with lowest p/(w G)} p/(w G)
  lamW   = W >= 0.99 C ? median of the q picked items with lowest p/w : 0
  gamma  = median_s G[s] / d(A[s], dest)            (stations before dest)
  detour = d(a,j) + d(j,b) - d(a,b), a,b = 2 nearest neighbours (excl. dest)   (= lagrange.cpp)
  R_j    = sum_{k in I(j)} max(0, p_k - lamT w_k gamma d(j,dest) - lamW w_k) - lamT detour_j / vmax
M2: Spearman(R_j, normalised position of j on the route) over stations, and
    Spearman(R_j, [j is a station]) over all cities (except start, dest).
Controls (what ACO already "knows"): -d(j,dest) alone, and R0_j = sum (p - lamW w)^+ (no time price).
GO for C2.1: |rho| >= 0.3 in the right direction (high R -> station, late on the route).
Usage (from optpack/): python results/e6_lambda/e6_lambda.py
"""
import ast, glob, math, os, sys
import numpy as np
from scipy.spatial import cKDTree
from scipy.stats import spearmanr

OPT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
INST_DIR = os.path.join(OPT, "..", "instances")
GROUP = {"p33b": "pla33810-thop/pla33810_10_bsc_10_03", "p33cap": "pla33810-thop/pla33810_10_bsc_01_03",
         "p33unc": "pla33810-thop/pla33810_10_unc_10_03", "p33usw": "pla33810-thop/pla33810_10_usw_10_03",
         "p85b": "pla85900-thop/pla85900_10_bsc_10_03", "p85unc": "pla85900-thop/pla85900_10_unc_10_03",
         "p85usw": "pla85900-thop/pla85900_10_usw_10_03"}
SETS = [("best", os.path.join(OPT, "results", "rwt_generic", "best_sol")),
        ("polished", os.path.join(OPT, "results", "e3_polish_offline", "best_sol")),
        ("typical", os.path.join(OPT, "results", "e3_polish_offline", "inputs", "typical"))]
Q = 50


def read_instance(path):
    hdr, xy, items = {}, [], []
    sec = None
    with open(path) as f:
        for line in f:
            s = line.strip()
            if not s:
                continue
            if s.startswith("NODE_COORD_SECTION"):
                sec = "n"; continue
            if s.startswith("ITEMS SECTION"):
                sec = "i"; continue
            if sec is None:
                k, _, v = s.partition(":"); hdr[k.strip()] = v.strip()
            elif sec == "n":
                p = s.split(); xy.append((int(p[0]), float(p[1]), float(p[2])))
            else:
                p = s.split(); items.append((int(p[0]), int(p[1]), int(p[2]), int(p[3])))
    n = int(hdr["DIMENSION"])
    X = np.zeros((n + 1, 2))
    for i, x, y in xy:
        X[i] = (x, y)
    it = np.array(items, dtype=np.int64)
    return dict(n=n, C=int(hdr["CAPACITY OF KNAPSACK"]), T=float(hdr["MAX TIME"]),
                vmin=float(hdr["MIN SPEED"]), vmax=float(hdr["MAX SPEED"]),
                ceil="CEIL_2D" in hdr.get("EDGE_WEIGHT_TYPE", ""), X=X,
                iid=it[:, 0], ip=it[:, 1].astype(float), iw=it[:, 2].astype(float), ic=it[:, 3])


def dist(I, a, b):
    d = np.sqrt(((I["X"][a] - I["X"][b]) ** 2).sum(axis=-1))
    return np.ceil(d) if I["ceil"] else d


_cache = {}


def instance(group):
    if group not in _cache:
        I = read_instance(os.path.join(INST_DIR, GROUP[group] + ".thop"))
        n = I["n"]
        I["dT"] = dist(I, np.arange(n + 1), np.full(n + 1, n))
        # detour from the 2 nearest neighbours (excluding dest and j itself), as in lagrange.cpp
        tree = cKDTree(I["X"][1:])
        _, nb = tree.query(I["X"][1:], k=4)
        nb = nb + 1
        det = np.zeros(n + 1)
        for j in range(1, n):
            c = [x for x in nb[j - 1] if x != j and x != n][:2]
            d = dist(I, j, c[0]) + dist(I, j, c[1]) - dist(I, c[0], c[1])
            det[j] = max(d, 0.0)
        I["detour"] = det
        _cache.clear(); _cache[group] = I
    return _cache[group]


def analyse(group, sol):
    I = instance(group)
    n, nu = I["n"], (I["vmax"] - I["vmin"]) / I["C"]
    L = [l for l in open(sol).read().splitlines() if l.strip()]
    stations = ast.literal_eval(L[0])
    picked = np.array(ast.literal_eval(L[1]), dtype=np.int64)
    route = np.array([1] + list(stations) + [n])
    # items by id (ids are not contiguous)
    pos_of_id = np.full(I["iid"].max() + 1, -1, dtype=np.int64)
    pos_of_id[I["iid"]] = np.arange(len(I["iid"]))
    k = pos_of_id[picked]
    pc, pp, pw = I["ic"][k], I["ip"][k], I["iw"][k]
    idx = np.full(n + 1, -1, dtype=np.int64)
    idx[route] = np.arange(len(route))
    wst = np.zeros(len(route))
    np.add.at(wst, idx[pc], pw)
    Wcum = np.cumsum(wst)                       # load after picking at A[s]
    d = dist(I, route[:-1], route[1:])
    v = I["vmax"] - nu * Wcum[:-1]
    T = float((d / v).sum())
    G = np.zeros(len(route))
    G[:-1] = nu * np.cumsum((d / v ** 2)[::-1])[::-1]
    Gk = G[idx[pc]]
    ratio = pp / (pw * np.maximum(Gk, 1e-300))
    lamT = float(np.median(np.sort(ratio)[:Q]))
    W = float(Wcum[-1])
    lamW = float(np.median(np.sort(pp / pw)[:Q])) if W >= 0.99 * I["C"] else 0.0
    dTs = I["dT"][route[:-1]]
    ok = dTs > 0
    gamma = float(np.median(G[:-1][ok] / dTs[ok]))
    # R_j for every city
    dTi = I["dT"][I["ic"]]
    s = I["ip"] - lamT * I["iw"] * gamma * dTi - lamW * I["iw"]
    R = np.zeros(n + 1)
    np.add.at(R, I["ic"], np.maximum(s, 0.0))
    R0 = np.zeros(n + 1)
    np.add.at(R0, I["ic"], np.maximum(I["ip"] - lamW * I["iw"], 0.0))
    R = R - lamT * I["detour"] / I["vmax"]
    cities = np.arange(2, n)                    # exclude start (1) and dest (n)
    is_st = np.zeros(n + 1); is_st[np.array(stations)] = 1
    st = np.array(stations)
    posn = idx[st] / (len(route) - 1)
    res = dict(T=T, Tmax=I["T"], W=W, C=I["C"], lamT=lamT, lamW=lamW, gamma=gamma,
               G0=float(G[0]), Rpos=float((R[cities] > 0).mean()), a=len(stations),
               rho_pos=spearmanr(R[st], posn)[0], rho_st=spearmanr(R[cities], is_st[cities])[0],
               ctl_pos=spearmanr(-I["dT"][st], posn)[0], ctl_st=spearmanr(-I["dT"][cities], is_st[cities])[0],
               r0_st=spearmanr(R0[cities], is_st[cities])[0])
    # does R add anything beyond distance-to-dest? station rate by R quintile within dT quintiles
    q_d = np.digitize(I["dT"][cities], np.quantile(I["dT"][cities], [0.2, 0.4, 0.6, 0.8]))
    within = []
    for b in range(5):
        m = q_d == b
        if m.sum() > 50 and is_st[cities][m].std() > 0:
            within.append(spearmanr(R[cities][m], is_st[cities][m])[0])
    res["rho_st_within_d"] = float(np.mean(within)) if within else float("nan")
    return res


def main():
    rows = []
    files = []
    for set_name, d in SETS:
        for p in sorted(glob.glob(os.path.join(d, "*.sol"))):
            name = os.path.basename(p)[:-4].split("__")[0]
            files.append((name.split("_s")[0], set_name, name, p))
    files.sort()                                # group by instance -> one load each
    for group, set_name, name, p in files:
        r = analyse(group, p)
        r.update(group=group, set=set_name, name=name)
        rows.append(r)
        print(f"{set_name:8s} {name:16s} T/Tmax={r['T'] / r['Tmax']:.6f} W/C={r['W'] / r['C']:.3f} "
              f"lamT={r['lamT']:.4g} lamW={r['lamW']:.4g} gamma={r['gamma']:.4g} R>0={100 * r['Rpos']:.1f}% "
              f"rho(R,pos)={r['rho_pos']:+.3f} rho(R,st)={r['rho_st']:+.3f} | ctl -dT: pos={r['ctl_pos']:+.3f} "
              f"st={r['ctl_st']:+.3f} | R0 st={r['r0_st']:+.3f} | R,st within dT-quintile={r['rho_st_within_d']:+.3f}",
              flush=True)
    import csv
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "e6.csv")
    with open(out, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0].keys()))
        w.writeheader(); w.writerows(rows)
    print("wrote", out)


if __name__ == "__main__":
    main()
