"""Build the explainer's data (docs/data/*.js) from the package's own files, checking every number on the way.

Usage: python3 explainer/build_explainer.py          (from the repository root; standard library only)

For each explainer instance (25 customers, without cuts):
  reads   data/n25/<I>.txt              the Solomon instance (first 25 customers)
          inputs/root_lp/n25/<I>.txt    RouteOpt basic's root LP: L, UB and one price per customer (+ vehicle row)
          explainer/lists/<I>.txt       the route list from ours/bin/route_list (explainer/make_lists.sh)
          explainer/lists/<I>.order     the order in which the DP tries each customer's routes (sort_order.cpp)
  checks  every listed route: its cost from the truncated distances, its reduced cost from the prices,
          its time windows and its load; then replays the cumulative-service DP of ours/src/route_item_dp.cpp
          (--prune, as in the reported runs) step by step and asserts the same DP node count, best cost and
          plan as the reported run in logs/nocut_n25/<I>_dp.txt
  writes  docs/data/<I>.js              the instance, the prices, the list and the recorded search
and docs/data/overview.js from results/*.csv (every instance, both sides).
"""
import csv
import json
import math
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
INSTANCES = ["R112", "R102", "R110", "R209", "RC101", "R211"]
EPS = 1e-6
OUT = os.path.join(ROOT, "docs", "data")


def path(*p):
    return os.path.join(ROOT, *p)


def read_instance(i, n=25):
    lines = open(path("data", "n%d" % n, i + ".txt")).read().splitlines()
    cap = None
    nodes = []
    for k, l in enumerate(lines):
        if l.strip().startswith("NUMBER"):
            cap = int(lines[k + 1].split()[1])
        t = l.split()
        if len(t) == 7 and all(re.fullmatch(r"-?\d+(\.\d+)?", x) for x in t):
            nodes.append([float(x) for x in t])
    nodes = nodes[: n + 1]
    assert [int(x[0]) for x in nodes] == list(range(n + 1)), "instance rows out of order"
    return cap, [{"x": x[1], "y": x[2], "q": x[3], "a": x[4], "b": x[5], "s": x[6]} for x in nodes]


def dist(p, q):
    """Euclidean distance truncated to one decimal (travel time = distance), as in the reported runs."""
    return math.floor(math.hypot(p["x"] - q["x"], p["y"] - q["y"]) * 10 + 1e-9) / 10


def read_root(i, n=25):
    head = dual = None
    for l in open(path("inputs", "root_lp", "n%d" % n, i + ".txt")):
        if l.startswith("ub "):
            t = l.split(); head = (float(t[1]), float(t[3]))
        elif l.startswith("dual "):
            dual = [float(x) for x in l.split()[1:]]
    assert head and dual and len(dual) == n + 1
    return head[0], head[1], dual


def read_list(i):
    routes = []
    for l in open(path("explainer", "lists", i + ".txt")):
        if l.startswith("col "):
            a, b = l.split(":")
            t = a.split()
            routes.append({"cost": float(t[2]), "rc": float(t[3]), "seq": [int(x) for x in b.split()]})
    return routes


def read_order(i):
    """The order in which route_item_dp tries each customer's routes (explainer/sort_order.cpp): std::sort does
    not keep the order of routes with equal reduced cost, so the replay takes the order from the C++ code."""
    order = []
    for l in open(path("explainer", "lists", i + ".order")):
        a, b = l.split(":")
        assert int(a.split()[1]) == len(order) + 1
        order.append([int(x) for x in b.split()])
    return order


def check_route(r, nodes, cap, dual):
    seq = [0] + r["seq"] + [0]
    cost = sum(dist(nodes[seq[k]], nodes[seq[k + 1]]) for k in range(len(seq) - 1))
    assert abs(cost - r["cost"]) < 1e-6, ("cost", r, cost)
    rc = cost - sum(dual[c - 1] for c in r["seq"]) - dual[-1]
    assert abs(rc - r["rc"]) < 1e-6, ("reduced cost", r, rc)
    t = 0.0
    for k in range(1, len(seq)):
        p, q = nodes[seq[k - 1]], nodes[seq[k]]
        t = max(t + (p["s"] if k > 1 else 0) + dist(p, q), q["a"])
        assert t <= q["b"] + 1e-9, ("time window", r)
    assert sum(nodes[c]["q"] for c in r["seq"]) <= cap, ("capacity", r)
    assert len(set(r["seq"])) == len(r["seq"])


