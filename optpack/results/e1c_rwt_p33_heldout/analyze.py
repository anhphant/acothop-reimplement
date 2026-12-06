"""E1c analysis (pla33810 held-out; same tables as E1, E1A = the 6 p33 groups). usage: python analyze.py [out_dir]   (default: ./out)
Per group: each B variant vs base, paired by seed (two-sided Wilcoxon), plus pooled E1a verdict
and the delta choice from E1b. Writes nothing; prints markdown-friendly tables."""
import os, re, sys
import numpy as np
from scipy.stats import wilcoxon

sys.stdout.reconfigure(encoding="utf-8")

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
E1A = [f"p33{k}{s}" for s in ("01", "02") for k in ("bsc", "unc", "usw")]
E1B = []
CFGS = ["B02", "B03", "B05"]
SEEDS = range(1, 11)


def parse(tag):
    p = os.path.join(OUT, tag + ".out")
    if not os.path.exists(p):
        return None
    o = open(p).read()
    b = re.search(r"Best objective: ([\d.]+)", o)
    if not b:
        return None
    g = re.search(r"Generations: (\d+)", o)
    be = re.search(r"b_eff=(\S+) updates", o)
    traj = [(int(x), float(t)) for x, t in re.findall(r"best\s+(\d+),\s+iteration:\s+\d+,\s+time\s+([\d.]+)", o)]
    return dict(best=float(b.group(1)), gens=int(g.group(1)) if g else 0, traj=traj,
                beff=float(be.group(1)) if be else float("nan"))


def at(traj, T):
    v = [b for b, t in traj if t <= T]
    return v[-1] if v else float("nan")


def wil(a, b):
    d = np.asarray(a) - np.asarray(b)
    return wilcoxon(a, b).pvalue if len(d) >= 5 and np.any(d != 0) else float("nan")


def holm(ps):
    ps = np.asarray(ps, float); order = np.argsort(ps); m = len(ps); out = np.empty(m); run = 0.0
    for k, i in enumerate(order):
        run = max(run, min(1.0, (m - k) * ps[i])); out[i] = run
    return out


pooled = {c: ([], []) for c in CFGS}      # E1a pooled (base, cfg)
rows = {c: [] for c in CFGS}
check = {}
cp = os.path.join(OUT, "check.txt")
if os.path.exists(cp):
    for line in open(cp):
        t = line.split()
        check[t[0]] = ("feasible=1" in line) and ("match=True" in line)

print(f"source: {OUT}")
print("\n| Nhóm | base TB | gen base p50 | " + " | ".join(f"{c}: Δ% (thắng, p)" for c in CFGS) + " | b_eff B05 p50 |")
print("|---|---:|---:|" + "---|" * len(CFGS) + "---:|")
for grp in E1A + E1B:
    base = {s: parse(f"{grp}_s{s}_base") for s in SEEDS}
    nb = [v for v in base.values() if v]
    if not nb:
        continue
    cells, beff = [], float("nan")
    for c in CFGS:
        A, B, G = [], [], []
        for s in SEEDS:
            x = parse(f"{grp}_s{s}_{c}")
            if x and base[s]:
                A.append(base[s]["best"]); B.append(x["best"]); G.append(x["beff"])
        if len(A) < 2:
            cells.append(f"n={len(A)}"); continue
        d = 100 * (np.array(B) / np.array(A) - 1)
        p = wil(B, A)
        rows[c].append((grp, d.mean(), p))
        cells.append(f"{d.mean():+.3f} % ({int((d > 0).sum())}/{len(d)}, {p:.3f})")
        if grp in E1A:
            pooled[c][0].extend(A); pooled[c][1].extend(B)
        if c == "B05":
            beff = np.nanmedian(G)
    print(f"| {grp} | {np.mean([v['best'] for v in nb]):,.0f} | {np.median([v['gens'] for v in nb]):.0f} | "
          + " | ".join(cells) + f" | {beff:.3f} |")

print("\nHolm-adjusted p per config (E1a groups):")
for c in CFGS:
    r = [x for x in rows[c] if x[0] in E1A and not np.isnan(x[2])]
    if r:
        adj = holm([x[2] for x in r])
        print(f"  {c}: " + ", ".join(f"{g} {m:+.3f}% p_holm={a:.3f}" for (g, m, _), a in zip(r, adj)))

print("\n=== E1a pooled (B vs base) ===")
for c in CFGS:
    A, B = map(np.array, pooled[c])
    if len(A) < 5:
        continue
    d = 100 * (B / A - 1)
    bad = [g for g, m, p in rows[c] if g in E1A and m < 0 and p < 0.05]
    print(f"{c}: n={len(d)} mean={d.mean():+.3f}% med={np.median(d):+.3f}% wins={int((d > 0).sum())}/{len(d)} "
          f"p={wil(B, A):.4f} sig-worse groups={bad}")

print("\n=== @100 s anytime (B05 vs base, mean Δ%) ===")
for grp in E1A + E1B:
    v = []
    for s in SEEDS:
        a, b = parse(f"{grp}_s{s}_base"), parse(f"{grp}_s{s}_B05")
        if a and b:
            v.append(100 * (at(b["traj"], 100) / at(a["traj"], 100) - 1))
    if v:
        print(f"  {grp}: {np.nanmean(v):+.3f}%")

if check:
    ok = sum(check.values())
    print(f"\nthop_check: {ok}/{len(check)} feasible and profit == solver 'Best objective'")
    bad = [t for t, v in check.items() if not v]
    if bad:
        print("  FAILED:", " ".join(bad))
