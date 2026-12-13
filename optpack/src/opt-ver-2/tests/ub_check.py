"""Validation harness for upper bounds (I1, docs/GECCO.md). Read docs/ub_validation.md first.

A bound is VALID only if it is >= the profit of every feasible solution. This script tries hard to find a counterexample.

  python ub_check.py tiny     [--count 2000] [--seed 1] [--level B0]   bound >= exact optimum (brute force) on tiny instances
  python ub_check.py negative [--count 300]  [--seed 7] [--level B0]   a sabotaged bound (x0.5) MUST be caught
  python ub_check.py real     [--sols GLOB ...]         [--level B0]   bound >= profit of every feasible known .sol
  python ub_check.py all                                                the three above; exit 0 only if all pass

Checks in `tiny`, per instance:
  1. brute --mode dp gives OPT and an optimal .sol; verification/thop_check.py must accept that .sol (feasible, profit == OPT).
  2. if n <= 7: brute --mode perm (plain enumeration) must give the same OPT.
  3. ubound must give UB >= OPT (tolerance 1e-9 relative; profits are integers).
Exit code 0 = PASS, 1 = FAIL (any violation or disagreement), 2 = setup error.
Outputs go to --work (default: build/ub_check): CSV per stage + summary.txt.
"""
import argparse, csv, glob, os, platform, re, statistics, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent              # src/opt-ver-2/tests
SRC = HERE.parent                                   # src/opt-ver-2
ROOT = SRC.parent.parent                            # optpack
INSTANCE_ROOTS = [ROOT.parent / 'instances', ROOT.parent / 'pickitem-opt' / 'instances']   # searched in order
sys.path.insert(0, str(ROOT / 'verification'))
import thop_check  # noqa: E402

EXE = '.exe' if platform.system() == 'Windows' else ''
TOL = 1e-9


def build(work):
    """Build brute and ubound into work/bin (always rebuilt: the bound under test must be the current source)."""
    b = Path(work) / 'bin'; b.mkdir(parents=True, exist_ok=True)
    stack = ['-Wl,--stack,1073741824'] if platform.system() == 'Windows' else []
    out = {}
    for name, src, extra in [('brute', 'tools/brute_main.cpp', []), ('ubound', 'tools/ubound_main.cpp', stack)]:
        exe = b / (name + EXE)
        cmd = ['g++', '-std=c++17', '-O2', '-Wall', '-o', str(exe), str(SRC / src)] + extra
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            print(r.stderr); sys.exit(2)
        out[name] = str(exe)
    return out


def parse_result(text, tag):
    for line in text.splitlines():
        if line.startswith(tag + ','):
            return dict(kv.split('=', 1) for kv in line[len(tag) + 1:].split(','))
    raise RuntimeError(f'no {tag} line in output:\n{text}')


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise RuntimeError(f"{' '.join(cmd)} failed:\n{r.stderr}")
    return r.stdout


def ub_of(exes, inst, level, sabotage=None):
    cmd = [exes['ubound'], str(inst), '--level', level] + (['--sabotage', str(sabotage)] if sabotage else [])
    return float(parse_result(run(cmd), 'RESULT_UB')['ub'])


def violates(ub, profit):
    return ub < profit - TOL * max(1.0, abs(profit))


# ---------------------------------------------------------------- tiny
def tiny_one(exes, inst, level, sabotage):
    row = dict(file=inst.name, n=None, feasible=None, opt=None, opt_perm=None, checker='', ub=None, ratio=None, status='ok', note='')
    try:
        sol = inst.with_suffix('.opt.sol')
        o = parse_result(run([exes['brute'], str(inst), '--mode', 'dp', '--sol', str(sol)]), 'RESULT_OPT')
        opt = int(o['opt']); row['opt'] = opt; row['feasible'] = int(o['feasible'])
        parsed = thop_check.read_instance(str(inst)); n = int(parsed[0]['DIMENSION']); row['n'] = n
        if o['feasible'] == '1':
            c = thop_check.check_parsed(parsed, str(sol))
            row['checker'] = f"profit={c['profit']} feasible={c['feasible']}"
            if c['feasible'] != 1 or c['profit'] != opt:
                row['status'] = 'BRUTE_CHECKER_MISMATCH'; return row
        if n <= 7:
            p = parse_result(run([exes['brute'], str(inst), '--mode', 'perm']), 'RESULT_OPT')
            row['opt_perm'] = int(p['opt'])
            if row['opt_perm'] != opt:
                row['status'] = 'BRUTE_DP_PERM_MISMATCH'; return row
        ub = ub_of(exes, inst, level, sabotage); row['ub'] = ub
        if opt > 0:
            row['ratio'] = ub / opt
        if violates(ub, opt):
            row['status'] = 'VIOLATION'; row['note'] = f'ub {ub!r} < opt {opt}'
    except Exception as e:  # noqa: BLE001
        row['status'] = 'ERROR'; row['note'] = str(e).splitlines()[0][:200]
    return row