def replay_dp(routes, order, ub, lp, n):
    """ours/src/route_item_dp.cpp with --prune and the memo, line by line, recording each DP node."""
    R = [dict(r, rc=max(r["rc"], 0.0), mask=sum(1 << (c - 1) for c in r["seq"]), id=j) for j, r in enumerate(routes)]
    full = (1 << n) - 1
    budget = ub - lp + EPS
    by_cust = [[] for _ in range(n)]
    for j, r in enumerate(R):
        for c in r["seq"]:
            by_cust[c - 1].append(j)
    for i, v in enumerate(by_cust):
        assert sorted(v) == sorted(order[i]), "order file does not match the list"
        v[:] = order[i]
        assert all(R[v[k]]["rc"] <= R[v[k + 1]]["rc"] for k in range(len(v) - 1))
    memo, cur, trace = {}, [], []
    best = {"cost": 1e300, "set": None}

    def dfs(covered, g, cost):
        node = {"d": len(cur), "j": cur[-1] if cur else -1, "g": round(g, 6)}
        trace.append(node)
        if covered == full:
            node["e"] = "cover"
            if cost < best["cost"] - 1e-9:
                best["cost"], best["set"] = cost, list(cur)
            return
        key = (covered, len(cur))
        if key in memo and memo[key] <= g + 1e-9:
            node["e"] = "memo"; return
        memo[key] = g
        lb, fewest, c = 0.0, 1 << 30, -1
        x = full & ~covered
        while x:
            i = (x & -x).bit_length() - 1; x &= x - 1
            cnt, first = 0, 0.0
            for j in by_cust[i]:
                r = R[j]
                if g + r["rc"] > budget: break
                if r["mask"] & covered: continue
                if cnt == 0: first = r["rc"]
                cnt += 1
                if cnt >= 16: break
            if cnt == 0:
                node["e"] = "dead"; node["c"] = i + 1; return
            lb = max(lb, first)
            if cnt < fewest: fewest, c = cnt, i
        if g + lb > budget:
            node["e"] = "lb"; node["lb"] = round(lb, 6); return
        node["e"] = "branch"; node["c"] = c + 1; node["lb"] = round(lb, 6)
        for j in by_cust[c]:
            r = R[j]
            if g + r["rc"] > budget: break
            if r["mask"] & covered: continue
            cur.append(j)
            dfs(covered | r["mask"], g + r["rc"], cost + r["cost"])
            cur.pop()

    sys.setrecursionlimit(10000)
    dfs(0, 0.0, 0.0)
    return trace, best


def reported(i):
    s = open(path("logs", "nocut_n25", i + "_dp.txt")).read()
    nodes = int(re.search(r"^dp_nodes (\d+)", s, re.M).group(1))
    best = float(re.search(r"^best_true_cost ([\d.]+)", s, re.M).group(1))
    plan = sorted(tuple(map(int, m.split())) for m in re.findall(r"^  route col \d+ cost \S+ rc \S+ :(.*)$", s, re.M))
    return nodes, best, plan


def write_js(name, obj):
    os.makedirs(OUT, exist_ok=True)
    with open(os.path.join(OUT, name + ".js"), "w", newline="\n") as f:
        f.write("window.SOP = window.SOP || {};\nwindow.SOP[%s] = " % json.dumps(name))
        json.dump(obj, f, separators=(",", ":"))
        f.write(";\n")


def overview():
    rows = []
    for r in csv.DictReader(open(path("results", "results_25_50_v3.csv"))):
        rows.append({"inst": r["instance"], "cls": r["cls"], "n": int(r["customers"]), "ub": r["ub"],
                     "gap": r["root_gap_pct"], "ro": r["ro_status"], "ro_nodes": r["ro_bb_nodes"],
                     "ro_sec": r["ro_after_root_sec"], "sop": r["ours_status"], "routes": r["list_routes"],
                     "sop_sec": r["ours_after_root_sec"], "cut": r["cut_status"], "cut_routes": r["cut_list_routes"], "cut_gap": r["cut_gap_pct"], "rocut": ""})
    for r in csv.DictReader(open(path("results", "results_100_v1.csv"))):
        rows.append({"inst": r["instance"], "cls": r["cls"], "n": 100, "ub": r["ub"], "windows": r["windows"],
                     "gap": r["root_gap_pct"], "ro": r["ro_status"], "ro_nodes": r["ro_bb_nodes"],
                     "ro_sec": r["ro_after_root_sec"], "sop": r["ours_status"], "routes": r["list_routes"],
                     "sop_sec": r["ours_after_root_sec"], "cut": r["cut_status"], "cut_routes": r["cut_list_routes"], "cut_gap": r["cut_gap_pct"],
                     "rocut": r["rocut_status"], "rocut_sec": r["rocut_after_root_sec"],
                     "cut_sec": r["cut_after_root_sec"], "rocut_note": r["rocut_note"]})
    write_js("overview", rows)
    write_js("headline", headline(rows))
    return len(rows)


