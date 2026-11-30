"""Phase A: equivalence (md5 / trajectory / verify counters).
Phase B/C: paired RWT-LU vs baseline, 900 s, Wilcoxon signed-rank."""
import glob, hashlib, os, re
import numpy as np
from scipy.stats import wilcoxon


def md5(p):
    return hashlib.md5(open(p, "rb").read()).hexdigest()[:12] if os.path.exists(p) else "-"


def parse(tag):
    o = open(tag + ".out").read()
    traj = [(int(b), int(i), float(t)) for b, i, t in
            re.findall(r"best\s+(\d+),\s+iteration:\s+(\d+),\s+time\s+([\d.]+)", o)]
    g = re.search(r"Generations: (\d+)", o)
    b = re.search(r"Best objective: ([\d.]+)", o)
    lines = [l for l in o.splitlines() if l.startswith(("[fp] verify", "[sh] verify", "[fp] pack() calls", "[rwt]"))]
    return traj, int(g.group(1)) if g else None, float(b.group(1)) if b else None, lines


print("=== Phase A: equivalence (60 gens) ===")
for case in ("p85s1", "p33s2", "p33cs3"):
    tags = [f"A_{case}_{v}" for v in ("off", "ver", "on")]
    if not all(os.path.exists(t + ".out") for t in tags):
        print(case, "incomplete"); continue
    P = {t: parse(t) for t in tags}
    ref = {i: b for b, i, _ in P[tags[0]][0]}
    for t in tags:
        tr, g, b, lines = P[t]
        d = {i: bb for bb, i, _ in tr}
        mism = sum(1 for i in set(d) | set(ref) if d.get(i) != ref.get(i))
        print(f"{t:14s} gens={g} best={b:.0f} md5={md5(t + '.sol')} traj_mismatch_vs_off={mism}")
        for l in lines:
            print("    ", l)

for inst in ("p85", "p33"):
    print(f"\n=== {inst}: RWT-LU(1.00,1.10) vs baseline, 900 s ===")
    rows = []
    for s in range(1, 11):
        tb, tl = f"{inst}_s{s}_base", f"{inst}_s{s}_LU"
        if not (os.path.exists(tb + ".out") and os.path.exists(tl + ".out")):
            continue
        pb, pl = parse(tb), parse(tl)
        if pb[2] is None or pl[2] is None:
            continue

        def at(traj, T):
            v = [b for b, _, t in traj if t <= T]
            return v[-1] if v else float("nan")
        rows.append((s, pb[2], pl[2], pb[1], pl[1],
                     [at(pb[0], T) for T in (100, 300, 600)], [at(pl[0], T) for T in (100, 300, 600)]))
        print(f"seed {s}: base {pb[2]:.0f} ({pb[1]} gens)  LU {pl[2]:.0f} ({pl[1]} gens)  "
              f"delta {100 * (pl[2] / pb[2] - 1):+.3f} %   anytime100/300/600 delta "
              + " ".join(f"{100 * (l / b - 1):+.2f}" for b, l in zip(rows[-1][5], rows[-1][6])))
    if len(rows) >= 2:
        b = np.array([r[1] for r in rows]); l = np.array([r[2] for r in rows])
        d = 100 * (l / b - 1)
        print(f"n={len(rows)} wins={int((d > 0).sum())}/{len(rows)} mean delta={d.mean():+.3f} % "
              f"median={np.median(d):+.3f} % min={d.min():+.3f} % max={d.max():+.3f} %")
        if len(rows) >= 5:
            print("Wilcoxon signed-rank (two-sided): p =", round(wilcoxon(l, b).pvalue, 4),
                  "| one-sided LU > base: p =", round(wilcoxon(l, b, alternative="greater").pvalue, 4))
        print("mean of paired d / sd:", round(d.mean() / d.std(ddof=1), 2) if len(rows) > 2 else "-")
