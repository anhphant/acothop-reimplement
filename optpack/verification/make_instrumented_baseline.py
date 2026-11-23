from pathlib import Path

root = Path(__file__).resolve().parent
src = root / "baseline_src" / "src" / "esaco" / "packing" / "packing.cpp"
dst = root / "instrumented_baseline_packing.cpp"
s = src.read_text(encoding="utf-8-sig")

hooks = r'''
// Testing-only trace hooks (logging only; no algorithmic changes).
void packTraceAttempt(int attempt, double theta, double delta, double gamma);
void packTraceDecision(int attempt, int item, int rank, double score,
                       int accepted, int reason, int oracleFeasible,
                       double totalWeight, double totalProfit,
                       double totalTime, int numActive,
                       const int* tour, const int* activeIdx);
void packTraceEnd(long profit, long weight, int pickedCount);
bool packTraceOracle(const int* tour, int numActive, const int* activeIdx,
                     const long* weightAcc, const double* prefixTime,
                     const long* prefixWeight, int node, long w,
                     int insertPos, bool isNew, double maxTimeVal,
                     double lowerBound);
#define PACK_ATTEMPT(a,t,d,g) packTraceAttempt(a,t,d,g)
#define PACK_DECISION(a,j,k,sc,acc,r,of,tw,tp,tt,na,tour,act) \
        packTraceDecision(a,j,k,sc,acc,r,of,tw,tp,tt,na,tour,act)
#define PACK_END(p,w,c) packTraceEnd(p,w,c)
#define PACK_ORACLE(tour,na,ai,wa,pt,pw,node,w,ip,isnew,mt,lb) \
        packTraceOracle(tour,na,ai,wa,pt,pw,node,w,ip,isnew,mt,lb)
'''

needle = "#include <bits/stdc++.h>\nusing namespace std;\n"
assert needle in s
s = s.replace(needle, needle + hooks, 1)

needle = "        theta /= sum; delta /= sum; gamma /= sum;\n"
assert needle in s
s = s.replace(needle, needle + "        PACK_ATTEMPT(attempt, theta, delta, gamma);\n", 1)

needle = "            if (total_weight + w > capacity) continue;\n"
assert needle in s
s = s.replace(needle, """            if (total_weight + w > capacity) {
                PACK_DECISION(attempt, j, k, item_scores[k].score, 0, 1, 0,
                              total_weight, total_profit, current_total_time,
                              num_active, tour, active_indices);
                continue;
            }
""", 1)

needle = "                if (min_dt > slack + EPSILON) continue; // O(1) PRUNE!\n"
assert s.count(needle) == 2
s = s.replace(needle, """                if (min_dt > slack + EPSILON) {
                    bool oracle = PACK_ORACLE(tour, num_active, active_indices,
                                  weight_accumulated, prefix_time, prefix_weight,
                                  node, w, insert_pos, is_new_station, maxTime, min_dt);
                    PACK_DECISION(attempt, j, k, item_scores[k].score, 0, 2,
                                  oracle ? 1 : 0, total_weight, total_profit,
                                  current_total_time, num_active, tour, active_indices);
                    continue; // O(1) PRUNE!
                }
""")

needle = """            } else {
                weight_accumulated[node] -= w;
"""
assert needle in s
s = s.replace(needle, """                PACK_DECISION(attempt, j, k, item_scores[k].score, 1, 0, 0,
                              total_weight, total_profit, t_time, num_active,
                              tour, active_indices);
            } else {
                PACK_DECISION(attempt, j, k, item_scores[k].score, 0, 3, 0,
                              total_weight, total_profit, current_total_time,
                              num_active, tour, active_indices);
                weight_accumulated[node] -= w;
""", 1)
# The accept branch lost its closing brace; restore it before the inserted else.
s = s.replace("""                PACK_DECISION(attempt, j, k, item_scores[k].score, 1, 0, 0,
                              total_weight, total_profit, t_time, num_active,
                              tour, active_indices);
            } else {""", """                PACK_DECISION(attempt, j, k, item_scores[k].score, 1, 0, 0,
                              total_weight, total_profit, t_time, num_active,
                              tour, active_indices);
            } else {""", 1)

needle = "    best.totalWeight = tw;\n    return best;\n"
assert needle in s
s = s.replace(needle, "    best.totalWeight = tw;\n    PACK_END(best.totalProfit, best.totalWeight, 0);\n    return best;\n", 1)

dst.write_text(s, encoding="utf-8")
print(f"wrote {dst}")
