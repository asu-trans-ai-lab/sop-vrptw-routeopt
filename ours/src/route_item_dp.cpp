// Route-item DP over a given route list (up to 128 customers).
// Input: a list file
//   ub <UB> lp <L> rows <m> cols <n> dim <customers+1>
//   col <j> <cost> <reduced cost at the LP duals> : <customer sequence>
// (written by RouteOpt's ROUTEOPT_DUMP hook, or by route_list).
// What it does (no branching tree, no LP):
//   Choose routes from the list that cover every customer exactly once.
//   Branch on the lowest uncovered customer; try its routes in order of reduced cost;
//   prune when L + (sum of reduced costs so far) > UB + eps.
//   Valid because, for any set partition x that also meets the LP's other rows,
//   true cost = L + sum rc_j x_j + (a nonnegative slack term) >= L + sum rc_j x_j.
//   Memo (default on): a partial cover is dropped when the same covered set was already reached with the same
//   number of routes and a reduced-cost sum no larger. For the same set and route count, the reduced-cost sum and
//   the true cost differ by a constant, so this keeps the cheapest full cover. Turn it off with --no-memo when the
//   list's reduced costs include cut prices (then the slack term is not constant).
// Output: DP nodes, covers reached, the least true cost and its routes, seconds, and whether the search finished.
// Usage: route_item_dp <list file> [--eps E] [--no-memo] [--max-nodes X] [--time-limit S] [--exact-k K]
//                      [--prune] [--memo-max N]
//   --exact-k K: a cover counts only with exactly K columns (a row "number of columns = K" in the LP, e.g. p medians).
//   --prune: three cuts on the search, none of which can remove a cover within the gap:
//     (1) capacity: with --exact-k and a "cap Q q1 .. qn" line in the file, the demand still uncovered must fit in
//         (K - columns used) * Q, and at least K - used customers must remain;
//     (2) look-ahead: every uncovered customer must still have a column that is disjoint from the covered set and
//         fits the remaining budget; the largest of their cheapest such reduced costs is a lower bound to add;
//     (3) branch on the uncovered customer with the fewest such columns (fewest first), not the lowest index.
//   --memo-max N: stop adding memo entries after N (default 20,000,000); the search stays exact, only slower.
//   --memo-cost: the memo keeps, per (covered set, number of columns), the least TRUE cost of the columns chosen so
//     far, instead of the least reduced-cost sum. Use it when the list's reduced costs include cut prices: then the two
//     no longer differ by a constant, but any completion adds the same true cost to both partial covers, so the one
//     with the higher true cost can never lead to a cheaper cover. Pruning still uses the reduced costs: with cuts,
//     cost(x) = L + sum rc + (nonnegative cut slack terms), so a cover cheaper than UB has sum rc < UB - L.
//     Without cuts the two rules keep the same partial covers.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

typedef unsigned __int128 u128;
struct Route { double cost, rc; u128 mask; std::vector<int> seq; int id; long load; };
struct KeyHash { size_t operator()(const std::pair<u128, int>& k) const {
    uint64_t lo = (uint64_t) k.first, hi = (uint64_t) (k.first >> 64);
    return std::hash<uint64_t>()(lo * 0x9E3779B97F4A7C15ULL ^ hi * 1000003ULL ^ (uint64_t) k.second * 7919ULL); } };

static std::vector<Route> R;
static std::vector<std::vector<int>> by_cust;
static u128 FULL = 0;
static double BUDGET = 0;
static long long nodes = 0, covers = 0, max_nodes = -1;
static double best_cost = 1e300, t_limit = 1e300, t0 = 0;
static bool use_memo = true, stopped = false;
static int exact_k = 0;     // --exact-k K: only covers with exactly K columns count (e.g. p medians); 0 = any number
static std::vector<int> cur, best_set;
static std::unordered_map<std::pair<u128, int>, double, KeyHash> memo;
static bool prune = false;                 // --prune
static bool memo_cost = false;             // --memo-cost
static long Qcap = 0;                      // capacity from a "cap" line (0 = none)
static std::vector<long> dem;              // demand per customer (0-based), from the "cap" line
static size_t memo_max = 20000000;         // --memo-max
static bool memo_full = false;
static long long cut_cap = 0, cut_count = 0, cut_dead = 0, cut_lb = 0;   // how often each prune fired
static const int COUNT_CAP = 16;           // count candidate columns up to this many when picking the customer

