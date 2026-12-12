// LÀM GÌ:   bộ đếm và đồng hồ CHỈ dùng để đo (không ảnh hưởng lựa chọn nào, không rút RNG), luôn bật:
//             pack_stats   quyết định bên trong pack_items() (cộng số nguyên, rẻ hơn một lần distance())
//             phase_times  thời gian từng pha của vòng lặp chính (vài lần đọc đồng hồ mỗi generation)
//           In ra ở diagnostics/report.cpp. Trước 12/12/2026 phần này nằm sau cờ -DSTAT_PROF cùng thống kê
//           từng con kiến ([ant], [stat2]) và đồng hồ rdtsc trong pack; các phần đó đã bỏ (tag optv2-last-ifdef).
// GỌI TỪ:   core/common.cpp include file này; core/packing.cpp, core/solver.cpp ghi vào.

struct PackStats {
    // pack_items(): lối tắt "lấy hết"
    long long calls = 0, fp_hits = 0, fp_fallback = 0, fp_fb_cap = 0, fp_fb_time = 0;
    long long fp_hit_items = 0, fp_check_cities = 0;
    // greedy_pack(): số lần gọi, số lần thử (θ, δ, γ), số món
    long long greedy_calls = 0, attempts = 0, items_avail = 0, tried = 0, cap_skip = 0, accepted = 0;
    // StationRoute::try_add(): món bị loại bằng cận (lb, lb2 = Σd/s², mindt) hoặc nhận chắc chắn (fast)
    long long lb_skip = 0, lb2_skip = 0, mindt_skip = 0, fast = 0, new_station = 0, sds_n = 0;
    // các lần tính chính xác: exact_check, refresh_times, rebuild_A (số lần và tổng số đoạn duyệt)
    long long exact_n = 0, exact_len = 0, exact_acc = 0, exact_rej = 0;
    long long recomp_n = 0, recomp_len = 0, rebuild_n = 0, rebuild_len = 0;
} pack_stats;

// Thời gian (giây) của vòng lặp chính, theo pha.
struct PhaseTimes {
    double construction = 0, ls = 0, pack = 0, pheromone = 0;
} phase_times;

// Cộng thời gian từ lúc tạo đến lúc ra khỏi khối { } vào acc (giây).
class ScopedTimer {
public:
    explicit ScopedTimer(double& acc) : acc_(acc), t0_(chrono::steady_clock::now()) {}
    ~ScopedTimer() { acc_ += chrono::duration<double>(chrono::steady_clock::now() - t0_).count(); }
    ScopedTimer(const ScopedTimer&) = delete;
    ScopedTimer& operator=(const ScopedTimer&) = delete;
private:
    double& acc_;
    chrono::steady_clock::time_point t0_;
};
