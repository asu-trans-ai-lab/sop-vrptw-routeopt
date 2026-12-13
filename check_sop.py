"""Compare your SOP reruns (out/) with the reported runs (logs/), instance by instance.

Usage: python3 check_sop.py            (checks every instance that has a rerun in out/)

Compared: whether the route list finished, routes listed, DP nodes, best cost, vehicles.
These do not depend on timing, so they must match exactly. Seconds are never compared.
Exit status 0 when everything rerun matches, 1 otherwise.
"""
import json
import os
import re
import sys

PKG = os.path.dirname(os.path.abspath(__file__))
# reported log folder for each (mode, N)
LOGS = {("nocut", 25): "nocut_n25", ("nocut", 50): "nocut_n50", ("nocut", 100): "nocut_n100_sop",
        ("cuts", 25): "cuts_n25", ("cuts", 50): "cuts_n50", ("cuts", 100): "cuts_n100_sop"}


def facts(folder, inst):
    """The timing-free facts of one SOP run, or None if the run is not there."""
    lj = os.path.join(folder, inst + "_list.json")
    if not os.path.isfile(lj):
        return None
    txt = open(lj).read().strip()
    f = {"list_complete": None, "routes": None}
    if txt:
        j = json.loads(txt.splitlines()[-1])
        f["list_complete"] = bool(j.get("complete"))
        f["routes"] = j.get("routes") if f["list_complete"] else None
    dp = os.path.join(folder, inst + "_dp.txt")
    if f["list_complete"] and os.path.isfile(dp):
        d = open(dp).read()
        for key, pat, cast in (("dp_nodes", r"^dp_nodes (\d+)", int),
                               ("dp_complete", r" complete (\d)", int),
                               ("best_cost", r"^best_true_cost ([\d.]+)", float),
                               ("vehicles", r"^best_true_cost [\d.]+ vehicles (\d+)", int)):
            m = re.search(pat, d, re.M)
            f[key] = cast(m.group(1)) if m else None
    return f


def main():
    checked = bad = 0
    for (mode, n), logdir in sorted(LOGS.items()):
        mine = os.path.join(PKG, "out", "sop_" + mode, "n%d" % n)
        if not os.path.isdir(mine):
            continue
        ref = os.path.join(PKG, "logs", logdir)
        for name in sorted(os.listdir(mine)):
            if not name.endswith("_list.json"):
                continue
            inst = name[:-len("_list.json")]
            a, b = facts(mine, inst), facts(ref, inst)
            checked += 1
            if b is None:
                print("%-5s %3d %-6s no reported run to compare with" % (mode, n, inst))
                continue
            keys = set(a) | set(b)
            if b.get("dp_complete") == 0:
                # the reported DP stopped at its time limit: how far it got depends on the machine, so compare the
                # list only; a rerun that finishes is reported, not counted as a difference
                keys = {"list_complete", "routes"}
            diff = {k: (a.get(k), b.get(k)) for k in keys if a.get(k) != b.get(k)}
            if diff:
                bad += 1
                print("%-5s %3d %-6s DIFFERENT %s" % (mode, n, inst, diff))
            elif not a["list_complete"]:
                print("%-5s %3d %-6s same (list not finished, as reported)" % (mode, n, inst))
            elif b.get("dp_complete") == 0:
                note = ("DP stopped at the time limit, as reported" if a.get("dp_complete") == 0 else
                        "DP finished here (best %s); the reported run stopped at the time limit" % a.get("best_cost"))
                print("%-5s %3d %-6s same list of %d routes; %s" % (mode, n, inst, a["routes"], note))
            else:
                print("%-5s %3d %-6s same (best %.1f, %d DP nodes)" % (mode, n, inst, a["best_cost"], a["dp_nodes"]))
    print("\n%d instances checked, %d different" % (checked, bad))
    if checked == 0:
        print("nothing to check: run bash run_sop.sh ... or bash check_sop.sh first")
    return 1 if bad or checked == 0 else 0


if __name__ == "__main__":
    sys.exit(main())
