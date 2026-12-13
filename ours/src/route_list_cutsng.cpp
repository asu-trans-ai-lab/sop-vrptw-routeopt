// route_list.cpp: list every elementary route whose reduced cost is <= UB - L
// (one route per customer set, the cheapest order), for Solomon VRPTW instances.
//
// Base (no switch): the enumerator of the paper's own code, vr_enumerate in vrptw_pricing.cpp
// (SOP V3 package): depth-first labels, two completion bounds (time-indexed and load-indexed,
// non-elementary, 2-cycles excluded), dominance among labels with the same node and visited set.
// Data in tenths: Euclidean distances truncated to one decimal, travel time = distance.
//
// Switches, off by default, each credited to its source:
//   --arc-elim   Arc elimination by reduced cost: drop arc (i,j) when even the cheapest route through it
//                exceeds the gap (forward bound to i + reduced arc cost + backward bound from j).
//                Source: Irnich, Desaulniers, Desrosiers and Hadjar (2010); RouteOpt does this on its
//                bucket graph (You and Yang 2026).
//   --bidir      (next step) bidirectional listing: Righini and Salani (2006); Baldacci, Christofides and
//                Mingozzi (2008); RouteOpt.
//   --cuts FILE  (next step) RouteOpt's rank-1 cut prices with full memory: Jepsen, Petersen, Spoorendonk
//                and Pisinger (2008); Pecin, Pessoa, Poggi and Uchoa (2017); RouteOpt.
//
// Usage: route_list <solomon file> <N> <root dump> <out list> [--arc-elim] [--bidir [--tmid F]] [--max-labels X] [--time-limit S]
// Root dump (from RouteOpt, ROUTEOPT_ROOT_DUMP): "ub U lp L rows R cols C dim D" and "dual y_1 .. y_N y_vehicle".
// Out list: the format read by route_item_dp ("col j cost rc : customers").
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>
using namespace std;

struct Bits { uint64_t w[2] = {0, 0};
    bool has(int i) const { return w[i >> 6] >> (i & 63) & 1; }
    void set(int i) { w[i >> 6] |= 1ULL << (i & 63); }
    bool operator==(const Bits& o) const { return w[0] == o.w[0] && w[1] == o.w[1]; } };
struct BitsHash { size_t operator()(const pair<int, Bits>& k) const {
    return std::hash<uint64_t>()(k.second.w[0] * 1000003ULL ^ k.second.w[1] * 7919ULL ^ (uint64_t)k.first * 0x9E3779B97F4A7C15ULL); } };
struct KeyEq { bool operator()(const pair<int, Bits>& a, const pair<int, Bits>& b) const { return a.first == b.first && a.second == b.second; } };

static int N = 0, M = 0;
static vector<long> D, Q, A, B, S;
static long CAP = 0, H = 0, H1 = 0;
static vector<double> PI;                 // customer duals in tenths, PI[0] = 0
static inline long d(int i, int j) { return D[i * M + j]; }
// --cuts: extra reduced cost per arc from RouteOpt's capacity cuts (tenths); all zero without cuts, so the
// bounds below are unchanged then.
static vector<double> CHG;
static inline double ac(int i, int j) { return (double)D[i * M + j] + CHG[i * M + j]; }
// --cuts: RouteOpt's limited-memory rank-1 cuts. pen = -10 * dual >= 0 (a <= row of a min LP has dual <= 0):
// the reduced cost a route pays each time the cut's count goes up by one.
struct R1C { int row, rhs, den; vector<int> cust, mult; vector<pair<int, int>> mem; double pen; };
static vector<R1C> CUTS;
static int NK = 0, NW = 0;
static vector<uint64_t> MEM;          // MEM[(i*M + j)*NW + word]: the cuts whose arc memory holds {i, j}
static vector<int> MULT;              // MULT[w*NK + k]: multiplier of customer w in cut k (0 if w is not in its set)
static vector<vector<int>> INC;       // INC[w]: the cuts whose set holds w
struct St { uint16_t k; uint8_t s; };
static vector<unsigned> STAMP; static unsigned STAMP_NOW = 0;
// RouteOpt's rule (Rank1CoefficientGetter::getCoefficientExtendR1C), moving along u -> w: a cut whose memory holds
// the arc keeps its state and adds w's multiplier, and its count goes up by one when the state reaches the
// denominator; a cut whose memory does not hold the arc forgets its state; a cut whose set holds w and was not
// carried over starts at w's multiplier. Returns the added reduced cost (sum of pen over the counts).
static double extend_r1c(const St* in, int nin, int u, int w, vector<St>& out) {
    out.clear(); double pen = 0; ++STAMP_NOW;
    const uint64_t* mem = &MEM[((long)u * M + w) * NW];
    for (int a = 0; a < nin; a++) {
        int k = in[a].k;
        if (!((mem[k >> 6] >> (k & 63)) & 1)) continue;          // arc not in memory: state forgotten
        STAMP[k] = STAMP_NOW;
        int st = in[a].s + (w ? MULT[w * NK + k] : 0);
        if (st >= CUTS[k].den) { pen += CUTS[k].pen; st -= CUTS[k].den; }
        if (st > 0) out.push_back({(uint16_t)k, (uint8_t)st});
    }
    if (w) for (int k : INC[w]) if (STAMP[k] != STAMP_NOW) out.push_back({(uint16_t)k, (uint8_t)MULT[w * NK + k]});
    return pen;
}
// the most a label with states a can still pay more than one with states b: sum of pen over the cuts where a's state
// is above b's (the usual rank-1 dominance term)
static double pen_excess(const St* a, int na, const St* b, int nb) {
    ++STAMP_NOW; static vector<int> sb; if ((int)sb.size() < NK) sb.assign(NK, 0);
    for (int x = 0; x < nb; x++) { STAMP[b[x].k] = STAMP_NOW; sb[b[x].k] = b[x].s; }
    double e = 0;
    for (int x = 0; x < na; x++) { int k = a[x].k; int s2 = (STAMP[k] == STAMP_NOW) ? sb[k] : 0; if (a[x].s > s2) e += CUTS[k].pen; }
    return e;
}
static long peak_rss_mb() {   // VmHWM from /proc (Linux); -1 if not available
    ifstream f("/proc/self/status"); string k; long v = -1;
    while (f >> k) { if (k == "VmHWM:") { f >> v; return v / 1024; } }
    return -1;
}
static double now() { return chrono::duration<double>(chrono::steady_clock::now().time_since_epoch()).count(); }
static const double BIG = 1e18;

