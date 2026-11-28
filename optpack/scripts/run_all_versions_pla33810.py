"""All solver versions on pla33810_10_{bsc,unc,usw}_10_03, 2 seeds, 900 s each.

Versions (the rows of docs/bestoverall.md §3, plus ACO++):

  key            binary (build/)   extra flags
  aco++          esaco_head        --esaco 0/0/0, no pack bounds
  esaco_base     esaco_head        --esaco 1/1/1
  esaco_a2       esaco_head        --esaco 1/1/1 --bounds 1 --interval 1
  lag_a1         esaco_head        A2 + lazy + Fenwick + --lag 1 --lag-mode 0
                                   ("Lagrangian tốt nhất" = A1 on pla85900)
  teacher_orig   teacher_orig      teacher gốc (src/teacher-esaco-orig)
  teacher_grid   teacher_rank      teacher-esaco + grid (-DPACK_RANK), --prepack 1
  teacher_list   teacher_cur       + pack stations by tour position, --prepack 1
  teacher_pp0    teacher_cur       + --prepack 0 (current src/teacher-esaco)
  optv2          optv2             src/opt-ver-2 (docs/opt-ver-2.md), --prepack 0

Flag sets follow the runs that produced the pla85900 numbers:
  - esaco_head variants use the COMMON set of scripts/run_lag_pla85900.py
    (alpha3 = alpha4 = 0, eps 0.1, delta 1, ptries 1).
  - teacher variants use the command line of results/teacher_*/ and
    results/prepack_pla85900/ (--alpha 1 --beta 2 ..., their own defaults).

teacher_grid and teacher_list are rebuilt from the current src/teacher-esaco,
so the script also runs on Linux (no Windows-only binaries needed):
  teacher_grid = -DPACK_RANK build (old compact-rank pack) + --prepack 1
  teacher_list = normal build + --prepack 1
Both were verified to give the same .sol as the original binaries
(PACK_RANK vs list: identical .sol on 28 configs + pla85900; --prepack 1 vs the
pre-flag binary: identical .sol on dsj1000 / pr107 / pla7397).

Usage (from optpack/):
  python scripts/run_all_versions_pla33810.py            # build + run everything
  DRY_RUN=1 python scripts/run_all_versions_pla33810.py  # print commands only
  python scripts/run_all_versions_pla33810.py --analyze  # rebuild tables from logs

Env:
  NPROC     parallel runs (default 4; pack is single-threaded, watch RAM)
  MAX_TIME  seconds per run (default 900)
  SEEDS     comma list (default 10,20)
  ONLY      comma list of version keys to run (default: all)
  DO_BUILD  1 = rebuild esaco_head / teacher_prepack / teacher_orig from source (default 1)
  OUT_DIR   default results/allver_pla33810
  INSTANCES_DIR  default ../instances/pla33810-thop
  CHECKER   default verification/thop_check.py
Finished runs (an .out containing "Best objective") are skipped, so the
script can be restarted after an interruption.
"""
import csv
import os
import re
import statistics
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor, as_completed
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]           # optpack/
INST_DIR = Path(os.environ.get("INSTANCES_DIR", ROOT.parent / "instances" / "pla33810-thop"))
INSTANCES = [f"pla33810_10_{k}_10_03.thop" for k in ("bsc", "unc", "usw")]
OUT = Path(os.environ.get("OUT_DIR", ROOT / "results" / "allver_pla33810"))
BUILD = ROOT / "build"
CHECKER = Path(os.environ.get("CHECKER", ROOT / "verification" / "thop_check.py"))
EXE = ".exe" if os.name == "nt" else ""

NPROC = int(os.environ.get("NPROC", "4"))
TL = float(os.environ.get("MAX_TIME", "900"))
SEEDS = [int(s) for s in os.environ.get("SEEDS", "10,20").split(",") if s.strip()]
DO_BUILD = os.environ.get("DO_BUILD", "1") == "1"
DRY_RUN = os.environ.get("DRY_RUN", "0") == "1"

ESACO_COMMON = ["--ants", "10", "--local-search", "1",
                "--alpha1", "1.0", "--alpha2", "2.0", "--alpha3", "0", "--alpha4", "0",
                "--eps1", "0.1", "--eps2", "0.1", "--rho", "0.5", "--delta", "1",
                "--ptries", "1", "--nnants", "20", "--nnls", "20"]
