"""Phase 3 benchmark: compare packing time with bounds off/on (eager/lazy)."""
import re
import statistics as st
import subprocess
import time
from pathlib import Path

root = Path(__file__).resolve().parent
build = root.parent / "build"
inst_root = root.parent.parent / "instances"

PACK = re.compile(r"\[prof\] it=\d+ pack=([0-9.]+)ms")
OBJ = re.compile(r"Best objective:\s*([0-9.eE+-]+)")

CONFIGS = {
    "before": (build / "esaco_before.exe", []),
    "bounds0": (build / "esaco_after.exe", []),
    "A1_eager": (build / "esaco_after.exe", ["--bounds", "1"]),
    "A1_lazy": (build / "esaco_after.exe", ["--bounds", "1", "--lazy-suffix", "1"]),
}


def run(instance, seed, gens, cfg):
    exe, flags = CONFIGS[cfg]
    args = [str(instance), "--ants", "2", "--ptries", "3", "--localsearch", "0",
            "--seed", str(seed), "--max-generations", str(gens),
            "--time-limit", "120"] + flags
    t0 = time.perf_counter()
    p = subprocess.run([str(exe)] + args, capture_output=True,
                       text=True, errors="replace", timeout=180)
    wall = time.perf_counter() - t0
    text = (p.stdout or "") + "\n" + (p.stderr or "")
    packs = [float(x) for x in PACK.findall(text)]
    m = OBJ.search(text)
    return {
        "pack_total": sum(packs), "pack_gen": st.mean(packs) if packs else 0.0,
        "gens": len(packs), "wall": wall, "objective": m.group(1) if m else "",
        "rc": p.returncode,
    }


def main():
    for name, pattern, gens, seeds in [
        ("pr107", "pr107-thop/pr107_01_bsc_01_01.thop", 8, [1910, 1911]),
        ("dsj1000", "dsj1000-thop/dsj1000_01_bsc_01_01.thop", 4, [1910]),
    ]:
        instance = inst_root / pattern
        print(f"\n=== {name} ({instance.name}) ===")
        for cfg in CONFIGS:
            rows = [run(instance, s, gens, cfg) for s in seeds]
            pt = st.mean(r["pack_total"] for r in rows)
            pg = st.mean(r["pack_gen"] for r in rows)
            print(f"{cfg:10s} pack_total={pt:8.1f}ms pack/gen={pg:6.3f}ms "
                  f"gens={rows[0]['gens']:2d} obj={rows[0]['objective']:>12s} "
                  f"rc={rows[0]['rc']}")


if __name__ == "__main__":
    main()