static void read_solomon(const string& path, int n) {
    ifstream in(path); string line; vector<vector<double>> rows; bool cap_found = false; int lineno = 0;
    while (getline(in, line)) {
        istringstream ss(line); vector<string> tok; string t; while (ss >> t) tok.push_back(t);
        ++lineno;
        if (!cap_found && lineno > 1 && tok.size() == 2 && isdigit(tok[0][0]) && isdigit(tok[1][0])) { CAP = stol(tok[1]); cap_found = true; continue; }
        if (tok.size() == 7 && isdigit(tok[0][0])) { vector<double> r; for (auto& x : tok) r.push_back(stod(x)); rows.push_back(r); }
    }
    N = n; M = n + 1; rows.resize(M);
    D.assign(M * M, 0); Q.assign(M, 0); A.assign(M, 0); B.assign(M, 0); S.assign(M, 0);
    for (int i = 0; i < M; i++) {
        for (int j = 0; j < M; j++) {
            double dx = rows[i][1] - rows[j][1], dy = rows[i][2] - rows[j][2];
            D[i * M + j] = (long)floor(sqrt(dx * dx + dy * dy) * 10 + 1e-9);
        }
        Q[i] = lround(rows[i][3]); A[i] = lround(rows[i][4] * 10); B[i] = lround(rows[i][5] * 10); S[i] = lround(rows[i][6] * 10);
    }
    H = B[0]; H1 = H + 1;
}

// backward bound g[w][T]: min reduced cost from w (service starts at T) back to the depot (the paper's bound 1)
struct BackBound { vector<double> g1, g2; vector<int> s1; };
static BackBound back_bound(const vector<unsigned char>& allowed) {
    BackBound bb; bb.g1.assign((long)M * H1, BIG); bb.g2.assign((long)M * H1, BIG); bb.s1.assign((long)M * H1, -1);
    for (long T = H; T >= 0; T--) for (int w = 1; w < M; w++) {
        if (T < A[w] || T > B[w]) continue;
        double b1 = BIG, b2 = BIG; int f1 = -1;
        auto offer = [&](double v, int k) { if (v < b1) { if (f1 != k) b2 = b1; b1 = v; f1 = k; } else if (k != f1 && v < b2) b2 = v; };
        if (allowed[w * M] && T + S[w] + d(w, 0) <= B[0]) offer(ac(w, 0), 0);
        for (int k = 1; k < M; k++) if (k != w && allowed[w * M + k]) {
            long A2 = max(T + S[w] + d(w, k), A[k]); if (A2 > B[k] || A2 > H) continue;
            long id = (long)k * H1 + A2;
            double v = (bb.s1[id] == w) ? bb.g2[id] : bb.g1[id]; if (v >= 1e17) continue;
            offer(ac(w, k) - PI[k] + v, k);
        }
        long id = (long)w * H1 + T; bb.g1[id] = b1; bb.g2[id] = b2; bb.s1[id] = f1;
    }
    return bb;
}

// Forward bound f[w][T]: min reduced cost of a path depot -> w (including -pi_w) whose service at w starts
// no later than T (non-elementary relaxation, so a valid lower bound). Used by --arc-elim and --bidir.
static vector<double> fwd_bound(const vector<unsigned char>& allowed) {
    vector<double> f((long)M * H1, BIG);
    for (long T = 0; T <= H; T++) for (int w = 1; w < M; w++) {
        long id = (long)w * H1 + T;
        if (T < A[w]) continue;
        if (T > B[w]) { f[id] = f[(long)w * H1 + B[w]]; continue; }
        double v = (T > 0) ? f[id - 1] : BIG;
        if (allowed[0 * M + w] && d(0, w) <= T) v = min(v, (double)d(0, w) - PI[w]);
        for (int k = 1; k < M; k++) if (k != w && allowed[k * M + w]) {
            long tk = T - S[k] - d(k, w); if (tk < A[k]) continue; tk = min(tk, B[k]);
            double fk = f[(long)k * H1 + tk]; if (fk >= 1e17) continue;
            v = min(v, fk + d(k, w) - PI[w]);
        }
        f[id] = v;
    }
    return f;
}

// switch --arc-elim: an arc is dropped when
// min over the service start t at its tail of  f[tail][t] + reduced arc cost + g[head][start at head]  > gamma.
static int arc_elimination(vector<unsigned char>& allowed, double gamma, int& passes) {
    int removed_total = 0; passes = 0;
    for (int pass = 0; pass < 5; pass++) {
        ++passes;
        BackBound bb = back_bound(allowed);
        vector<double> f = fwd_bound(allowed);
        int removed = 0;
        for (int i = 0; i < M; i++) for (int j = 0; j < M; j++) {
            if (i == j || !allowed[i * M + j]) continue;
            double lb = BIG;
            if (i == 0) {                                       // depot -> j
                long tj = max(d(0, j), A[j]);
                if (tj <= B[j]) { long id = (long)j * H1 + tj; lb = d(0, j) - PI[j] + bb.g1[id]; }
            } else if (j == 0) {                                // i -> depot
                for (long t = A[i]; t <= B[i]; t++) {
                    if (t + S[i] + d(i, 0) > B[0]) break;
                    double fi = f[(long)i * H1 + t]; if (fi < 1e17) lb = min(lb, fi + d(i, 0));
                }
            } else {                                            // i -> j
                for (long t = A[i]; t <= B[i]; t++) {
                    long tj = max(t + S[i] + d(i, j), A[j]); if (tj > B[j]) break;
                    double fi = f[(long)i * H1 + t]; if (fi >= 1e17) continue;
                    long id = (long)j * H1 + tj;
                    double gj = (bb.s1[id] == i) ? bb.g2[id] : bb.g1[id]; if (gj >= 1e17) continue;
                    lb = min(lb, fi + d(i, j) - PI[j] + gj);
                }
            }
            if (lb > gamma + 1e-6) { allowed[i * M + j] = 0; ++removed; }
        }
        removed_total += removed;
        if (removed == 0) break;
    }
    return removed_total;
}

struct Label { int node, parent; long t, q; double c; Bits V; bool dead; };
struct Found { Bits V; double rc; vector<int> path; };