ESACO_ON = ["--esaco", "1", "--esaco2", "1", "--esaco3", "1"]
ESACO_OFF = ["--esaco", "0", "--esaco2", "0", "--esaco3", "0"]
A2 = ["--bounds", "1", "--interval", "1"]
TEACHER_COMMON = ["--ants", "10", "--alpha", "1", "--beta", "2", "--rho", "0.5",
                  "--localsearch", "1", "--nnants", "20", "--nnls", "20", "--ptries", "1"]

# key -> (binary name, flags); order = table order
VERSIONS = {
    "aco++":        ("esaco_head", ESACO_COMMON + ESACO_OFF + ["--bounds", "0", "--interval", "0"]),
    "esaco_base":   ("esaco_head", ESACO_COMMON + ESACO_ON + ["--bounds", "0", "--interval", "0"]),
    "esaco_a2":     ("esaco_head", ESACO_COMMON + ESACO_ON + A2),
    "lag_a1":       ("esaco_head", ESACO_COMMON + ESACO_ON + A2 +
                     ["--lazy-suffix", "1", "--fenwick-distance", "1", "--lag", "1", "--lag-mode", "0"]),
    "teacher_orig": ("teacher_orig", TEACHER_COMMON),
    "teacher_grid": ("teacher_rank", TEACHER_COMMON + ["--prepack", "1"]),
    "teacher_list": ("teacher_cur", TEACHER_COMMON + ["--prepack", "1"]),
    "teacher_pp0":  ("teacher_cur", TEACHER_COMMON + ["--prepack", "0"]),
    "optv2":        ("optv2", TEACHER_COMMON + ["--prepack", "0"]),
}
LABEL = {
    "aco++": "ACO++", "esaco_base": "ESACO base", "esaco_a2": "ESACO + A2",
    "lag_a1": "Lagrangian (A1)", "teacher_orig": "teacher gốc",
    "teacher_grid": "teacher-esaco + grid", "teacher_list": "+ pack theo vị trí tour",
    "teacher_pp0": "+ --prepack 0",
    "optv2": "opt-ver-2",
}
ONLY = [k for k in os.environ.get("ONLY", "").split(",") if k]
if ONLY:
    bad = [k for k in ONLY if k not in VERSIONS]
    if bad:
        raise SystemExit(f"unknown version(s): {bad}; valid: {list(VERSIONS)}")
    VERSIONS = {k: v for k, v in VERSIONS.items() if k in ONLY}

# binary -> (source, extra defines). Windows needs a big linked stack; on Linux
# the stack rlimit is raised for each child instead (see _raise_stack).
SOURCES = {
    "esaco_head":   (ROOT / "src" / "esaco" / "main.cpp", []),
    "teacher_cur":  (ROOT / "src" / "teacher-esaco" / "main.cpp", []),
    "teacher_rank": (ROOT / "src" / "teacher-esaco" / "main.cpp", ["-DPACK_RANK"]),
    "teacher_orig": (ROOT / "src" / "teacher-esaco-orig" / "main.cpp", []),
    "optv2":        (ROOT / "src" / "opt-ver-2" / "main.cpp", []),
}
STACK = ["-Wl,--stack,1073741824"] if os.name == "nt" else []


def _raise_stack():
    import resource
    _, hard = resource.getrlimit(resource.RLIMIT_STACK)
    try:
        resource.setrlimit(resource.RLIMIT_STACK, (hard, hard))
    except (ValueError, OSError):
        pass


PREEXEC = None if os.name == "nt" else _raise_stack

FINAL_RE = re.compile(r"Best objective:\s*(-?\d+(?:\.\d*)?)")
INC_RE = re.compile(r"best\s+(-?\d+)\s*,\s*iteration:\s*(\d+)\s*,\s*time\s+([\d.]+)")
FOUND_RE = re.compile(r"found at iteration\s+(\d+),\s*found at time\s+([\d.]+)")
GENS_RE = re.compile(r"Generations\D*(\d+)")

