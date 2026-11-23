"""Benchmark --fenwick-distance against suffixActive eager / lazy.

Configs (same seed, same instance, --ants 10 --ptries 1 --localsearch 0):
  base          bounds 0                          (reference only)
  A1-E / A1-L / A1-F   bounds 1, interval 0, suffix eager / lazy / Fenwick
  A2-E / A2-L / A2-F   bounds 1, interval 1, suffix eager / lazy / Fenwick

All configs make identical packing decisions, so under --max-generations the
ACO trajectory (tours, number of pack() calls) is identical -> fixed-work is
"same tour, same seed, same number of packing attempts". The script asserts
that every config reaches the same objective as base.

Two binaries:
  build/esaco_fw_timer.exe  (-DPACK_OPTIMER): op-level rdtsc timers + counters
  build/esaco_fw.exe        (production)    : wall-clock and peak memory

Usage: python bench_fenwick.py [fixed-work|fixed-time|all] [--only NAME ...]
"""
import argparse
import csv
import ctypes
import ctypes.wintypes as wt
import re
import statistics as st
import subprocess
import tempfile
import time
from pathlib import Path

root = Path(__file__).resolve().parent
BUILD = root.parent / "build"
EXE_TIMER = BUILD / "esaco_fw_timer.exe"   # -DPACK_OPTIMER: op breakdown (intrusive)
EXE_TOTAL = BUILD / "esaco_fw_total.exe"   # -DPACK_OPTIMER_TOTAL: unbiased pack time
EXE_REL = BUILD / "esaco_fw.exe"           # production: wall clock, peak memory
INST = root.parent.parent / "instances"
BASE_ARGS = ["--ants", "10", "--ptries", "1", "--localsearch", "0"]

CONFIGS = {
    "base": [],
    "A1-E": ["--bounds", "1"],
    "A1-L": ["--bounds", "1", "--lazy-suffix", "1"],
    "A1-F": ["--bounds", "1", "--fenwick-distance", "1"],
    "A2-E": ["--bounds", "1", "--interval", "1"],
    "A2-L": ["--bounds", "1", "--interval", "1", "--lazy-suffix", "1"],
    "A2-F": ["--bounds", "1", "--interval", "1", "--fenwick-distance", "1"],
}

# (name, instance, generations, seeds)
FIXED_WORK = [
    ("pr107_01", "pr107-thop/pr107_01_bsc_01_01.thop", 100, [1910, 1911, 1912]),
    ("pr107_03", "pr107-thop/pr107_03_bsc_01_01.thop", 100, [1910, 1911, 1912]),
    ("pr107_05", "pr107-thop/pr107_05_bsc_01_01.thop", 100, [1910, 1911, 1912]),
    ("pr107_10", "pr107-thop/pr107_10_bsc_01_01.thop", 100, [1910, 1911, 1912]),
    ("dsj1000_01", "dsj1000-thop/dsj1000_01_bsc_01_01.thop", 30, [1910, 1911, 1912]),
    ("dsj1000_03", "dsj1000-thop/dsj1000_03_bsc_01_01.thop", 30, [1910, 1911, 1912]),
    ("dsj1000_05", "dsj1000-thop/dsj1000_05_bsc_01_01.thop", 30, [1910, 1911, 1912]),
    ("dsj1000_10", "dsj1000-thop/dsj1000_10_bsc_01_01.thop", 30, [1910, 1911, 1912]),
    ("d2103_01", "d2103-thop/d2103_01_bsc_01_01.thop", 10, [1910, 1911]),
    ("d2103_10", "d2103-thop/d2103_10_bsc_01_01.thop", 10, [1910, 1911]),
    ("pla7397_01", "pla7397-thop/pla7397_01_bsc_01_01.thop", 3, [1910, 1911]),
    ("pla7397_10", "pla7397-thop/pla7397_10_bsc_01_01.thop", 3, [1910, 1911]),
    ("pla33810_10", "pla33810-thop/pla33810_10_bsc_01_01.thop", 2, [1910]),
]
# (name, instance, seconds, seeds, configs)
FIXED_TIME = [
    ("pr107_10", "pr107-thop/pr107_10_bsc_01_01.thop", 10, [1910, 1911, 1912]),
    ("dsj1000_10", "dsj1000-thop/dsj1000_10_bsc_01_01.thop", 20, [1910, 1911, 1912]),
    ("d2103_10", "d2103-thop/d2103_10_bsc_01_01.thop", 30, [1910, 1911, 1912]),
]
FIXED_TIME_CONFIGS = ["A1-E", "A1-L", "A1-F", "A2-E", "A2-L", "A2-F"]

