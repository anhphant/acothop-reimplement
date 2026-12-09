"""E5 analysis: does a surrogate rank the ants of a generation like the full pack?

Reads out/*.err ([topk] lines + 'generation N start' timestamps).
Surrogates compared against the full post-LS pack profit ('post'):
  apx   greedy pass, same theta/delta/gamma, items needing the exact sweep rejected
  -len  post-LS tour length (shorter = better), zero cost
  n     post-LS tour size (more cities = better), zero cost
Per generation: is the true best ant in the surrogate's top-2 (ties counted against
the surrogate), Spearman(surrogate, post), and the profit lost by fully packing only
the surrogate top-2. Cost: pack time if every ant gets the surrogate and only the
top-2 get the full pack, compared with packing every ant fully.
GO (plan): top-1 in surrogate top-2 in >= 95 % of generations and Spearman >= 0.8.
Usage: python analyze_e5.py [out_dir]
"""
import glob, os, re, statistics, sys
from collections import defaultdict

OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
TOPK = re.compile(r"\[topk\] it=(\d+) ant=(\d+) .*?post_len=(-?\d+) post_n=(\d+) post=(\S+) apx=(-?\d+) "
                  r"apx_ms=(\S+) full_ms=(\S+)")
GEN = re.compile(r"^\[(\d+\.\d+)s\] aco: generation (\d+) start")


def ranks(v):
    order = sorted(range(len(v)), key=lambda i: v[i])
    r = [0.0] * len(v)
    i = 0
    while i < len(order):
        j = i
        while j + 1 < len(order) and v[order[j + 1]] == v[order[i]]:
            j += 1
        for k in range(i, j + 1):
            r[order[k]] = (i + j) / 2.0 + 1
        i = j + 1
    return r


def spearman(a, b):
    ra, rb = ranks(a), ranks(b)
    ma, mb = statistics.mean(ra), statistics.mean(rb)
    num = sum((x - ma) * (y - mb) for x, y in zip(ra, rb))
    den = (sum((x - ma) ** 2 for x in ra) * sum((y - mb) ** 2 for y in rb)) ** 0.5
    return num / den if den else float("nan")


def load(path):
    gens = defaultdict(list)
    starts = {}
    with open(path, errors="replace") as f:
        for line in f:
            m = TOPK.search(line)
            if m:
                it, a, ln, n, post, apx, ams, fms = m.groups()
                post = float(post)
                if post == float("-inf") or int(n) == 0:
                    continue
                gens[int(it)].append(dict(ant=int(a), len=int(ln), n=int(n), post=post, apx=float(apx),
                                          apx_ms=float(ams), full_ms=float(fms)))
                continue
            m = GEN.match(line)
            if m:
                starts[int(m.group(2))] = float(m.group(1))
    return gens, starts


SURR = {"apx": lambda r: r["apx"], "-len": lambda r: -r["len"], "n": lambda r: r["n"]}


def gen_metrics(rows):
    post = [r["post"] for r in rows]
    best = max(range(len(rows)), key=lambda i: post[i])
    res = {}
    for name, f in SURR.items():
        s = [f(r) for r in rows]
        # pessimistic rank of the true best: 1 + #others with surrogate >= its value
        rank = 1 + sum(1 for i in range(len(rows)) if i != best and s[i] >= s[best])
        top2 = sorted(range(len(rows)), key=lambda i: -s[i])[:2]
        loss = (post[best] - max(post[i] for i in top2)) / post[best] if post[best] > 0 else 0.0
        res[name] = dict(hit2=rank <= 2, hit1=rank == 1, rho=spearman(s, post), loss=loss)
    # cost model for apx: surrogate for every ant + full pack for the apx top-2
    s = [r["apx"] for r in rows]
    top2 = sorted(range(len(rows)), key=lambda i: -s[i])[:2]
    full_all = sum(r["full_ms"] for r in rows)
    apx_all = sum(r["apx_ms"] for r in rows)
    res["cost"] = dict(full_all=full_all, apx_all=apx_all,
                       new_apx=apx_all + sum(rows[i]["full_ms"] for i in top2),
                       new_free=sum(rows[i]["full_ms"] for i in top2),
                       apx_exact=sum(1 for r in rows if r["apx"] == r["post"]), ants=len(rows))
    return res


def summarize(label, per_gen):
    if not per_gen:
        return
    print(f"\n### {label}  ({len(per_gen)} generations)\n")
    print("| surrogate | best in top-2 | best = top-1 | Spearman median | Spearman mean | profit lost (top-2), mean / max |")
    print("|---|---:|---:|---:|---:|---:|")
    for name in SURR:
        g = [m[name] for m in per_gen]
        rhos = [x["rho"] for x in g if x["rho"] == x["rho"]]
        print(f"| {name} | {100 * sum(x['hit2'] for x in g) / len(g):.1f} % | {100 * sum(x['hit1'] for x in g) / len(g):.1f} % "
              f"| {statistics.median(rhos):.3f} | {statistics.mean(rhos):.3f} "
              f"| {100 * statistics.mean(x['loss'] for x in g):.4f} % / {100 * max(x['loss'] for x in g):.4f} % |")
    c = [m["cost"] for m in per_gen]
    fa, aa = sum(x["full_all"] for x in c), sum(x["apx_all"] for x in c)
    na, nf = sum(x["new_apx"] for x in c), sum(x["new_free"] for x in c)
    ex = sum(x["apx_exact"] for x in c) / sum(x["ants"] for x in c)
    print(f"\npack time per generation: full {fa / len(c):.1f} ms, apx {aa / len(c):.1f} ms (apx/full = {aa / fa:.3f}); "
          f"apx profit == full profit for {100 * ex:.1f} % of ants")
    print(f"pack time if apx for all + full for apx top-2: {na / fa:.3f} x of today; "
          f"zero-cost surrogate + full for top-2: {nf / fa:.3f} x")


def main():
    files = sorted(glob.glob(os.path.join(OUT, "*.err")))
    by_inst = defaultdict(list)
    for p in files:
        tag = os.path.basename(p).rsplit("_s", 1)[0]
        gens, starts = load(p)
        last = max(gens) if gens else 0
        # generation wall time without the probe's own surrogate pack
        dur = []
        for g in sorted(gens):
            if g in starts and g + 1 in starts:
                dur.append(starts[g + 1] - starts[g] - sum(r["apx_ms"] for r in gens[g]) / 1000.0)
        pack = [sum(r["full_ms"] for r in gens[g]) / 1000.0 for g in sorted(gens) if g + 1 in starts]
        share = sum(pack) / sum(dur) if dur else float("nan")
        print(f"{os.path.basename(p)}: {len(gens)} generations, gen time median {statistics.median(dur) if dur else float('nan'):.2f} s, "
              f"full pack share of generation time {100 * share:.1f} %")
        for g in sorted(gens):
            rows = gens[g]
            if len(rows) >= 2:
                by_inst[tag].append((g, last, gen_metrics(rows)))
    for tag, lst in sorted(by_inst.items()):
        summarize(f"{tag}: all generations", [m for _, _, m in lst])
        summarize(f"{tag}: generations 1-20", [m for g, _, m in lst if g <= 20])
        summarize(f"{tag}: last 20 generations", [m for g, last, m in lst if g > last - 20])
    allm = [m for lst in by_inst.values() for _, _, m in lst]
    summarize("ALL instances", allm)


if __name__ == "__main__":
    main()