FIELDS = ["instance", "seed", "version", "best_objective", "generations",
          "found_at_iter", "found_at_time", "wall_s",
          "check_profit", "check_feasible", "check_ok", "rc"]

sys.path.insert(0, str(CHECKER.parent))
from thop_check import check  # noqa: E402


def build():
    needed = {b for b, _ in VERSIONS.values()}
    BUILD.mkdir(parents=True, exist_ok=True)
    for exe, (src, defs) in SOURCES.items():
        if exe not in needed:
            continue
        cmd = ["g++", "-std=c++17", "-O2"] + defs + STACK + ["-o", str(BUILD / (exe + EXE)), str(src)]
        print("BUILD", " ".join(cmd), flush=True)
        if not DRY_RUN:
            subprocess.run(cmd, check=True)
    missing = [b for b in needed if not (BUILD / (b + EXE)).exists()]
    if missing and not DRY_RUN:
        raise SystemExit(f"missing binaries (not rebuildable here): {missing}")


def paths(inst, seed, ver):
    stem = f"{Path(inst).stem}_{ver.replace('+', 'p')}_s{seed}"
    return {k: OUT / f"{stem}{ext}" for k, ext in
            (("sol", ".sol"), ("rep", ".sol.log"), ("out", ".out"), ("err", ".err"))}


def parse(p):
    out = p["out"].read_text(errors="replace") if p["out"].exists() else ""
    err = p["err"].read_text(errors="replace") if p["err"].exists() else ""
    rep = p["rep"].read_text(errors="replace") if p["rep"].exists() else ""
    m = FINAL_RE.search(out)
    inc = INC_RE.findall(out) or INC_RE.findall(rep)
    f = FOUND_RE.findall(rep)
    g = GENS_RE.findall(out + err)
    return dict(best_objective=m.group(1) if m else "",
                generations=g[-1] if g else (inc[-1][1] if inc else ""),
                found_at_iter=f[-1][0] if f else "", found_at_time=f[-1][1] if f else "")


def verify(inst, p, obj):
    if not p["sol"].exists() or not obj:
        return dict(check_profit="", check_feasible="", check_ok=0)
    try:
        r = check(str(inst), str(p["sol"]))
    except Exception as e:  # keep going, record the failure
        print(f"CHECK-ERROR {p['sol'].name}: {e}", flush=True)
        return dict(check_profit="", check_feasible=0, check_ok=0)
    ok = int(r["feasible"] == 1 and r["profit"] == int(float(obj)))
    return dict(check_profit=r["profit"], check_feasible=r["feasible"], check_ok=ok)


def run_one(task):
    inst, seed, ver = task
    exe, flags = VERSIONS[ver]
    p = paths(inst, seed, ver)
    base = dict(instance=inst.stem, seed=seed, version=ver)
    done = parse(p)
    if done["best_objective"]:
        return {**base, **done, "wall_s": "", "rc": 0, **verify(inst, p, done["best_objective"])}
    cmd = [str(BUILD / (exe + EXE)), "--inputfile", str(inst), "--outputfile", str(p["sol"]),
           "--time", f"{TL:g}", "--seed", str(seed)] + flags
    if DRY_RUN:
        print(" ".join(cmd), flush=True)
        return None
    t0 = time.time()
    with open(p["out"], "w") as fo, open(p["err"], "w") as fe:
        rc = subprocess.call(cmd, stdout=fo, stderr=fe, preexec_fn=PREEXEC)
    r = parse(p)
    return {**base, **r, "wall_s": f"{time.time() - t0:.1f}", "rc": rc,
            **verify(inst, p, r["best_objective"])}


