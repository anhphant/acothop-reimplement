#!/usr/bin/env python3
"""pla85900_10_{bsc,unc,usw}_10_03: fixed ESACO vs origin, in parallel on SSH server.

Variants (two different source trees, NOT just --esaco flags):
  esaco_fixed : current working tree (packing/tour fixes) with --esaco 1 --esaco2 1 --esaco3 1
  origin      : git HEAD ea8bb14 (verification/baseline_src) with --esaco 0 --esaco2 0 --esaco3 0

Set INCLUDE_CURRENT_ORIGIN=1 to add a third variant: current tree with --esaco 0
(isolates packing changes from the tour-construction changes).

Env: NPROC MAX_TIME SEED OUT_DIR INSTANCES_DIR SRC_FIXED SRC_ORIGIN
     BIN_FIXED BIN_ORIGIN ESACO_BUILD INCLUDE_CURRENT_ORIGIN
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
OUT = Path(os.environ.get("OUT_DIR", ROOT / "results" / "pla85900_10_fixed_vs_origin_ssh"))
SRC_FIXED = Path(os.environ.get("SRC_FIXED", ROOT / "src" / "esaco"))
SRC_ORIGIN = Path(os.environ.get("SRC_ORIGIN", ROOT / "verification" / "baseline_src" / "src" / "esaco"))
BIN_FIXED = Path(os.environ.get("BIN_FIXED", ROOT / "build" / "esaco_fixed_big"))
BIN_ORIGIN = Path(os.environ.get("BIN_ORIGIN", ROOT / "build" / "esaco_origin_big"))
BIN_CUR_ORIGIN = ROOT / "build" / "esaco_curorigin_big"
NPROC = int(os.environ.get("NPROC", "6") or "6")
SEED = int(os.environ.get("SEED", "10") or "10")
TL = float(os.environ.get("MAX_TIME", "900") or "900")
DO_BUILD = os.environ.get("ESACO_BUILD", "1") != "0"
EXTRA = os.environ.get("INCLUDE_CURRENT_ORIGIN", "0") == "1"
CASES = ["bsc", "unc", "usw"]
PATTERN = "pla85900_10_{}_10_03.thop"

FINAL_RE = re.compile(r"Best objective:\s*(-?\d+(?:\.\d*)?)")
INC_RE = re.compile(r"best\s+(-?\d+)\s*,\s*iteration:\s*(\d+)")
GEN_RE = re.compile(r"stopping after\s+(\d+)\s+generations")


def build(src, binary, tag):
    patched = ROOT / "build" / f"src_{tag}_patched"
    if patched.exists():
        shutil.rmtree(patched)
    shutil.copytree(src, patched)
    helper = patched / "helper" / "helper.cpp"
    text = helper.read_text(encoding="utf-8-sig")
    text2 = (text.replace("MAX_CITIES = 35000", "MAX_CITIES = 86000")
                 .replace("MAX_ITEMS = 400000", "MAX_ITEMS = 860000"))
    if text2 == text:
        raise SystemExit(f"cap patch failed for {src}: check helper.cpp")
    helper.write_text(text2, encoding="utf-8")
    binary.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(["g++", "-std=c++17", "-O2", str(patched / "main.cpp"),
                    "-o", str(binary)], check=True)
    print(f"BUILD-OK [{tag}] {binary}", flush=True)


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
    if variant == "esaco_fixed":
        binary, esaco = BIN_FIXED, "1"
    elif variant == "origin":
        binary, esaco = BIN_ORIGIN, "0"
    else:
        binary, esaco = BIN_CUR_ORIGIN, "0"
    cmd = [str(binary), str(instance),
           "--ants", "10", "--time-limit", f"{TL:.6f}",
           "--local-search", "1",
           "--alpha1", "1.0", "--alpha2", "2.0", "--alpha3", "0", "--alpha4", "0",
           "--eps1", "0.1", "--eps2", "0.1", "--rho", "0.5", "--delta", "1",
           "--seed", str(SEED), "--ptries", "1", "--nnants", "20", "--nnls", "20",
           "--esaco", esaco, "--esaco2", esaco, "--esaco3", esaco,
           "--output", str(out)]
    with open(log, "w") as lf:
        rc = subprocess.call(cmd, stdout=lf, stderr=subprocess.STDOUT)
    obj, gen, rec = parse(log, rep)
    return [code, variant, obj, gen, rc, int(rec)]


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    if DO_BUILD:
        build(SRC_FIXED, BIN_FIXED, "fixed")
        build(SRC_ORIGIN, BIN_ORIGIN, "origin")
        if EXTRA:
            build(SRC_FIXED, BIN_CUR_ORIGIN, "curorigin")
    files = [INST / PATTERN.format(c) for c in CASES]
    missing = [str(f) for f in files if not f.exists()]
    if missing:
        raise SystemExit(f"missing instances: {missing}")
    variants = ["esaco_fixed", "origin"] + (["origin_current_tree"] if EXTRA else [])
    tasks = [(str(f), v) for f in files for v in variants]
    print(f"instances={len(files)} variants={variants} tasks={len(tasks)} "
          f"nproc={NPROC} tl={TL}s seed={SEED}", flush=True)

    csv_path = OUT / "summary.csv"
    with open(csv_path, "w", newline="") as csvf:
        w = csv.writer(csvf)
        w.writerow(["instance", "variant", "best_objective", "generations", "rc", "recovered"])
        with ThreadPoolExecutor(max_workers=NPROC) as pool:
            futures = {pool.submit(run_one, t): t for t in tasks}
            for fut in as_completed(futures):
                row = fut.result()
                w.writerow(row)
                csvf.flush()
                print(f"[{row[0]} {row[1]:18s}] obj={row[2]} gen={row[3]} "
                      f"rc={row[4]} rec={row[5]}", flush=True)
    print(f"done -> {csv_path}", flush=True)


if __name__ == "__main__":
    main()
