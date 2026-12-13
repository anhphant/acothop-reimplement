"""Random TINY ThOP instances for validating upper bounds against brute force (docs/ub_validation.md).

usage: python ub_tiny_gen.py <out_dir> --count 2000 --seed 1 [--nmax 9] [--kmax 14]

Covers the cases where a bound is most likely to be wrong:
  geometry  uniform, clustered, collinear, duplicate points (distance 0), lattice (many ties), huge coordinates
  items     uncorrelated, strongly correlated, similar weights; some items at the start / destination city;
            some items heavier than the capacity
  capacity  0.1x .. 2x the total weight
  speeds    vmin in {0.01, 0.1, 0.5, 0.9} (vmax = 1)
  time      from infeasible (below the direct start -> dest time), exactly equal to it (tie with <=),
            up to loose (3x a nearest-neighbour tour over all cities)
Writes <out_dir>/tiny_<k>.thop and <out_dir>/manifest.csv (file, family, n, items, ...).
"""
import argparse, csv, math, os, random


def ceil_dist(a, b):
    return math.ceil(math.sqrt((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2))


def make_coords(rng, fam, n):
    S = rng.choice([10, 100, 1000])
    if fam == 'uniform':
        return [(rng.randint(0, S), rng.randint(0, S)) for _ in range(n)]
    if fam == 'cluster':
        cs = [(rng.randint(0, 10 * S), rng.randint(0, 10 * S)) for _ in range(2)]
        return [(c[0] + rng.randint(0, S // 10 + 1), c[1] + rng.randint(0, S // 10 + 1)) for c in (rng.choice(cs) for _ in range(n))]
    if fam == 'collinear':
        xs = [rng.randint(0, S) for _ in range(n)]
        return [(x, x if rng.random() < 0.5 else 0) for x in xs]
    if fam == 'duplicate':
        base = [(rng.randint(0, S), rng.randint(0, S)) for _ in range(max(1, n // 3))]
        return [rng.choice(base) for _ in range(n)]
    if fam == 'lattice':
        step = rng.choice([1, 3, 10])
        return [(step * rng.randint(0, 3), step * rng.randint(0, 3)) for _ in range(n)]
    if fam == 'huge':
        return [(rng.randint(0, 10 ** 7), rng.randint(0, 10 ** 7)) for _ in range(n)]
    raise ValueError(fam)


def make_instance(rng, nmax, kmax):
    fam = rng.choice(['uniform', 'cluster', 'collinear', 'duplicate', 'lattice', 'huge'])
    n = rng.randint(3, nmax)
    coords = make_coords(rng, fam, n)
    endpoint_items = rng.random() < 0.2
    hosts = list(range(n)) if endpoint_items else list(range(1, n - 1))
    kp = rng.choice(['unc', 'bsc', 'usw'])
    items = []
    for c in hosts:
        for _ in range(rng.randint(0, 3)):
            if len(items) >= kmax:
                break
            if kp == 'unc':
                w = rng.randint(1, 100); p = rng.randint(1, 100)
            elif kp == 'bsc':
                w = rng.randint(1, 100); p = w + 10
            else:
                w = rng.randint(100, 105); p = rng.randint(1, 100)
            items.append((p, w, c))
    if not items and hosts:                       # at least one item
        items.append((rng.randint(1, 100), rng.randint(1, 100), rng.choice(hosts)))
    totw = sum(w for _, w, _ in items)
    cap = max(1, int(totw * rng.choice([0.1, 0.3, 0.6, 1.0, 2.0])))
    if rng.random() < 0.15:                       # an item heavier than the capacity
        p, w, c = items[0]; items[0] = (p, cap + rng.randint(1, 50), c)
    vmax = 1.0
    vmin = rng.choice([0.01, 0.1, 0.5, 0.9])
    direct = ceil_dist(coords[0], coords[-1]) / vmax
    # nearest-neighbour tour over all cities, start -> ... -> dest, at vmax
    left = set(range(1, n - 1)); cur = 0; L = 0
    while left:
        nx = min(left, key=lambda j: (ceil_dist(coords[cur], coords[j]), j)); L += ceil_dist(coords[cur], coords[nx]); left.remove(nx); cur = nx
    L += ceil_dist(coords[cur], coords[-1])
    tour = L / vmax
    # edge cases (infeasible, exact tie) are rarer: most of their instances have OPT = 0 and test little
    beta = rng.choices([-0.1, 0.0, 0.1, 0.3, 0.6, 1.0, 1.5, 3.0], weights=[1, 1, 3, 3, 3, 3, 3, 3])[0]
    if beta < 0:
        T = direct * 0.9
    elif beta == 0:
        T = direct                                # exact tie: the empty route has t == maxTime
    else:
        T = direct + beta * max(tour - direct, 1.0) / max(vmin, 0.05) * rng.choice([0.2, 1.0])
    T = max(T, 1.0)
    return dict(family=fam, kp=kp, n=n, coords=coords, items=items, cap=cap, vmin=vmin, vmax=vmax, T=T,
                beta=beta, endpoint_items=int(endpoint_items))


def write_thop(path, I):
    with open(path, 'w') as f:
        f.write(f"PROBLEM NAME: \t{os.path.basename(path)}\n")
        f.write(f"KNAPSACK DATA TYPE: {I['kp']}\n")
        f.write(f"DIMENSION: {I['n']}\n")
        f.write(f"NUMBER OF ITEMS: {len(I['items'])}\n")
        f.write(f"CAPACITY OF KNAPSACK: {I['cap']}\n")
        f.write(f"MAX TIME: {I['T']!r}\n")
        f.write(f"MIN SPEED: {I['vmin']!r}\n")
        f.write(f"MAX SPEED: {I['vmax']!r}\n")
        f.write("EDGE_WEIGHT_TYPE:   CEIL_2D\n")
        f.write("NODE_COORD_SECTION  (INDEX, X, Y):\n")
        for i, (x, y) in enumerate(I['coords']):
            f.write(f"{i + 1} {x}.0 {y}.0\n")
        f.write("ITEMS SECTION    (INDEX, PROFIT, WEIGHT, ASSIGNED NODE NUMBER):\n")
        for k, (p, w, c) in enumerate(I['items']):
            f.write(f"{k + 1} {p} {w} {c + 1}\n")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('out'); ap.add_argument('--count', type=int, default=2000); ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--nmax', type=int, default=9); ap.add_argument('--kmax', type=int, default=14)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    rng = random.Random(a.seed)
    rows = []
    for k in range(a.count):
        I = make_instance(rng, a.nmax, a.kmax)
        fn = f"tiny_{k:05d}.thop"
        write_thop(os.path.join(a.out, fn), I)
        rows.append(dict(file=fn, family=I['family'], kp=I['kp'], n=I['n'], items=len(I['items']), cap=I['cap'],
                         vmin=I['vmin'], beta=I['beta'], endpoint_items=I['endpoint_items']))
    with open(os.path.join(a.out, 'manifest.csv'), 'w', newline='') as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0])); w.writeheader(); w.writerows(rows)
    print(f"wrote {len(rows)} instances to {a.out}")


if __name__ == '__main__':
    main()
