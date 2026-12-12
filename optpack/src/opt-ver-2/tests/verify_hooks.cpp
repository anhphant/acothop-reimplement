// LÀM GÌ:   thân các hàm kiểm chứng khai báo trong verify_hooks.h. Mỗi nhóm chỉ được biên dịch khi
//           bật cờ tương ứng. Không hàm nào làm đổi quỹ đạo: RNG luôn được khôi phục.
//           Lệch ở PACK/NEXT/PHE thì in ra rồi abort(); FP thì đếm và in ở verify_report().
// GỌI TỪ:   main.cpp include file này sau mọi module (cần đủ kiểu Packing, Ant, Pheromone, ...).

#ifdef PACK_VERIFY
#include "../reference/pack_reference.cpp"
static long long g_pack_verify_calls = 0;
void verify_pack(const int* tour, int tourLen, long seed_in, const Packing& got) {
    const long seed_after = seed;
    seed = seed_in;
    const Packing& ref = pack_reference(tour, tourLen);
    const bool same = seed == seed_after && ref.totalProfit == got.totalProfit &&
                      ref.totalWeight == got.totalWeight && memcmp(ref.picked, got.picked, nItems) == 0;
    seed = seed_after;
    ++g_pack_verify_calls;
    if (!same) {
        fprintf(stderr, "PACK_VERIFY mismatch at call %lld: pack profit=%ld weight=%ld, reference profit=%ld weight=%ld\n",
                g_pack_verify_calls, got.totalProfit, got.totalWeight, ref.totalProfit, ref.totalWeight);
        abort();
    }
}
#endif

#ifdef FP_VERIFY
struct FastPathVerify {
    long long cmp = 0, mismatch_plan = 0, mismatch_profit = 0, mismatch_weight = 0,
              mismatch_seed = 0, mismatch_eval = 0, fb_allpicked = 0;
    double t_full_on_hits = 0, max_dt = 0;
} g_fpv;

// independent evaluation of a plan: per-city weight from picked[], station model
static long long fpv_w[MAX_CITIES];
static double plan_time(const int* tour, int tourLen, const bool* picked, long long& W, long long& P) {
    for (int i = 0; i < tourLen; ++i) fpv_w[tour[i]] = 0;
    W = 0; P = 0;
    for (int i = 0; i < tourLen; ++i) {
        int u = tour[i];
        for (int k = cityItemStart[u]; k < cityItemStart[u + 1]; ++k) {
            int j = itemsByCity[k];
            if (picked[j]) { fpv_w[u] += items[j].weight; W += items[j].weight; P += items[j].profit; }
        }
    }
    const int dest_node = tour[tourLen - 1];
    int prev_st = 0; long wsf = 0; double t = 0.0;
    for (int i = 0; i < tourLen; ++i) {
        int u = tour[i];
        if (fpv_w[u] == 0 && u != dest_node) continue;
        t += distance(prev_st, u) / (maxSpeed - nu * wsf);
        wsf += (long)fpv_w[u];
        prev_st = u;
    }
    return t;
}
static Packing fpv_ref;

void verify_fastpath_hit(const int* tour, int tourLen, long seed_in, const Packing& best,
                         long long W, long long P, double t_all) {
    const long seed_fast = seed;
    seed = seed_in;
    const double v0 = fp_now();
    fpv_ref = greedy_pack(tour, tourLen);
    g_fpv.t_full_on_hits += fp_now() - v0;
    --g_pack_calls;                      // the reference call is not a solver call
    g_fpv.cmp++;
    if (seed != seed_fast) g_fpv.mismatch_seed++;
    if (fpv_ref.totalProfit != best.totalProfit) g_fpv.mismatch_profit++;
    if (fpv_ref.totalWeight != best.totalWeight) g_fpv.mismatch_weight++;
    if (memcmp(fpv_ref.picked, best.picked, nItems) != 0) g_fpv.mismatch_plan++;
    long long Wr, Pr, Wf, Pf;
    const double tr = plan_time(tour, tourLen, fpv_ref.picked, Wr, Pr);
    const double tf = plan_time(tour, tourLen, best.picked, Wf, Pf);
    g_fpv.max_dt = max(g_fpv.max_dt, max(fabs(tr - tf), fabs(tf - t_all)));
    if (Wf != W || Pf != P || Wr != fpv_ref.totalWeight || Pr != fpv_ref.totalProfit ||
        Wf > capacity || tf > maxTime)
        g_fpv.mismatch_eval++;
    seed = seed_fast;
}

