import csv
import re
import statistics as st
import subprocess
import time
from pathlib import Path

root = Path(__file__).resolve().parent
build = root.parent / "build"
inst_root = root.parent.parent / "instances"

CONFIGS = {
    "A": (build / "esaco_A_maxgen.exe", []),
    "B": (build / "esaco_FINAL.exe", ["--logscore", "0", "--sparse", "0",
                                      "--edgecache", "0", "--csr", "0"]),
    "C": (build / "esaco_FINAL.exe", []),
    "ABL_log": (build / "esaco_FINAL.exe", ["--logscore", "1", "--sparse", "0",
                                            "--edgecache", "0", "--csr", "0"]),
    "ABL_sparse": (build / "esaco_FINAL.exe", ["--sparse", "1", "--logscore", "0",
                                               "--edgecache", "0", "--csr", "0"]),
    "ABL_edge": (build / "esaco_FINAL.exe", ["--edgecache", "1", "--logscore", "0",
                                             "--sparse", "0", "--csr", "0"]),
    "ABL_csr": (build / "esaco_FINAL.exe", ["--csr", "1", "--logscore", "0",
                                            "--sparse", "0", "--edgecache", "0"]),
}

OBJ = re.compile(r"Best objective:\s*([0-9.eE+-]+)")
RUNTIME = re.compile(r"Runtime:\s*([0-9.eE+-]+)\s*s")
GEN = re.compile(r"stopping after\s+(\d+)\s+generations")
PACK = re.compile(r"\[prof\] it=\d+ pack=([0-9.]+)ms")
CONS = re.compile(r"\[prof\] it=\d+ construction=([0-9.]+)ms")
FIELDS = ["config", "instance", "protocol", "seed", "objective", "runtime",
          "generations", "pack_ms", "construction_ms", "wall", "rc", "feasible"]


def protocol(name, instance, seeds, gens, time_limit, timeout, proto):
    rows = []
    for cfg, (exe, flags) in CONFIGS.items():
        for sd in seeds:
            args = [str(instance), "--ants", "2", "--ptries", "3",
                    "--localsearch", "0", "--seed", str(sd)] + (
                    ["--max-generations", str(gens)] if gens else []) + \
                   ["--time-limit", str(time_limit)] + flags
            t0 = time.perf_counter()
            try:
                p = subprocess.run([str(exe)] + args, capture_output=True,
                                   text=True, errors="replace", timeout=timeout)
                text = (p.stdout or "") + "\n" + (p.stderr or "")
                rc = p.returncode
            except subprocess.TimeoutExpired:
                text, rc = "", -99
            wall = round(time.perf_counter() - t0, 3)
            def last(rx, default=""):
                m = rx.findall(text)
                return m[-1] if m else default
            obj = last(OBJ)
            rows.append({
                "config": cfg, "instance": name, "protocol": proto, "seed": sd,
                "objective": float(obj) if obj else "",
                "runtime": float(last(RUNTIME, "0")),
                "generations": int(last(GEN, "0")),
                "pack_ms": float(last(PACK, "0")),
                "construction_ms": float(last(CONS, "0")),
                "wall": wall, "rc": rc, "feasible": int(bool(obj)),
            })
        print(f"{name}/{proto} {cfg}: done", flush=True)
    return rows


def write_csv(path, rows, fields=FIELDS):
    with path.open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=fields)
        w.writeheader()
        for r in rows:
            w.writerow({k: r.get(k, "") for k in fields})


if __name__ == "__main__":
    pr107 = inst_root / "pr107-thop" / "pr107_01_bsc_01_01.thop"
    dsj = inst_root / "dsj1000-thop" / "dsj1000_01_bsc_01_01.thop"
    seeds = list(range(1, 31))
    rows = protocol("pr107", pr107, seeds, 30, 600, 60, "fixed_work")
    rows += protocol("dsj1000", dsj, seeds, 15, 600, 60, "fixed_work")
    rows += protocol("pr107", pr107, seeds[:10], 0, 3, 30, "fixed_time")
    rows += protocol("dsj1000", dsj, seeds[:10], 0, 3, 30, "fixed_time")

    write_csv(root / "performance_comparison.csv", rows)
    write_csv(root / "baseline_results.csv",
              [r for r in rows if r["config"] in ("A", "B")])
    write_csv(root / "optimized_results.csv",
              [r for r in rows if r["config"] not in ("A", "B")])

    with (root / "quality_comparison.csv").open("w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(["instance", "protocol", "config", "n", "mean", "median",
                    "std", "min", "max", "wins_vs_A", "losses_vs_A", "ties_vs_A"])
        for inst in ("pr107", "dsj1000"):
            for proto in ("fixed_work", "fixed_time"):
                for cfg in CONFIGS:
                    sel = [r for r in rows if r["instance"] == inst and
                           r["protocol"] == proto and r["config"] == cfg]
                    vals = [r["objective"] for r in sel if r["objective"] != ""]
                    if not vals:
                        continue
                    a_by_seed = {r["seed"]: r["objective"] for r in rows
                                 if r["instance"] == inst and r["protocol"] == proto
                                 and r["config"] == "A" and r["objective"] != ""}
                    wins = sum(1 for r in sel if r["objective"] != "" and
                               r["objective"] > a_by_seed.get(r["seed"], -1))
                    losses = sum(1 for r in sel if r["objective"] != "" and
                                 r["objective"] < a_by_seed.get(r["seed"], 1e30))
                    ties = len(vals) - wins - losses
                    w.writerow([inst, proto, cfg, len(vals), round(st.mean(vals), 2),
                                round(st.median(vals), 2),
                                round(st.pstdev(vals), 2) if len(vals) > 1 else 0,
                                min(vals), max(vals), wins, losses, ties])
    print("all done")
