"""Round 3: generic (instance-agnostic) RWT variants on 7 instance groups, 10 paired seeds, 900 s.
  base : RWT off
  C    : U-only, all-items r, fixed b = 1.05                      (--rwt-b 1.05)
  A    : U-only, ratio-filtered shadow (theta* from incumbent), b = 1.05   (--rwt-theta 1 --rwt-b 1.05)
  B    : U-only, all-items r (capped load), b = r_end(incumbent) * 1.05 (--rwt-adapt 0.05)
  AB   : A + B                                                    (--rwt-theta 1 --rwt-adapt 0.05)
All configs of one (group, seed) are queued back to back so they run concurrently. env: NPROC (default 10)"""
import os, subprocess, time
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(ROOT, "out3")
os.makedirs(OUT, exist_ok=True)
NPROC = int(os.environ.get("NPROC", "10"))
COMMON = "--ants 10 --time 900 --localsearch 1 --prepack 0 --alpha 1 --beta 2 --rho 0.5"
inst = lambda n: os.path.join(ROOT, "instances", n + ".thop")
CFGS = [("base", ""), ("C", "--rwt-b 1.05"), ("A", "--rwt-theta 1 --rwt-b 1.05"),
        ("B", "--rwt-adapt 0.05"), ("AB", "--rwt-theta 1 --rwt-adapt 0.05")]
GROUPS = [("p85b", "pla85900_10_bsc_10_03"), ("p85unc", "pla85900_10_unc_10_03"),
          ("p85usw", "pla85900_10_usw_10_03"), ("p33b", "pla33810_10_bsc_10_03"),
          ("p33unc", "pla33810_10_unc_10_03"), ("p33usw", "pla33810_10_usw_10_03"),
          ("p33cap", "pla33810_10_bsc_01_03")]
jobs = []
for s in range(1, 11):
    for pre, name in GROUPS:
        for c, extra in CFGS:
            jobs.append((f"{pre}_s{s}_{c}", f"--inputfile {inst(name)} --seed {s} {extra}"))


def run(job):
    tag, args = job
    o = os.path.join(OUT, tag)
    if os.path.exists(o + ".out") and "Best objective" in open(o + ".out").read():
        return f"skip {tag}"
    cmd = f"ulimit -s unlimited; exec {ROOT}/build/rwtgen {args} --outputfile {o}.sol {COMMON} > {o}.out 2> {o}.err"
    t0 = time.time()
    rc = subprocess.call(["bash", "-c", cmd])
    line = f"{tag} rc={rc} wall={time.time() - t0:.1f}s start={time.strftime('%H:%M:%S', time.localtime(t0))}"
    with open(os.path.join(OUT, "summary.txt"), "a") as f:
        f.write(line + "\n")
    return line


print(f"{len(jobs)} jobs, NPROC={NPROC}", flush=True)
with ThreadPoolExecutor(NPROC) as ex:
    for r in ex.map(run, jobs):
        print(r, flush=True)
print("ALL-DONE", flush=True)
