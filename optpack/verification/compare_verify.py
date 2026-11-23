"""Compare two fixed-tour harness decision traces (carried over from verification)."""
import csv
import sys
from pathlib import Path

root = Path(__file__).resolve().parent


def load(name, suffix="decisions"):
    with (root / f"{name}.{suffix}.csv").open(newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def compare(a_name, b_name, ignore_score=True):
    a = load(a_name)
    b = load(b_name)
    ka = {(r["tour"], r["attempt"], r["rank"]): r for r in a}
    kb = {(r["tour"], r["attempt"], r["rank"]): r for r in b}
    fields = ["item", "accepted", "reason", "numActive", "weight",
              "profit", "time", "stations"]
    if not ignore_score:
        fields.append("score")
    diffs = []
    for k in sorted(set(ka) | set(kb)):
        ra, rb = ka.get(k), kb.get(k)
        if ra is None or rb is None:
            diffs.append((k, "MISSING_ROW", "", ""))
            continue
        for f in fields:
            va, vb = ra[f], rb[f]
            if f in ("time",) or f == "score":
                try:
                    if abs(float(va) - float(vb)) <= 1e-6 * max(1.0, abs(float(va))):
                        continue
                except ValueError:
                    pass
            if va != vb:
                if (f == "reason" and ra["accepted"] == rb["accepted"]
                        and {va, vb} <= {"3", "5"}):
                    continue  # A1 bound-reject short-circuits an exact time violation
                diffs.append((k, f, va, vb))
    from collections import Counter
    fields_count = Counter(d[1] for d in diffs)
    print(f"{a_name} vs {b_name}: rows={len(a)}/{len(b)} diffs={len(diffs)} "
          f"by_field={dict(fields_count)}")
    for d in diffs[:20]:
        print("  ", d)
    return len(diffs)


if __name__ == "__main__":
    pairs = sys.argv[1:]
    if not pairs:
        pairs = ["VER_C_before VER_C_after_opt", "VER_A VER_C_after_legacy",
                 "VER_C_deg_before VER_C_deg_after"]
    bad = 0
    for p in pairs:
        a, b = p.split()
        bad += compare(a, b)
    sys.exit(1 if bad else 0)
