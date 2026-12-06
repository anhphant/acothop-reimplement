"""E3: run build/polish on every input .sol, check every output with thop_check.py, write gain.csv.
usage (from optpack/): python results/e3_polish_offline/run_polish.py [NPROC]
inputs: results/e3_polish_offline/inputs/{best,typical}/<group>_<...>.sol
configs: full  = route-LS + refill (i) + refill (ii), 3 rounds
         noLS  = refill (i) + (ii) only (ablation: how much comes from the route LS)"""
import csv, os, re, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
OPT = os.path.abspath(os.path.join(HERE, "..", ".."))
INST = os.path.abspath(os.path.join(OPT, "..", "instances"))
BIN = os.path.join(OPT, "build", "polish.exe" if os.name == "nt" else "polish")
CHECK = os.path.join(OPT, "verification", "thop_check.py")
OUT = os.path.join(HERE, "out")
os.makedirs(OUT, exist_ok=True)
NPROC = int(sys.argv[1]) if len(sys.argv) > 1 else 4

GROUP = {"p33b": "pla33810-thop/pla33810_10_bsc_10_03", "p33unc": "pla33810-thop/pla33810_10_unc_10_03",
         "p33usw": "pla33810-thop/pla33810_10_usw_10_03", "p33cap": "pla33810-thop/pla33810_10_bsc_01_03",
         "p85b": "pla85900-thop/pla85900_10_bsc_10_03", "p85unc": "pla85900-thop/pla85900_10_unc_10_03",
         "p85usw": "pla85900-thop/pla85900_10_usw_10_03"}
CFGS = {"full": [], "noLS": ["--no-ls"]}
COLS = "P0,P1,gain,T0,T_ls1,T1,maxTime,a0,a1,W1,cap,dP_items,dP_cities,oropt,twoopt,items_added,cities_added,ms".split(",")

jobs = []
for kind in ("best", "typical"):
    d = os.path.join(HERE, "inputs", kind)
    for f in sorted(os.listdir(d)):
        grp = f.split("_")[0]
        for cfg in CFGS:
            jobs.append((kind, grp, f[:-4], cfg, os.path.join(d, f)))


def run(job):
    kind, grp, name, cfg, sol = job
    inst = os.path.join(INST, GROUP[grp] + ".thop")
    out = os.path.join(OUT, f"{kind}__{name}__{cfg}.sol")
    t0 = time.time()
    r = subprocess.run([BIN, inst, sol, out] + CFGS[cfg], capture_output=True, text=True)
    m = re.search(r"^RESULT,(.*)$", r.stdout, re.M)
    if not m:
        return dict(kind=kind, group=grp, name=name, cfg=cfg, error=r.stderr[-300:])
    row = dict(zip(COLS, m.group(1).split(",")))
    c = subprocess.run([sys.executable, CHECK, inst, out], capture_output=True, text=True).stdout
    prof = re.search(r"profit=(\d+)", c); feas = re.search(r"feasible=(\d)", c); tt = re.search(r"time=([\d.]+)", c)
    row.update(kind=kind, group=grp, name=name, cfg=cfg,
               check_profit=prof.group(1) if prof else "", check_time=tt.group(1) if tt else "",
               feasible=feas.group(1) if feas else "ERR",
               match=str(prof is not None and int(prof.group(1)) == int(row["P1"])), wall=f"{time.time() - t0:.1f}")
    with open(os.path.join(OUT, f"{kind}__{name}__{cfg}.log"), "w") as f:
        f.write(r.stderr)
    return row


rows = []
with ThreadPoolExecutor(NPROC) as ex:
    for row in ex.map(run, jobs):
        rows.append(row)
        print(row.get("kind"), row.get("name"), row.get("cfg"), "gain%=", row.get("gain"), "feasible=", row.get("feasible"),
              "match=", row.get("match"), "ms=", row.get("ms"), row.get("error", ""), flush=True)

keys = ["kind", "group", "name", "cfg"] + COLS + ["check_profit", "check_time", "feasible", "match", "wall", "error"]
with open(os.path.join(HERE, "gain.csv"), "w", newline="") as f:
    w = csv.DictWriter(f, fieldnames=keys)
    w.writeheader()
    for r in rows:
        w.writerow({k: r.get(k, "") for k in keys})
print("wrote gain.csv")
