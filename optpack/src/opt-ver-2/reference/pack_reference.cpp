// LÀM GÌ:   "định nghĩa" của bước chọn đồ: cùng greedy với pack_items() nhưng KHÔNG có cận, cache,
//           Fenwick hay fast path. Mỗi món được thử bằng cách tính lại toàn bộ thời gian đi.
//           Đọc file này để hiểu pack_items() làm gì; core/packing.cpp chỉ là bản chạy nhanh của nó.
// ĐẦU VÀO:  tour mở tour[0] = 0 (xuất phát) ... tour[L-1] = đích; seed RNG toàn cục.
// ĐẦU RA:   Packing (món được chọn, tổng profit, tổng weight). Tiêu hao đúng 3 * ptries lần ran01().
// GỌI TỪ:   chỉ từ kiểm chứng (-DPACK_VERIFY, tests/verify_hooks.cpp). Chậm: O(số món × số station).
// MÔ HÌNH:  station = thành phố có nhặt ít nhất 1 món, cộng thêm đích. Đi thẳng từ station này sang
//           station kế tiếp theo thứ tự tour; tốc độ trên một đoạn = vmax - nu * (khối lượng đã nhặt
//           trước đoạn đó). Khả thi khi tổng khối lượng <= capacity và T <= maxTime (như thop_check.py).
//           Phép tính số thực theo đúng thứ tự của pack_items(), nên kết quả phải giống từng bit
//           (với maxSpeed = 1, như mọi instance ThOP).

// Total travel time when the per-city picked weight is wcity[] (stations = cities with
// wcity > 0, plus the destination). Stops early once the limit is exceeded: the prefix
// time only grows.
static double ref_travel_time(const int* tour, int tourLen, const long* wcity) {
    const int dest = tour[tourLen - 1];
    int prev = 0;
    long wsf = 0;
    double t = 0.0;
    for (int i = 0; i < tourLen; ++i) {
        const int u = tour[i];
        if (wcity[u] == 0 && u != dest) continue;
        const int d = distance(prev, u);
        const double speed = maxSpeed - nu * wsf;
        t += d / speed;
        if (t > maxTime) return t;
        wsf += wcity[u];
        prev = u;
    }
    return t;
}

Packing pack_reference(const int* tour, int tourLen) {
    static long wcity[MAX_CITIES];
    static double dist_left[MAX_CITIES];       // distance from the city to the end of the tour
    static bool on_tour[MAX_CITIES];
    vector<int> cand;                          // items whose city is on the tour, increasing idx
    vector<ItemScore> order;
    vector<int> picked, best_picked;

    double total = 0.0;
    for (int i = 0; i + 1 < tourLen; ++i) total += distance(tour[i], tour[i + 1]);
    double acc = 0.0;
    for (int i = 0; i < tourLen; ++i) {
        const int u = tour[i];
        on_tour[u] = true; wcity[u] = 0;
        dist_left[u] = total - acc;
        if (i + 1 < tourLen) acc += distance(u, tour[i + 1]);
    }
    for (int j = 0; j < nItems; ++j)
        if (on_tour[cityIdToNodeIdx[items[j].city]]) cand.push_back(j);

    long best_profit = 0, best_weight = 0;
    for (int attempt = 0; attempt < packParams.ptries; ++attempt) {
        double theta = ran01(&seed), delta = ran01(&seed), gamma = ran01(&seed);
        const double s = theta + delta + gamma;
        theta /= s; delta /= s; gamma /= s;

        // 1. score every candidate (lower = better), sort by (score, idx)
        order.clear();
        for (int j : cand) {
            const int node = cityIdToNodeIdx[items[j].city];
            const double d_end = max(dist_left[node], 1e-12);
            double score;
            if (useLogScore)
                score = delta * logWeight[j] + gamma * log(d_end) - theta * logProfit[j];
            else
                score = -pow((double)items[j].profit, theta) /
                        (pow((double)items[j].weight, delta) * pow(d_end, gamma));
            order.push_back({score, j});
        }
        sort(order.begin(), order.end());

        // 2. greedy: keep an item iff capacity and time still hold with it
        long W = 0, P = 0;
        picked.clear();
        for (const ItemScore& is : order) {
            const int j = is.idx;
            const long w = items[j].weight;
            if (W + w > capacity) continue;
            const int node = cityIdToNodeIdx[items[j].city];
            wcity[node] += w;
            if (ref_travel_time(tour, tourLen, wcity) > maxTime) { wcity[node] -= w; continue; }
            W += w; P += items[j].profit;
            picked.push_back(j);
        }
        if (P > best_profit) { best_profit = P; best_weight = W; best_picked = picked; }
        for (int i = 0; i < tourLen; ++i) wcity[tour[i]] = 0;
    }
    for (int i = 0; i < tourLen; ++i) on_tour[tour[i]] = false;

    static Packing res;
    memset(res.picked, 0, nItems);
    for (int j : best_picked) res.picked[j] = true;
    res.totalProfit = best_profit;
    res.totalWeight = best_weight;
    return res;
}