// the paper's vr_enumerate, unchanged in logic
static vector<Found> enumerate_mono(const vector<unsigned char>& allowed, double gamma, long maxlabels, double tlim,
                                    int& status, long& nlabels) {
    double t0 = now(); status = 0;
    BackBound bb = back_bound(allowed);
    long C1 = CAP + 1;
    vector<double> h1((long)M * C1, BIG), h2((long)M * C1, BIG); vector<int> t1((long)M * C1, -1);
    for (long r = 0; r <= CAP; r++) for (int w = 1; w < M; w++) {
        double b1 = BIG, b2 = BIG; int f1 = -1;
        auto offer = [&](double v, int k) { if (v < b1) { if (f1 != k) b2 = b1; b1 = v; f1 = k; } else if (k != f1 && v < b2) b2 = v; };
        if (allowed[w * M]) offer((double)d(w, 0), 0);
        for (int k = 1; k < M; k++) if (k != w && allowed[w * M + k] && Q[k] <= r) {
            long id = (long)k * C1 + r - Q[k];
            double v = (t1[id] == w) ? h2[id] : h1[id]; if (v < 1e17) offer(d(w, k) - PI[k] + v, k); }
        long id = (long)w * C1 + r; h1[id] = b1; h2[id] = b2; t1[id] = f1;
    }
    auto bound = [&](int u, int w, long t, long q) { if (w == 0) return 0.0;
        long i1 = (long)w * H1 + t, i2 = (long)w * C1 + CAP - q;
        double a = (bb.s1[i1] == u && u != 0) ? bb.g2[i1] : bb.g1[i1];
        double b = (t1[i2] == u && u != 0) ? h2[i2] : h1[i2];
        return max(a, b); };
    vector<Label> L; L.reserve(1 << 20);
    unordered_map<pair<int, Bits>, vector<int>, BitsHash, KeyEq> at;
    L.push_back({0, -1, 0, 0, 0.0, Bits(), false});
    vector<int> stack{0};
    unordered_map<pair<int, Bits>, pair<double, int>, BitsHash, KeyEq> best_by_set;
    while (!stack.empty()) {
        if (((long)L.size() & 4095) == 0 && (now() - t0 > tlim || (long)L.size() > maxlabels)) { status = 1; break; }
        int li = stack.back(); stack.pop_back();
        if (L[li].dead) continue;
        Label cur = L[li]; int u = cur.node;
        if (u != 0 && allowed[u * M] && cur.t + S[u] + d(u, 0) <= B[0]) {
            double rc = cur.c + d(u, 0);
            if (rc <= gamma + 1e-6) {
                auto key = make_pair(0, cur.V);
                auto it = best_by_set.find(key);
                if (it == best_by_set.end() || rc < it->second.first - 1e-9) best_by_set[key] = {rc, li};
            }
        }
        for (int w = 1; w < M; w++) {
            if (w == u || !allowed[u * M + w] || cur.V.has(w)) continue;
            long t2 = max(cur.t + S[u] + d(u, w), A[w]); if (t2 > B[w]) continue;
            long q2 = cur.q + Q[w]; if (q2 > CAP) continue;
            double c2 = cur.c + d(u, w) - PI[w];
            if (c2 + bound(u, w, t2, q2) > gamma + 1e-6) continue;
            Label nl{w, li, t2, q2, c2, cur.V, false}; nl.V.set(w);
            auto& lst = at[{w, nl.V}];
            bool dom = false;
            for (int e : lst) { const Label& E = L[e]; if (!E.dead && E.c <= c2 + 1e-9 && E.t <= t2) { dom = true; break; } }
            if (dom) continue;
            size_t k2 = 0;
            for (size_t k = 0; k < lst.size(); k++) { Label& E = L[lst[k]]; if (E.dead) continue;
                if (c2 <= E.c + 1e-9 && t2 <= E.t) { E.dead = true; continue; } lst[k2++] = lst[k]; }
            lst.resize(k2);
            L.push_back(nl); lst.push_back(L.size() - 1); stack.push_back(L.size() - 1);
        }
    }
    nlabels = L.size();
    vector<Found> out;
    for (auto& [key, val] : best_by_set) {
        Found fd; fd.V = key.second; fd.rc = val.first;
        for (int x = val.second; x >= 0; x = L[x].parent) fd.path.push_back(L[x].node);
        reverse(fd.path.begin(), fd.path.end()); fd.path.push_back(0);
        out.push_back(fd);
    }
    return out;
}