KV = re.compile(r"(\w+)=([0-9.]+)")
OBJ = re.compile(r"Best objective:\s*([0-9.eE+-]+)")
GEN = re.compile(r"\[prof\] it=(\d+) construction")


class PMC(ctypes.Structure):
    _fields_ = [("cb", wt.DWORD), ("PageFaultCount", wt.DWORD),
                ("PeakWorkingSetSize", ctypes.c_size_t),
                ("WorkingSetSize", ctypes.c_size_t),
                ("QuotaPeakPagedPoolUsage", ctypes.c_size_t),
                ("QuotaPagedPoolUsage", ctypes.c_size_t),
                ("QuotaPeakNonPagedPoolUsage", ctypes.c_size_t),
                ("QuotaNonPagedPoolUsage", ctypes.c_size_t),
                ("PagefileUsage", ctypes.c_size_t),
                ("PeakPagefileUsage", ctypes.c_size_t)]


def peak_mb(proc):
    """Peak working set of an exited child (its handle is still open)."""
    try:
        pmc = PMC()
        pmc.cb = ctypes.sizeof(PMC)
        ok = ctypes.windll.psapi.GetProcessMemoryInfo(
            int(proc._handle), ctypes.byref(pmc), pmc.cb)
        return pmc.PeakWorkingSetSize / 2**20 if ok else float("nan")
    except Exception:
        return float("nan")


def run(exe, inst, cfg, seed, gens, tlimit, tmp):
    out = Path(tmp) / f"r_{cfg}_{seed}.sol"
    args = [str(exe), str(INST / inst), "--outputfile", str(out)] + BASE_ARGS + [
        "--seed", str(seed), "--max-generations", str(gens),
        "--time-limit", str(tlimit)] + CONFIGS[cfg]
    t0 = time.perf_counter()
    p = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                         text=True, errors="replace")
    so, se = p.communicate(timeout=tlimit + 1800)
    wall = time.perf_counter() - t0
    r = {"rc": p.returncode, "wall_s": wall, "peak_mb": peak_mb(p)}
    m = OBJ.search(so + se)
    r["objective"] = float(m.group(1)) if m else float("nan")
    r["gens"] = len(GEN.findall(se))
    log = Path(str(out) + ".log")
    if log.exists():
        for line in log.read_text(errors="replace").splitlines():
            if line.startswith("[pack]") or line.startswith("[packtime]"):
                for k, v in KV.findall(line):
                    r[k] = float(v)
    return r


