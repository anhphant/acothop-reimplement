"""Exhaustive local-optimality check of the polish route-LS on small instances (independent of the C++ tool).
Input: a .sol produced by `polish --no-items --no-cities --k 100 --L 100000` (route-LS only, full neighbourhood).
Tries EVERY Or-opt move (segment length 1..3, both orientations, every insertion gap) and EVERY 2-opt move
on the station route, with the exact load-dependent time. Reports the best improvement found.
PASS = no move improves T by more than 1e-6 (the tool accepts moves with dT < -1e-7).
usage: python brute_ls_check.py <instance.thop> <ls_only.sol>"""
import ast, math, sys

sys.path.insert(0, __import__("os").path.join(__import__("os").path.dirname(__file__), "..", "..", "..", "verification"))
from thop_check import read_instance

hdr, nodes, items = read_instance(sys.argv[1])
lines = [l for l in open(sys.argv[2]).read().splitlines() if l.strip()]
cities = ast.literal_eval(lines[0]); picked = ast.literal_eval(lines[1]) if len(lines) > 1 else []
n = int(hdr["DIMENSION"]); C = float(hdr["CAPACITY OF KNAPSACK"]); T_MAX = float(hdr["MAX TIME"])
vmin, vmax = float(hdr["MIN SPEED"]), float(hdr["MAX SPEED"])
nu = (vmax - vmin) / C
ceil2d = "CEIL_2D" in hdr.get("EDGE_WEIGHT_TYPE", "")
byid = {it[0]: it for it in items}
w = {}
for i in picked:
    w[byid[i][3]] = w.get(byid[i][3], 0) + byid[i][2]


def d(a, b):
    (x1, y1), (x2, y2) = nodes[a], nodes[b]
    r = math.hypot(x1 - x2, y1 - y2)
    return math.ceil(r) if ceil2d else r


def T(route):                      # route = stations only; start 1 and dest n added here
    full = [1] + route + [n]
    W, t = w.get(1, 0), 0.0
    for k in range(1, len(full)):
        t += d(full[k - 1], full[k]) / (vmax - nu * W)
        W += w.get(full[k], 0)
    return t


R = list(cities); T0 = T(R); m = len(R)
best = (0.0, None)
cnt = 0
for L in (1, 2, 3):                                   # Or-opt
    for s in range(0, m - L + 1):
        seg = R[s:s + L]; rest = R[:s] + R[s + L:]
        for rev in ((False, True) if L > 1 else (False,)):
            sg = seg[::-1] if rev else seg
            for g in range(0, len(rest) + 1):
                if g == s and not rev:
                    continue
                cand = rest[:g] + sg + rest[g:]
                cnt += 1
                dt = T(cand) - T0
                if dt < best[0]:
                    best = (dt, f"oropt L={L} s={s} rev={rev} gap={g}")
for i in range(0, m - 1):                             # 2-opt: reverse R[i..j]
    for j in range(i + 1, m):
        cand = R[:i] + R[i:j + 1][::-1] + R[j + 1:]
        cnt += 1
        dt = T(cand) - T0
        if dt < best[0]:
            best = (dt, f"2opt i={i} j={j}")
ok = best[0] > -1e-6
print(f"stations={m} T={T0:.6f} moves_tried={cnt} best_dT={best[0]:.3e} {best[1] or ''} -> {'PASS' if ok else 'FAIL'}")
sys.exit(0 if ok else 1)
