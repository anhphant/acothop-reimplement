// Definition of Pheromone::best_next (tests only): O(n) argmax scan, realbench ants.c:302.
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
