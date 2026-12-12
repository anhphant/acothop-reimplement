// LÀM GÌ:   cả đàn kiến vẽ lộ trình: mỗi vòng, mọi con kiến đi thêm một bước, cho đến khi tất cả tới đích
//           (thứ tự rút RNG giống realbench).
// GỌI TỪ:   Solver::build_routes (core/solver.cpp).

class Colony {

public:

    Ant* ants = nullptr;
    int antsCount = 0;

    //------------------------------------------------------------

    void initialize_ants() {

        for (int a = 0; a < antsCount; ++a)
            ants[a].initialize(nCities + 1);
    }

    //------------------------------------------------------------

    bool move_one_step(Ant& ant) {

        if (ant.termination_condition())
            return false;

        ant.move_next();
        return true;
    }

    //------------------------------------------------------------

    bool step() {

        bool moved = false;

        for (int a = 0; a < antsCount; ++a)
            moved |= move_one_step(ants[a]);

        return moved;
    }

    //------------------------------------------------------------

    void ants_build_routes() {

        initialize_ants();
        // realbench constructs full tours for every ant with no time check here;
        // the 900s limit is a SOFT deadline applied only between generations.
        while (step()) {}
    }

} Colony;