static int popcount128(u128 x) { return __builtin_popcountll((uint64_t) x) + __builtin_popcountll((uint64_t) (x >> 64)); }

static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static int lowest_bit(u128 x) {
    uint64_t lo = (uint64_t) x; if (lo) return __builtin_ctzll(lo);
    return 64 + __builtin_ctzll((uint64_t) (x >> 64));
}

static void dfs(u128 covered, double g, double cost, long dem_left) {
    if (stopped) return;
    ++nodes;
    if ((nodes & 4095) == 0 && ((max_nodes > 0 && nodes > max_nodes) || now() - t0 > t_limit)) { stopped = true; return; }
    if (covered == FULL) {
        if (exact_k > 0 && (int) cur.size() != exact_k) return;
        ++covers;
        if (cost < best_cost - 1e-9) { best_cost = cost; best_set = cur; }
        return;
    }
    if (use_memo) {
        auto key = std::make_pair(covered, (int) cur.size());
        double v = memo_cost ? cost : g;
        auto it = memo.find(key);
        if (it != memo.end()) {
            if (it->second <= v + 1e-9) return;
            it->second = v;
        } else if (!memo_full) {
            if (memo.size() >= memo_max) memo_full = true;   // stop adding; dropping memo entries keeps the search exact
            else memo.emplace(key, v);
        }
    }
    int used = (int) cur.size();
    if (exact_k > 0 && used >= exact_k) return;     // no room for another column
    u128 open = ~covered & FULL;
    int c = -1;
    if (prune) {
        if (exact_k > 0) {
            int room = exact_k - used;
            if (popcount128(open) < room) { ++cut_count; return; }            // each column needs a customer of its own
            if (Qcap > 0 && dem_left > (long) room * Qcap) { ++cut_cap; return; }
        }
        double lb = 0; int fewest = 1 << 30;
        for (u128 x = open; x; ) {
            int i = lowest_bit(x); x &= x - 1;
            int cnt = 0; double first = 0;
            for (int j : by_cust[i]) {
                const Route &r = R[j];
                if (g + r.rc > BUDGET) break;
                if (r.mask & covered) continue;
                if (cnt == 0) first = r.rc;
                if (++cnt >= COUNT_CAP) break;
            }
            if (cnt == 0) { ++cut_dead; return; }                             // this customer can no longer be covered
            if (first > lb) lb = first;
            if (cnt < fewest) { fewest = cnt; c = i; }
        }
        if (g + lb > BUDGET) { ++cut_lb; return; }
    } else c = lowest_bit(open);
    for (int j : by_cust[c]) {
        const Route &r = R[j];
        if (g + r.rc > BUDGET) break;
        if (r.mask & covered) continue;
        cur.push_back(j);
        dfs(covered | r.mask, g + r.rc, cost + r.cost, dem_left - r.load);
        cur.pop_back();
        if (stopped) return;
    }
}

