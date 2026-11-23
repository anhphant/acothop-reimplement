#!/usr/bin/env python3
"""Current src vs itself: ESACO (--esaco 1/1/1) vs ACO++ (--esaco 0/0/0).

Instances: pla85900_10_{bsc,unc,usw}_10_03.thop
Seeds:     SEEDS env, default 10,11
Budget:    MAX_TIME env, default 900s (15 min) per case, soft deadline
Parallel:  NPROC env, default 12 (matches the 12-core SSH server)

Env: NPROC MAX_TIME SEEDS OUT_DIR INSTANCES_DIR SRC ESACO_BUILD BIN
Results -> OUT_DIR/summary.csv
"""
import csv
import os
import re
import shutil
import subprocess
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
INST = Path(os.environ.get("INSTANCES_DIR", ROOT.parent / "instances" / "pla85900-thop"))
OUT = Path(os.environ.get("OUT_DIR", ROOT / "results" / "pla85900_10_esaco_vs_aco_current_ssh"))
SRC = Path(os.environ.get("SRC", ROOT / "src" / "esaco"))
BIN = Path(os.environ.get("BIN", ROOT / "build" / "esaco_current_big"))
NPROC = int(os.environ.get("NPROC", "12") or "12")
TL = float(os.environ.get("MAX_TIME", "900") or "900")
SEEDS = [int(s) for s in os.environ.get("SEEDS", "10,11").split(",") if s.strip()]
DO_BUILD = os.environ.get("ESACO_BUILD", "1") != "0"
CASES = ["bsc", "unc", "usw"]

FINAL_RE = re.compile(r"Best objective:\s*(-?\d+(?:\.\d*)?)")
INC_RE = re.compile(r"best\s+(-?\d+)\s*,\s*iteration:\s*(\d+)")
GEN_RE = re.compile(r"stopping after\s+(\d+)\s+generations")
RUNTIME_RE = re.compile(r"Runtime:\s*([0-9.]+)")


def build():
    patched = ROOT / "build" / "src_current_big_patched"
    if patched.exists():
        shutil.rmtree(patched)
    shutil.copytree(SRC, patched)
    helper = patched / "helper" / "helper.cpp"
    text = helper.read_text(encoding="utf-8-sig")
    text2 = (text.replace("MAX_CITIES = 35000", "MAX_CITIES = 86000")
                 .replace("MAX_ITEMS = 400000", "MAX_ITEMS = 860000"))
    if text2 == text:
        raise SystemExit("cap patch failed — check helper.cpp")
    helper.write_text(text2, encoding="utf-8")
    BIN.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(["g++", "-std=c++17", "-O2", str(patched / "main.cpp"),
                    "-o", str(BIN)], check=True)
    print(f"BUILD-OK {BIN}", flush=True)


def parse(log_path, report_path):
    log = log_path.read_text(errors="replace") if log_path.exists() else ""
    rep = report_path.read_text(errors="replace") if report_path.exists() else ""
    m = FINAL_RE.search(log)
    recovered = m is None
    if m is None:
        inc = INC_RE.findall(log + "\n" + rep)
        if inc:
            m = re.match(r"(-?\d+(?:\.\d*)?)", inc[-1][0])
    obj = m.group(1) if m else ""
    g = GEN_RE.findall(log)
    if not g:
        g = [x[1] for x in INC_RE.findall(log + "\n" + rep)]
    gen = g[-1] if g else ""
    rt = RUNTIME_RE.findall(log)
    return obj, gen, recovered, (rt[-1] if rt else "")


def run_one(task):
    instance, seed, variant = task
    code = Path(instance).stem
    stem = f"{code}_{variant}_seed{seed}"
    out, rep, log = OUT / f"{stem}.sol", OUT / f"{stem}.sol.log", OUT / f"{stem}.log"
    if log.exists():
        obj, gen, rec, rt = parse(log, rep)
        if obj:
            return [code, seed, variant, obj, gen, rt, 0, int(rec)]
    flag = "1" if variant == "esaco" else "0"
    cmd = [str(BIN), str(instance),
           "--ants", "10", "--time-limit", f"{TL:.6f}", "--local-search", "1",
           "--alpha1", "1.0", "--alpha2", "2.0", "--alpha3", "0", "--alpha4", "0",
           "--eps1", "0.1", "--eps2", "0.1", "--rho", "0.5", "--delta", "1",
           "--seed", str(seed), "--ptries", "1", "--nnants", "20", "--nnls", "20",
           "--esaco", flag, "--esaco2", flag, "--esaco3", flag,
           "--output", str(out)]
    with open(log, "w") as lf:
        rc = subprocess.call(cmd, stdout=lf, stderr=subprocess.STDOUT)
    obj, gen, rec, rt = parse(log, rep)
    return [code, seed, variant, obj, gen, rt, rc, int(rec)]


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    if DO_BUILD:
        build()
    if not BIN.exists():
        raise SystemExit(f"missing binary {BIN}")
    files = [INST / f"pla85900_10_{c}_10_03.thop" for c in CASES]
    missing = [str(f) for f in files if not f.exists()]
    if missing:
        raise SystemExit(f"missing instances: {missing}")
    tasks = [(str(f), sd, v) for f in files for sd in SEEDS
             for v in ("esaco", "aco++")]
    print(f"instances={len(files)} seeds={SEEDS} variants=[esaco, aco++] "
          f"tasks={len(tasks)} nproc={NPROC} tl={TL}s", flush=True)
    csv_path = OUT / "summary.csv"
    with open(csv_path, "w", newline="") as csvf:
        w = csv.writer(csvf)
        w.writerow(["instance", "seed", "variant", "best_objective",
                    "generations", "runtime_s", "rc", "recovered"])
        with ThreadPoolExecutor(max_workers=NPROC) as pool:
            futures = {pool.submit(run_one, t): t for t in tasks}
            for fut in as_completed(futures):
                row = fut.result()
                w.writerow(row)
                csvf.flush()
                print(f"[{row[0]} {row[1]} {row[2]:5s}] obj={row[3]} gen={row[4]} "
                      f"rt={row[5]} rc={row[6]} rec={row[7]}", flush=True)
    print(f"done -> {csv_path}", flush=True)


if __name__ == "__main__":
    main()
