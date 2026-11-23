#!/usr/bin/env python3
"""pla85900_10: 90 instance x (esaco, origin), tl=900s, 12 cores.

Same binary / same params for both variants; only --esaco{1,2,3} differs.
  origin = --esaco 0 --esaco2 0 --esaco3 0
  esaco  = --esaco 1 --esaco2 1 --esaco3 1

Env: NPROC MAX_TIME SEED OUT_DIR ESACO_BIN INSTANCES_DIR INSTANCE_GLOB ESACO_BUILD
Results -> results/pla85900_10_all_900_ssh/summary.csv
"""
import os
import re
import csv
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
INST = Path(os.environ.get("INSTANCES_DIR", ROOT.parent / "instances" / "pla85900-thop"))
OUT = Path(os.environ.get("OUT_DIR", ROOT / "results" / "pla85900_10_all_900_ssh"))
BIN = Path(os.environ.get("ESACO_BIN", ROOT / "build" / "esaco_big"))
SRC = ROOT / "src-patched"
NPROC = int(os.environ.get("NPROC", "12") or "12")
SEED = int(os.environ.get("SEED", "10") or "10")
TL = float(os.environ.get("MAX_TIME", "900") or "900")
PATTERN = os.environ.get("INSTANCE_GLOB", "pla85900_10_*.thop")
DO_BUILD = os.environ.get("ESACO_BUILD", "1") != "0"

FINAL_RE = re.compile(r"Best objective:\s*(-?\d+(?:\.\d*)?)")
INC_RE = re.compile(r"best\s+(-?\d+)\s*,\s*iteration:\s*(\d+)")
GEN_RE = re.compile(r"stopping after\s+(\d+)\s+generations")


def build():
    """Copy source and raise static caps for pla85900 (85900 cities / 858980 items)."""
    if SRC.exists():
        shutil.rmtree(SRC)
    shutil.copytree(ROOT / "src" / "esaco", SRC)
    helper = SRC / "helper" / "helper.cpp"
    text = helper.read_text(encoding="utf-8")
    text2 = (text.replace("MAX_CITIES = 35000", "MAX_CITIES = 86000")
                 .replace("MAX_ITEMS = 400000", "MAX_ITEMS = 860000"))
    if text2 == text:
        raise SystemExit("cap patch did not apply — check helper.cpp")
    helper.write_text(text2, encoding="utf-8")
    BIN.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(["g++", "-std=c++17", "-O2", str(SRC / "main.cpp"), "-o", str(BIN)], check=True)
    print(f"BUILD-OK {BIN}", flush=True)


def parse(log_path, report_path):
    """Return (objective, generations, recovered) from solver log / incremental report."""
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
    return obj, gen, recovered


def run_one(task):
    instance, variant = task
    code = Path(instance).stem
    stem = f"{code}_{variant}_seed{SEED}"
    out = OUT / f"{stem}.sol"
    rep = OUT / f"{stem}.sol.log"
    log = OUT / f"{stem}.log"
    if log.exists():
        obj, gen, rec = parse(log, rep)
        if obj:
            return [code, variant, obj, gen, 0, int(rec)]
    flag = "1" if variant == "esaco" else "0"
    cmd = [str(BIN), str(instance),
           "--ants", "10", "--time-limit", f"{TL:.6f}",
           "--local-search", "1",
           "--alpha1", "1.0", "--alpha2", "2.0", "--alpha3", "0", "--alpha4", "0",
           "--eps1", "0.1", "--eps2", "0.1", "--rho", "0.5", "--delta", "1",
           "--seed", str(SEED), "--ptries", "1", "--nnants", "20", "--nnls", "20",
           "--esaco", flag, "--esaco2", flag, "--esaco3", flag,
           "--output", str(out)]
    with open(log, "w") as lf:
        rc = subprocess.call(cmd, stdout=lf, stderr=subprocess.STDOUT)
    obj, gen, rec = parse(log, rep)
    return [code, variant, obj, gen, rc, int(rec)]


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    if DO_BUILD:
        build()
    if not BIN.exists():
        raise SystemExit(f"missing binary {BIN} (set ESACO_BUILD=1 or ESACO_BIN)")
    files = sorted(str(p) for p in INST.glob(PATTERN))
    if not files:
        raise SystemExit(f"no instances matching {PATTERN} in {INST}")
    tasks = [(f, v) for f in files for v in ("esaco", "origin")]
    print(f"instances={len(files)} tasks={len(tasks)} nproc={NPROC} "
          f"tl={TL}s seed={SEED} bin={BIN}", flush=True)
    csv_path = OUT / "summary.csv"
    with open(csv_path, "w", newline="") as csvf:
        w = csv.writer(csvf)
        w.writerow(["instance", "variant", "best_objective", "generations", "rc", "recovered"])
        with ThreadPoolExecutor(max_workers=NPROC) as pool:
            for row in pool.map(run_one, tasks):
                w.writerow(row)
                csvf.flush()
                print(f"[{row[0]} {row[1]:6s}] obj={row[2]} gen={row[3]} "
                      f"rc={row[4]} rec={row[5]}", flush=True)
    print(f"done -> {csv_path}", flush=True)


if __name__ == "__main__":
    main()
