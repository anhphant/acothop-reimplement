"""E3-diverse: build a stratified instance set and generate one input .sol per instance with opt-ver-2.
For every TSP family (8): KP type {bsc,unc,usw} x capacity {01,05,10} = 9 instances, item factor and
time level rotated over {01,03,05,10} / {01,02,03}; plus capacity 'inf' x 3 KP types where it exists.
Solver: build/regress/cur.exe (current opt-ver-2, default flags), seed 1, short run (--max-generations).
usage (from optpack/): python results/e3_polish_offline/diverse/gen_inputs.py [NPROC]"""
import os, subprocess, sys, json
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
OPT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
ROOT = os.path.abspath(os.path.join(OPT, ".."))
BIN = os.path.join(OPT, "build", "regress", "cur.exe" if os.name == "nt" else "cur")
NPROC = int(sys.argv[1]) if len(sys.argv) > 1 else 6
FAM = [("eil51", "pickitem-opt/instances/eil51-thop", 200), ("pr107", "instances/pr107-thop", 200),
       ("a280", "pickitem-opt/instances/a280-thop", 200), ("dsj1000", "instances/dsj1000-thop", 150),
       ("d2103", "instances/d2103-thop", 100), ("pla7397", "instances/pla7397-thop", 60),
       ("d15112", "instances/d15112-thop", 40), ("pla33810", "instances/pla33810-thop", 25)]
ITEMF, TL = ["01", "03", "05", "10"], ["01", "02", "03"]
COMMON = "--ants 10 --alpha 1 --beta 2 --rho 0.5 --localsearch 1 --nnants 20 --nnls 20 --time 300 --seed 1"
os.makedirs(os.path.join(HERE, "inputs"), exist_ok=True)

insts = []
for fam, d, gens in FAM:
    k = 0
    for kp in ("bsc", "unc", "usw"):
        for cap in ("01", "05", "10"):
            name = f"{fam}_{ITEMF[k % 4]}_{kp}_{cap}_{TL[k % 3]}"
            k += 1
            insts.append((fam, os.path.join(ROOT, d, name + ".thop"), name, gens))
        for itf in ("10", "05", "03", "01"):         # 'inf' instances only exist for some item factors
            inf = f"{fam}_{itf}_{kp}_inf_02"
            if os.path.exists(os.path.join(ROOT, d, inf + ".thop")):
                insts.append((fam, os.path.join(ROOT, d, inf + ".thop"), inf, gens))
                break
missing = [i for i in insts if not os.path.exists(i[1])]
if missing:
    print("missing:", [m[2] for m in missing]); insts = [i for i in insts if os.path.exists(i[1])]
json.dump([dict(family=f, inst=p, name=n) for f, p, n, _ in insts], open(os.path.join(HERE, "instances.json"), "w"), indent=1)


def run(x):
    fam, path, name, gens = x
    sol = os.path.join(HERE, "inputs", name + ".sol")
    if os.path.exists(sol):
        return f"skip {name}"
    cmd = [BIN, "--inputfile", path, "--outputfile", sol, "--max-generations", str(gens)] + COMMON.split()
    r = subprocess.run(cmd, capture_output=True, text=True)
    best = [l for l in r.stdout.splitlines() if l.startswith("Best objective")]
    return f"{name} rc={r.returncode} {best[0] if best else r.stderr[-200:]}"


print(f"{len(insts)} instances, NPROC={NPROC}", flush=True)
with ThreadPoolExecutor(NPROC) as ex:
    for line in ex.map(run, insts):
        print(line, flush=True)
