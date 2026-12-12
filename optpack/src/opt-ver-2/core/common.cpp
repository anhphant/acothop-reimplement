// LÀM GÌ:   hằng số kích thước mảng, bộ sinh số ngẫu nhiên (ran01, giống aco++), đồng hồ của run
//           (start_time, elapsed_time), ghi log ra stderr (log_debug).
// GỌI TỪ:   mọi module (include đầu tiên trong main.cpp và tools/). Kéo theo diagnostics/profiler.cpp
//           và tests/verify_hooks.h để mọi file dùng được macro SP/PK_*/VERIFY_* (rỗng khi không bật cờ).

#include <bits/stdc++.h>
using namespace std;

// Fixed capacity for static (1-D) arrays. No n x n matrix is stored (distances and
// the heuristic are computed on the fly, pheromone is a sparse kNN store), so the caps
// come from per-city / per-item buffers: 86000 cities and 860000 items cover
// pla85900_10 (85900 cities, 858990 items).
constexpr int MAX_CITIES = 86000;
constexpr int MAX_ITEMS = 860000;
constexpr int MAX_ANTS = 500;
constexpr int MAX_KN = 100;

long seed = 1910;
FILE* log_report_file = nullptr;

// Park–Miller minimal standard generator (Schrage's method), as in aco++: uniform in (0, 1).
double ran01(long *idum) {
    constexpr long IA = 16807, IM = 2147483647, IQ = 127773, IR = 2836;
    constexpr double AM = 1.0 / IM;
    const long k = (*idum) / IQ;
    long temp = IA * (*idum - k * IQ) - IR * k;
    if (temp < 0) temp += IM;
    *idum = temp;
    return AM * (*idum);
}

chrono::steady_clock::time_point start_time = chrono::steady_clock::now();

const double INF = numeric_limits<double>::infinity();
const double epsilon = 1e-10;

double elapsed_time()  {
    auto now = chrono::steady_clock::now();
    return chrono::duration<double>(now - start_time).count();
}

string log_timestamp() {
    ostringstream oss;
    oss << fixed << setprecision(3) << elapsed_time() << "s";
    return oss.str();
}

template <typename... Args>
void log_debug(Args&&... args) {
    cerr << "[" << log_timestamp() << "] ";
    (cerr << ... << args);
    cerr << '\n';
}

#include "../diagnostics/profiler.cpp"   // measurement only (STAT_PROF); empty macros otherwise
#include "../tests/verify_hooks.h"        // verification hooks (*_VERIFY); empty macros otherwise
