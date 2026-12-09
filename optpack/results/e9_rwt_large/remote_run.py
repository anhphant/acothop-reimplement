"""E9 (docs/experiment_plan.md): comprehensive check of RWT-B on large-scale ThOP instances.

Question: on large instances, does RWT-B (--rwt-adapt 0.02) beat no RWT (--rwt-adapt 0)?
From which instance size on? E2 showed RWT-B hurts on n <= 1000 (downward drift of b_eff over
many incumbent updates); E1 only covered pla33810/pla85900, k = 10, mostly capacity class 10.

Instances (full factorial, 180): TSP {d2103, pla7397, d15112, pla33810, pla85900}
  x KP {bsc, unc, usw} x items/city k {01, 10} x capacity class {01, 05, 10} x time class {01, 03}
Configs (only difference: the RWT flag):
  rwt0  --rwt-adapt 0
  B02   --rwt-adapt 0.02
Budget 900 s per run (GECCO plan, large set). Seeds 1-5 by default.
Job order is seed-major: seed 1 on all instances first, then seed 2, ... so stopping early still
leaves a balanced design. Both configs of one (instance, seed) are queued back to back, so they
run concurrently under the same machine load.
Afterwards every .sol is checked with thop_check.py -> out/check.txt; best .sol per instance -> best_sol/.
env: NPROC (12), TL (900), SEEDS (1-5), ONLY (comma list of instance-name prefixes), BIN, INST_DIR,
BASH_EXE / PY_EXE (Windows smoke tests)."""
import os, re, shutil, subprocess, time
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(ROOT, "out")
BEST = os.path.join(ROOT, "best_sol")
os.makedirs(OUT, exist_ok=True)
os.makedirs(BEST, exist_ok=True)
NPROC = int(os.environ.get("NPROC", "12"))
TL = os.environ.get("TL", "900")
SEEDS = [int(s) for s in os.environ.get("SEEDS", "1,2,3,4,5").split(",")]
BIN = os.environ.get("BIN", os.path.join(ROOT, "build", "e9bin"))
INST_DIR = os.environ.get("INST_DIR", os.path.join(ROOT, "instances"))
BASH = os.environ.get("BASH_EXE", "bash")
PY = os.environ.get("PY_EXE", "python3")
COMMON = (f"--ants 10 --time {TL} --localsearch 1 --prepack 0 --alpha 1 --beta 2 --rho 0.5 "
          "--nnants 20 --nnls 20")

TSPS = ["pla85900", "pla33810", "d15112", "pla7397", "d2103"]   # largest first (load balance)
KPS = ["bsc", "unc", "usw"]
KS = ["01", "10"]
CAPS = ["01", "05", "10"]
TTS = ["01", "03"]
CFGS = [("rwt0", "--rwt-adapt 0"), ("B02", "--rwt-adapt 0.02")]

INSTANCES = [f"{t}_{k}_{kp}_{c}_{tt}" for t in TSPS for k in KS for kp in KPS for c in CAPS for tt in TTS]
ONLY = [g for g in os.environ.get("ONLY", "").split(",") if g]
if ONLY:
    INSTANCES = [n for n in INSTANCES if any(n.startswith(g) for g in ONLY)]


def inst(n):
    sub = n.split("_")[0] + "-thop"          # instances/<tsp>-thop/<name>.thop
    p = os.path.join(INST_DIR, sub, n + ".thop")
    return p if os.path.exists(p) else os.path.join(INST_DIR, n + ".thop")


jobs = []
for s in SEEDS:
    for name in INSTANCES:
        for c, extra in CFGS:
            jobs.append((f"{name}_s{s}_{c}", name, f"--inputfile {inst(name)} --seed {s} {extra}"))


def done(tag):
    p = os.path.join(OUT, tag + ".out")
    return os.path.exists(p) and "Best objective" in open(p, errors="replace").read()


def run(job):
    tag, _, args = job
    if done(tag):
        return f"skip {tag}"
    o = os.path.join(OUT, tag)
    cmd = f"ulimit -s unlimited 2>/dev/null; exec {BIN} {args} --outputfile {o}.sol {COMMON} > {o}.out 2> {o}.err"
    t0 = time.time()
    rc = subprocess.call([BASH, "-c", cmd.replace("\\", "/")])
    # stderr carries per-generation [prof] lines (large); keep only the RWT trace
    e = o + ".err"
    if os.path.exists(e):
        with open(e, errors="replace") as f:
            keep = [l for l in f if l.startswith("[rwt-upd]")]
        with open(e, "w") as f:
            f.writelines(keep)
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


if __name__ == "__main__":
    print(f"{len(jobs)} jobs ({len(INSTANCES)} instances x {len(SEEDS)} seeds x {len(CFGS)} configs), "
          f"NPROC={NPROC}, TL={TL}", flush=True)
    with ThreadPoolExecutor(NPROC) as ex:
        for r in ex.map(run, jobs):
            print(r, flush=True)
    print("RUNS-DONE", flush=True)
    best = {}
    with ThreadPoolExecutor(min(NPROC, 6)) as ex, open(os.path.join(OUT, "check.txt"), "w") as f:
        for tag, name, profit, feas in ex.map(check, jobs):
            p = os.path.join(OUT, tag + ".out")
            o = open(p, errors="replace").read() if os.path.exists(p) else ""
            b = re.search(r"Best objective: ([\d.]+)", o)
            rep = int(float(b.group(1))) if b else None
            f.write(f"{tag} {name} checker_profit={profit} solver_profit={rep} feasible={feas} "
                    f"match={profit is not None and profit == rep}\n")
            if profit is not None and feas == "1" and profit == rep and profit > best.get(name, (-1, ""))[0]:
                best[name] = (profit, tag)
    for name, (profit, tag) in best.items():
        shutil.copy(os.path.join(OUT, tag + ".sol"), os.path.join(BEST, f"{name}__{tag}.sol"))
    print("ALL-DONE", flush=True)
