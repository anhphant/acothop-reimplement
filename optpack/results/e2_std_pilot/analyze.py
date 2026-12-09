"""E2 analysis. usage: python analyze.py [out_dir]   (default ./out)
Per instance: mean profit of each config, opt-ver-2 vs ACO++ paired by seed (W/T/L, Δ%, two-sided Wilcoxon,
Holm over the 24 instances). Per TSP: pooled Δ%, W/T/L, Wilcoxon. Plus gens, feasibility, measured wall time."""
import os, re, sys
from collections import defaultdict
import numpy as np
from scipy.stats import wilcoxon

sys.stdout.reconfigure(encoding="utf-8")
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
os.environ.setdefault("NPROC", "1")
import remote_run as R  # noqa: E402  (only for instance list / parsing; does not run anything when imported)

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "out")
R.OUT = OUT
SEEDS = range(1, 11)
CMP = ["B02", "rwt0", "P2"]


def gens(tag, cfg):
    p = os.path.join(OUT, tag + (".sol.log" if cfg == "acopp" else ".out"))
    if not os.path.exists(p):
        return None
    t = open(p).read()
    if cfg == "acopp":
        m = re.findall(r"iteration\s+(\d+)", t)
        return int(m[-1]) if m else None
    m = re.search(r"Generations: (\d+)", t)
    return int(m.group(1)) if m else None


def wil(a, b):
    d = np.asarray(a, float) - np.asarray(b, float)
    return wilcoxon(a, b).pvalue if len(d) >= 5 and np.any(d != 0) else float("nan")


def holm(ps):
    ps = np.asarray(ps, float); order = np.argsort(np.nan_to_num(ps, nan=1.0)); m = len(ps)
    out = np.full(m, np.nan); run = 0.0
    for k, i in enumerate(order):
        if np.isnan(ps[i]):
            continue
        run = max(run, min(1.0, (m - k) * ps[i])); out[i] = run
    return out


def wtl(a, b):
    a, b = np.asarray(a), np.asarray(b)
    return f"{int((a > b).sum())}/{int((a == b).sum())}/{int((a < b).sum())}"


check = {}
cp = os.path.join(OUT, "check.txt")
if os.path.exists(cp):
    for line in open(cp):
        t = line.split()
        check[t[0]] = ("feasible=1" in line) and ("match=True" in line)

print(f"source: {OUT}\n")
rows, pooled = [], defaultdict(lambda: defaultdict(lambda: ([], [])))
for name, tsp, k, kp, T in R.INSTANCES:
    vals = {c: [] for c in R.CFGS}
    ok = True
    for s in SEEDS:
        v = {c: R.solver_profit(f"{name}_s{s}_{c}", c) for c in R.CFGS}
        if any(x is None for x in v.values()):
            ok = False; continue
        for c in R.CFGS:
            vals[c].append(v[c])
    if not vals["acopp"]:
        continue
    a = np.asarray(vals["acopp"], float)
    r = dict(name=name, tsp=tsp, T=T, n=len(a), aco=a.mean(), complete=ok,
             g_aco=np.median([g for s in SEEDS if (g := gens(f"{name}_s{s}_acopp", "acopp")) is not None] or [0]),
             g_b=np.median([g for s in SEEDS if (g := gens(f"{name}_s{s}_B02", "B02")) is not None] or [0]))
    for c in CMP:
        b = np.asarray(vals[c], float)
        r[c] = (100 * np.mean((b - a) / a), wtl(b, a), wil(b, a), b.mean())
        pooled[tsp][c][0].extend(a); pooled[tsp][c][1].extend(b)
        pooled["ALL"][c][0].extend(a); pooled["ALL"][c][1].extend(b)
    rows.append(r)

for c in CMP:
    for r, ph in zip(rows, holm([r[c][2] for r in rows])):
        r[c + "_holm"] = ph

print(f"| Instance | T (s) | n | ACO++ TB | iter best ACO++ p50 | gen B02 p50 | B02: Δ% | W/T/L | p | p_Holm | rwt0: Δ% | W/T/L | p | P2: Δ% | W/T/L | p | p_Holm |")
print("|---|---:|---:|---:|---:|---:|---:|---|---:|---:|---:|---|---:|---:|---|---:|---:|")
for r in rows:
    b, z, q = r["B02"], r["rwt0"], r["P2"]
    print(f"| {r['name']}{'' if r['complete'] else ' *'} | {r['T']:.0f} | {r['n']} | {r['aco']:,.0f} | {r['g_aco']:.0f} | {r['g_b']:.0f} "
          f"| {b[0]:+.3f} | {b[1]} | {b[2]:.3f} | {r['B02_holm']:.3f} | {z[0]:+.3f} | {z[1]} | {z[2]:.3f} "
          f"| {q[0]:+.3f} | {q[1]} | {q[2]:.3f} | {r['P2_holm']:.3f} |")

print("\n**Gộp theo TSP (cặp seed × instance):**\n")
print("| TSP | Config | cặp | Δ% TB | Δ% trung vị | W/T/L | p | instance kém có ý nghĩa (Holm < 0.05) |")
print("|---|---|---:|---:|---:|---|---:|---|")
for tsp in R.TSPS[::-1] + ["ALL"]:
    for c in CMP:
        a, b = map(lambda x: np.asarray(x, float), pooled[tsp][c])
        if not len(a):
            continue
        d = 100 * (b - a) / a
        bad = [r["name"] for r in rows if (tsp == "ALL" or r["tsp"] == tsp) and r[c][0] < 0 and r[c + "_holm"] < 0.05]
        print(f"| {tsp} | {c} | {len(a)} | {d.mean():+.3f} | {np.median(d):+.3f} | {wtl(b, a)} | {wil(b, a):.4f} | {', '.join(bad) or 'không'} |")

walls = defaultdict(list)
sp = os.path.join(OUT, "summary.txt")
if os.path.exists(sp):
    for line in open(sp):
        m = re.match(r"(\S+)_s\d+_(\w+) rc=(\d+) wall=([\d.]+)s", line)
        if m:
            walls[m.group(2)].append(float(m.group(4)))
tot = sum(sum(v) for v in walls.values())
print(f"\nWall time đo được: {tot / 3600:.1f} h CPU trên {sum(map(len, walls.values()))} run "
      + ", ".join(f"{c}: {sum(v) / 3600:.1f} h" for c, v in walls.items()))
nck = len(check); nok = sum(check.values())
print(f"Kiểm lời giải: {nok}/{nck} feasible và profit khớp" if nck else "Kiểm lời giải: chưa có out/check.txt")