// a fallback where the greedy still took every item = a missed hit
void verify_fastpath_miss(const int* tour, int tourLen, const Packing& res) {
#ifndef NO_FASTPATH
    long long n = 0, sel = 0;
    for (int i = 0; i < tourLen; ++i)
        for (int k = cityItemStart[tour[i]]; k < cityItemStart[tour[i] + 1]; ++k) { n++; sel += res.picked[itemsByCity[k]]; }
    if (sel == n) g_fpv.fb_allpicked++;
#else
    (void)tour; (void)tourLen; (void)res;
#endif
}
#endif

#ifdef NEXT_VERIFY
#include "../reference/best_next_scan.cpp"
static long long g_next_verify_calls = 0;
void verify_next(int i, const bool* visited, int got) {
    int ref = best_next_scan(i, visited);
    ++g_next_verify_calls;
    if (ref != got) {
        fprintf(stderr, "NEXT_VERIFY mismatch i=%d fast=%d ref=%d\n", i, got, ref);
        abort();
    }
}
#endif

#ifdef PHE_VERIFY
static long long g_phe_verify_calls = 0;
void verify_phe(int i, int j, float fast, float ref, int rev_rank_ij, int nn_rank_ji) {
    ++g_phe_verify_calls;
    if (memcmp(&fast, &ref, sizeof fast) != 0 || rev_rank_ij != nn_rank_ji) {
        fprintf(stderr, "PHE_VERIFY mismatch i=%d j=%d fast=%.9g ref=%.9g\n", i, j, fast, ref);
        abort();
    }
}
#endif

#if defined(PACK_VERIFY) || defined(FP_VERIFY) || defined(NEXT_VERIFY) || defined(PHE_VERIFY)
void verify_report() {
#ifdef PACK_VERIFY
    printf("[verify] pack vs reference: %lld calls, 0 mismatches\n", g_pack_verify_calls);
#endif
#ifdef NEXT_VERIFY
    printf("[verify] best_next vs O(n) scan: %lld calls, 0 mismatches\n", g_next_verify_calls);
#endif
#ifdef PHE_VERIFY
    printf("[verify] pheromone read vs old path: %lld calls, 0 mismatches\n", g_phe_verify_calls);
#endif
#ifdef FP_VERIFY
    printf("[fp] verify: compared=%lld plan_mismatch=%lld profit_mismatch=%lld weight_mismatch=%lld seed_mismatch=%lld "
           "eval_mismatch=%lld max|dt|=%.3g; fallback calls where the greedy still took all items=%lld\n",
           g_fpv.cmp, g_fpv.mismatch_plan, g_fpv.mismatch_profit, g_fpv.mismatch_weight, g_fpv.mismatch_seed,
           g_fpv.mismatch_eval, g_fpv.max_dt, g_fpv.fb_allpicked);
    printf("[fp] verify: pack_full() on hit routes %.3f s vs fast path (check+fill) %.4f s -> saved on hits %.3f s; "
           "check cost on fallbacks %.4f s; net saved %.3f s\n",
           g_fpv.t_full_on_hits, fp.t_check_hit + fp.t_fill, g_fpv.t_full_on_hits - fp.t_check_hit - fp.t_fill,
           fp.t_check_fb, g_fpv.t_full_on_hits - fp.t_check_hit - fp.t_fill - fp.t_check_fb);
#endif
}
#endif
