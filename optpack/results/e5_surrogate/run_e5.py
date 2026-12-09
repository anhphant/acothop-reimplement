"""E5: surrogate ranking of ants (docs/experiment_plan.md, E5).

Runs build/optv2_topk.exe (opt-ver-2 built with -DTOPK_PROBE) for GENS generations.
Per ant and generation the probe logs the full pack profit (post) and the surrogate
profit (apx = same greedy pass, same theta/delta/gamma, items that need the exact
suffix sweep are rejected) plus both pack times. analyze_e5.py reads the [topk] lines.
Usage (from optpack/): python results/e5_surrogate/run_e5.py [NPROC]
env: GENS (60), SEEDS (1,2,3)
"""
import os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.abspath(__file__))
OPT = os.path.abspath(os.path.join(ROOT, "..", ".."))
BIN = os.path.join(OPT, "build", "optv2_topk.exe" if os.name == "nt" else "optv2_topk")
INST = {
    "p85bsc03": os.path.join(OPT, "..", "instances", "pla85900-thop", "pla85900_10_bsc_10_03.thop"),
    "p33unc03": os.path.join(OPT, "..", "instances", "pla33810-thop", "pla33810_10_unc_10_03.thop"),
}
GENS = int(os.environ.get("GENS", "60"))
SEEDS = [int(s) for s in os.environ.get("SEEDS", "1,2,3").split(",")]
NPROC = int(sys.argv[1]) if len(sys.argv) > 1 else 3
COMMON = ("--ants 10 --alpha 1 --beta 2 --rho 0.5 --localsearch 1 --nnants 20 --nnls 20 "
          "--prepack 0 --time 100000").split()
OUT = os.path.join(ROOT, "out")
os.makedirs(OUT, exist_ok=True)


def run(job):
    tag, seed = job
    base = os.path.join(OUT, f"{tag}_s{seed}")
    cmd = [BIN, "--inputfile", INST[tag], "--outputfile", base + ".sol", "--seed", str(seed),
           "--max-generations", str(GENS)] + COMMON
    with open(base + ".out", "w") as fo, open(base + ".err", "w") as fe:
        rc = subprocess.call(cmd, stdout=fo, stderr=fe)
    print(f"{tag} s{seed} rc={rc}", flush=True)
    return rc


jobs = [(t, s) for t in INST for s in SEEDS]
with ThreadPoolExecutor(NPROC) as ex:
    rcs = list(ex.map(run, jobs))
sys.exit(0 if all(r == 0 for r in rcs) else 1)
