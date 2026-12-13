// ThOP solver: MAX-MIN Ant System + 2-opt + greedy packing + station-route polish (see MAP.md).
// Build: g++ -std=c++17 -O2 [-Wl,--stack,1073741824 on Windows] -o optv2 main.cpp
#include "core/common.cpp"
#include "core/config.cpp"
#include "core/instance.cpp"
#include "core/packing.cpp"
#include "core/nextgrid.cpp"
#include "core/pheromone.cpp"
#include "core/ant.cpp"
#include "core/two_opt.cpp"
#include "core/solver.cpp"
#include "core/setup.cpp"
#include "extensions/polish/polish_aco.cpp"
#include "core/output.cpp"

int main(int argc, char* argv[]) {
    if (!parse_arguments(argc, argv) || !open_run_logs() || !readData(params.inputfile)) return 1;
    packInit();
    ACOinit();
    Pheromone.compute_heuristic();
    start_time = chrono::steady_clock::now();   // initialization is outside the time budget (like aco++)
    printf("begin try 0 \n");
    fflush(stdout);
    int it = 1;
    for (; !termination_criterion() && (params.max_generations == 0 || it <= params.max_generations); it++) {
        if (!solver.build_routes(it)) break;             // 1. every ant draws a route (false: hard deadline)
        solver.evaluate_ants(it);                        // 2-4. 2-opt, pack, keep the best
        if (params.polish == 2) polish_periodic(it);     //      polish the best
        solver.update_pheromone(it);                     // 5-6. evaporate, deposit, restart if stuck
    }
    if (params.polish) polish_final(it - 1);
    print_run_summary(it - 1);
    write_solution(params.outputfile, solver.best_solution);
}
