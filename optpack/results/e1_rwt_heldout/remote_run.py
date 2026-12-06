"""E1 (docs/experiment_plan.md): RWT-B on held-out instances + delta sweep. 900 s, 10 paired seeds.
  E1a: pla85900_10_{bsc,unc,usw}_10_{01,02}   (never used while developing RWT)
  E1b: pla85900_10_bsc_10_03, pla33810_10_unc_10_03 (development groups; only used to pick delta)
Configs: base (--rwt-adapt 0), B.02, B.03, B.05 (B.05 = current default).
All configs of one (instance, seed) are queued back to back so they run concurrently (NPROC multiple of 4).
After the runs, every .sol is checked with thop_check.py -> out/check.txt, and the best .sol per instance
is copied to best_sol/. env: NPROC (default 12), TL (900), SEEDS (1-10)."""
import os, re, shutil, subprocess, time
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(ROOT, "out")
BEST = os.path.join(ROOT, "best_sol")
os.makedirs(OUT, exist_ok=True)
os.makedirs(BEST, exist_ok=True)
NPROC = int(os.environ.get("NPROC", "12"))
TL = os.environ.get("TL", "900")
SEEDS = [int(s) for s in os.environ.get("SEEDS", ",".join(map(str, range(1, 11)))).split(",")]
BIN = os.path.join(ROOT, "build", "e1bin")
BASH = os.environ.get("BASH_EXE", "bash")       # override for local smoke tests (Windows)
PY = os.environ.get("PY_EXE", "python3")
COMMON = (f"--ants 10 --time {TL} --localsearch 1 --prepack 0 --alpha 1 --beta 2 --rho 0.5 "
          "--nnants 20 --nnls 20")
inst = lambda n: os.path.join(ROOT, "instances", n + ".thop")

CFGS = [("base", "--rwt-adapt 0"), ("B02", "--rwt-adapt 0.02"),
        ("B03", "--rwt-adapt 0.03"), ("B05", "--rwt-adapt 0.05")]
E1A = [(f"p85{k}{s}", f"pla85900_10_{k}_10_{s}") for s in ("01", "02") for k in ("bsc", "unc", "usw")]
E1B = [("p85bsc03", "pla85900_10_bsc_10_03"), ("p33unc03", "pla33810_10_unc_10_03")]

ONLY = [g for g in os.environ.get("ONLY", "").split(",") if g]      # smoke tests: restrict to these prefixes
if ONLY:
    E1A = [g for g in E1A if g[0] in ONLY]; E1B = [g for g in E1B if g[0] in ONLY]
jobs = []
for groups in (E1A, E1B):                 # E1a first: it is the priority if the server must be stopped
    for s in SEEDS:
        for pre, name in groups:
            for c, extra in CFGS:
                jobs.append((f"{pre}_s{s}_{c}", name, f"--inputfile {inst(name)} --seed {s} {extra}"))


def run(job):
    tag, _, args = job
    o = os.path.join(OUT, tag)
    if os.path.exists(o + ".out") and "Best objective" in open(o + ".out").read():
        return f"skip {tag}"
    cmd = f"ulimit -s unlimited; exec {BIN} {args} --outputfile {o}.sol {COMMON} > {o}.out 2> {o}.err"
    t0 = time.time()
    rc = subprocess.call([BASH, "-c", cmd.replace("\\", "/")])
    line = f"{tag} rc={rc} wall={time.time() - t0:.1f}s start={time.strftime('%H:%M:%S', time.localtime(t0))}"
    with open(os.path.join(OUT, "summary.txt"), "a") as f:
        f.write(line + "\n")
    return line


def check(job):
    tag, name, _ = job
    o = os.path.join(OUT, tag)
    if not os.path.exists(o + ".sol"):
        return tag, name, None, "missing-sol"
    r = subprocess.run([PY, os.path.join(ROOT, "verification", "thop_check.py"), inst(name), o + ".sol"],
                       capture_output=True, text=True)
    m = re.search(r"profit=(\d+)", r.stdout)
    feas = re.search(r"feasible=(\S+)", r.stdout)
    return tag, name, int(m.group(1)) if m else None, (feas.group(1) if feas else "ERR " + r.stderr[-200:])


print(f"{len(jobs)} jobs, NPROC={NPROC}, TL={TL}", flush=True)
with ThreadPoolExecutor(NPROC) as ex:
    for r in ex.map(run, jobs):
        print(r, flush=True)
print("RUNS-DONE", flush=True)

best = {}
with ThreadPoolExecutor(NPROC) as ex, open(os.path.join(OUT, "check.txt"), "w") as f:
    for tag, name, profit, feas in ex.map(check, jobs):
        o = open(os.path.join(OUT, tag + ".out")).read() if os.path.exists(os.path.join(OUT, tag + ".out")) else ""
        b = re.search(r"Best objective: ([\d.]+)", o)
        rep = int(float(b.group(1))) if b else None
        f.write(f"{tag} {name} checker_profit={profit} solver_profit={rep} feasible={feas} "
                f"match={profit is not None and profit == rep}\n")
        if profit is not None and feas == "1" and profit == rep and profit > best.get(name, (-1, ""))[0]:
            best[name] = (profit, tag)
for name, (profit, tag) in best.items():
    shutil.copy(os.path.join(OUT, tag + ".sol"), os.path.join(BEST, f"{name}__{tag}.sol"))
print("ALL-DONE", flush=True)