// switch --cuts with --ng K: a completion bound that also counts the rank-1 penalties.
// Backward ng labels as in route_list's --ng bound (Baldacci, Mingozzi and Roberti 2011): a label at node j stands for
// a path j -> ... -> depot, with tau (latest service start at j), an ng memory, and c = its arc reduced costs (distance
// + capacity-cut prices) minus the duals of the customers after j PLUS the rank-1 penalties of j and the customers after
// j, counted along the path from the depot end with every cut's state starting at zero. Reading a path backward gives
// the same rank-1 penalties as reading it forward: the arc memory holds unordered pairs, the depot is in no cut, and in
// each run of arcs that a cut remembers it pays floor(sum of multipliers / denominator) either way.
// NGBC[w][t] = min over labels at w with tau >= t of c WITHOUT w's own dual and w's own penalty. It is a valid lower
// bound on what the rest of a route adds after the forward label at w, whatever that label's cut states are: a forward
// state s >= 0 at w makes the rest pay at least as much as starting from zero (floor((s + x)/d) >= floor(x/d) in the
// run that continues past w, and the later runs start from zero either way). Every label offers its value to NGBC
// before the dominance test, so dominance (tau no smaller, ng memory a subset, c + pen_excess no larger) only stops
// extensions, which can only leave the bound lower. Used as max(old bounds, NGBC).
static vector<double> NGBC;
static long NGC_LABELS = 0;
static bool build_ngr1c_bound(const vector<unsigned char>& allowed, int K, long maxlab, double tlim, double& secs) {
    double t0 = now();
    vector<Bits> ng(M);
    for (int i = 1; i < M; i++) {
        vector<pair<long, int>> v; for (int j = 1; j < M; j++) if (j != i) v.push_back({d(i, j), j});
        sort(v.begin(), v.end()); ng[i].set(i);
        for (int a = 0; a < K - 1 && a < (int)v.size(); a++) ng[i].set(v[a].second);
    }
    struct NL { int node; long tau; double c; Bits mem; bool dead; long off; int n; };
    vector<NL> L; L.reserve(1 << 20);
    vector<St> pool; pool.reserve(1 << 22);
    vector<vector<int>> at(M), bucket(H + 1);
    NGBC.assign((long)M * H1, BIG);
    L.push_back({0, B[0], 0.0, Bits(), false, 0, 0});
    bucket[B[0]].push_back(0);
    vector<St> ext;
    auto sub = [](const Bits& a, const Bits& b) { return (a.w[0] & ~b.w[0]) == 0 && (a.w[1] & ~b.w[1]) == 0; };
    bool ok = true;
    for (long T = H; T >= 0 && ok; T--) {
        for (size_t bi = 0; bi < bucket[T].size(); bi++) {
            int li = bucket[T][bi];
            if (L[li].dead) continue;
            if (((long)L.size() & 4095) == 0 && ((long)L.size() > maxlab || now() - t0 > tlim)) { ok = false; break; }
            NL cur = L[li]; int j = cur.node;
            for (int k = 1; k < M; k++) {
                if (k == j || !allowed[k * M + j] || cur.mem.has(k)) continue;
                long tau = min(B[k], cur.tau - S[k] - d(k, j)); if (tau < A[k]) continue;
                double cex = cur.c + ac(k, j) - (j ? PI[j] : 0.0);          // the rest after k: no dual or penalty of k
                long id = (long)k * H1 + tau; if (cex < NGBC[id]) NGBC[id] = cex;
                double pen = extend_r1c(pool.data() + cur.off, cur.n, j, k, ext);   // add k, along the arc {k, j}
                double c = cex + pen;
                Bits mem; mem.w[0] = cur.mem.w[0] & ng[k].w[0]; mem.w[1] = cur.mem.w[1] & ng[k].w[1]; mem.set(k);
                const St* ns = ext.data(); int nn = (int)ext.size();
                bool dom = false;
                for (int e : at[k]) { const NL& E = L[e];
                    if (!E.dead && E.tau >= tau && sub(E.mem, mem) && E.c + pen_excess(pool.data() + E.off, E.n, ns, nn) <= c + 1e-9) { dom = true; break; } }
                if (dom) continue;
                size_t k2 = 0;
                for (size_t x = 0; x < at[k].size(); x++) { NL& E = L[at[k][x]]; if (E.dead) continue;
                    if (tau >= E.tau && sub(mem, E.mem) && c + pen_excess(ns, nn, pool.data() + E.off, E.n) <= E.c + 1e-9) { E.dead = true; continue; }
                    at[k][k2++] = at[k][x]; }
                at[k].resize(k2);
                long off = pool.size(); pool.insert(pool.end(), ext.begin(), ext.end());
                L.push_back({k, tau, c, mem, false, off, nn}); at[k].push_back(L.size() - 1); bucket[tau].push_back(L.size() - 1);
            }
        }
        vector<int>().swap(bucket[T]);
    }
    NGC_LABELS = L.size(); secs = now() - t0;
    if (!ok) { NGBC.clear(); return false; }
    for (int w = 1; w < M; w++) for (long t = H - 1; t >= 0; t--) {
        long id = (long)w * H1 + t; NGBC[id] = min(NGBC[id], NGBC[id + 1]); }
    return true;
}

