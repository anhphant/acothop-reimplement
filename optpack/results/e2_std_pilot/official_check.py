"""Run the official ThOP checker (thop_solution_checker.py) on every out/*.sol; compare with solver-reported profit."""
import io, os, re, sys, contextlib
from multiprocessing import Pool
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
os.environ.setdefault("NPROC", "1")
import thop_solution_checker as C
import remote_run as R

def one(job):
    tag, name, cfg = job
    sol = os.path.join(R.OUT, tag + ".sol")
    if not os.path.exists(sol):
        return f"{tag} official=MISSING solver={R.solver_profit(tag, cfg)} match=False"
    buf = io.StringIO()
    try:
        with contextlib.redirect_stdout(buf):
            C.check_solution(R.inst(name), sol, draw=False)
        out = buf.getvalue().strip()
    except Exception as e:
        out = "EXC " + repr(e)
    rep = R.solver_profit(tag, cfg)
    m = re.search(r"\s(\d+\.\d{3})$", out)
    if m:
        prof = float(m.group(1))
        return f"{tag} official={prof:.3f} solver={rep} match={rep is not None and abs(prof - rep) < 1e-6}"
    return f"{tag} official=INFEASIBLE solver={rep} match=False detail={out[-200:]!r}"

if __name__ == "__main__":
    jobs = [(j[0], j[1], j[2]) for j in R.jobs]
    with Pool(int(sys.argv[1]) if len(sys.argv) > 1 else 12) as p, open(os.path.join(R.OUT, "official_check.txt"), "w") as f:
        res = p.map(one, jobs, chunksize=4)
        f.write("\n".join(res) + "\n")
    ok = sum("match=True" in r for r in res)
    print(f"official checker: {ok}/{len(res)} feasible & profit matches solver")
    for r in res:
        if "match=True" not in r:
            print("  ", r)
