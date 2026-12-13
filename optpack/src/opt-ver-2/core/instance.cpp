// ThOP instance (.thop): cities, items, capacity, time limit, speeds; CEIL_2D distance; profit upper bound.
struct Point { int id; double x, y; };
struct Item { long id, profit, weight, city; };

long nCities = 0, nItems = 0, capacity = 0;
double maxTime = 0, minSpeed = 0, maxSpeed = 0;
Point nodes[MAX_CITIES];
Item items[MAX_ITEMS];

// CEIL_2D only: the pack bounds and the take-everything shortcut need the triangle inequality.
// The dummy node nCities is 0 away from the start and the destination, "far" from every other city.
inline int distance(int i, int j) {
    if (i == j) return 0;
    const int dummy = (int)nCities;
    if (i == dummy || j == dummy) return (i + j - dummy == 0 || i + j - dummy == dummy - 1) ? 0 : 1000000000;
    const double dx = nodes[i].x - nodes[j].x, dy = nodes[i].y - nodes[j].y;
    return (int)lround(ceil(sqrt(dx * dx + dy * dy)));
}

// Fractional knapsack bound, with realbench's quicksort (inout.c:331) so that ties fall the same way.
double compute_upper_bound() {
    static double v[MAX_ITEMS];
    static int idx[MAX_ITEMS];
    for (int j = 0; j < nItems; ++j) v[j] = (-1.0 * items[j].profit) / items[j].weight, idx[j] = j;
    function<void(int, int)> sort2 = [&](int l, int r) {
        if (l >= r) return;
        auto sw = [&](int a, int b) { swap(v[a], v[b]); swap(idx[a], idx[b]); };
        sw(l, (l + r) / 2);
        int last = l;
        for (int k = l + 1; k <= r; k++) if (v[k] < v[l]) sw(++last, k);
        sw(l, last);
        sort2(l, last);
        sort2(last + 1, r);
    };
    sort2(0, nItems - 1);
    double UB = 0;
    long w = 0;
    for (int k = 0; k < nItems; ++k) {
        const Item& it = items[idx[k]];
        if (w + it.weight > capacity) return UB + ceil((capacity - w) / (double)it.weight * it.profit);
        w += it.weight;
        UB += it.profit;
    }
    return UB;
}

// Header "KEY: value" lines up to NODE_COORD_SECTION, cities "id x y", ITEMS SECTION, items "id profit weight city".
bool readData(const string& path) {
    ifstream fin(path);
    auto fail = [&](const string& why) { log_debug("instance: ", path, ": ", why); return false; };
    if (!fin) return fail("cannot open file");
    auto trim = [](const string& s) {
        const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
        return a == string::npos ? string() : s.substr(a, b - a + 1);
    };
    map<string, string> hdr;
    string line;
    auto seek = [&](const char* tag) {
        while (getline(fin, line)) {
            if (line.rfind(tag, 0) == 0) return true;
            const size_t c = line.find(':');
            if (c != string::npos) hdr[trim(line.substr(0, c))] = trim(line.substr(c + 1));
        }
        return false;
    };
    if (!seek("NODE_COORD_SECTION")) return fail("no NODE_COORD_SECTION");
    auto num = [&](const char* k, auto& out) { istringstream is(hdr[k]); return bool(is >> out); };
    if (!num("DIMENSION", nCities) || !num("NUMBER OF ITEMS", nItems) || !num("CAPACITY OF KNAPSACK", capacity) ||
        !num("MAX TIME", maxTime) || !num("MIN SPEED", minSpeed) || !num("MAX SPEED", maxSpeed))
        return fail("missing or unreadable header field");
    if (hdr["EDGE_WEIGHT_TYPE"] != "CEIL_2D") return fail("EDGE_WEIGHT_TYPE must be CEIL_2D");
    if (nCities < 2 || nCities + 1 > MAX_CITIES || nItems < 0 || nItems > MAX_ITEMS) return fail("too many cities or items");
    if (capacity <= 0 || maxTime <= 0 || !(0 < minSpeed && minSpeed < maxSpeed)) return fail("invalid capacity, time or speeds");
    for (long i = 0; i < nCities; ++i)
        if (!(fin >> nodes[i].id >> nodes[i].x >> nodes[i].y) || --nodes[i].id < 0 || nodes[i].id >= nCities) return fail("bad city line");
    if (!seek("ITEMS SECTION")) return fail("no ITEMS SECTION");
    for (long k = 0; k < nItems; ++k) {
        Item& it = items[k];
        if (!(fin >> it.id >> it.profit >> it.weight >> it.city) || --it.city < 0 || it.city >= nCities) return fail("bad item line");
        it.id--;
    }
    log_debug("instance: ", nCities, " cities, ", nItems, " items, capacity=", capacity, ", maxTime=", maxTime);
    return true;
}