// switch --cuts: the base listing with RouteOpt's cut prices. Reduced cost of a route = sum of arc reduced costs
// (distance + capacity-cut prices) - customer duals - vehicle dual + rank-1 penalties; the bounds use the first two
// terms only (rank-1 penalties are >= 0, so leaving them out keeps the bounds valid). Labels carry their rank-1
// states and their true cost. Dominance (same node and customer set) needs all three: no later start, no higher true
// cost, and a reduced cost that stays no higher whatever the rest of the route pays (pen_excess). For each customer
// set the cheapest route by true cost among those within the gap is kept.
struct LabC { int node, parent; long t, q; double c, cost; Bits V; bool dead; long off; int n; };
struct FoundC { Bits V; double rc, cost; int li; };
static vector<Found> enumerate_mono_cuts(const vector<unsigned char>& allowed, double gamma, long maxlabels, double tlim,
                                         int& status, long& nlabels) {
    double t0 = now(); status = 0;
    BackBound bb = back_bound(allowed);
    long C1 = CAP + 1;
    vector<double> h1((long)M * C1, BIG), h2((long)M * C1, BIG); vector<int> t1((long)M * C1, -1);
    for (long r = 0; r <= CAP; r++) for (int w = 1; w < M; w++) {
        double b1 = BIG, b2 = BIG; int f1 = -1;
        auto offer = [&](double v, int k) { if (v < b1) { if (f1 != k) b2 = b1; b1 = v; f1 = k; } else if (k != f1 && v < b2) b2 = v; };
        if (allowed[w * M]) offer(ac(w, 0), 0);
        for (int k = 1; k < M; k++) if (k != w && allowed[w * M + k] && Q[k] <= r) {
            long id = (long)k * C1 + r - Q[k];
            double v = (t1[id] == w) ? h2[id] : h1[id]; if (v < 1e17) offer(ac(w, k) - PI[k] + v, k); }
        long id = (long)w * C1 + r; h1[id] = b1; h2[id] = b2; t1[id] = f1;
    }
    auto bound = [&](int u, int w, long t, long q) { if (w == 0) return 0.0;
        long i1 = (long)w * H1 + t, i2 = (long)w * C1 + CAP - q;
        double a = (bb.s1[i1] == u && u != 0) ? bb.g2[i1] : bb.g1[i1];
        double b = (t1[i2] == u && u != 0) ? h2[i2] : h1[i2];
        if (!NGBC.empty()) a = max(a, NGBC[i1]);                        // --ng: the bound with rank-1 penalties
        return max(a, b); };
    vector<LabC> L; L.reserve(1 << 20);
    vector<St> pool; pool.reserve(1 << 22);
    unordered_map<pair<int, Bits>, vector<int>, BitsHash, KeyEq> at;
    L.push_back({0, -1, 0, 0, 0.0, 0.0, Bits(), false, 0, 0});
    vector<int> stack{0};
    unordered_map<pair<int, Bits>, FoundC, BitsHash, KeyEq> best_by_set;
    vector<St> ext;
    while (!stack.empty()) {
        if (((long)L.size() & 4095) == 0 && (now() - t0 > tlim || (long)L.size() > maxlabels)) { status = 1; break; }
        int li = stack.back(); stack.pop_back();
        if (L[li].dead) continue;
        LabC cur = L[li]; int u = cur.node;
        if (u != 0 && allowed[u * M] && cur.t + S[u] + d(u, 0) <= B[0]) {
            double rc = cur.c + ac(u, 0), cost = cur.cost + d(u, 0);     // the depot is in no cut's set or memory
            if (rc <= gamma + 1e-6) {
                auto key = make_pair(0, cur.V);
                auto it = best_by_set.find(key);
                if (it == best_by_set.end() || cost < it->second.cost - 1e-9 || (cost < it->second.cost + 1e-9 && rc < it->second.rc - 1e-9))
                    best_by_set[key] = {cur.V, rc, cost, li};
            }
        }
        for (int w = 1; w < M; w++) {
            if (w == u || !allowed[u * M + w] || cur.V.has(w)) continue;
            long t2 = max(cur.t + S[u] + d(u, w), A[w]); if (t2 > B[w]) continue;
            long q2 = cur.q + Q[w]; if (q2 > CAP) continue;
            double pen = extend_r1c(pool.data() + cur.off, cur.n, u, w, ext);
            double c2 = cur.c + ac(u, w) - PI[w] + pen;
            if (c2 + bound(u, w, t2, q2) > gamma + 1e-6) continue;
            double cost2 = cur.cost + d(u, w);
            Bits V2 = cur.V; V2.set(w);
            auto& lst = at[{w, V2}];
            const St* ns = ext.data(); int nn = (int)ext.size();
            bool dom = false;
            for (int e : lst) { const LabC& E = L[e];
                if (!E.dead && E.t <= t2 && E.cost <= cost2 + 1e-9 && E.c + pen_excess(pool.data() + E.off, E.n, ns, nn) <= c2 + 1e-9) { dom = true; break; } }
            if (dom) continue;
            size_t k2 = 0;
            for (size_t k = 0; k < lst.size(); k++) { LabC& E = L[lst[k]]; if (E.dead) continue;
                if (t2 <= E.t && cost2 <= E.cost + 1e-9 && c2 + pen_excess(ns, nn, pool.data() + E.off, E.n) <= E.c + 1e-9) { E.dead = true; continue; }
                lst[k2++] = lst[k]; }
            lst.resize(k2);
            long off = pool.size(); pool.insert(pool.end(), ext.begin(), ext.end());
            L.push_back({w, li, t2, q2, c2, cost2, V2, false, off, nn}); lst.push_back(L.size() - 1); stack.push_back(L.size() - 1);
        }
    }
    nlabels = L.size();
    vector<Found> out;
    for (auto& [key, val] : best_by_set) {
        Found fd; fd.V = key.second; fd.rc = val.rc;
        for (int x = val.li; x >= 0; x = L[x].parent) fd.path.push_back(L[x].node);
        reverse(fd.path.begin(), fd.path.end()); fd.path.push_back(0);
        out.push_back(fd);
    }
    return out;
}

// switch --bidir: bidirectional listing. Same routes as the base listing, built from two halves.
// Forward halves start at the depot and keep only customers whose service starts no later than TMID;
// backward halves start at the depot at the end of the day and keep only customers whose latest start is after TMID.
// A route is the join of one forward half (ending at i, or the empty half at the depot) and one backward half
// (starting at j, or the empty half at the depot), with the arc i -> j as the crossing: the service at j (forward
// clock) must start after TMID, which makes the split of each route unique. Pruning: each half's reduced cost plus a
// valid bound on the other part must stay within gamma. Dominance inside each half: same node and same customer set.
// Source: Righini and Salani (2006) for bidirectional labeling; Baldacci, Christofides and Mingozzi (2008) for route
// enumeration by joining halves; RouteOpt (You and Yang 2026) does the same on its bucket graph.
struct FLab { int node, parent; long t, q; double c; Bits V; bool dead; };
struct BLab { int node, parent; long tau, q; double c; Bits V; bool dead; };   // parent = next node's label (toward the end)

