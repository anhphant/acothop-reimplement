#!/usr/bin/env python3
"""Analyze pla85900_10 summary.csv: esaco vs origin, W/T/L, mean/median gap.

Usage: python scripts/analyze_pla85900.py [SUMMARY_CSV]
"""
import sys
import csv
import statistics
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SUMMARY = Path(sys.argv[1]) if len(sys.argv) > 1 else \
    ROOT / "results" / "pla85900_10_all_900_ssh" / "summary.csv"
OUT = SUMMARY.parent / "gap.csv"


def load():
    rows = {}
    recovered = []
    with open(SUMMARY, newline="") as f:
        for r in csv.DictReader(f):
            if not r["best_objective"]:
                continue
            c = rows.setdefault(r["instance"], {})
            c[r["variant"]] = {
                "obj": float(r["best_objective"]),
                "gen": int(r["generations"]) if r["generations"] else None,
            }
            if r.get("recovered") == "1":
                recovered.append((r["instance"], r["variant"]))
    return rows, recovered


def pct(a, b):
    return (a - b) / b * 100.0 if b else 0.0


def main():
    rows, recovered = load()
    pairs = {c: v for c, v in rows.items() if "esaco" in v and "origin" in v}
    print(f"configs={len(pairs)}  recovered={len(recovered)}")
    gaps, w, t, l = [], 0, 0, 0
    with open(OUT, "w", newline="") as f:
        cw = csv.writer(f)
        cw.writerow(["instance", "esaco_obj", "esaco_gen", "origin_obj", "origin_gen", "gap_pct"])
        for c in sorted(pairs):
            e = pairs[c]["esaco"]["obj"]
            o = pairs[c]["origin"]["obj"]
            g = pct(e, o)
            gaps.append(g)
            w += e > o
            t += e == o
            l += e < o
            cw.writerow([c, f"{e:.0f}", pairs[c]["esaco"]["gen"],
                         f"{o:.0f}", pairs[c]["origin"]["gen"], f"{g:+.4f}"])
    print(f"W/T/L = {w}/{t}/{l}")
    if gaps:
        print(f"mean gap = {statistics.mean(gaps):+.2f}%  median = {statistics.median(gaps):+.2f}%")
        print(f"best = {max(gaps):+.2f}%  worst = {min(gaps):+.2f}%")

    for label, idx in [("relation", 2), ("cap", 3), ("time-factor", 4)]:
        by = defaultdict(list)
        for c in sorted(pairs):
            parts = c.split("_")
            if len(parts) > idx:
                by[parts[idx]].append(pct(pairs[c]["esaco"]["obj"], pairs[c]["origin"]["obj"]))
        print(f"\n== Theo {label} ==")
        for k in sorted(by):
            gs = by[k]
            nw = sum(1 for g in gs if g > 0)
            nt = sum(1 for g in gs if g == 0)
            print(f"  {k:5s}: n={len(gs):3d} mean={statistics.mean(gs):+6.2f}% "
                  f"median={statistics.median(gs):+6.2f}% W/T/L={nw}/{nt}/{len(gs)-nw-nt}")
    gen_e = [pairs[c]["esaco"]["gen"] for c in pairs if pairs[c]["esaco"]["gen"]]
    gen_o = [pairs[c]["origin"]["gen"] for c in pairs if pairs[c]["origin"]["gen"]]
    if gen_e and gen_o:
        print(f"\nGeneration (mean): esaco={statistics.mean(gen_e):.1f} "
              f"origin={statistics.mean(gen_o):.1f}")
    print(f"done -> {OUT}")


if __name__ == "__main__":
    main()
