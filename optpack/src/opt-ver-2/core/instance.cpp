// LÀM GÌ:   đọc file instance ThOP (.thop): thành phố, đồ vật, sức chứa, thời gian tối đa, tốc độ.
//           Khoảng cách giữa hai thành phố (tính lại từ tọa độ, không lưu ma trận n x n),
//           k láng giềng gần nhất bằng lưới (grid_knn), cận trên của tổng giá trị (compute_upper_bound).
// ĐẦU VÀO:  đường dẫn file .thop.
// GỌI TỪ:   main.cpp (readData), mọi module cần distance(); cả tools/.
// GỐC:      experiments-esaco-opt/src/esaco/problem/thopproblem.cpp.
#include <bits/stdc++.h>
using namespace std;


struct Point { int id; double x, y; };

struct Item {
    long int id, profit, weight, city;
};

string name, knapsackType, edgeWeightType;
long nCities = 0, nItems = 0, capacity = 0;
double maxTime = 0, minSpeed = 0, maxSpeed = 0;

Point nodes[MAX_CITIES];
Item items[MAX_ITEMS];
double city_profit[MAX_CITIES];
double city_weight[MAX_CITIES];

// ========================================================

// CEIL_2D only: readData() refuses other edge weight types, because the packing bounds and the
// all-items fast path rely on the triangle inequality, which ceil keeps and lround(EUC_2D) breaks.
double distance(Point i, Point j) {
    double xd = i.x - j.x;
    double yd = i.y - j.y;
    return ceil(sqrt(xd * xd + yd * yd));
}

// On-the-fly CEIL_2D distance (no O(n^2) memo): recompute from coordinates.
// Dummy node (id == nCities) has no coordinates and is "far" from every city
// except start (0) and destination (nCities-1), matching the old memo semantics.
inline int distance(int i, int j) {
    if (i == j) return 0;
    const int dummy = (int)nCities;
    if (i == dummy || j == dummy) {
        int other = (i == dummy) ? j : i;
        if (other == 0 || other == (int)nCities - 1) return 0;
        return 1000000000;   // far: LS never pulls the dummy into the tour
    }
    return (int)lround(distance(nodes[i], nodes[j]));
}

// Fractional knapsack upper bound, matching realbench read_thop_instance (inout.c:331-353).
static void ub_swap2(double *v, int *v2, int i, int j) {
    double tmp = v[i]; v[i] = v[j]; v[j] = tmp;
    int tmp2 = v2[i]; v2[i] = v2[j]; v2[j] = tmp2;
}
static void ub_sort2(double *v, int *v2, int left, int right) {
    int k, last;
    if (left >= right) return;
    ub_swap2(v, v2, left, (left + right) / 2);
    last = left;
    for (k = left + 1; k <= right; k++)
        if (v[k] < v[left]) ub_swap2(v, v2, ++last, k);
    ub_swap2(v, v2, left, last);
    ub_sort2(v, v2, left, last);
    ub_sort2(v, v2, last + 1, right);
}
double compute_upper_bound() {
    static double item_vector[MAX_ITEMS];
    static int help_vector[MAX_ITEMS];
    for (int j = 0; j < nItems; ++j) {
        item_vector[j] = (-1.0 * items[j].profit) / items[j].weight;
        help_vector[j] = j;
    }
    ub_sort2(item_vector, help_vector, 0, nItems - 1);
    double UB = 0;
    long int _w = 0;
    for (int k = 0; k < nItems; ++k) {
        int j = help_vector[k];
        if (_w + items[j].weight <= capacity) {
            _w += items[j].weight;
            UB += items[j].profit;
        } else {
            UB += ceil((capacity - _w) / (double)items[j].weight * items[j].profit);
            break;
        }
    }
    return UB;
}


// Grid-based exact kNN over real cities (O(n * k) average instead of O(n^2 log n)).
// out[c][0..k-1] = k nearest real cities of c (excluding c), sorted by (distance, id).
void grid_knn(int k, int (*out)[MAX_KN]) {
    const int m = (int)nCities;
    if (k > m - 1) k = m - 1;
    double minx = 1e300, miny = 1e300, maxx = -1e300, maxy = -1e300;
    for (int i = 0; i < m; ++i) {
        minx = min(minx, nodes[i].x); maxx = max(maxx, nodes[i].x);
        miny = min(miny, nodes[i].y); maxy = max(maxy, nodes[i].y);
    }
    double area = max(1.0, (maxx - minx) * (maxy - miny));
    double cell = max(1.0, sqrt(area * 2.0 / m));          // ~2 points per cell
    cell = max(cell, max(maxx - minx, maxy - miny) * 2.0 / m);   // flat box: at most ~m/2 cells per side
    int gx = (int)((maxx - minx) / cell) + 1, gy = (int)((maxy - miny) / cell) + 1;
    vector<int> head(gx * gy + 1, 0), pts(m);
    auto cx = [&](int i) { return min(gx - 1, (int)((nodes[i].x - minx) / cell)); };
    auto cy = [&](int i) { return min(gy - 1, (int)((nodes[i].y - miny) / cell)); };
    for (int i = 0; i < m; ++i) head[cy(i) * gx + cx(i) + 1]++;
    for (int c = 0; c < gx * gy; ++c) head[c + 1] += head[c];
    vector<int> fill(head.begin(), head.end() - 1);
    for (int i = 0; i < m; ++i) pts[fill[cy(i) * gx + cx(i)]++] = i;
    vector<pair<int,int>> cand;
    for (int i = 0; i < m; ++i) {
        int x0 = cx(i), y0 = cy(i);
        cand.clear();
        for (int r = 0;; ++r) {
            for (int yy = max(0, y0 - r); yy <= min(gy - 1, y0 + r); ++yy) {   // rows inside the grid only
                bool edge_row = (yy == y0 - r || yy == y0 + r);
                int step = (edge_row || r == 0) ? 1 : 2 * r;
                for (int xx = (step == 1) ? max(0, x0 - r) : x0 - r; xx <= x0 + r && xx < gx; xx += step) {
                    if (xx < 0) continue;
                    int c = yy * gx + xx;
                    for (int t = head[c]; t < head[c + 1]; ++t)
                        if (pts[t] != i) cand.push_back({distance(i, pts[t]), pts[t]});
                }
            }
            if ((int)cand.size() >= k) {
                nth_element(cand.begin(), cand.begin() + (k - 1), cand.end());
                if (cand[k - 1].first <= (double)r * cell) break;   // unseen points are >= r*cell away
            }
            if (r > gx + gy) break;
        }
        int take = min(k, (int)cand.size());
        partial_sort(cand.begin(), cand.begin() + take, cand.end());
        for (int t = 0; t < take; ++t) out[i][t] = cand[t].second;
    }
}

