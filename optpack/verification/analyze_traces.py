import csv
from pathlib import Path

root = Path(__file__).resolve().parent


def load(name, suffix):
    with (root / f"{name}.{suffix}.csv").open(newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def keyed(rows, keys):
    return {tuple(r[k] for k in keys): r for r in rows}


def classify(a, b):
    if not a or not b:
        return "MISSING_ROW"
    if a["item"] != b["item"]:
        return "SCORE_ORDERING_OR_TIE"
    try:
        sa, sb = float(a["score"]), float(b["score"])
        if abs(sa - sb) > 1e-9 * max(1.0, abs(sa), abs(sb)):
            return "SCORE_NUMERICAL"
    except Exception:
        pass
    for f, label in [("accepted", "FEASIBILITY_DECISION"),
                     ("reason", "FEASIBILITY_DECISION"),
                     ("stations", "CACHE_INCONSISTENCY")]:
        if a[f] != b[f]:
            return label
    for f, label in [("weight", "ACCUMULATOR_DIFF"),
                     ("profit", "ACCUMULATOR_DIFF"),
                     ("time", "TIME_DIFF")]:
        try:
            if abs(float(a[f]) - float(b[f])) > 1e-6 * max(1.0, abs(float(a[f]))):
                return label
        except Exception:
            if a[f] != b[f]:
                return label
    return "NONE"


baseline = {s: load("A_trace", s) for s in ("attempts", "decisions", "oracle", "summary")}
configs = ["B_trace2", "ABL_log2", "ABL_sparse2", "ABL_edge2",
           "ABL_csr2", "ABL_all2", "C_trace2"]

out = root / "packing_decision_diff.csv"
with out.open("w", newline="", encoding="utf-8") as f:
    w = csv.writer(f)
    w.writerow(["config", "tour", "attempt", "rank", "baseline_item", "candidate_item",
                "baseline_score", "candidate_score", "baseline_accepted",
                "candidate_accepted", "baseline_reason", "candidate_reason",
                "classification", "decisionChanged"])
    for cfg in configs:
        cur = load(cfg, "decisions")
        bmap = keyed(baseline["decisions"], ("tour", "attempt", "rank"))
        cmap = keyed(cur, ("tour", "attempt", "rank"))
        counts, decisions_changed = {}, 0
        for k in sorted(set(bmap) | set(cmap)):
            c = classify(bmap.get(k), cmap.get(k))
            counts[c] = counts.get(c, 0) + 1
            a, b = bmap.get(k, {}), cmap.get(k, {})
            changed = (a.get("item", "") != b.get("item", "") or
                       a.get("accepted", "") != b.get("accepted", "") or
                       a.get("reason", "") != b.get("reason", "") or
                       a.get("stations", "") != b.get("stations", ""))
            if changed:
                decisions_changed += 1
            if c != "NONE":
                w.writerow([cfg, k[0], k[1], k[2],
                            a.get("item", ""), b.get("item", ""),
                            a.get("score", ""), b.get("score", ""),
                            a.get("accepted", ""), b.get("accepted", ""),
                            a.get("reason", ""), b.get("reason", ""),
                            c, int(changed)])
        print(f"{cfg:12s} decisions={len(cur):4d} decisionChanged={decisions_changed} " +
              " ".join(f"{k}={v}" for k, v in sorted(counts.items())))

# RNG sequence comparison
for cfg in configs:
    a = load("A_trace", "attempts")
    b = load(cfg, "attempts")
    same = len(a) == len(b) and all(
        all(x[k] == y[k] for k in ("attempt", "theta", "delta", "gamma"))
        for x, y in zip(a, b))
    print(f"{cfg:12s} RNG_sequence_identical={same}")

# Pruning oracle: normal-coordinate sweep and degenerate (triangle-inequality) case.
all_oracle = []
for cfg, name in [("PRUNE_normal_90", "normal_mt90"),
                  ("PRUNE_normal_sweep", "normal_mt200"),
                  ("PRUNE_sweep", "degenerate_mt8")]:
    for r in load(cfg, "oracle"):
        all_oracle.append((name, r))
with (root / "pruning_violations.csv").open("w", newline="", encoding="utf-8") as f:
    w = csv.writer(f)
    w.writerow(["config", "tour", "attempt", "item", "lowerBound", "slack",
                "oracleTime", "predictedReject", "oracleFeasible", "verdict"])
    for name, r in all_oracle:
        fp = r["predictedReject"] == "1" and r["oracleFeasible"] == "1"
        w.writerow([name, r["tour"], r["attempt"], r["item"], r["lowerBound"],
                    r["slack"], r["oracleTime"], r["predictedReject"],
                    r["oracleFeasible"], "FALSE_PRUNE" if fp else "OK"])
for name in ("normal_mt90", "normal_mt200", "degenerate_mt8"):
    rows = [r for c, r in all_oracle if c == name]
    pruned = sum(1 for r in rows if r["predictedReject"] == "1")
    fp = sum(1 for r in rows if r["predictedReject"] == "1" and r["oracleFeasible"] == "1")
    print(f"prune[{name}] checks={len(rows)} pruned={pruned} false_prunes={fp}")
