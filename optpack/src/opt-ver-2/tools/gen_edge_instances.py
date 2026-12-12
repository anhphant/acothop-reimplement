#!/usr/bin/env python3
# LÀM GÌ:   sinh các instance ThOP "trường hợp biên" cho khảo sát NextGrid (docs/nextgridsurvey.md, S1):
#           thẳng hàng, trùng tọa độ, lưới nguyên (nhiều hòa), hai cụm xa nhau, tọa độ rất lớn / rất nhỏ,
#           n < BACKUP_K. Mỗi thành phố (trừ thành phố 1) có 1–3 món.
# DÙNG:     python gen_edge_instances.py <out_dir> [seed]
import math, random, sys, os


def nn_tour_length(pts):
    n = len(pts)
    seen = [False] * n
    cur, seen[0], total = 0, True, 0.0
    for _ in range(n - 1):
        best, bj = float("inf"), -1
        cx, cy = pts[cur]
        for j in range(n):
            if not seen[j]:
                d = math.ceil(math.hypot(pts[j][0] - cx, pts[j][1] - cy))
                if d < best:
                    best, bj = d, j
        total += best
        seen[bj] = True
        cur = bj
    return total


def write(path, name, pts, rng):
    items = []
    for c in range(2, len(pts) + 1):
        for _ in range(rng.randint(1, 3)):
            w = rng.randint(1, 1000)
            items.append((w + rng.randint(0, 100), w, c))
    cap = sum(w for _, w, _ in items) // 10
    max_time = max(1, int(0.4 * nn_tour_length(pts)))
    with open(path, "w") as f:
        f.write(f"PROBLEM NAME: \t{name}-ThOP\nKNAPSACK DATA TYPE: edge case\nDIMENSION: {len(pts)}\n")
        f.write(f"NUMBER OF ITEMS: {len(items)}\nCAPACITY OF KNAPSACK: {cap}\nMAX TIME: {max_time}\n")
        f.write("MIN SPEED: 0.10\nMAX SPEED: 1.00\nEDGE_WEIGHT_TYPE:   CEIL_2D\nNODE_COORD_SECTION  (INDEX, X, Y):\n")
        for i, (x, y) in enumerate(pts, 1):
            f.write(f"{i} {x:.6f} {y:.6f}\n")
        f.write("ITEMS SECTION    (INDEX, PROFIT, WEIGHT, ASSIGNED NODE NUMBER):\n")
        for k, (p, w, c) in enumerate(items, 1):
            f.write(f"{k} {p} {w} {c}\n")


def main():
    out = sys.argv[1]
    seed = int(sys.argv[2]) if len(sys.argv) > 2 else 1
    rng = random.Random(seed)
    os.makedirs(out, exist_ok=True)
    cases = {
        # mọi điểm trên một đường thẳng: bao hình chữ nhật dẹt, gy = 1
        "e_collinear": [(3.0 * i, 0.0) for i in range(1500)],
        # thẳng hàng với tọa độ lớn: rất nhiều ô rỗng (gx ~ 1e6)
        "e_collinear_big": [(float(rng.randint(0, 10**6)), 7.0) for _ in range(1000)],
        # 300 điểm, mỗi điểm lặp 5 lần: d = 0 và hòa giữa các bản sao
        "e_duplicates": [p for p in [(rng.uniform(0, 1000), rng.uniform(0, 1000)) for _ in range(300)] for _ in range(5)],
        # lưới nguyên 40 x 40 bước 10: rất nhiều khoảng cách bằng nhau, luật hòa theo id
        "e_lattice": [(10.0 * (i % 40), 10.0 * (i // 40)) for i in range(1600)],
        # hai cụm cách nhau 1e5: vòng tìm phải đi qua vùng trống lớn
        "e_two_clusters": [(rng.uniform(0, 100), rng.uniform(0, 100)) for _ in range(800)] +
                          [(1e5 + rng.uniform(0, 100), 1e5 + rng.uniform(0, 100)) for _ in range(800)],
        # tọa độ rất lớn
        "e_huge": [(rng.uniform(0, 1e7), rng.uniform(0, 1e7)) for _ in range(2000)],
        # tọa độ rất nhỏ: cell bị chặn dưới ở 1, mọi khoảng cách làm tròn thành 0 hoặc 1
        "e_tiny": [(rng.uniform(0, 0.9), rng.uniform(0, 0.9)) for _ in range(1000)],
        # phân bố đều, làm mốc
        "e_uniform": [(rng.uniform(0, 1000), rng.uniform(0, 1000)) for _ in range(2000)],
        # n < BACKUP_K: danh sách dự phòng phủ hết, không bao giờ tìm vòng
        "e_small": [(rng.uniform(0, 100), rng.uniform(0, 100)) for _ in range(60)],
    }
    for name, pts in cases.items():
        write(os.path.join(out, name + ".thop"), name, pts, rng)
        print(name, len(pts))


if __name__ == "__main__":
    main()
