"""E8 (docs/experiment_plan.md): 900 s pilot of C1.6, station-route polish inside opt-ver-2.
Groups (plan): pla33810_10_{bsc,unc,usw}_10_03, pla85900_10_bsc_10_03.
Configs (base = RWT-B with delta 0.02, the E1c decision; passed explicitly):
  B02  --rwt-adapt 0.02
  P1   B02 + --polish 1                        (ACO until 900-60 s, then polish the best once)
  P2   B02 + --polish 2 --polish-every 100     (P1 + periodic polish of the global best, deposit on it)
All configs of one (instance, seed) are queued back to back so they run concurrently (NPROC multiple of 3).
Afterwards every .sol is checked with thop_check.py -> out/check.txt; best .sol per instance -> best_sol/.
env: NPROC (12), TL (900), SEEDS (1-10), ONLY (group prefixes), BIN, INST_DIR, BASH_EXE / PY_EXE (Windows)."""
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
BIN = os.environ.get("BIN", os.path.join(ROOT, "build", "e8bin"))
INST_DIR = os.environ.get("INST_DIR", os.path.join(ROOT, "instances"))
BASH = os.environ.get("BASH_EXE", "bash")
PY = os.environ.get("PY_EXE", "python3")
COMMON = (f"--ants 10 --time {TL} --localsearch 1 --prepack 0 --alpha 1 --beta 2 --rho 0.5 "
          "--nnants 20 --nnls 20")


def inst(n):
    sub = n.split("_")[0] + "-thop"          # local layout: instances/pla33810-thop/<name>.thop
    p = os.path.join(INST_DIR, sub, n + ".thop")
    return p if os.path.exists(p) else os.path.join(INST_DIR, n + ".thop")


CFGS = [("B02", "--rwt-adapt 0.02"),
        ("P1", "--rwt-adapt 0.02 --polish 1"),
        ("P2", "--rwt-adapt 0.02 --polish 2 --polish-every 100")]
GROUPS = [("p33bsc03", "pla33810_10_bsc_10_03"), ("p33unc03", "pla33810_10_unc_10_03"),
          ("p33usw03", "pla33810_10_usw_10_03"), ("p85bsc03", "pla85900_10_bsc_10_03")]
ONLY = [g for g in os.environ.get("ONLY", "").split(",") if g]
if ONLY:
    GROUPS = [g for g in GROUPS if g[0] in ONLY]
jobs = []
for s in SEEDS:
    for pre, name in GROUPS:
        for c, extra in CFGS:
            jobs.append((f"{pre}_s{s}_{c}", name, f"--inputfile {inst(name)} --seed {s} {extra}"))


def run(job):
    tag, _, args = job
    o = os.path.join(OUT, tag)
    if os.path.exists(o + ".out") and "Best objective" in open(o + ".out").read():
        return f"skip {tag}"
    cmd = f"ulimit -s unlimited 2>/dev/null; exec {BIN} {args} --outputfile {o}.sol {COMMON} > {o}.out 2> {o}.err"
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


if __name__ == "__main__":
    print(f"{len(jobs)} jobs, NPROC={NPROC}, TL={TL}", flush=True)
    with ThreadPoolExecutor(NPROC) as ex:
        for r in ex.map(run, jobs):
            print(r, flush=True)
    print("RUNS-DONE", flush=True)
    best = {}
    with ThreadPoolExecutor(NPROC) as ex, open(os.path.join(OUT, "check.txt"), "w") as f:
        for tag, name, profit, feas in ex.map(check, jobs):
            p = os.path.join(OUT, tag + ".out")
            o = open(p).read() if os.path.exists(p) else ""
            b = re.search(r"Best objective: ([\d.]+)", o)
            rep = int(float(b.group(1))) if b else None
            f.write(f"{tag} {name} checker_profit={profit} solver_profit={rep} feasible={feas} "
                    f"match={profit is not None and profit == rep}\n")
            if profit is not None and feas == "1" and profit == rep and profit > best.get(name, (-1, ""))[0]:
                best[name] = (profit, tag)
    for name, (profit, tag) in best.items():
        shutil.copy(os.path.join(OUT, tag + ".sol"), os.path.join(BEST, f"{name}__{tag}.sol"))
    print("ALL-DONE", flush=True)
