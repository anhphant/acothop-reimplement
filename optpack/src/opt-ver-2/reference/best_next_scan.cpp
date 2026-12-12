// LÀM GÌ:   "định nghĩa" của Ant::choose_best_next(): quét mọi thành phố chưa thăm, lấy thành phố có
//           tau^alpha * eta^beta lớn nhất (hòa thì id nhỏ nhất). Bản gốc realbench ants.c:302, O(n).
//           Pheromone::best_next() + nextGrid là bản nhanh của nó.
// ĐẦU VÀO:  thành phố hiện tại i, mảng visited[].
// ĐẦU RA:   thành phố được chọn, hoặc nCities + 1 nếu không còn thành phố nào.
// GỌI TỪ:   chỉ từ kiểm chứng (-DNEXT_VERIFY, tests/verify_hooks.cpp).
#pragma once
int best_next_scan(int i, const bool* visited) {
    int next_city = nCities + 1;   // sentinel == instance.n
    double value_best = -1.0;      // total values are always >= 0
    for (int city = 0; city < nCities; ++city) {
        if (visited[city]) continue;
        double help = Pheromone.getTotal(i, city);
        if (help > value_best) { value_best = help; next_city = city; }
    }
    return next_city;
}