static vector<Found> enumerate_bidir(const vector<unsigned char>& allowed, double gamma, long maxlabels, double tlim,
                                     int& status, long& nlabels, long& nfwd, long& nbwd, long tmid) {
    double t0 = now(); status = 0;
    BackBound bb = back_bound(allowed);
    long C1 = CAP + 1;   // load bound of the base listing (backward direction)
    vector<double> h1((long)M * C1, BIG), h2((long)M * C1, BIG); vector<int> t1((long)M * C1, -1);
    for (long r = 0; r <= CAP; r++) for (int w = 1; w < M; w++) {
        double b1 = BIG, b2 = BIG; int f1 = -1;
        auto offer = [&](double v, int k) { if (v < b1) { if (f1 != k) b2 = b1; b1 = v; f1 = k; } else if (k != f1 && v < b2) b2 = v; };
        if (allowed[w * M]) offer((double)d(w, 0), 0);
        for (int k = 1; k < M; k++) if (k != w && allowed[w * M + k] && Q[k] <= r) {
            long id = (long)k * C1 + r - Q[k];
            double v = (t1[id] == w) ? h2[id] : h1[id]; if (v < 1e17) offer(d(w, k) - PI[k] + v, k); }
        long id = (long)w * C1 + r; h1[id] = b1; h2[id] = b2; t1[id] = f1;
    }
    auto bwd_lb = [&](int u, int w, long t, long q) {     // forward half at w came from u: cheapest way back to the depot
        long i1 = (long)w * H1 + t, i2 = (long)w * C1 + CAP - q;
        double a = (bb.s1[i1] == u && u != 0) ? bb.g2[i1] : bb.g1[i1];
        double b = (t1[i2] == u && u != 0) ? h2[i2] : h1[i2];
        return max(a, b); };
    // Forward bound for backward halves, 2-cycles excluded (without this, wide time windows let the relaxed path
    // bounce between two customers and the bound becomes useless). fe = exact service start T at w; pre = best over
    // starts <= T. Each entry keeps the best value, its predecessor, and the best value with another predecessor.
    struct P3 { double b1; int p1; double b2; };
    auto merge = [](const P3& a, const P3& c) {
        if (a.b1 <= c.b1) return P3{a.b1, a.p1, min(a.b2, c.p1 != a.p1 ? c.b1 : c.b2)};
        return P3{c.b1, c.p1, min(c.b2, a.p1 != c.p1 ? a.b1 : a.b2)}; };
    const P3 NONE{BIG, -1, BIG};
    vector<P3> fe((long)M * H1, NONE), pre((long)M * H1, NONE);
    for (long T = 0; T <= H; T++) for (int w = 1; w < M; w++) {
        long id = (long)w * H1 + T;
        if (T >= A[w] && T <= B[w]) {
            P3 cur = NONE;
            auto offer = [&](double v, int pred) { cur = merge(cur, P3{v, pred, BIG}); };
            if (allowed[0 * M + w] && max(d(0, w), A[w]) == T) offer(d(0, w) - PI[w], 0);
            for (int k = 1; k < M; k++) if (k != w && allowed[k * M + w]) {
                long tk = T - S[k] - d(k, w); if (tk < A[k]) continue;
                const P3& src = (T == A[w]) ? pre[(long)k * H1 + min(tk, B[k])] : (tk <= B[k] ? fe[(long)k * H1 + tk] : NONE);
                double v = (src.p1 == w) ? src.b2 : src.b1; if (v >= 1e17) continue;
                offer(v + d(k, w) - PI[w], k);
            }
            fe[id] = cur;
        }
        pre[id] = (T > 0) ? merge(pre[id - 1], fe[id]) : fe[id];
    }
    auto fwd_lb = [&](int k, int succ, long tau, long q) {   // backward half starting at k, next node succ: cheapest way
        const P3& e = pre[(long)k * H1 + tau];                // from the depot to k (k's own -pi is already in the half)
        double a = (e.p1 == succ && succ != 0) ? e.b2 : e.b1;
        a = (a >= 1e17) ? BIG : a + PI[k];
        long r = CAP - q; if (r < 0) return BIG;              // load: by symmetric distances, the load bound of the base
        long i2 = (long)k * C1 + r;                           // listing read backwards (customers before k use load <= r)
        double b = (t1[i2] == succ && succ != 0) ? h2[i2] : h1[i2];
        return max(a, b); };

    // forward halves
    vector<FLab> F; F.reserve(1 << 20);
    F.push_back({0, -1, A[0], 0, 0.0, Bits(), false});
    { unordered_map<pair<int, Bits>, vector<int>, BitsHash, KeyEq> at;
      vector<int> stack{0};
      while (!stack.empty()) {
          if (((long)F.size() & 4095) == 0 && (now() - t0 > tlim || (long)F.size() > maxlabels)) { status = 1; break; }
          int li = stack.back(); stack.pop_back();
          if (F[li].dead) continue;
          FLab cur = F[li]; int u = cur.node;
          for (int w = 1; w < M; w++) {
              if (w == u || !allowed[u * M + w] || cur.V.has(w)) continue;
              long t2 = max(cur.t + S[u] + d(u, w), A[w]); if (t2 > B[w] || t2 > tmid) continue;
              long q2 = cur.q + Q[w]; if (q2 > CAP) continue;
              double c2 = cur.c + d(u, w) - PI[w];
              if (c2 + bwd_lb(u, w, t2, q2) > gamma + 1e-6) continue;
              FLab nl{w, li, t2, q2, c2, cur.V, false}; nl.V.set(w);
              auto& lst = at[{w, nl.V}];
              bool dom = false;
              for (int e : lst) { const FLab& E = F[e]; if (!E.dead && E.c <= c2 + 1e-9 && E.t <= t2) { dom = true; break; } }
              if (dom) continue;
              size_t k2 = 0;
              for (size_t k = 0; k < lst.size(); k++) { FLab& E = F[lst[k]]; if (E.dead) continue;
                  if (c2 <= E.c + 1e-9 && t2 <= E.t) { E.dead = true; continue; } lst[k2++] = lst[k]; }
              lst.resize(k2);
              F.push_back(nl); lst.push_back(F.size() - 1); stack.push_back(F.size() - 1);
          }
      } }
    nfwd = F.size();
    // backward halves
    vector<BLab> Bk; Bk.reserve(1 << 20);
    Bk.push_back({0, -1, B[0], 0, 0.0, Bits(), false});
    if (status == 0) {
      unordered_map<pair<int, Bits>, vector<int>, BitsHash, KeyEq> at;
      vector<int> stack{0};
      while (!stack.empty()) {
          if (((long)(F.size() + Bk.size()) & 4095) == 0 && (now() - t0 > tlim || (long)(F.size() + Bk.size()) > maxlabels)) { status = 1; break; }
          int li = Bk[stack.back()].dead ? -1 : stack.back(); int popped = stack.back(); stack.pop_back();
          if (li < 0) continue;
          BLab cur = Bk[popped]; int j = cur.node;
          for (int k = 1; k < M; k++) {
              if (k == j || !allowed[k * M + j] || cur.V.has(k)) continue;
              long tau = min(B[k], cur.tau - S[k] - d(k, j)); if (tau < A[k] || tau <= tmid) continue;
              long q2 = cur.q + Q[k]; if (q2 > CAP) continue;
              double c2 = cur.c + d(k, j) - PI[k];
              if (c2 + fwd_lb(k, j, tau, q2) > gamma + 1e-6) continue;
              BLab nl{k, popped, tau, q2, c2, cur.V, false}; nl.V.set(k);
              auto& lst = at[{k, nl.V}];
              bool dom = false;
              for (int e : lst) { const BLab& E = Bk[e]; if (!E.dead && E.c <= c2 + 1e-9 && E.tau >= tau) { dom = true; break; } }
              if (dom) continue;
              size_t k2 = 0;
              for (size_t x = 0; x < lst.size(); x++) { BLab& E = Bk[lst[x]]; if (E.dead) continue;
                  if (c2 <= E.c + 1e-9 && tau >= E.tau) { E.dead = true; continue; } lst[k2++] = lst[x]; }
              lst.resize(k2);
              Bk.push_back(nl); lst.push_back(Bk.size() - 1); stack.push_back(Bk.size() - 1);
          }
      } }
    nbwd = Bk.size();
    nlabels = nfwd + nbwd;
    vector<Found> out;
    if (status != 0) return out;
    // join: forward half F (node i) + arc i -> j + backward half starting at j; or F + return to the depot
    vector<vector<int>> bj(M);
    for (int b = 1; b < (int)Bk.size(); b++) if (!Bk[b].dead) bj[Bk[b].node].push_back(b);
    for (auto& v : bj) sort(v.begin(), v.end(), [&](int a, int b) { return Bk[a].c < Bk[b].c; });
    unordered_map<pair<int, Bits>, pair<double, pair<int, int>>, BitsHash, KeyEq> best_by_set;   // set -> (rc, (F, B or -1))
    auto offer_route = [&](const Bits& V, double rc, int fi, int bi) {
        auto key = make_pair(0, V);
        auto it = best_by_set.find(key);
        if (it == best_by_set.end() || rc < it->second.first - 1e-9) best_by_set[key] = {rc, {fi, bi}};
    };
    for (int fi = 0; fi < (int)F.size(); fi++) {
        const FLab& f = F[fi]; if (f.dead) continue;
        int i = f.node;
        if (i != 0 && allowed[i * M] && f.t + S[i] + d(i, 0) <= B[0]) {          // the whole route is in the forward half
            double rc = f.c + d(i, 0); if (rc <= gamma + 1e-6) offer_route(f.V, rc, fi, -1);
        }
        for (int j = 1; j < M; j++) {
            if (j == i || !allowed[i * M + j] || f.V.has(j) || bj[j].empty()) continue;
            long sj = max(f.t + S[i] + d(i, j), A[j]); if (sj <= tmid || sj > B[j]) continue;   // the crossing arc
            double base = f.c + d(i, j);
            for (int b : bj[j]) {
                const BLab& g = Bk[b];
                if (base + g.c > gamma + 1e-6) break;
                if (sj > g.tau || f.q + g.q > CAP) continue;
                if ((f.V.w[0] & g.V.w[0]) || (f.V.w[1] & g.V.w[1])) continue;
                Bits V = f.V; V.w[0] |= g.V.w[0]; V.w[1] |= g.V.w[1];
                offer_route(V, base + g.c, fi, b);
            }
        }
    }
    for (auto& [key, val] : best_by_set) {
        Found fd; fd.V = key.second; fd.rc = val.first;
        vector<int> fwd; for (int x = val.second.first; x >= 0; x = F[x].parent) fwd.push_back(F[x].node);
        reverse(fwd.begin(), fwd.end());                     // starts with the depot
        fd.path = fwd;
        if (val.second.second >= 0) for (int x = val.second.second; x >= 0; x = Bk[x].parent) fd.path.push_back(Bk[x].node);
        else fd.path.push_back(0);
        out.push_back(fd);
    }
    return out;
}

