// Prints, for each customer, the order in which ours/src/route_item_dp.cpp tries that customer's routes.
// The DP sorts each customer's routes by reduced cost with std::sort, which does not keep the order of ties;
// the explainer's replay (build_explainer.py) uses this order so that it takes exactly the same steps.
// Reading, filtering and sorting are copied from route_item_dp.cpp unchanged.
// Usage: sort_order <list file>   ->   one line per customer: "cust <i> : <route indices in order>"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

typedef unsigned __int128 u128;
struct Route { double cost, rc; u128 mask; std::vector<int> seq; int id; };
static std::vector<Route> R;

int main(int argc, char **argv) {
    if (argc < 2) { std::fprintf(stderr, "usage: sort_order <list file>\n"); return 2; }
    std::ifstream in(argv[1]);
    std::string line, tag;
    int dim = 0;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        ss >> tag;
        if (tag == "ub") { std::string t; double ub, lp; int m, n; ss >> ub >> t >> lp >> t >> m >> t >> n >> t >> dim; continue; }
        if (tag != "col") continue;
        Route r; std::string colon; ss >> r.id >> r.cost >> r.rc >> colon;
        r.mask = 0; bool ele = true; int c;
        while (ss >> c) {
            u128 b = (u128) 1 << (c - 1);
            if (r.mask & b) ele = false;
            r.mask |= b; r.seq.push_back(c);
        }
        if (r.cost >= 1e5 || r.seq.empty()) continue;
        if (!ele) continue;
        if (r.rc < 0) r.rc = 0;
        R.push_back(r);
    }
    int ncust = dim - 1;
    std::vector<std::vector<int>> by_cust(ncust);
    for (int j = 0; j < (int) R.size(); ++j)
        for (int c: R[j].seq) by_cust[c - 1].push_back(j);
    for (auto &v: by_cust) std::sort(v.begin(), v.end(), [](int a, int b) { return R[a].rc < R[b].rc; });
    for (int i = 0; i < ncust; ++i) {
        std::printf("cust %d :", i + 1);
        for (int j: by_cust[i]) std::printf(" %d", j);
        std::printf("\n");
    }
    return 0;
}
