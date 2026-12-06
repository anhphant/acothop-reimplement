"""E3-diverse analysis: correctness invariants + gain breakdown. usage: python analyze_diverse.py"""
import csv, os, sys
import numpy as np

sys.stdout.reconfigure(encoding="utf-8")
HERE = os.path.dirname(os.path.abspath(__file__))
rows = list(csv.DictReader(open(os.path.join(HERE, "diverse.csv"))))
F = lambda r, k: float(r[k])
ok = [r for r in rows if not r["error"]]

print("## Correctness\n")
print(f"- runs: {len(rows)} (instances: {len({r['name'] for r in rows})}), tool errors: {len(rows) - len(ok)}")
for r in rows:
    if r["error"]:
        print(f"  ERROR {r['name']} {r['cfg']}: {r['error'][:150]}")
checks = {
    "input infeasible": [r for r in ok if r["input_feasible"] != "1"],
    "output infeasible (thop_check)": [r for r in ok if r["feasible"] != "1"],
    "profit tool != checker": [r for r in ok if r["match"] != "True"],
    "|T_tool - T_checker| > 1e-6 rel": [r for r in ok if r["check_time"] and abs(F(r, "T1") - F(r, "check_time")) > 1e-6 * max(1, F(r, "T1"))],
    "profit decreased (P1 < P0)": [r for r in ok if int(r["P1"]) < int(r["P0"])],
    "route-LS increased T (T_ls1 > T0)": [r for r in ok if r["cfg"] != "noLS" and F(r, "T_ls1") > F(r, "T0") + 1e-6],
    "SLS_VERIFY: T/load/pos/perm mismatch": [r for r in ok if r["v_checks"] and (int(r["v_badT"]) + int(r["v_badload"]) + int(r["v_badpos"]) + int(r["v_badperm"])) > 0],
    "brute-force: improving move left": [r for r in ok if r["cfg"] == "lsonly_fullnbh" and r["brute_pass"] != "True"],
}
for k, v in checks.items():
    print(f"- {k}: **{len(v)}**" + ("" if not v else "  -> " + ", ".join(f"{r['name']}/{r['cfg']}" for r in v[:10])))
vc = sum(int(r["v_checks"] or 0) for r in ok)
mr = max(float(r["v_maxrel"] or 0) for r in ok)
print(f"- SLS_VERIFY checks in total: {vc:,}, max relative drift {mr:.2e}")
br = [r for r in ok if r["cfg"] == "lsonly_fullnbh"]
print(f"- brute-force local-optimality checks: {len(br)} ({sum(r['brute_pass'] == 'True' for r in br)} PASS)")
for r in br:
    print(f"    {r['name']}: {r['brute']}")

full = [r for r in ok if r["cfg"] == "full"]
nols = {r["name"]: r for r in ok if r["cfg"] == "noLS"}


def tab(key, order=None):
    vals = sorted({r[key] for r in full}, key=(order.index if order else None))
    print(f"\n| {key} | n | gain full: trung vị | TB | min | max | tăng | gain noLS trung vị | T giảm nhờ LS (trung vị) | T/maxTime đầu vào (trung vị) |")
    print("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for v in vals:
        g = np.array([F(r, "gain") for r in full if r[key] == v])
        gn = np.array([F(nols[r["name"]], "gain") for r in full if r[key] == v and r["name"] in nols])
        tl = np.array([100 * (1 - F(r, "T_ls1") / F(r, "T0")) for r in full if r[key] == v])
        tu = np.array([100 * F(r, "T0") / F(r, "maxTime") for r in full if r[key] == v])
        print(f"| {v} | {len(g)} | **{np.median(g):+.3f}** | {g.mean():+.3f} | {g.min():+.3f} | {g.max():+.3f} | "
              f"{int((g > 1e-9).sum())}/{len(g)} | {np.median(gn):+.3f} | {np.median(tl):.2f} % | {np.median(tu):.2f} % |")


print("\n## Gain (config full) theo từng chiều")
tab("family", ["eil51", "pr107", "a280", "dsj1000", "d2103", "pla7397", "d15112", "pla33810"])
tab("kp")
tab("capf", ["01", "05", "10", "inf"])
tab("itemf")
tab("tl")
g = np.array([F(r, "gain") for r in full])
print(f"\n- Toàn bộ {len(g)} instance: trung vị {np.median(g):+.3f} %, TB {g.mean():+.3f} %, tăng {int((g > 1e-9).sum())}/{len(g)}, "
      f"bằng 0: {int((g <= 1e-9).sum())}")
print("\n### Instance không tăng (gain = 0) hoặc tăng < 0.05 %\n")
for r in sorted(full, key=lambda r: F(r, "gain")):
    if F(r, "gain") < 0.05:
        print(f"- {r['name']}: gain {F(r, 'gain'):+.4f} %, T0/maxTime {100 * F(r, 'T0') / F(r, 'maxTime'):.2f} %, "
              f"W/cap {100 * F(r, 'W1') / F(r, 'cap'):.2f} %, LS giảm T {100 * (1 - F(r, 'T_ls1') / F(r, 'T0')):.2f} %, stations {r['a0']}")
ms = np.array([F(r, "ms") for r in full])
print(f"\n- thời gian polish: trung vị {np.median(ms):.0f} ms, max {ms.max() / 1000:.1f} s")
