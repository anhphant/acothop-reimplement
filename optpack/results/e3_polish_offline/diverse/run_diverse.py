"""E3-diverse: polish every generated input with the SLS_VERIFY binary, check every output with thop_check.py,
and run the exhaustive local-optimality check (brute_ls_check.py) on the small families.
configs: full | noLS (ablation) | lsonly_fullnbh (route-LS only, k=100, L=1e5; small families, for the brute check)
usage (from optpack/): python results/e3_polish_offline/diverse/run_diverse.py [NPROC]  -> diverse.csv"""
import csv, json, os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
OPT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
BIN = os.path.join(OPT, "build", "polish_verify.exe" if os.name == "nt" else "polish_verify")
CHECK = os.path.join(OPT, "verification", "thop_check.py")
BRUTE = os.path.join(HERE, "brute_ls_check.py")
OUT = os.path.join(HERE, "out"); os.makedirs(OUT, exist_ok=True)
NPROC = int(sys.argv[1]) if len(sys.argv) > 1 else 6
SMALL = {"eil51", "pr107"}
COLS = "P0,P1,gain,T0,T_ls1,T1,maxTime,a0,a1,W1,cap,dP_items,dP_cities,oropt,twoopt,items_added,cities_added,ms".split(",")

jobs = []
for e in json.load(open(os.path.join(HERE, "instances.json"))):
    sol = os.path.join(HERE, "inputs", e["name"] + ".sol")
    if not os.path.exists(sol):
        continue
    jobs.append((e, "full", []))
    jobs.append((e, "noLS", ["--no-ls"]))
    if e["family"] in SMALL:
        jobs.append((e, "lsonly_fullnbh", ["--no-items", "--no-cities", "--k", "100", "--L", "100000"]))


def run(job):
    e, cfg, flags = job
    name = e["name"]; sol = os.path.join(HERE, "inputs", name + ".sol"); out = os.path.join(OUT, f"{name}__{cfg}.sol")
    r = subprocess.run([BIN, e["inst"], sol, out] + flags, capture_output=True, text=True)
    row = dict(family=e["family"], name=name, cfg=cfg)
    parts = name.split("_")
    row.update(itemf=parts[1], kp=parts[2], capf=parts[3], tl=parts[4])
    m = re.search(r"^RESULT,(.*)$", r.stdout, re.M); v = re.search(r"^VERIFY,(.*)$", r.stdout, re.M)
    if not m:
        row["error"] = (r.stderr or r.stdout)[-300:]; return row
    row.update(zip(COLS, m.group(1).split(",")))
    if v:
        row.update(zip(["v_checks", "v_badT", "v_badload", "v_badpos", "v_badperm", "v_maxrel"], v.group(1).split(",")))
    c = subprocess.run([sys.executable, CHECK, e["inst"], out], capture_output=True, text=True).stdout
    p = re.search(r"profit=(\d+)", c); f = re.search(r"feasible=(\d)", c); t = re.search(r"time=([\d.]+)", c)
    row.update(check_profit=p.group(1) if p else "", check_time=t.group(1) if t else "",
               feasible=f.group(1) if f else "ERR", match=str(bool(p) and int(p.group(1)) == int(row["P1"])))
    # input feasibility too (the tool must never start from / hide an infeasible input)
    ci = subprocess.run([sys.executable, CHECK, e["inst"], sol], capture_output=True, text=True).stdout
    fi = re.search(r"feasible=(\d)", ci); row["input_feasible"] = fi.group(1) if fi else "ERR"
    if cfg == "lsonly_fullnbh":
        b = subprocess.run([sys.executable, BRUTE, e["inst"], out], capture_output=True, text=True)
        row["brute"] = b.stdout.strip() or b.stderr[-200:]
        row["brute_pass"] = str(b.returncode == 0)
    open(os.path.join(OUT, f"{name}__{cfg}.log"), "w").write(r.stderr)
    return row


rows = []
with ThreadPoolExecutor(NPROC) as ex:
    for row in ex.map(run, jobs):
        rows.append(row)
        print(row["name"], row["cfg"], row.get("gain"), row.get("feasible"), row.get("match"),
              row.get("v_badT"), row.get("brute", ""), row.get("error", ""), flush=True)
keys = ["family", "name", "itemf", "kp", "capf", "tl", "cfg"] + COLS + ["check_profit", "check_time", "feasible", "match",
        "input_feasible", "v_checks", "v_badT", "v_badload", "v_badpos", "v_badperm", "v_maxrel", "brute", "brute_pass", "error"]
with open(os.path.join(HERE, "diverse.csv"), "w", newline="") as f:
    w = csv.DictWriter(f, fieldnames=keys); w.writeheader()
    for r in rows:
        w.writerow({k: r.get(k, "") for k in keys})
print("wrote diverse.csv")