def stage_tiny(a, exes, sabotage=None, name='tiny'):
    d = Path(a.work) / name; d.mkdir(parents=True, exist_ok=True)
    for f in d.glob('tiny_*'):
        f.unlink()
    subprocess.run([sys.executable, str(SRC / 'tools' / 'ub_tiny_gen.py'), str(d), '--count', str(a.count), '--seed', str(a.seed)],
                   check=True, capture_output=True)
    insts = sorted(d.glob('tiny_*.thop'))
    with ThreadPoolExecutor(max_workers=a.jobs) as ex:
        rows = list(ex.map(lambda p: tiny_one(exes, p, a.level, sabotage), insts))
    with open(d / 'results.csv', 'w', newline='') as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0])); w.writeheader(); w.writerows(rows)
    cnt = {}
    for r in rows:
        cnt[r['status']] = cnt.get(r['status'], 0) + 1
    ratios = sorted(r['ratio'] for r in rows if r['ratio'] is not None)
    lines = [f"[{name}] level={a.level} sabotage={sabotage} instances={len(rows)} seed={a.seed}",
             f"  status: {cnt}",
             f"  no feasible solution at all: {sum(1 for r in rows if r['feasible'] == 0)}; "
             f"only the empty solution (opt=0): {sum(1 for r in rows if r['feasible'] == 1 and r['opt'] == 0)}; "
             f"opt>0: {sum(1 for r in rows if (r['opt'] or 0) > 0)}",
             f"  dp vs perm compared: {sum(1 for r in rows if r['opt_perm'] is not None)}"]
    if ratios:
        q = lambda x: ratios[min(len(ratios) - 1, int(x * len(ratios)))]
        lines.append(f"  UB/OPT: min={ratios[0]:.4f} p50={q(0.5):.4f} p90={q(0.9):.4f} max={ratios[-1]:.4f}")
    bad = [r for r in rows if r['status'] != 'ok']
    for r in bad[:10]:
        lines.append(f"  {r['status']}: {r['file']} {r['note']}")
    print('\n'.join(lines))
    return cnt, lines


# ---------------------------------------------------------------- real
ALIASES = [  # short run names -> instance (from docs/bestoverall.md); anything else unmatched is reported as unmapped
    (r'(?:^|[/\\_])p33b(?:sc)?(?:03)?_', 'pla33810_10_bsc_10_03'), (r'(?:^|[/\\_])p33unc(?:03)?_', 'pla33810_10_unc_10_03'),
    (r'(?:^|[/\\_])p33usw(?:03)?_', 'pla33810_10_usw_10_03'), (r'(?:^|[/\\_])p33cap_', 'pla33810_10_bsc_01_03'),
    (r'(?:^|[/\\_])p85b(?:sc)?(?:03)?_', 'pla85900_10_bsc_10_03'), (r'(?:^|[/\\_])p85unc(?:03)?_', 'pla85900_10_unc_10_03'),
    (r'(?:^|[/\\_])p85usw(?:03)?_', 'pla85900_10_usw_10_03'),
]
NAME = re.compile(r'([a-z]+\d+_\d{2}_(?:bsc|unc|usw)_\d{2}_\d{2})')   # '_inf_' files are OP variants (vmin = vmax), not ThOP


def instance_for(sol):
    s = str(sol).replace('\\', '/')
    m = NAME.findall(os.path.basename(s)) or NAME.findall(s)
    name = m[0] if m else next((inst for pat, inst in ALIASES if re.search(pat, os.path.basename(s))), None)
    if not name:
        return None
    for root in INSTANCE_ROOTS:
        p = root / f"{name.split('_')[0]}-thop" / f"{name}.thop"
        if p.exists():
            return p
    return None


