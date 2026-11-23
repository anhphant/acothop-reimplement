"""Phase B benchmark: top-L item filter (--topl) vs full sort.

Two experiments, same binary, same seeds:
  * fixed-work : --max-generations N  -> pack time per generation + objective
  * fixed-time : --time-limit T       -> objective (the quality A/B that matters)

Top-L CHANGES the greedy heuristic, so objectives are expected to differ;
this script measures by how much and whether the packing time saved is worth it.

Usage: python bench_topl.py [fixed-work|fixed-time|all] [--out results.csv]
"""
import argparse
import csv
import re
import statistics as st
import subprocess
import time
from pathlib import Path

root = Path(__file__).resolve().parent
EXE = root.parent / "build" / "esaco_topl.exe"
inst_root = root.parent.parent / "instances"

PACK = re.compile(r"\[prof\] it=\d+ pack=([0-9.]+)ms")
CONS = re.compile(r"\[prof\] it=\d+ construction=([0-9.]+)ms")
OBJ = re.compile(r"Best objective:\s*([0-9.eE+-]+)")

TOPL = ["0", "0.75", "0.5", "0.25", "0.1"]
SEEDS = [1910, 1911, 1912, 1913, 1914]
# Production settings (deploy scripts): --ants 10 --ptries 1.
BASE = ["--ants", "10", "--ptries", "1", "--localsearch", "0"]

FIXED_WORK = [  # (name, instance, generations)
    ("pr107", "pr107-thop/pr107_01_bsc_01_01.thop", 30),
    ("dsj1000", "dsj1000-thop/dsj1000_01_bsc_01_01.thop", 20),
    ("pla7397", "pla7397-thop/pla7397_01_bsc_01_01.thop", 40),  # obj=0 for first ~5 gens
]
FIXED_TIME = [  # (name, instance, seconds)
    ("pr107", "pr107-thop/pr107_01_bsc_01_01.thop", 5),
    ("dsj1000", "dsj1000-thop/dsj1000_01_bsc_01_01.thop", 10),
    ("pla7397", "pla7397-thop/pla7397_01_bsc_01_01.thop", 20),
]


def run(instance, seed, topl, gens, tlimit):
    args = [str(EXE), str(instance)] + BASE + [
        "--seed", str(seed), "--max-generations", str(gens),
        "--time-limit", str(tlimit), "--topl", topl]
    t0 = time.perf_counter()
    p = subprocess.run(args, capture_output=True, text=True, errors="replace",
                       timeout=tlimit + 600)
    wall = time.perf_counter() - t0
    text = (p.stdout or "") + "\n" + (p.stderr or "")
    packs = [float(x) for x in PACK.findall(text)]
    cons = [float(x) for x in CONS.findall(text)]
    m = OBJ.search(text)
    return {
        "rc": p.returncode, "wall_s": round(wall, 3), "gens": len(packs),
        "pack_ms_gen": st.mean(packs) if packs else 0.0,
        "cons_ms_gen": st.mean(cons) if cons else 0.0,
        "objective": float(m.group(1)) if m else float("nan"),
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("mode", nargs="?", default="all",
                    choices=["fixed-work", "fixed-time", "all"])
    ap.add_argument("--out", default=str(root / "topl_bench.csv"))
    ap.add_argument("--only", nargs="*", help="restrict to these instance names")
    a = ap.parse_args()

    plans = []
    if a.mode in ("fixed-work", "all"):
        plans += [("fixed-work", n, i, g, 600) for n, i, g in FIXED_WORK]
    if a.mode in ("fixed-time", "all"):
        plans += [("fixed-time", n, i, 0, t) for n, i, t in FIXED_TIME]

    if a.only:
        plans = [p for p in plans if p[1] in a.only]
    rows = []
    for mode, name, inst, gens, tl in plans:
        print(f"\n=== {mode} {name} (gens={gens}, time={tl}s) ===", flush=True)
        base_obj = None
        for topl in TOPL:
            rs = []
            for s in SEEDS:
                r = run(inst_root / inst, s, topl, gens, tl)
                r.update(mode=mode, instance=name, topl=topl, seed=s)
                rows.append(r)
                rs.append(r)
            obj = st.mean(r["objective"] for r in rs)
            if base_obj is None:
                base_obj = obj
            print(f"topl={topl:5s} pack/gen={st.mean(r['pack_ms_gen'] for r in rs):8.3f}ms "
                  f"cons/gen={st.mean(r['cons_ms_gen'] for r in rs):8.3f}ms "
                  f"gens={st.mean(r['gens'] for r in rs):7.1f} "
                  f"obj={obj:12.1f} ({(100*(obj/base_obj-1) if base_obj else float("nan")):+6.2f}%) "
                  f"rc={max(r['rc'] for r in rs)}", flush=True)

    with open(a.out, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=["mode", "instance", "topl", "seed", "rc",
                                          "gens", "pack_ms_gen", "cons_ms_gen",
                                          "objective", "wall_s"])
        w.writeheader()
        w.writerows(rows)
    print(f"\nwrote {a.out}")


if __name__ == "__main__":
    main()
