"""E3 analysis of gain.csv -> markdown tables (stdout)."""
import csv, os, sys
import numpy as np

sys.stdout.reconfigure(encoding="utf-8")
HERE = os.path.dirname(os.path.abspath(__file__))
rows = list(csv.DictReader(open(os.path.join(HERE, "gain.csv"))))
ok = [r for r in rows if not r["error"]]
bad = [r for r in rows if r["error"] or r["feasible"] != "1" or r["match"] != "True"]
print(f"runs: {len(rows)}, errors/infeasible/mismatch: {len(bad)}")
for r in bad:
    print("  BAD:", r["kind"], r["name"], r["cfg"], r["feasible"], r["match"], r["error"][:120])
tdiff = [abs(float(r["T1"]) - float(r["check_time"])) for r in ok if r["check_time"]]
print(f"max |T_tool - T_checker| = {max(tdiff):.6f}")

GORDER = ["p33b", "p33unc", "p33usw", "p33cap", "p85b", "p85unc", "p85usw"]
f = lambda r, k: float(r[k])

print("\n### Gain theo file (config full)\n")
print("| Loại | File | P0 | P1 | gain % | T sau LS vòng 1 (% giảm) | dùng T / maxTime | station a0 → a1 | ΔP từ (i) | ΔP từ (ii) | thời gian (s) |")
print("|---|---|---:|---:|---:|---:|---:|---|---:|---:|---:|")
for kind in ("best", "typical"):
    for g in GORDER:
        for r in sorted([r for r in ok if r["kind"] == kind and r["group"] == g and r["cfg"] == "full"], key=lambda r: r["name"]):
            tls = 100 * (1 - f(r, "T_ls1") / f(r, "T0"))
            print(f"| {kind} | {r['name']} | {int(r['P0']):,} | {int(r['P1']):,} | **{f(r, 'gain'):+.3f}** | {tls:.2f} % | "
                  f"{100 * f(r, 'T1') / f(r, 'maxTime'):.3f} % | {r['a0']} → {r['a1']} | {int(r['dP_items']):,} | {int(r['dP_cities']):,} | {f(r, 'ms') / 1000:.0f} |")

print("\n### Tóm tắt theo nhóm (gain %, trung vị [min, max])\n")
print("| Nhóm | best: full | best: noLS | typical (3 file): full | typical: noLS | phần gain nhờ LS (typical, full − noLS) |")
print("|---|---:|---:|---:|---:|---:|")
allg = {("best", "full"): [], ("best", "noLS"): [], ("typical", "full"): [], ("typical", "noLS"): []}
for g in GORDER:
    cells = []
    for kind in ("best", "typical"):
        for cfg in ("full", "noLS"):
            v = [f(r, "gain") for r in ok if r["kind"] == kind and r["group"] == g and r["cfg"] == cfg]
            allg[(kind, cfg)] += v
            cells.append(f"{np.median(v):+.3f}" + (f" [{min(v):+.2f}, {max(v):+.2f}]" if len(v) > 1 else "") if v else "—")
    tf = [f(r, "gain") for r in ok if r["kind"] == "typical" and r["group"] == g and r["cfg"] == "full"]
    tn = [f(r, "gain") for r in ok if r["kind"] == "typical" and r["group"] == g and r["cfg"] == "noLS"]
    cells.append(f"{np.median(tf) - np.median(tn):+.3f}" if tf and tn else "—")
    print(f"| {g} | " + " | ".join(cells) + " |")

print("\n### Toàn bộ\n")
for (kind, cfg), v in allg.items():
    v = np.array(v)
    if len(v):
        print(f"- {kind}/{cfg}: n={len(v)}, trung vị {np.median(v):+.3f} %, TB {v.mean():+.3f} %, "
              f"file tăng {int((v > 0).sum())}/{len(v)} ({100 * (v > 0).mean():.0f} %), min {v.min():+.3f}, max {v.max():+.3f}")
nonCap = np.array([f(r, "gain") for r in ok if r["cfg"] == "full" and r["group"] != "p33cap"])
print(f"- full, bỏ nhóm cap chặt: n={len(nonCap)}, trung vị {np.median(nonCap):+.3f} %, tăng {int((nonCap > 0).sum())}/{len(nonCap)}")
ms = np.array([f(r, "ms") for r in ok if r["cfg"] == "full"])
print(f"- thời gian polish (full): trung vị {np.median(ms) / 1000:.1f} s, max {ms.max() / 1000:.1f} s")