static string trim(const string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == string::npos ? string() : s.substr(a, b - a + 1);
}

// Reads a benchmark .thop file. Header lines "KEY: value" (any order) up to NODE_COORD_SECTION,
// then one line per city "id x y", then ITEMS SECTION, then one line per item "id profit weight city".
// Returns false with a message on any format or size problem (nothing is written past the arrays).
bool readData(const string& path) {
    log_debug("thopproblem: loading data from ", path);
    ifstream fin(path);
    auto fail = [&](const string& why) { log_debug("thopproblem: ", path, ": ", why); return false; };
    if (!fin) return fail("cannot open file");

    map<string, string> hdr;
    string line;
    bool coords = false;
    while (getline(fin, line)) {
        if (line.rfind("NODE_COORD_SECTION", 0) == 0) { coords = true; break; }
        const size_t c = line.find(':');
        if (c != string::npos) hdr[trim(line.substr(0, c))] = trim(line.substr(c + 1));
    }
    if (!coords) return fail("no NODE_COORD_SECTION");
    for (const char* k : {"DIMENSION", "NUMBER OF ITEMS", "CAPACITY OF KNAPSACK", "MAX TIME", "MIN SPEED", "MAX SPEED", "EDGE_WEIGHT_TYPE"})
        if (!hdr.count(k)) return fail(string("missing header field ") + k);
    auto num = [&](const char* k, auto& out) { istringstream is(hdr[k]); return bool(is >> out); };
    if (!num("DIMENSION", nCities) || !num("NUMBER OF ITEMS", nItems) || !num("CAPACITY OF KNAPSACK", capacity) ||
        !num("MAX TIME", maxTime) || !num("MIN SPEED", minSpeed) || !num("MAX SPEED", maxSpeed))
        return fail("unreadable number in the header");
    name = hdr["PROBLEM NAME"];
    knapsackType = hdr["KNAPSACK DATA TYPE"];
    edgeWeightType = hdr["EDGE_WEIGHT_TYPE"];
    if (edgeWeightType != "CEIL_2D") return fail("EDGE_WEIGHT_TYPE " + edgeWeightType + " is not supported (CEIL_2D only)");
    if (nCities < 2 || nCities + 1 > MAX_CITIES) return fail("DIMENSION out of range [2, MAX_CITIES - 1]");
    if (nItems < 0 || nItems > MAX_ITEMS) return fail("NUMBER OF ITEMS out of range [0, MAX_ITEMS]");
    if (capacity <= 0 || maxTime <= 0 || !(0 < minSpeed && minSpeed < maxSpeed)) return fail("invalid capacity, time or speeds");

    for (long i = 0; i < nCities; ++i) {
        if (!(fin >> nodes[i].id >> nodes[i].x >> nodes[i].y)) return fail("truncated NODE_COORD_SECTION");
        nodes[i].id--;
        if (nodes[i].id < 0 || nodes[i].id >= nCities) return fail("city id out of range");
    }
    bool items_header = false;
    while (getline(fin, line))
        if (line.rfind("ITEMS SECTION", 0) == 0) { items_header = true; break; }
    if (!items_header) return fail("no ITEMS SECTION");
    for (long k = 0; k < nItems; ++k) {
        if (!(fin >> items[k].id >> items[k].profit >> items[k].weight >> items[k].city)) return fail("truncated ITEMS SECTION");
        items[k].id--;
        items[k].city--;
        if (items[k].city < 0 || items[k].city >= nCities) return fail("item city out of range");
    }

    for (int i = 0; i <= nCities; ++i) {
        city_profit[i] = 0.0;
        city_weight[i] = 0.0;
    }
    for (long k = 0; k < nItems; ++k) {
        city_profit[items[k].city] += items[k].profit;
        city_weight[items[k].city] += items[k].weight;
    }

    log_debug("thopproblem: read header -> cities=", nCities,
         ", items=", nItems, ", capacity=", capacity,
         ", maxTime=", maxTime);
    log_debug("thopproblem: loaded ", nCities, " nodes and ",
         nItems, " items");
    return true;
}
