// ThOP solver opt-ver-2: MAX-MIN Ant System + 2-opt + greedy item packing (see MAP.md).
// Build: g++ -std=c++17 -O2 [-Wl,--stack,1073741824 on Windows] -o optv2 main.cpp
// This file is the table of contents: the modules below are compiled as one unit, in this order.
#include <bits/stdc++.h>
#include "core/common.cpp"            // array limits, RNG, clock, log_debug (+ diagnostics, verify hooks)
#include "core/config.cpp"            // command-line parameters
#include "core/instance.cpp"          // cities, items, distances, kNN
#include "core/packing.cpp"           // choose the items for a fixed route
#include "core/route.cpp"             // route + plan (State), kNN lists
#include "core/nextgrid.cpp"          // nearest unvisited city (fallback of the construction)
#include "core/pheromone.cpp"         // pheromone store, evaporation, deposit
#include "core/ant.cpp"               // one ant draws one route
#include "core/colony.cpp"            // all ants draw their routes
#include "core/two_opt.cpp"           // 2-opt local search on a route
#include "diagnostics/report.cpp"     // measurement output only
#include "core/solver.cpp"            // one generation: evaluate the ants, keep the best, update pheromone
#include "core/setup.cpp"             // initial solution, initial pheromone, time limit
#include "extensions/polish/polish_aco.cpp"   // --polish: station-route polish of the best solution
#include "core/output.cpp"            // final summary and .sol file
#include "tests/verify_hooks.cpp"     // bodies of the *_VERIFY hooks (empty unless a flag is set)
using namespace std;

int main(int argc, char* argv[]) {
    if (!parse_arguments(argc, argv) || !open_run_logs()) return 1;
    if (!readData(params.inputfile)) {
        log_debug("Cannot read: ", params.inputfile);
        return 1;
    }
    log_debug("main: input loaded (", nCities, " cities, ", nItems, " items)");

    packInit();                           // item lists per city
    ACOinit();                            // kNN, initial solution (NN tour + 2-opt + pack), pheromone, ants
    Pheromone.compute_heuristic();        // distance part of the ants' preference, once
    SP(pk_calibrate(); pk = PackStat{});  // -DSTAT_PROF: profile only the main loop

    start_time = chrono::steady_clock::now();   // initialization is outside the time budget (like aco++)
    Pheromone.compute_total_information();
    cout << "begin try 0 \n";
    cout.flush();

    int iteration = 1;
    while (!termination_criterion() &&
           (params.max_generations == 0 || iteration <= params.max_generations)) {
        log_debug("aco: generation ", iteration, " start");
        solver.build_routes(iteration);                                   // 1. every ant draws a route
        solver.evaluate_ants(iteration);                                  // 2-4. 2-opt, pack, keep the best
        if (params.polish == 2) polish_periodic(iteration);               //      polish the best (default)
        SP_TIMED(t_evap, Pheromone.pheromone_evaporation());              // 5. old trails fade
        SP_TIMED(t_daemon, solver.deposit_pheromone(iteration));          // 5. reinforce a good solution
        SP_TIMED(t_search_ctl, solver.restart_if_stagnant(iteration));    // 6. restart if the colony is stuck
        SP_TIMED(t_total_info, Pheromone.prepare_next_generation());
        iteration++;
    }
    log_debug("aco: stopping after ", iteration, " generations");
    if (params.polish) polish_final(iteration - 1);

    print_run_summary(iteration - 1);
    NGP(ng_report(iteration - 1));
    write_solution(params.outputfile, solver.best_solution);
    return 0;
}