def stage_real(a, exes):
    sols = sorted({p for g in a.sols for p in glob.glob(g, recursive=True)})
    groups, unmapped = {}, []
    for s in sols:
        inst = instance_for(s)
        (groups.setdefault(inst, []).append(s) if inst else unmapped.append(s))
    rows = []

    def one_instance(item):
        inst, ss = item
        out = []
        try:
            parsed = thop_check.read_instance(str(inst))
            ub = ub_of(exes, inst, a.level)
        except Exception as e:  # noqa: BLE001
            return [dict(instance=inst.stem, sol=s, profit=None, feasible=None, ub=None, status='ERROR', note=str(e)[:200]) for s in ss]
        for s in ss:
            r = dict(instance=inst.stem, sol=s, profit=None, feasible=None, ub=ub, status='ok', note='')
            try:
                c = thop_check.check_parsed(parsed, s)
                r['profit'], r['feasible'] = c['profit'], c['feasible']
                if c['feasible'] != 1:
                    r['status'] = 'infeasible_sol'
                elif violates(ub, c['profit']):
                    r['status'] = 'VIOLATION'; r['note'] = f"ub {ub!r} < profit {c['profit']}"
            except Exception as e:  # noqa: BLE001
                r['status'] = 'sol_error'; r['note'] = str(e)[:200]     # e.g. a .sol mapped to the wrong instance
            out.append(r)
        return out

    with ThreadPoolExecutor(max_workers=min(a.jobs, 4)) as ex:   # large instances: limit memory
        for out in ex.map(one_instance, sorted(groups.items(), key=lambda kv: str(kv[0]))):
            rows.extend(out)
    d = Path(a.work) / 'real'; d.mkdir(parents=True, exist_ok=True)
    if rows:
        with open(d / 'results.csv', 'w', newline='') as f:
            w = csv.DictWriter(f, fieldnames=list(rows[0])); w.writeheader(); w.writerows(rows)
    with open(d / 'unmapped.txt', 'w') as f:
        f.write('\n'.join(unmapped))
    cnt = {}
    for r in rows:
        cnt[r['status']] = cnt.get(r['status'], 0) + 1
    best = {}
    for r in rows:
        if r['status'] == 'ok' or r['status'] == 'VIOLATION':
            best[r['instance']] = max(best.get(r['instance'], (0, r['ub'])), (r['profit'], r['ub']))
    gaps = sorted(ub / p - 1 for p, ub in best.values() if p > 0)
    lines = [f"[real] level={a.level} sols={len(sols)} mapped={len(rows)} unmapped={len(unmapped)} instances={len(groups)}",
             f"  status: {cnt}"]
    if gaps:
        lines.append(f"  gap UB/best-1 over {len(gaps)} instances: min={gaps[0]:.2%} p50={statistics.median(gaps):.2%} max={gaps[-1]:.2%}")
    for r in [r for r in rows if r['status'] in ('VIOLATION', 'ERROR')][:10]:
        lines.append(f"  {r['status']}: {r['sol']} {r['note']}")
    print('\n'.join(lines))
    return cnt, lines


# ---------------------------------------------------------------- main
def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('stage', choices=['tiny', 'negative', 'real', 'all'])
    ap.add_argument('--level', default='B0'); ap.add_argument('--count', type=int, default=None)
    ap.add_argument('--seed', type=int, default=None); ap.add_argument('--jobs', type=int, default=os.cpu_count() or 4)
    ap.add_argument('--work', default=str(ROOT / 'build' / 'ub_check'))
    ap.add_argument('--sols', nargs='*', default=[str(ROOT / 'results' / '**' / '*.sol')])
    a = ap.parse_args()
    exes = build(a.work)
    ok, summary = True, []

    if a.stage in ('tiny', 'all'):
        a.count, a.seed = a.count or 2000, a.seed or 1
        cnt, lines = stage_tiny(a, exes); summary += lines
        ok &= set(cnt) == {'ok'}
    if a.stage in ('negative', 'all'):
        a.count, a.seed = (300 if a.stage == 'all' else a.count or 300), (7 if a.stage == 'all' else a.seed or 7)
        cnt, lines = stage_tiny(a, exes, sabotage=0.5, name='negative')
        caught = cnt.get('VIOLATION', 0)
        verdict = f"  negative control: {'PASS' if caught else 'FAIL'} ({caught} violations caught; must be > 0)"
        print(verdict); summary += lines + [verdict]
        ok &= caught > 0 and not any(k.startswith('BRUTE') or k == 'ERROR' for k in cnt)
    if a.stage in ('real', 'all'):
        cnt, lines = stage_real(a, exes); summary += lines
        ok &= not cnt.get('VIOLATION') and not cnt.get('ERROR')

    verdict = 'PASS' if ok else 'FAIL'
    summary.append(f"OVERALL: {verdict}")
    Path(a.work).mkdir(parents=True, exist_ok=True)
    with open(Path(a.work) / f'summary_{a.stage}.txt', 'w') as f:
        f.write('\n'.join(summary) + '\n')
    print(f"OVERALL: {verdict}")
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