def write_tables(rows):
    with open(OUT / "summary.csv", "w", newline="") as fh:
        w = csv.DictWriter(fh, fieldnames=FIELDS)
        w.writeheader()
        for r in sorted(rows, key=lambda r: (r["instance"], list(VERSIONS).index(r["version"]), r["seed"])):
            w.writerow(r)

    insts = [Path(i).stem for i in INSTANCES]
    lines = [f"# Mọi phiên bản trên pla33810_10_*_10_03 ({len(SEEDS)} seed: {SEEDS}, {TL:g} s/run)", "",
             "Ô = trung bình các seed (best / số generation trung bình). ✓ = mọi .sol qua thop_check.", ""]
    hdr = "| Phiên bản | " + " | ".join(i.replace("pla33810_10_", "") for i in insts) + " | Δ TB so với ACO++ |"
    lines += [hdr, "|---|" + "---:|" * (len(insts) + 1)]
    by = {(r["instance"], r["version"], r["seed"]): r for r in rows}

    def vals(inst, ver):
        return [int(float(by[(inst, ver, s)]["best_objective"])) for s in SEEDS
                if (inst, ver, s) in by and by[(inst, ver, s)]["best_objective"]]

    ref_ver = "aco++" if "aco++" in VERSIONS else None
    for ver in VERSIONS:
        cells, gaps = [], []
        for inst in insts:
            v = vals(inst, ver)
            if not v:
                cells.append("—")
                continue
            gens = [int(by[(inst, ver, s)]["generations"]) for s in SEEDS
                    if (inst, ver, s) in by and str(by[(inst, ver, s)]["generations"]).isdigit()]
            ok = all(int(by[(inst, ver, s)]["check_ok"] or 0) for s in SEEDS if (inst, ver, s) in by)
            mean = statistics.mean(v)
            g = f" / {statistics.mean(gens):.0f} gen" if gens else ""
            cells.append(f"{mean:,.0f}{g}{' ✓' if ok else ' ✗'}".replace(",", " "))
            ref = vals(inst, ref_ver) if ref_ver else []
            if ref:
                gaps.append((mean / statistics.mean(ref) - 1) * 100)
        gap = f"{statistics.mean(gaps):+.2f} %" if gaps and ver != ref_ver else "—"
        lines.append(f"| {LABEL[ver]} | " + " | ".join(cells) + f" | {gap} |")

    lines += ["", "## Từng run", "", "| instance | version | seed | best | gen | found@gen | found@s | check |",
              "|---|---|---:|---:|---:|---:|---:|---|"]
    for r in sorted(rows, key=lambda r: (r["instance"], list(VERSIONS).index(r["version"]), r["seed"])):
        lines.append(f"| {r['instance']} | {r['version']} | {r['seed']} | {r['best_objective']} | "
                     f"{r['generations']} | {r['found_at_iter']} | {r['found_at_time']} | "
                     f"{'ok' if int(r['check_ok'] or 0) else 'FAIL'} |")
    (OUT / "analysis.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("\n".join(lines[:len(VERSIONS) + 6]), flush=True)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    files = [INST_DIR / f for f in INSTANCES]
    missing = [str(f) for f in files if not f.exists()]
    if missing:
        raise SystemExit(f"missing instances: {missing}")
    # seed-major, versions interleaved: every wave of NPROC runs mixes versions,
    # so no version systematically runs under a heavier machine load
    tasks = [(f, s, v) for s in SEEDS for f in files for v in VERSIONS]

    if "--analyze" in sys.argv:
        rows = []
        for f, s, v in tasks:
            p = paths(f, s, v)
            r = parse(p)
            if r["best_objective"]:
                rows.append({"instance": f.stem, "seed": s, "version": v, **r, "wall_s": "", "rc": 0,
                             **verify(f, p, r["best_objective"])})
        write_tables(rows)
        return

    if DO_BUILD:
        build()
    print(f"tasks={len(tasks)} versions={list(VERSIONS)} seeds={SEEDS} nproc={NPROC} tl={TL:g}s "
          f"(~{len(tasks) / NPROC * (TL + 120) / 3600:.1f} h)", flush=True)
    rows = []
    with ThreadPoolExecutor(max_workers=1 if DRY_RUN else NPROC) as ex:
        futs = {ex.submit(run_one, t): t for t in tasks}
        for fu in as_completed(futs):
            r = fu.result()
            if r is None:
                continue
            rows.append(r)
            print(f"DONE {r['instance']} {r['version']} s{r['seed']} best={r['best_objective']} "
                  f"gen={r['generations']} check_ok={r['check_ok']} rc={r['rc']} "
                  f"[{len(rows)}/{len(tasks)}]", flush=True)
            write_tables(rows)
    if rows:
        write_tables(rows)


if __name__ == "__main__":
    main()