FIELDS = ["mode", "instance", "config", "seed", "build", "rc", "gens", "objective",
          "wall_s", "peak_mb", "packing_ms", "suffix_rebuild_ms", "fenwick_update_ms",
          "fenwick_query_ms", "suffix_rebuilds", "fenwick_updates", "fenwick_queries",
          "new_station_accepts", "new_station_rejects", "existing_station_attempts",
          "bound_accepts", "bound_rejects", "exact_evals"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mode", nargs="?", default="all",
                    choices=["fixed-work", "fixed-time", "all"])
    ap.add_argument("--only", nargs="*")
    ap.add_argument("--out", default=str(root / "fenwick_bench.csv"))
    a = ap.parse_args()

    rows, mismatches = [], 0
    with tempfile.TemporaryDirectory() as tmp, open(a.out, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=FIELDS, extrasaction="ignore")
        w.writeheader()

        if a.mode in ("fixed-work", "all"):
            for name, inst, gens, seeds in FIXED_WORK:
                if a.only and name not in a.only:
                    continue
                print(f"\n=== fixed-work {name} gens={gens} seeds={len(seeds)} ===", flush=True)
                agg = {c: [] for c in CONFIGS}
                for seed in seeds:
                    objs = {}
                    for build, exe in (("timer", EXE_TIMER), ("total", EXE_TOTAL),
                                       ("release", EXE_REL)):
                        for cfg in CONFIGS:               # interleaved per seed
                            r = run(exe, inst, cfg, seed, gens, 3600, tmp)
                            r.update(mode="fixed-work", instance=name, config=cfg,
                                     seed=seed, build=build)
                            w.writerow(r); f.flush()
                            rows.append(r)
                            agg[cfg].append(r)
                            objs[(build, cfg)] = r["objective"]
                    if len(set(objs.values())) != 1:
                        mismatches += 1
                        print(f"  !! objective mismatch seed={seed}: {objs}", flush=True)

                def mean(cfg, key, build):
                    v = [r.get(key, 0.0) for r in agg[cfg] if r["build"] == build]
                    return st.mean(v) if v else 0.0
                print(f"{'cfg':5s} {'pack_ms':>10s} {'suffix_ms':>9s} {'fw_upd_ms':>9s} "
                      f"{'fw_qry_ms':>9s} {'rebuilds':>9s} {'fw_upd':>8s} {'fw_qry':>8s} "
                      f"{'b_acc':>8s} {'b_rej':>8s} {'wall_s':>7s} {'peakMB':>7s} obj"
                      f"   (pack_ms from total-only build; *_ms breakdown from op-timer build)")
                for cfg in CONFIGS:
                    print(f"{cfg:5s} {mean(cfg,'packing_ms','total'):10.2f} "
                          f"{mean(cfg,'suffix_rebuild_ms','timer'):9.3f} "
                          f"{mean(cfg,'fenwick_update_ms','timer'):9.3f} "
                          f"{mean(cfg,'fenwick_query_ms','timer'):9.3f} "
                          f"{mean(cfg,'suffix_rebuilds','timer'):9.0f} "
                          f"{mean(cfg,'fenwick_updates','timer'):8.0f} "
                          f"{mean(cfg,'fenwick_queries','timer'):8.0f} "
                          f"{mean(cfg,'bound_accepts','timer'):8.0f} "
                          f"{mean(cfg,'bound_rejects','timer'):8.0f} "
                          f"{mean(cfg,'wall_s','release'):7.2f} "
                          f"{mean(cfg,'peak_mb','release'):7.1f} "
                          f"{mean(cfg,'objective','release'):.0f}", flush=True)

        if a.mode in ("fixed-time", "all"):
            for name, inst, secs, seeds in FIXED_TIME:
                if a.only and name not in a.only:
                    continue
                print(f"\n=== fixed-time {name} {secs}s seeds={len(seeds)} ===", flush=True)
                agg = {c: [] for c in FIXED_TIME_CONFIGS}
                for seed in seeds:
                    for cfg in FIXED_TIME_CONFIGS:
                        r = run(EXE_REL, inst, cfg, seed, 0, secs, tmp)
                        r.update(mode="fixed-time", instance=name, config=cfg,
                                 seed=seed, build="release")
                        w.writerow(r); f.flush()
                        rows.append(r)
                        agg[cfg].append(r)
                for cfg in FIXED_TIME_CONFIGS:
                    rs = agg[cfg]
                    print(f"{cfg:5s} gens={st.mean(r['gens'] for r in rs):9.1f} "
                          f"obj={st.mean(r['objective'] for r in rs):14.1f} "
                          f"objs={[int(r['objective']) for r in rs]}", flush=True)

    print(f"\nobjective mismatches (fixed-work, all configs/builds per seed): {mismatches}")
    print(f"wrote {a.out}")


if __name__ == "__main__":
    main()
