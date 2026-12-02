"""Round 3 analysis (run inside out3): generic RWT variants vs base, paired by (group, seed).
Prints a per-group table and an overall verdict per config:
  'generic OK' = no group significantly worse (two-sided Wilcoxon p<0.05 with mean delta<0)."""
import re, os, sys
import numpy as np
from scipy.stats import wilcoxon

GROUPS = ["p85b", "p85unc", "p85usw", "p33b", "p33unc", "p33usw", "p33cap"]
CFGS = ["C", "A", "B", "AB"]


def parse(tag):
    if not os.path.exists(tag + ".out"):
        return None
    o = open(tag + ".out").read()
    b = re.search(r"Best objective: ([\d.]+)", o)
    if not b:
        return None
    g = int(re.search(r"Generations: (\d+)", o).group(1))
    traj = [(int(x), float(t)) for x, _, t in re.findall(r"best\s+(\d+),\s+iteration:\s+(\d+),\s+time\s+([\d.]+)", o)]
    rwt = re.search(r"stop: natural=(\d+) upper=(\d+)", o)
    gen = re.search(r"final theta\*=(\S+) b_eff=(\S+) updates=(\d+)", o)
    return dict(best=float(b.group(1)), gens=g, traj=traj,
                up=(int(rwt.group(2)) / max(1, int(rwt.group(1)) + int(rwt.group(2)))) if rwt else 0.0,
                beff=float(gen.group(2)) if gen else float("nan"))


def at(traj, T):
    v = [b for b, t in traj if t <= T]
    return v[-1] if v else float("nan")


summary = {c: [] for c in CFGS}
for grp in GROUPS:
    base = {s: parse(f"{grp}_s{s}_base") for s in range(1, 11)}
    nb = sum(1 for v in base.values() if v)
    if not nb:
        continue
    print(f"\n=== {grp} === base n={nb} mean={np.mean([v['best'] for v in base.values() if v]):.0f} "
          f"gens p50={np.median([v['gens'] for v in base.values() if v]):.0f}")
    for c in CFGS:
        R = []
        for s in range(1, 11):
            x = parse(f"{grp}_s{s}_{c}")
            if x and base[s]:
                R.append((base[s]["best"], x["best"], x["gens"], x["up"], x["beff"],
                          at(base[s]["traj"], 100), at(x["traj"], 100)))
        if len(R) < 2:
            print(f"  {c:3s} incomplete ({len(R)})")
            continue
        R = np.array(R)
        d = 100 * (R[:, 1] / R[:, 0] - 1)
        d100 = 100 * (R[:, 6] / R[:, 5] - 1)
        p2 = wilcoxon(R[:, 1], R[:, 0]).pvalue if len(R) >= 5 and np.any(d != 0) else float("nan")
        summary[c].append((grp, len(R), d.mean(), p2, int((d > 0).sum())))
        print(f"  {c:3s} n={len(R)} wins={int((d > 0).sum())}/{len(R)} mean={d.mean():+.3f}% med={np.median(d):+.3f}% "
              f"min={d.min():+.2f} max={d.max():+.2f} p2={p2:.4f} | @100s {np.nanmean(d100):+.2f}% | "
              f"gens p50 {np.median(R[:, 2]):.0f} | upper-stop {100 * R[:, 3].mean():.0f}% | b_eff p50 {np.nanmedian(R[:, 4]):.3f}")
        print("      per-seed %:", " ".join(f"{v:+.2f}" for v in d))

print("\n=== verdict (generic = no group significantly worse) ===")
for c in CFGS:
    rows = summary[c]
    if not rows:
        continue
    bad = [g for g, n, m, p, w in rows if m < 0 and p < 0.05]
    good = [g for g, n, m, p, w in rows if m > 0 and p < 0.05]
    print(f"{c:3s} groups={len(rows)} mean-of-means={np.mean([m for _, _, m, _, _ in rows]):+.3f}% "
          f"sig-better={good} sig-worse={bad} -> {'generic OK' if not bad else 'NOT generic'}")
