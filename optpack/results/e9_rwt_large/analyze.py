"""E9 analysis: B02 (--rwt-adapt 0.02) vs rwt0 (--rwt-adapt 0), paired by (instance, seed).
delta % = 100 (P_B02 / P_rwt0 - 1).

Decision rule (fixed before the run, docs/experiment_plan.md E9). For each TSP size:
  APPLY RWT-B   pooled delta > 0, Wilcoxon p < 0.05, bootstrap CI95 over instances above 0,
                and no cell (k x cap x time, pooled over KP and seeds) significantly negative after Holm;
  NEUTRAL       p >= 0.05 and no cell significantly negative;
  DO NOT APPLY  otherwise.
The size threshold for "large scale" = smallest TSP from which every larger TSP is APPLY.

Usage: python analyze.py [out_dir]   -> prints the report, writes per_instance.csv next to out_dir."""
import glob, os, random, re, statistics, sys
from collections import defaultdict
from scipy.stats import wilcoxon

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
TSPS = ["d2103", "pla7397", "d15112", "pla33810", "pla85900"]
A, B = "rwt0", "B02"


def load():
    R = defaultdict(dict)        # (instance, seed) -> cfg -> dict
    for p in glob.glob(os.path.join(OUT, "*.out")):
        m = re.match(r"(.+)_s(\d+)_(\w+)\.out$", os.path.basename(p))
        if not m:
            continue
        txt = open(p, errors="replace").read()
        b = re.search(r"Best objective: ([\d.]+)", txt)
        if not b:
            continue
        g = re.search(r"Generations: (\d+)", txt)
        st = re.search(r"stop: natural=(\d+) upper=(\d+)", txt)
        be = re.search(r"b_eff=([\d.]+) updates=(\d+)", txt)
        R[(m.group(1), int(m.group(2)))][m.group(3)] = dict(
            P=float(b.group(1)), gens=int(g.group(1)) if g else 0,
            upper_frac=(int(st.group(2)) / max(1, int(st.group(1)) + int(st.group(2)))) if st else float("nan"),
            b_eff=float(be.group(1)) if be else float("nan"), updates=int(be.group(2)) if be else 0)
    return R


def wil(d):
    d = [x for x in d if x != 0]
    if len(d) < 2:
        return float("nan")
    return wilcoxon(d).pvalue


def holm(ps):
    idx = sorted(range(len(ps)), key=lambda i: ps[i])
    out, run = [1.0] * len(ps), 0.0
    for r, i in enumerate(idx):
        run = max(run, min(1.0, (len(ps) - r) * ps[i]))
        out[i] = run
    return out


def boot_ci(by_inst, n=4000, seed=1):
    keys = list(by_inst)
    rng = random.Random(seed)
    ms = []
    for _ in range(n):
        s = [x for k in (rng.choice(keys) for _ in keys) for x in by_inst[k]]
        ms.append(statistics.mean(s))
    ms.sort()
    return ms[int(0.025 * n)], ms[int(0.975 * n) - 1]


def parts(name):
    t, k, kp, cap, tt = name.split("_")
    return dict(tsp=t, k=k, kp=kp, cap=cap, tt=tt)


