"""E8 analysis: P1 / P2 (polish inside opt-ver-2) vs B02, paired by seed.
Per group: mean delta %, wins, Wilcoxon signed-rank (two-sided), generations, polish stats.
Pooled over all pairs + Holm over groups. Checker summary from out/check.txt.
Decision (plan, same as E1): pooled delta > 0, p < 0.05, no group significantly negative.
Usage: python analyze.py [out_dir]"""
import glob, os, re, statistics, sys
from collections import defaultdict
from scipy.stats import wilcoxon

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
BASE, CFGS = "B02", ["P1", "P2"]


def load():
    R = defaultdict(dict)        # (group, seed) -> cfg -> dict
    for p in glob.glob(os.path.join(OUT, "*.out")):
        m = re.match(r"(\w+?)_s(\d+)_(\w+)\.out$", os.path.basename(p))
        if not m:
            continue
        txt = open(p, errors="replace").read()
        b = re.search(r"Best objective: ([\d.]+)", txt)
        if not b:
            continue
        g = re.search(r"Generations: (\d+)", txt)
        pol = re.findall(r"\[polish\] it=(\d+) (\w+) P (\d+) -> (\d+) \(([-+\d.]+) %\).*? ([\d.]+) s \(budget", txt)
        last_aco = re.findall(r"^best\s+(\d+),", txt, re.M)
        R[(m.group(1), int(m.group(2)))][m.group(3)] = dict(
            P=float(b.group(1)), gens=int(g.group(1)) if g else 0, pol=pol,
            aco=float(last_aco[-1]) if last_aco else float("nan"))
    return R


def holm(ps):
    order = sorted(range(len(ps)), key=lambda i: ps[i])
    out, run = [0.0] * len(ps), 0.0
    for r, i in enumerate(order):
        run = max(run, min(1.0, (len(ps) - r) * ps[i]))
        out[i] = run
    return out


def wil(d):
    d = [x for x in d if x != 0]
    return wilcoxon(d).pvalue if len(d) >= 2 else 1.0


def main():
    R = load()
    groups = sorted({g for g, _ in R})
    print(f"| group | seeds | {BASE} mean | gens {BASE} | " + " | ".join(
        f"{c}: delta % (wins, p) | gens {c}" for c in CFGS) + " |")
    print("|---|---:|---:|---:|" + "---|---:|" * len(CFGS))
    pooled = defaultdict(list)
    pg = defaultdict(list)
    for g in groups:
        seeds = sorted(s for gg, s in R if gg == g and BASE in R[(gg, s)])
        row = []
        for c in CFGS:
            d = [100 * (R[(g, s)][c]["P"] - R[(g, s)][BASE]["P"]) / R[(g, s)][BASE]["P"] for s in seeds if c in R[(g, s)]]
            pooled[c] += d
            p = wil(d)
            pg[c].append(p)
            gens = statistics.median(R[(g, s)][c]["gens"] for s in seeds if c in R[(g, s)]) if d else 0
            row.append(f"{statistics.mean(d):+.3f} % ({sum(x > 0 for x in d)}/{len(d)}, {p:.3f}) | {gens:.0f}" if d else "- | -")
        base = statistics.mean(R[(g, s)][BASE]["P"] for s in seeds)
        bg = statistics.median(R[(g, s)][BASE]["gens"] for s in seeds)
        print(f"| {g} | {len(seeds)} | {base:,.0f} | {bg:.0f} | " + " | ".join(row) + " |")
    print()
    for c in CFGS:
        d = pooled[c]
        if not d:
            continue
        hp = holm(pg[c])
        print(f"pooled {c} vs {BASE}: mean {statistics.mean(d):+.3f} %, median {statistics.median(d):+.3f} %, "
              f"wins {sum(x > 0 for x in d)}/{len(d)}, Wilcoxon p = {wil(d):.4g}; Holm per group: "
              + ", ".join(f"{g}={p:.3f}" for g, p in zip(groups, hp)))
    print("\npolish details (median over runs):")
    for c in CFGS:
        for g in groups:
            runs = [R[k][c] for k in R if k[0] == g and c in R[k]]
            fin = [float(x[4]) for r in runs for x in r["pol"] if x[1] == "final"]
            per = [float(x[4]) for r in runs for x in r["pol"] if x[1] == "periodic"]
            secs = [sum(float(x[5]) for x in r["pol"]) for r in runs]
            # how far the ACO itself got (unpolished best) vs B02 -- feedback effect of P2
            aco = [100 * (r["aco"] - R[k][BASE]["P"]) / R[k][BASE]["P"]
                   for k in R if k[0] == g and c in R[k] and BASE in R[k] for r in [R[k][c]]]
            print(f"  {c} {g}: final polish gain {statistics.median(fin) if fin else float('nan'):+.3f} % (n={len(fin)}), "
                  f"periodic calls/run {len(per) / max(1, len(runs)):.1f} (median gain {statistics.median(per) if per else float('nan'):+.3f} %), "
                  f"polish time/run {statistics.median(secs) if secs else 0:.1f} s, "
                  f"ACO best before final polish vs {BASE}: {statistics.median(aco) if aco else float('nan'):+.3f} %")
    chk = os.path.join(OUT, "check.txt")
    if os.path.exists(chk):
        L = open(chk).read().splitlines()
        print(f"\ncheck: {len(L)} solutions, feasible=1: {sum('feasible=1' in l for l in L)}, "
              f"match=True: {sum('match=True' in l for l in L)}")


if __name__ == "__main__":
    main()
