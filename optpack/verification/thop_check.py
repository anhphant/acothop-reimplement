"""Independent ThOP solution checker.
usage: python thop_check.py <instance.thop> <solution.sol>
Prints: profit weight time maxTime feasible
"""
import math, sys, ast

def read_instance(path):
    hdr, nodes, items = {}, {}, []
    sec = None
    with open(path) as f:
        for line in f:
            s = line.strip()
            if not s:
                continue
            if s.startswith('NODE_COORD_SECTION'):
                sec = 'n'; continue
            if s.startswith('ITEMS SECTION'):
                sec = 'i'; continue
            if sec is None:
                k, _, v = s.partition(':')
                hdr[k.strip()] = v.strip()
            elif sec == 'n':
                p = s.split(); nodes[int(p[0])] = (float(p[1]), float(p[2]))
            else:
                p = s.split(); items.append((int(p[0]), int(p[1]), int(p[2]), int(p[3])))
    return hdr, nodes, items

def check(inst_path, sol_path):
    """Return dict(profit, weight, cap, time, maxTime, feasible)."""
    return check_parsed(read_instance(inst_path), sol_path)


def check_parsed(inst, sol_path):
    """Same as check(), with the instance already read by read_instance() (reuse it for many solutions)."""
    hdr, nodes, items = inst
    with open(sol_path) as f:
        lines = [l for l in f.read().splitlines() if l.strip()]
    cities = ast.literal_eval(lines[0])
    picked = ast.literal_eval(lines[1]) if len(lines) > 1 else []
    n = int(hdr['DIMENSION'])
    C = int(hdr['CAPACITY OF KNAPSACK'])
    T = float(hdr['MAX TIME'])
    vmin = float(hdr['MIN SPEED']); vmax = float(hdr['MAX SPEED'])
    ceil2d = 'CEIL_2D' in hdr.get('EDGE_WEIGHT_TYPE', '')
    def dist(a, b):
        (x1, y1), (x2, y2) = nodes[a], nodes[b]
        r = math.sqrt((x1 - x2) ** 2 + (y1 - y2) ** 2)
        return math.ceil(r) if ceil2d else r
    tour = [1] + list(cities) + [n]
    assert len(set(tour)) == len(tour), 'city repeated in tour'
    byid = {it[0]: it for it in items}
    assert len(set(picked)) == len(picked), 'item repeated'
    wat = {}
    profit = 0
    tourset = set(tour)
    for i in picked:
        _, p, w, c = byid[i]
        assert c in tourset, f'item {i} at city {c} not on tour'
        wat[c] = wat.get(c, 0) + w
        profit += p
    W = 0; t = 0.0
    for k in range(len(tour) - 1):
        W += wat.get(tour[k], 0)
        t += dist(tour[k], tour[k + 1]) / (vmax - (vmax - vmin) * W / C)
    W += wat.get(tour[-1], 0)
    return dict(profit=profit, weight=W, cap=C, time=t, maxTime=T,
                feasible=int(W <= C and t <= T))


if __name__ == '__main__':
    r = check(sys.argv[1], sys.argv[2])
    print(f"profit={r['profit']} weight={r['weight']} cap={r['cap']} time={r['time']:.3f} "
          f"maxTime={r['maxTime']:.0f} feasible={r['feasible']}")