int main(int argc, char** argv) {
    if (argc < 5) { cerr << "usage: route_list <solomon file> <N> <root dump> <out list> [--arc-elim] [--max-labels X] [--time-limit S]\n"; return 2; }
    string inst = argv[1], dump = argv[3], outp = argv[4]; int n = atoi(argv[2]);
    bool arc_elim = false, bidir = false, cuts = false; long maxlabels = 25000000; double tlim = 300, tmid_frac = 0.5;
    int ngk = 0;
    for (int a = 5; a < argc; a++) {
        string s = argv[a];
        if (s == "--arc-elim") arc_elim = true;
        else if (s == "--max-labels" && a + 1 < argc) maxlabels = atol(argv[++a]);
        else if (s == "--time-limit" && a + 1 < argc) tlim = atof(argv[++a]);
        else if (s == "--bidir") bidir = true;
        else if (s == "--tmid" && a + 1 < argc) tmid_frac = atof(argv[++a]);
        else if (s == "--cuts") cuts = true;
        else if (s == "--ng" && a + 1 < argc) ngk = atoi(argv[++a]);
    }
    if (ngk > 0 && !cuts) { cerr << "--ng here is for --cuts (route_list has --ng without cuts)\n"; return 2; }
    if (cuts && bidir) { cerr << "--cuts with --bidir is not written yet\n"; return 2; }
    read_solomon(inst, n);
    CHG.assign((long)M * M, 0.0);
    double ub = 0, lp = 0; vector<double> y;
    struct RccIn { int row, form; double rhs; vector<int> S, O; };
    vector<RccIn> rccs; vector<pair<double, vector<int>>> rocols;   // RouteOpt's own columns: (rc, sequence), to check
    vector<double> rocost;
    { ifstream in(dump); string line, tag;
      while (getline(in, line)) { istringstream ss(line); ss >> tag;
          if (tag == "ub") { string t; ss >> ub >> t >> lp; }
          else if (tag == "dual") { double v; while (ss >> v) y.push_back(v); if (!cuts) break; }
          else if (tag == "rcc") { RccIn r; string t; int m; ss >> r.row >> r.form >> r.rhs >> t >> m; r.S.resize(m); for (auto& x : r.S) ss >> x;
                                   ss >> t >> m; r.O.resize(m); for (auto& x : r.O) ss >> x; rccs.push_back(r); }
          else if (tag == "r1c") { R1C c; string t; int m; ss >> c.row >> c.rhs >> c.den >> t >> m; c.cust.resize(m); for (auto& x : c.cust) ss >> x;
                                   ss >> t >> m; c.mult.resize(m); for (auto& x : c.mult) ss >> x;
                                   ss >> t >> m; c.mem.resize(m); for (auto& x : c.mem) ss >> x.first >> x.second; CUTS.push_back(c); }
          else if (tag == "col") { int j; double obj, rc; string colon; ss >> j >> obj >> rc >> colon; vector<int> seq; int x;
                                   while (ss >> x) seq.push_back(x); rocols.push_back({rc, seq}); rocost.push_back(obj); } } }
    if ((int)y.size() < N) { cerr << "dump has " << y.size() << " duals, need " << N << "\n"; return 2; }
    double y_veh = (int)y.size() > N ? y[N] : 0.0;
    PI.assign(M, 0.0); for (int i = 1; i <= N; i++) PI[i] = 10 * y[i - 1];
    double gamma = 10 * (ub - lp + y_veh);       // in tenths, without the vehicle dual
    // --cuts: capacity-cut prices go on the arcs (RouteOpt's RCCRCController::priceRCC); rank-1 cuts get their tables
    int bad_sign = 0; double verify_rc = 0, verify_cost = 0; long verified = 0;
    if (cuts) {
        for (auto& r : rccs) {
            double dv = 10 * y[r.row]; if (dv > 1e-7) ++bad_sign;
            auto add = [&](int i, int j, double v) { CHG[i * M + j] += v; CHG[j * M + i] += v; };
            if (r.form == 1) { for (size_t a = 0; a < r.S.size(); a++) for (size_t b = a + 1; b < r.S.size(); b++) add(r.S[a], r.S[b], -dv); }
            else if (r.form == 2) { for (size_t a = 0; a < r.O.size(); a++) for (size_t b = a + 1; b < r.O.size(); b++) add(r.O[a], r.O[b], -dv);
                                    for (int o : r.O) add(0, o, -0.5 * dv); for (int c : r.S) add(0, c, 0.5 * dv); }
            else { cerr << "capacity cut of form " << r.form << " is not handled\n"; return 2; }
        }
        NK = (int)CUTS.size(); NW = (NK + 63) / 64; if (NW == 0) NW = 1;
        MEM.assign((long)M * M * NW, 0); MULT.assign((long)M * max(NK, 1), 0); INC.assign(M, {}); STAMP.assign(max(NK, 1), 0);
        for (int k = 0; k < NK; k++) {
            auto& c = CUTS[k]; c.pen = -10 * y[c.row]; if (c.pen < -1e-7) ++bad_sign;
            for (size_t a = 0; a < c.cust.size(); a++) { MULT[c.cust[a] * NK + k] = c.mult[a]; INC[c.cust[a]].push_back(k); }
            for (auto& [i, j] : c.mem) { MEM[((long)i * M + j) * NW + (k >> 6)] |= 1ULL << (k & 63); MEM[((long)j * M + i) * NW + (k >> 6)] |= 1ULL << (k & 63); }
        }
        if (bad_sign) { cerr << bad_sign << " cut duals have the wrong sign for a <= row; the bounds would not be valid\n"; return 3; }
        // check: rebuild the reduced cost and cost of every column in RouteOpt's LP from these prices
        vector<St> sa, sb;
        for (size_t c = 0; c < rocols.size(); c++) {
            auto& seq = rocols[c].second; if (seq.empty() || rocost[c] >= 1e5) continue;
            double r = 0, cost = 0; int prev = 0; sa.clear();
            for (int v : seq) { double pen = extend_r1c(sa.data(), (int)sa.size(), prev, v, sb); r += ac(prev, v) - PI[v] + pen; cost += d(prev, v); swap(sa, sb); prev = v; }
            r += ac(prev, 0) - 10 * y_veh; cost += d(prev, 0);
            if (fabs(r / 10 - rocols[c].first) > 1e-6 && getenv("ROUTE_LIST_SHOW_MISMATCH")) {
                cerr << "mismatch col " << c << " ours " << r / 10 << " RO " << rocols[c].first << " :"; for (int v : seq) cerr << " " << v; cerr << "\n"; }
            verify_rc = max(verify_rc, fabs(r / 10 - rocols[c].first)); verify_cost = max(verify_cost, fabs(cost / 10 - rocost[c])); ++verified;
        }
    }

    vector<unsigned char> allowed(M * M, 1);
    for (int i = 0; i < M; i++) allowed[i * M + i] = 0;
    long arcs_before = 0; for (auto x : allowed) arcs_before += x;
    double t0 = now(); int passes = 0, removed = 0;
    if (arc_elim) removed = arc_elimination(allowed, gamma, passes);
    double t_arc = now() - t0;
    int status; long nlabels;
    t0 = now();
    long nfwd = 0, nbwd = 0, tmid = (long)(tmid_frac * H);
    bool ng_ok = false; double ng_sec = 0;
    if (ngk > 0) ng_ok = build_ngr1c_bound(allowed, ngk, maxlabels, tlim, ng_sec);
    t0 = now();
    vector<Found> R = cuts ? enumerate_mono_cuts(allowed, gamma, maxlabels, tlim, status, nlabels)
                    : bidir ? enumerate_bidir(allowed, gamma, maxlabels, tlim, status, nlabels, nfwd, nbwd, tmid)
                            : enumerate_mono(allowed, gamma, maxlabels, tlim, status, nlabels);
    double t_enum = now() - t0;

    sort(R.begin(), R.end(), [](const Found& a, const Found& b) { return a.rc < b.rc || (a.rc == b.rc && a.path < b.path); });
    ofstream out(outp);
    out.precision(12);
    out << "ub " << ub << " lp " << lp << " rows " << N + 1 << " cols " << R.size() << " dim " << M << "\n";
    for (size_t c = 0; c < R.size(); c++) {
        long cost = 0; for (size_t k = 1; k < R[c].path.size(); k++) cost += d(R[c].path[k - 1], R[c].path[k]);
        out << "col " << c << " " << cost / 10.0 << " " << R[c].rc / 10.0 - y_veh << " :";
        for (size_t k = 1; k + 1 < R[c].path.size(); k++) out << " " << R[c].path[k];
        out << "\n";
    }
    if (cuts) printf("{\"cuts\": true, \"ng\": %d, \"ng_ok\": %s, \"ng_labels\": %ld, \"ng_sec\": %.4f, \"rccs\": %zu, \"r1cs\": %d, \"checked_cols\": %ld, \"max_rc_diff\": %.2e, \"max_cost_diff\": %.2e, ",
                     ngk, ng_ok ? "true" : "false", NGC_LABELS, ng_sec, rccs.size(), NK, verified, verify_rc, verify_cost);
    else printf("{");
    printf("\"bidir\": %s, \"fwd_labels\": %ld, \"bwd_labels\": %ld, \"arc_elim\": %s, \"arcs_before\": %ld, \"arcs_removed\": %d, \"passes\": %d, \"arc_sec\": %.4f, "
           "\"labels\": %ld, \"routes\": %zu, \"complete\": %s, \"list_sec\": %.4f, \"peak_mb\": %ld}\n",
           bidir ? "true" : "false", nfwd, nbwd, arc_elim ? "true" : "false", arcs_before, removed, passes, t_arc, nlabels, R.size(), status == 0 ? "true" : "false", t_enum, peak_rss_mb());
    return 0;
}