def headline(rows):
    """The main messages, computed from the result tables and asserted against the numbers in the README."""
    import statistics as st
    num = lambda x: float(x) if x not in ("", None) else None
    gap = lambda r: num(r["gap"]) is not None and num(r["gap"]) > 0
    h = {}
    for n in (25, 50):
        g = [r for r in rows if r["n"] == n and gap(r)]
        both = [r for r in g if r["ro"] == "proved" and r["sop"] == "proved"]
        h["n%d" % n] = {"gap": len(g), "ro_proved": sum(r["ro"] == "proved" for r in g),
                        "sop_proved": sum(r["sop"] == "proved" for r in g), "both": len(both),
                        "ro_median_nodes": st.median(num(r["ro_nodes"]) for r in both),
                        "ro_median_sec": st.median(num(r["ro_sec"]) for r in both),
                        "sop_median_sec": st.median(num(r["sop_sec"]) for r in both)}
    t = [r for r in rows if r["n"] == 100 and r.get("windows") == "tight" and gap(r)]
    ro = [r for r in t if r["ro"] == "proved"]
    both = [r for r in ro if r["sop"] == "proved"]
    h["tight"] = {"gap": len(t), "ro_proved": len(ro), "sop_proved": sum(r["sop"] == "proved" for r in t),
                  "ro_nodes_total": sum(num(r["ro_nodes"]) for r in ro),
                  "ro_median_nodes": st.median(num(r["ro_nodes"]) for r in ro),
                  "both": len(both), "both_ro_median_nodes": st.median(num(r["ro_nodes"]) for r in both),
                  "cut_sop_proved": sum(r["cut"] == "proved" for r in t),
                  "cut_ro_proved": sum(r["rocut"] == "proved" for r in t)}
    w = [r for r in rows if r["n"] == 100 and r.get("windows") == "wide" and r["cut"] != "no gap at root"]
    h["wide"] = {"gap": len(w), "sop_proved": sum(r["cut"] == "proved" for r in w),
                 "list_not_finished": sum(r["cut"] == "list not finished" for r in w),
                 "ro_branched": [r["inst"] for r in w if r["rocut"] == "stopped past root"],
                 "ro_proved": sum(r["rocut"] == "proved" for r in w),
                 "no_root": sum(r["cut"] == "no cut root" for r in w)}
    exp = {("n25", "gap"): 17, ("n25", "sop_proved"): 17, ("n25", "ro_median_nodes"): 3,
           ("n50", "gap"): 28, ("n50", "sop_proved"): 26, ("n50", "ro_proved"): 23, ("n50", "ro_median_nodes"): 19,
           ("tight", "gap"): 19, ("tight", "ro_proved"): 9, ("tight", "sop_proved"): 6,
           ("tight", "ro_nodes_total"): 1779, ("tight", "ro_median_nodes"): 117, ("tight", "both"): 5,
           ("tight", "both_ro_median_nodes"): 27, ("tight", "cut_sop_proved"): 19, ("tight", "cut_ro_proved"): 19,
           ("wide", "gap"): 19, ("wide", "sop_proved"): 4, ("wide", "list_not_finished"): 11, ("wide", "no_root"): 4}
    for (k, f), v in exp.items():
        assert h[k][f] == v, (k, f, h[k][f], v)
    assert h["wide"]["ro_branched"] == ["R202", "R205", "R206", "R210", "RC206"]
    return h


def main():
    for i in INSTANCES:
        cap, nodes = read_instance(i)
        ub, lp, dual = read_root(i)
        routes = read_list(i)
        for r in routes:
            check_route(r, nodes, cap, dual)
        assert all(r["rc"] <= ub - lp + EPS for r in routes)
        trace, best = replay_dp(routes, read_order(i), ub, lp, 25)
        rn, rbest, rplan = reported(i)
        plan = sorted(tuple(routes[j]["seq"]) for j in best["set"])
        assert len(trace) == rn, (i, "DP nodes", len(trace), rn)
        assert abs(best["cost"] - rbest) < 1e-6, (i, "best", best["cost"], rbest)
        assert plan == rplan, (i, "plan")
        write_js(i, {"inst": i, "n": 25, "cap": cap, "nodes": nodes, "ub": ub, "lp": lp, "dual": dual,
                     "routes": [[round(r["cost"], 4), round(max(r["rc"], 0.0), 6), r["seq"]] for r in routes],
                     "trace": [[t["d"], t["j"], t["g"], t["e"], t.get("c", 0), t.get("lb", 0)] for t in trace],
                     "best": best["set"], "best_cost": round(best["cost"], 4)})
        print("%-6s %5d routes checked (cost, reduced cost, windows, load); DP replay %5d nodes, best %.1f: "
              "same as the reported run" % (i, len(routes), len(trace), best["cost"]))
    print("overview: %d instance rows from results/" % overview())


if __name__ == "__main__":
    main()
