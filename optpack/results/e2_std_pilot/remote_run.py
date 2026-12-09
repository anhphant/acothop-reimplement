"""E2: standard ThOP benchmark pilot, ACO++ (original code, tuned params) vs opt-ver-2.
See docs/experiment_plan.md, E2.

Instances: 4 TSP (eil51, pr107, a280, dsj1000) x 3 KP types (bsc, unc, usw) x 2 settings
  A = {tsp}_03_{kp}_01_01   (3 items/city, tight capacity, tight time)
  B = {tsp}_10_{kp}_10_03   (10 items/city, loose capacity, loose time)
  -> 24 instances.
Time budget = Chagas & Wagner (benchmark/aco++/run_aco++_experiments.py):
  T = ceil((n - 2) * k / 10) s,  n = number in the TSP name, k = items per city.
Configs:
  acopp  benchmark/aco++ (acothop --mmas --tries 1 + per-(tsp,k,kp) tuned parameters)
  B02    opt-ver-2, --rwt-adapt 0.02 (default chosen in E1c)
  rwt0   opt-ver-2, --rwt-adapt 0     (diagnostic, plan: "try --rwt-adapt 0 on a TSP that loses")
  P2     B02 + --polish 2 --polish-every 100 (E8 winner), reserve/max scaled from E8's 60 s / 30 s of 900 s:
         --polish-reserve T/15 --polish-max T/30
All configs of one (instance, seed) are queued back to back so they run concurrently.
Afterwards every .sol is checked with thop_check.py -> out/check.txt; best .sol per instance -> best_sol/.
env: NPROC (12), SEEDS (1-10), ONLY (comma list of instance-name prefixes), TSCALE (budget multiplier,
smoke tests), BASH_EXE / PY_EXE (local runs on Windows)."""
import math, os, re, shutil, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from acopp_params import PARAMS  # noqa: E402

ROOT = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(ROOT, "out")
BEST = os.path.join(ROOT, "best_sol")
os.makedirs(OUT, exist_ok=True)
os.makedirs(BEST, exist_ok=True)
NPROC = int(os.environ.get("NPROC", "12"))
SEEDS = [int(s) for s in os.environ.get("SEEDS", ",".join(map(str, range(1, 11)))).split(",")]
TSCALE = float(os.environ.get("TSCALE", "1"))
BASH = os.environ.get("BASH_EXE", "bash")
PY = os.environ.get("PY_EXE", "python3")
OPTV2 = os.path.join(ROOT, "build", "optv2")
ACOPP = os.path.join(ROOT, "build", "acothop")
OPTV2_COMMON = "--ants 10 --localsearch 1 --prepack 0 --alpha 1 --beta 2 --rho 0.5 --nnants 20 --nnls 20"
TSPS = ["dsj1000", "a280", "pr107", "eil51"]          # longest budget first (load balance)
KPS = ["bsc", "unc", "usw"]
SETTINGS = [("A", 3, "01", "01"), ("B", 10, "10", "03")]
CFGS = ["acopp", "B02", "rwt0", "P2"]


def budget(tsp, k):
    n = int("".join(c for c in tsp if c.isdigit()))
    return TSCALE * math.ceil((n - 2) * k / 10.0)


INSTANCES = []   # (name, tsp, k, kp, T)
for tsp in TSPS:
    for kp in KPS:
        for _, k, cap, tt in SETTINGS:
            INSTANCES.append((f"{tsp}_{k:02d}_{kp}_{cap}_{tt}", tsp, k, kp, budget(tsp, k)))
ONLY = [g for g in os.environ.get("ONLY", "").split(",") if g]
if ONLY:
    INSTANCES = [x for x in INSTANCES if any(x[0].startswith(g) for g in ONLY)]
inst = lambda n: os.path.join(ROOT, "instances", n + ".thop")


