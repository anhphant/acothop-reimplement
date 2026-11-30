"""Run on the SSH server. Phase A (equivalence, 60 gens) then phase B (RWT paired, 900 s).
Base and LU runs of the same seed are queued back to back so they run concurrently.
env: NPROC (default 8), SEEDS (default 1..10), PHASES (default AB)"""
import os, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(ROOT, "out")
os.makedirs(OUT, exist_ok=True)
NPROC = int(os.environ.get("NPROC", "8"))
SEEDS = [int(s) for s in os.environ.get("SEEDS", ",".join(map(str, range(1, 11)))).split(",")]
PHASES = os.environ.get("PHASES", "AB")
I85 = os.path.join(ROOT, "instances/pla85900_10_bsc_10_03.thop")
I33 = os.path.join(ROOT, "instances/pla33810_10_bsc_10_03.thop")
I33c = os.path.join(ROOT, "instances/pla33810_10_bsc_10_01.thop")
COMMON = "--ants 10 --time 900 --localsearch 1 --prepack 0 --alpha 1 --beta 2 --rho 0.5"
LU = "--rwt-a 1.00 --rwt-b 1.10 --rwt-cap 1"

jobs = []
if "A" in PHASES:
    for name, inst, s in (("p85s1", I85, 1), ("p33s2", I33, 2), ("p33cs3", I33c, 3)):
        for exe, v in (("fpoff", "off"), ("allv", "ver"), ("rwt", "on")):
            jobs.append((exe, f"A_{name}_{v}", f"--inputfile {inst} --seed {s} --max-generations 60"))
if "B" in PHASES:
    for s in SEEDS:
        for inst, ip in (("p85", I85), ("p33", I33)):
            jobs.append(("rwt", f"{inst}_s{s}_base", f"--inputfile {ip} --seed {s}"))
            jobs.append(("rwt", f"{inst}_s{s}_LU", f"--inputfile {ip} --seed {s} {LU}"))


def run(job):
    exe, tag, args = job
    o = os.path.join(OUT, tag)
    if os.path.exists(o + ".out") and "Best objective" in open(o + ".out").read():
        return f"skip {tag}"
    cmd = f"ulimit -s unlimited; exec {ROOT}/build/{exe} {args} --outputfile {o}.sol {COMMON} > {o}.out 2> {o}.err"
    t0 = time.time()
    rc = subprocess.call(["bash", "-c", cmd])
    line = f"{tag} exe={exe} rc={rc} wall={time.time() - t0:.1f}s start={time.strftime('%H:%M:%S', time.localtime(t0))}"
    with open(os.path.join(OUT, "summary.txt"), "a") as f:
        f.write(line + "\n")
    return line


print(f"{len(jobs)} jobs, NPROC={NPROC}", flush=True)
with ThreadPoolExecutor(NPROC) as ex:
    for r in ex.map(run, jobs):
        print(r, flush=True)
print("ALL-DONE", flush=True)
