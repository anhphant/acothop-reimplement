// LÀM GÌ:   điểm móc kiểm chứng. Thuật toán gọi VERIFY_xxx(...) đúng một dòng; khi không bật cờ
//           tương ứng, macro biến thành rỗng (đối số không được tính). Thân các hàm ở verify_hooks.cpp.
//             -DPACK_VERIFY   pack_items() == reference/pack_reference.cpp (plan, profit, weight, RNG)
//             -DFP_VERIFY     all-items fast path == greedy_pack() trên mọi lần hit
//             -DNEXT_VERIFY   Pheromone::best_next() == reference/best_next_scan.cpp
//             -DPHE_VERIFY    đọc pheromone nhanh == đường đọc cũ
// GỌI TỪ:   core/common.cpp include file này; verify_hooks.cpp được include cuối main.cpp.
#pragma once

struct Packing;

#ifdef PACK_VERIFY
void verify_pack(const int* tour, int tourLen, long seed_in, const Packing& got);
#define VERIFY_PACK(...) verify_pack(__VA_ARGS__)
#else
#define VERIFY_PACK(...) ((void)0)
#endif

#ifdef FP_VERIFY
void verify_fastpath_hit(const int* tour, int tourLen, long seed_in, const Packing& best,
                         long long W, long long P, double t_all);
void verify_fastpath_miss(const int* tour, int tourLen, const Packing& res);
#define VERIFY_FASTPATH_HIT(...) verify_fastpath_hit(__VA_ARGS__)
#define VERIFY_FASTPATH_MISS(...) verify_fastpath_miss(__VA_ARGS__)
#else
#define VERIFY_FASTPATH_HIT(...) ((void)0)
#define VERIFY_FASTPATH_MISS(...) ((void)0)
#endif


#ifdef NEXT_VERIFY
void verify_next(int i, const bool* visited, int got);
#define VERIFY_NEXT(...) verify_next(__VA_ARGS__)
#else
#define VERIFY_NEXT(...) ((void)0)
#endif

#ifdef PHE_VERIFY
void verify_phe(int i, int j, float fast, float ref, int rev_rank_ij, int nn_rank_ji);
#define VERIFY_PHE(...) verify_phe(__VA_ARGS__)
#else
#define VERIFY_PHE(...) ((void)0)
#endif

#if defined(PACK_VERIFY) || defined(FP_VERIFY) || defined(NEXT_VERIFY) || defined(PHE_VERIFY)
void verify_report();
#define VERIFY_REPORT() verify_report()
#else
#define VERIFY_REPORT() ((void)0)
#endif