def cmdline(cfg, name, tsp, k, kp, T, seed, o):
    if cfg == "acopp":
        p = " ".join(f"{a} {v.strip()}" for a, v in PARAMS[f"{tsp}_{k:02d}_{kp}"].items())
        return (f"exec {ACOPP} --mmas --tries 1 --seed {seed} --time {T:.1f} --inputfile {inst(name)} "
                f"--outputfile {o}.sol {p} --log > {o}.out 2> {o}.err")
    extra = {"B02": "--rwt-adapt 0.02", "rwt0": "--rwt-adapt 0",
             "P2": f"--rwt-adapt 0.02 --polish 2 --polish-every 100 --polish-reserve {T / 15:.2f} --polish-max {T / 30:.2f}"}[cfg]
    return (f"ulimit -s unlimited; exec {OPTV2} --inputfile {inst(name)} --seed {seed} --time {T:.1f} {extra} "
            f"{OPTV2_COMMON} --outputfile {o}.sol > {o}.out 2> {o}.err")


jobs = []
for name, tsp, k, kp, T in INSTANCES:
    for s in SEEDS:
        for c in CFGS:
            jobs.append((f"{name}_s{s}_{c}", name, c, cmdline(c, name, tsp, k, kp, T, s, os.path.join(OUT, f"{name}_s{s}_{c}"))))


def solver_profit(tag, cfg):
    o = os.path.join(OUT, tag)
    if cfg == "acopp":
        p = o + ".sol.log"
        m = re.findall(r"best\s+(\d+)", open(p).read()) if os.path.exists(p) else []
        return int(m[-1]) if m else None
    p = o + ".out"
    m = re.search(r"Best objective: ([\d.]+)", open(p).read()) if os.path.exists(p) else None
    return int(float(m.group(1))) if m else None


def run(job):
    tag, _, cfg, cmd = job
    if solver_profit(tag, cfg) is not None:
        return f"skip {tag}"
    t0 = time.time()
    rc = subprocess.call([BASH, "-c", cmd.replace("\\", "/")])
    line = f"{tag} rc={rc} wall={time.time() - t0:.1f}s start={time.strftime('%H:%M:%S', time.localtime(t0))}"
    with open(os.path.join(OUT, "summary.txt"), "a") as f:
        f.write(line + "\n")
    return line


def check(job):
    tag, name, cfg, _ = job
    sol = os.path.join(OUT, tag + ".sol")
    if not os.path.exists(sol):
        return tag, name, cfg, None, "missing-sol"
    r = subprocess.run([PY, os.path.join(ROOT, "verification", "thop_check.py"), inst(name), sol],
                       capture_output=True, text=True)
    m = re.search(r"profit=(\d+)", r.stdout)
    feas = re.search(r"feasible=(\S+)", r.stdout)
    return tag, name, cfg, int(m.group(1)) if m else None, (feas.group(1) if feas else "ERR " + r.stderr[-200:])


if __name__ == "__main__":
    cpu = sum(T for *_, T in INSTANCES) * len(SEEDS) * len(CFGS)
    print(f"{len(jobs)} jobs, NPROC={NPROC}, CPU budget {cpu / 3600:.1f} h, "
          f"wall >= {cpu / 3600 / NPROC:.1f} h", flush=True)
    with ThreadPoolExecutor(NPROC) as ex:
        for r in ex.map(run, jobs):
            print(r, flush=True)
    print("RUNS-DONE", flush=True)
    best = {}
    with ThreadPoolExecutor(NPROC) as ex, open(os.path.join(OUT, "check.txt"), "w") as f:
        for tag, name, cfg, profit, feas in ex.map(check, jobs):
            rep = solver_profit(tag, cfg)
            f.write(f"{tag} {name} checker_profit={profit} solver_profit={rep} feasible={feas} "
                    f"match={profit is not None and profit == rep}\n")
            if profit is not None and feas == "1" and profit == rep and profit > best.get(name, (-1, ""))[0]:
                best[name] = (profit, tag)
    for name, (profit, tag) in best.items():
        shutil.copy(os.path.join(OUT, tag + ".sol"), os.path.join(BEST, f"{name}__{tag}.sol"))
    print("ALL-DONE", flush=True)
