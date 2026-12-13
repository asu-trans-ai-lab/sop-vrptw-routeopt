"""One CSV per size from out/n<N>/: both sides without cuts, from the same root LP.
Usage: python3 summarize.py <25|50|100>   ->  out/results_n<N>.csv  (and a short summary on screen)
       python3 summarize.py <N> --tag <TAG>  ->  out/results_n<N>_<TAG>.csv, our side read from out/n<N>/ours_<TAG>/
                                               (a rerun of our side only, made by run_ours.sh; RO columns unchanged)
Columns
  instance, class, customers, ub                  the instance and the upper bound given to both sides
  root_lp, root_gap_pct                           RO's root LP without cuts (exported by RO itself)
  ro_status        proved | time limit | crashed | no result
  ro_bb_nodes      RO's B&B nodes as RO prints them (the root counts as 1)
  ro_sec, ro_root_sec, ro_after_root_sec          RO's own elapsed time, its root part, and the rest (branching)
  ours_status      proved | list not finished | dp not finished | cheaper cover found | no cover | no root LP
                   | list/dp gave no result (the program was stopped before it wrote anything, e.g. out of memory)
  ours_bb_nodes    0 when our list + DP close the gap at the root (no B&B tree at all)
  list_routes, labels, list_sec, list_peak_mb     route_list
  dp_nodes, dp_sec, dp_best                       route_item_dp (search steps, not B&B nodes)
  ours_after_root_sec                             list_sec + dp_sec, the counterpart of ro_after_root_sec
  ours_total_sec                                  the shared root LP time (RO's, without cuts) + ours_after_root_sec
  ro_full_status, ro_full_bb_nodes, ro_full_sec   RO as published (cuts and enumeration on), when run with RO_FULL=1
"""
import csv, json, os, re, sys

PKG = os.path.dirname(os.path.abspath(__file__))


def ro_log(path):
    r = dict(ro_status="no result", ro_bb_nodes="", ro_sec="", ro_root_sec="", ro_lb="", ro_ub="")
    if not os.path.exists(path):
        return r
    txt = open(path, errors="replace").read()
    m = re.search(r"Nodes Explored= (\d+)", txt); r["ro_bb_nodes"] = int(m.group(1)) if m else ""
    m = re.search(r"Elapsed Time= ([\d.]+)", txt); r["ro_sec"] = float(m.group(1)) if m else ""
    m = re.search(r"<LB= ([\d.]+)>", txt); r["ro_lb"] = float(m.group(1)) if m else ""
    m = re.search(r"<UB= ([\d.]+)>", txt); r["ro_ub"] = float(m.group(1)) if m else ""
    rc = re.search(r"RUN_EXIT (\d+)", txt); rc = int(rc.group(1)) if rc else None
    if r["ro_lb"] != "" and r["ro_ub"] != "" and abs(r["ro_lb"] - r["ro_ub"]) < 1e-6:
        r["ro_status"] = "proved"
    elif rc == 124:
        r["ro_status"] = "time limit"
    elif rc not in (0, None):
        r["ro_status"] = "crashed"
    elif r["ro_lb"] != "":
        r["ro_status"] = "stopped with gap"
    last = None
    for line in txt.splitlines():
        m = re.match(r"elapsed time= ([\d.]+)", line.strip())
        if m: last = float(m.group(1))
        if line.startswith("pseudo=") or "#candidates in phase1" in line:   # branching starts (both RO builds print 'pseudo=')
            r["ro_root_sec"] = last; break
    if r["ro_root_sec"] == "" and r["ro_bb_nodes"] == 1 and r["ro_sec"] != "":
        r["ro_root_sec"] = r["ro_sec"]
    return r


