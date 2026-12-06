"""E4 step 0 (back-of-envelope): how big is the core pool {j : p_j/w_j >= kappa * rho} built from a best .sol?
rho = min p/w over the picked items (gecco2027_plan C3.2), or a low percentile of it (robust variant).
Reports |core| / nItems (upper bound on the item-count reduction of every pack() call) and the fraction of the
best's picked items that the core would drop (0 by construction for rho = min).
usage (from optpack/): python results/e4_core/core_size_estimate.py"""
import ast, os, sys
import numpy as np

sys.stdout.reconfigure(encoding="utf-8")
HERE = os.path.dirname(os.path.abspath(__file__)); OPT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(OPT, "verification"))
from thop_check import read_instance

INST = os.path.abspath(os.path.join(OPT, "..", "instances"))
GROUP = {"p33b": "pla33810-thop/pla33810_10_bsc_10_03", "p33unc": "pla33810-thop/pla33810_10_unc_10_03",
         "p33usw": "pla33810-thop/pla33810_10_usw_10_03", "p33cap": "pla33810-thop/pla33810_10_bsc_01_03",
         "p85b": "pla85900-thop/pla85900_10_bsc_10_03", "p85unc": "pla85900-thop/pla85900_10_unc_10_03",
         "p85usw": "pla85900-thop/pla85900_10_usw_10_03"}
SOLDIR = os.path.join(OPT, "results", "e3_polish_offline", "best_sol")
KAPPA = (0.5, 0.7, 0.8, 0.9, 1.0)
print("| nhóm | items | picked | picked/items tại station | " + " | ".join(f"core κ={k} (ρ=min)" for k in KAPPA)
      + " | core κ=1 (ρ=P5) | picked bị bỏ (ρ=P5) |")
print("|---|---:|---:|---:|" + "---:|" * len(KAPPA) + "---:|---:|")
for f in sorted(os.listdir(SOLDIR)):
    grp = f.split("_")[0]
    hdr, nodes, items = read_instance(os.path.join(INST, GROUP[grp] + ".thop"))
    lines = [l for l in open(os.path.join(SOLDIR, f)).read().splitlines() if l.strip()]
    cities = set(ast.literal_eval(lines[0])); picked = set(ast.literal_eval(lines[1]))
    r_all = np.array([it[1] / it[2] for it in items])
    r_pk = np.array([it[1] / it[2] for it in items if it[0] in picked])
    at_st = sum(1 for it in items if it[3] in cities)
    rmin, r5 = r_pk.min(), np.percentile(r_pk, 5)
    cells = [f"{100 * (r_all >= k * rmin).mean():.1f} %" for k in KAPPA]
    print(f"| {grp} | {len(items):,} | {len(r_pk):,} | {100 * len(r_pk) / at_st:.1f} % | " + " | ".join(cells)
          + f" | {100 * (r_all >= r5).mean():.1f} % | {100 * (r_pk < r5).mean():.1f} % |", flush=True)
