from pathlib import Path
import re, csv

D = Path(r"C:\Users\ADMIN\AppData\Local\Temp\opencode\pla_final_logs")
TS = re.compile(r"^\[([0-9.]+)s\]")
OBJ = re.compile(r"Best objective:\s*([0-9.]+)")
RUNTIME = re.compile(r"Runtime:\s*([0-9.]+)")
GEN = re.compile(r"stopping after\s+(\d+)")
FOUND = re.compile(r"found at iteration\s+(\d+),\s+found at time\s+([0-9.]+)")
PROF_PACK = re.compile(r"\[prof\] it=\d+ pack=([0-9.]+)ms")
PROF_CONS = re.compile(r"construction=([0-9.]+)ms")
PROF_LS = re.compile(r"ls=([0-9.]+)ms")
INIT = re.compile(r"^\[([0-9.]+)s\] main: heuristic precomputed")

rows = []
for f in sorted(D.glob("*_seed10.log")):
    text = f.read_text(errors="replace")
    variant = "esaco_fixed" if "esaco_fixed" in f.name else "origin"
    instance = f.name.split("_seed10")[0].replace("_esaco_fixed", "").replace("_origin", "")
    init_m = re.findall(INIT.pattern, text, re.M)
    obj = OBJ.findall(text)
    rt = RUNTIME.findall(text)
    gen = GEN.findall(text)
    found = FOUND.findall(text)
    pk = PROF_PACK.findall(text)
    cons = PROF_CONS.findall(text)
    ls = PROF_LS.findall(text)
    rows.append({
        "instance": instance, "variant": variant,
        "objective": float(obj[-1]) if obj else 0.0,
        "runtime_s": float(rt[-1]) if rt else 0.0,
        "init_s": float(init_m[-1]) if init_m else 0.0,
        "generations": int(gen[-1]) if gen else 0,
        "found_iter": int(found[-1][0]) if found else 0,
        "found_time_s": float(found[-1][1]) if found else 0.0,
        "pack_ms_last": float(pk[-1]) if pk else 0.0,
        "construction_ms_last": float(cons[-1]) if cons else 0.0,
        "ls_ms_last": float(ls[-1]) if ls else 0.0,
    })

out = Path(r"D:\PhD\THOP-TTP\acothop\experiments-esaco-opt\results\pla85900_10_fixed_vs_origin_analysis.csv")
out.parent.mkdir(parents=True, exist_ok=True)
with out.open("w", newline="", encoding="utf-8") as fh:
    w = csv.DictWriter(fh, fieldnames=list(rows[0]))
    w.writeheader(); w.writerows(rows)

for r in rows:
    print(f"{r['instance']:24s} {r['variant']:12s} obj={r['objective']:>14.0f} "
          f"init={r['init_s']:>8.1f}s rt={r['runtime_s']:>8.1f}s gen={r['generations']} "
          f"pack={r['pack_ms_last']:>10.1f}ms cons={r['construction_ms_last']:>8.1f}ms "
          f"ls={r['ls_ms_last']:>7.1f}ms")

print("\n--- fixed vs origin ---")
for inst in sorted({r["instance"] for r in rows}):
    a = next(r for r in rows if r["instance"] == inst and r["variant"] == "esaco_fixed")
    b = next(r for r in rows if r["instance"] == inst and r["variant"] == "origin")
    delta = a["objective"] - b["objective"]
    pct = 100 * delta / b["objective"]
    print(f"{inst:24s} delta={delta:>+12.0f} ({pct:+.2f}%) gen {b['generations']}->{a['generations']} "
          f"init {b['init_s']:.0f}->{a['init_s']:.0f}s pack {b['pack_ms_last']:.0f}->{a['pack_ms_last']:.0f}ms")