def main(n, tag=""):
    out = os.path.join(PKG, "out", f"n{n}")
    ours_dir = "ours" + (f"_{tag}" if tag else "")
    ub = {l.split()[0]: float(l.split()[1]) for l in open(os.path.join(PKG, "data", f"ub_{n}.txt")) if l.strip()}
    rows = []
    for inst in sorted(ub):
        if not os.path.exists(os.path.join(out, "ro", f"{inst}.txt")):
            continue
        if tag and not os.path.exists(os.path.join(out, ours_dir, f"{inst}_list.json")):
            continue        # a tagged rerun covers only the instances it reran
        row = dict(instance=inst, cls=re.match(r"[A-Z]+\d", inst).group(0), customers=n, ub=ub[inst])
        row.update(ro_log(os.path.join(out, "ro", f"{inst}.txt")))
        full = ro_log(os.path.join(out, "ro_full", f"{inst}.txt"))      # RO as published (cuts + enumeration), if run
        row.update(ro_full_status=full["ro_status"], ro_full_bb_nodes=full["ro_bb_nodes"], ro_full_sec=full["ro_sec"])
        if row["ro_sec"] != "" and row["ro_root_sec"] not in ("", None):
            row["ro_after_root_sec"] = round(row["ro_sec"] - row["ro_root_sec"], 3)
        dump = os.path.join(out, "dumps", f"{inst}.txt")
        row["root_lp"] = row["root_gap_pct"] = ""
        ours = dict(ours_status="no root LP", ours_bb_nodes="", list_routes="", labels="", list_sec="", list_peak_mb="",
                    dp_nodes="", dp_sec="", dp_best="", ours_after_root_sec="")
        if not (os.path.exists(dump) and os.path.getsize(dump) > 0) and row["ro_status"] == "proved" and row["ro_bb_nodes"] == 1:
            # RO closed the root with its LP alone (LP value = UB), before any cut round, so it exported nothing:
            # no gap at the root, nothing to list, 0 B&B nodes on both sides.
            row["root_lp"] = row["ro_lb"]; row["root_gap_pct"] = 0.0
            ours.update(ours_status="no gap at root", ours_bb_nodes=0, ours_after_root_sec=0.0)
        elif os.path.exists(dump) and os.path.getsize(dump) > 0:
            head = open(dump).readline().split()
            row["root_lp"] = float(head[3]); row["root_gap_pct"] = round(100 * (ub[inst] - row["root_lp"]) / ub[inst], 4)
            lj = os.path.join(out, ours_dir, f"{inst}_list.json")
            js = None
            if os.path.exists(lj):
                try: js = json.loads(open(lj).read().strip().splitlines()[-1])
                except Exception: js = None
            if js is None:
                ours["ours_status"] = "list gave no result"
            else:
                ours.update(list_routes=js["routes"], labels=js["labels"], list_sec=js["list_sec"], list_peak_mb=js.get("peak_mb", ""))
                if not js["complete"]:
                    ours["ours_status"] = "list not finished"
                else:
                    dp = os.path.join(out, ours_dir, f"{inst}_dp.txt")
                    txt = open(dp).read() if os.path.exists(dp) else ""
                    m = re.search(r"dp_nodes (\d+) covers_within_gap (\d+) seconds ([\d.e+-]+) complete (\d)", txt)
                    b = re.search(r"best_true_cost ([\d.]+)", txt)
                    if not m:
                        ours["ours_status"] = "dp gave no result"
                    else:
                        ours.update(dp_nodes=int(m.group(1)), dp_sec=float(m.group(3)), dp_best=float(b.group(1)) if b else "")
                        ours["ours_after_root_sec"] = round(js["list_sec"] + float(m.group(3)), 4)
                        if m.group(4) != "1":
                            ours["ours_status"] = "dp not finished"
                        elif not b:
                            ours["ours_status"] = "no cover"
                        elif abs(float(b.group(1)) - ub[inst]) < 1e-6:
                            ours["ours_status"] = "proved"; ours["ours_bb_nodes"] = 0
                        elif float(b.group(1)) < ub[inst]:
                            ours["ours_status"] = "cheaper cover found"; ours["ours_bb_nodes"] = 0
                        else:
                            ours["ours_status"] = "no cover"
        row.update(ours)
        # our total = the shared root LP (computed by RO without cuts) + our list and DP
        if ours["ours_after_root_sec"] != "" and row.get("ro_root_sec") not in ("", None):
            row["ours_total_sec"] = round(float(row["ro_root_sec"]) + float(ours["ours_after_root_sec"]), 4)
        rows.append(row)
    if not rows:
        print("no results under", out); return
    cols = ["instance", "cls", "customers", "ub", "root_lp", "root_gap_pct", "ro_status", "ro_bb_nodes", "ro_sec", "ro_root_sec",
            "ro_after_root_sec", "ours_status", "ours_bb_nodes", "list_routes", "labels", "list_sec", "list_peak_mb", "dp_nodes",
            "dp_sec", "dp_best", "ours_after_root_sec", "ours_total_sec", "ro_full_status", "ro_full_bb_nodes", "ro_full_sec"]
    path = os.path.join(PKG, "out", f"results_n{n}" + (f"_{tag}" if tag else "") + ".csv")
    with open(path, "w", newline="") as h:
        w = csv.DictWriter(h, fieldnames=cols, extrasaction="ignore"); w.writeheader(); w.writerows(rows)
    gap = [r for r in rows if r["ours_status"] != "no gap at root"]
    ro_ok = sum(1 for r in gap if r["ro_status"] == "proved")
    us_ok = sum(1 for r in gap if r["ours_status"] == "proved")
    print(f"{len(rows)} instances at {n} customers -> {path}")
    print(f"  {len(rows) - len(gap)} have no gap at the root (both sides: 0 extra work).")
    print(f"  {len(gap)} have a gap: RO basic proved {ro_ok}; we proved {us_ok} with 0 B&B nodes.")
    for r in gap:
        print(f"  {r['instance']:6s} gap {str(r['root_gap_pct']):>8s}%  RO {r['ro_status']:>12s} nodes {str(r['ro_bb_nodes']):>5s} "
              f"after-root {str(r.get('ro_after_root_sec', '')):>8s}s | ours {r['ours_status']:>18s} list {str(r['list_routes']):>9s} "
              f"after-root {str(r['ours_after_root_sec']):>8s}s")


if __name__ == "__main__":
    a = sys.argv[1:]
    tag = a[a.index("--tag") + 1] if "--tag" in a else ""
    main(int(a[0]), tag)