def main():
    R = load()
    pairs = []      # (instance, seed, delta, rowA, rowB)
    zero = []       # infeasible instances (direct start->dest exceeds the time limit): P = 0
    for (name, s), c in sorted(R.items()):
        if A in c and B in c:
            if c[A]["P"] == 0 or c[B]["P"] == 0:
                zero.append((name, s, c[A]["P"], c[B]["P"]))
                continue
            pairs.append((name, s, 100 * (c[B]["P"] / c[A]["P"] - 1), c[A], c[B]))
    incomplete = [k for k, c in R.items() if not (A in c and B in c)]
    print(f"pairs: {len(pairs)}  (incomplete (instance, seed): {len(incomplete)})")
    print(f"excluded, P = 0: {len(zero)} pairs on {len({z[0] for z in zero})} instances"
          f" (one-sided: {sum((z[2] == 0) != (z[3] == 0) for z in zero)})\n")

    # ---- per TSP -----------------------------------------------------------------------
    print("| TSP | instances | pairs | delta mean | delta median | W/T/L | p | p_Holm | CI95 (bootstrap by instance) "
          "| cells sig. negative | gens rwt0 p50 | gens B02 p50 | b_eff p50 | upper-stop % p50 | decision |")
    print("|---|---:|---:|---:|---:|---|---:|---:|---|---:|---:|---:|---:|---:|---|")
    rows, ps = [], []
    for t in TSPS:
        P = [x for x in pairs if parts(x[0])["tsp"] == t]
        if not P:
            continue
        d = [x[2] for x in P]
        by_inst = defaultdict(list)
        cells = defaultdict(list)
        for name, s, dd, ra, rb in P:
            by_inst[name].append(dd)
            q = parts(name)
            cells[(q["k"], q["cap"], q["tt"])].append(dd)
        cp = {c: wil(v) for c, v in cells.items()}
        keys = [c for c in cp if cp[c] == cp[c]]
        ch = dict(zip(keys, holm([cp[c] for c in keys])))
        neg = [c for c in keys if ch[c] < 0.05 and statistics.mean(cells[c]) < 0]
        lo, hi = boot_ci(by_inst)
        p = wil(d)
        rows.append((t, P, d, lo, hi, neg, p))
        ps.append(p if p == p else 1.0)
    ph = holm(ps)
    decisions = {}
    for (t, P, d, lo, hi, neg, p), p_h in zip(rows, ph):
        w = sum(x > 0 for x in d); l = sum(x < 0 for x in d)
        if statistics.mean(d) > 0 and p < 0.05 and lo > 0 and not neg:
            dec = "APPLY"
        elif (p >= 0.05 or p != p) and not neg:
            dec = "NEUTRAL"
        else:
            dec = "DO NOT APPLY"
        decisions[t] = dec
        gA = statistics.median(x[3]["gens"] for x in P); gB = statistics.median(x[4]["gens"] for x in P)
        be = statistics.median(x[4]["b_eff"] for x in P); uf = 100 * statistics.median(x[4]["upper_frac"] for x in P)
        print(f"| {t} | {len({x[0] for x in P})} | {len(P)} | {statistics.mean(d):+.3f} % | {statistics.median(d):+.3f} % "
              f"| {w}/{len(d) - w - l}/{l} | {p:.2g} | {p_h:.2g} | [{lo:+.3f}, {hi:+.3f}] | {len(neg)} "
              f"| {gA:.0f} | {gB:.0f} | {be:.3f} | {uf:.1f} | **{dec}** |")
    thr = None
    for t in reversed(TSPS):
        if decisions.get(t) == "APPLY":
            thr = t
        else:
            break
    print(f"\nlarge-scale threshold (every TSP from here up is APPLY): {thr}\n")

    # ---- per TSP x factor ----------------------------------------------------------------
    for fac in ["kp", "k", "cap", "tt"]:
        print(f"### delta % by TSP x {fac}  (mean, wins/pairs, Wilcoxon p)")
        levels = sorted({parts(x[0])[fac] for x in pairs})
        print("| TSP | " + " | ".join(levels) + " |")
        print("|---|" + "---|" * len(levels))
        for t in TSPS:
            cells = []
            for lv in levels:
                d = [x[2] for x in pairs if parts(x[0])["tsp"] == t and parts(x[0])[fac] == lv]
                cells.append(f"{statistics.mean(d):+.3f} ({sum(v > 0 for v in d)}/{len(d)}, {wil(d):.2g})" if d else "-")
            if any(c != "-" for c in cells):
                print(f"| {t} | " + " | ".join(cells) + " |")
        print()

    # ---- significantly negative cells ------------------------------------------------------
    print("### cells (TSP x k x cap x time, pooled over KP and seeds) with mean delta < 0 and Wilcoxon p < 0.05 (before Holm)")
    any_ = False
    for t in TSPS:
        cells = defaultdict(list)
        for x in pairs:
            q = parts(x[0])
            if q["tsp"] == t:
                cells[(q["k"], q["cap"], q["tt"])].append(x[2])
        for c, v in sorted(cells.items()):
            if statistics.mean(v) < 0 and wil(v) < 0.05:
                any_ = True
                print(f"  {t} k={c[0]} cap={c[1]} time={c[2]}: {statistics.mean(v):+.3f} %, {sum(x > 0 for x in v)}/{len(v)}, p={wil(v):.3g}")
    if not any_:
        print("  none")

    # ---- per instance csv -------------------------------------------------------------------
    csv = os.path.join(os.path.dirname(os.path.abspath(OUT)), "per_instance.csv")
    with open(csv, "w") as f:
        f.write("instance,tsp,k,kp,cap,time,seeds,delta_mean,wins,gens_rwt0,gens_B02,b_eff_B02,upper_frac_B02\n")
        by = defaultdict(list)
        for x in pairs:
            by[x[0]].append(x)
        for name in sorted(by):
            P = by[name]; q = parts(name)
            f.write(f"{name},{q['tsp']},{q['k']},{q['kp']},{q['cap']},{q['tt']},{len(P)},"
                    f"{statistics.mean(x[2] for x in P):.4f},{sum(x[2] > 0 for x in P)},"
                    f"{statistics.median(x[3]['gens'] for x in P):.0f},{statistics.median(x[4]['gens'] for x in P):.0f},"
                    f"{statistics.median(x[4]['b_eff'] for x in P):.4f},{statistics.median(x[4]['upper_frac'] for x in P):.4f}\n")
    print(f"\nper-instance table: {csv}")

    # ---- checker --------------------------------------------------------------------------
    ck = os.path.join(OUT, "check.txt")
    if os.path.exists(ck):
        L = open(ck).read().splitlines()
        print(f"check: {len(L)} solutions, feasible=1: {sum('feasible=1' in l for l in L)}, "
              f"match=True: {sum('match=True' in l for l in L)}")
        for l in L:
            if "match=True" not in l:
                print("  ", l)
    else:
        print("check: out/check.txt missing")


if __name__ == "__main__":
    main()
