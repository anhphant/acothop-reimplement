// LÀM GÌ:   kiểu dữ liệu dùng chung của phần ACO: thành phố (Component), danh sách kNN của mỗi
//           thành phố, và một lời giải (State = lộ trình + kế hoạch chọn đồ).
// GỌI TỪ:   mọi module sau core/packing.cpp.

struct Component {
    int id;
    int x, y;
};
Component componentList[MAX_CITIES];
int knn[MAX_CITIES][MAX_KN];
int NN_ANTS = 0;


struct State {
    int sequence[MAX_CITIES];   // component ids (holds only city ids)
    int sequenceSize = 0;
    Packing packing;

    double solution_cost() {
        packing = pack_items(sequence, sequenceSize);
        SP(pk.c_copy += pk_tsc() - g_pk_end_tsc);
        return packing.totalProfit;
    }
    void restart() {
        sequenceSize = 0;
    }
};

bool termination_criterion();   // core/setup.cpp