int main(int argc, char **argv) {
    if (argc < 2) { std::cerr << "usage: route_item_dp <list file> [--eps E] [--no-memo] [--max-nodes X] [--time-limit S]\n"; return 2; }
    double eps = 1e-6;
    for (int a = 2; a < argc; a++) {
        std::string s = argv[a];
        if (s == "--eps" && a + 1 < argc) eps = std::atof(argv[++a]);
        else if (s == "--no-memo") use_memo = false;
        else if (s == "--max-nodes" && a + 1 < argc) max_nodes = std::atoll(argv[++a]);
        else if (s == "--time-limit" && a + 1 < argc) t_limit = std::atof(argv[++a]);
        else if (s == "--exact-k" && a + 1 < argc) exact_k = std::atoi(argv[++a]);
        else if (s == "--prune") prune = true;
        else if (s == "--memo-cost") memo_cost = true;
        else if (s == "--memo-max" && a + 1 < argc) memo_max = (size_t) std::atoll(argv[++a]);
        else if (a == 2 && s[0] != '-') eps = std::atof(argv[a]);   // old call: route_item_dp <file> <eps>
    }
    std::ifstream in(argv[1]);
    std::string line, tag;
    double ub = 0, lp = 0; int dim = 0;
    long long skipped_art = 0, skipped_nonele = 0;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        ss >> tag;
        if (tag == "ub") { std::string t; int m, n; ss >> ub >> t >> lp >> t >> m >> t >> n >> t >> dim; continue; }
        if (tag == "cap") { long v; ss >> Qcap; while (ss >> v) dem.push_back(v); continue; }
        if (tag != "col") continue;
        Route r; std::string colon; ss >> r.id >> r.cost >> r.rc >> colon;
        r.mask = 0; bool ele = true; int c;
        while (ss >> c) {
            u128 b = (u128) 1 << (c - 1);
            if (r.mask & b) ele = false;
            r.mask |= b; r.seq.push_back(c);
        }
        if (r.cost >= 1e5 || r.seq.empty()) { ++skipped_art; continue; }
        if (!ele) { ++skipped_nonele; continue; }
        if (r.rc < 0) r.rc = 0;
        R.push_back(r);
    }
    int ncust = dim - 1;
    if (ncust > 128 || ncust < 1) { std::cerr << "customers must be 1..128, got " << ncust << "\n"; return 2; }
    FULL = (ncust == 128) ? ~(u128) 0 : (((u128) 1 << ncust) - 1);
    BUDGET = ub - lp + eps;
    by_cust.assign(ncust, {});
    for (int j = 0; j < (int) R.size(); ++j)
        for (int c: R[j].seq) by_cust[c - 1].push_back(j);
    for (auto &v: by_cust) std::sort(v.begin(), v.end(), [](int a, int b) { return R[a].rc < R[b].rc; });
    long long under_gap = 0;
    for (auto &r: R) if (r.rc <= BUDGET) ++under_gap;
    if (Qcap > 0 && (int) dem.size() != ncust) { std::cerr << "cap line has " << dem.size() << " demands, expected " << ncust << "; capacity cut off\n"; Qcap = 0; }
    long dem_total = 0;
    for (int i = 0; i < (int) dem.size(); ++i) dem_total += dem[i];
    for (auto &r: R) { r.load = 0; if (Qcap > 0) for (int c: r.seq) r.load += dem[c - 1]; }

    t0 = now();
    dfs(0, 0.0, 0.0, Qcap > 0 ? dem_total : 0);
    double sec = now() - t0;

    std::printf("file %s\n", argv[1]);
    std::printf("ub %.6f lp_with_cuts %.6f gap %.6f customers %d\n", ub, lp, ub - lp, ncust);
    std::printf("routes_read %zu routes_rc_within_gap %lld skipped_artificial %lld skipped_nonelementary %lld\n",
                R.size(), under_gap, skipped_art, skipped_nonele);
    std::printf("dp_nodes %lld covers_within_gap %lld seconds %.6f complete %d memo %d\n", nodes, covers, sec, stopped ? 0 : 1, use_memo ? 1 : 0);
    std::printf("prune %d memo_cost %d memo_entries %zu memo_full %d cut_cap %lld cut_count %lld cut_dead %lld cut_lb %lld\n",
                prune ? 1 : 0, memo_cost ? 1 : 0, memo.size(), memo_full ? 1 : 0, cut_cap, cut_count, cut_dead, cut_lb);
    if (best_set.empty()) { std::printf("best none\n"); return 0; }
    std::printf("best_true_cost %.6f vehicles %zu\n", best_cost, best_set.size());
    for (int j: best_set) {
        std::printf("  route col %d cost %.4f rc %.6f :", R[j].id, R[j].cost, R[j].rc);
        for (int c: R[j].seq) std::printf(" %d", c);
        std::printf("\n");
    }
    return 0;
}
