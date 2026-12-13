"""Report in the same form as section 7.23.5 of the plan, for every size that has results: out/report.md and out/report.html.
Per size: a headline, one row per instance with a gap at the root, then the median rows, the improvement at the median
(red in the HTML), and the total. At the end, one table across sizes.
Usage: python3 report.py            (reads out/results_n25.csv, out/results_n50.csv, out/results_n100.csv, whichever exist)
"""
import csv, html, os, statistics as st

PKG = os.path.dirname(os.path.abspath(__file__))
SIZES = [25, 50, 100]


def f(x, nd=2):
    try:
        v = float(x)
    except (TypeError, ValueError):
        return "–"
    return f"{v:,.{nd}f}"


def load(n):
    p = os.path.join(PKG, "out", f"results_n{n}.csv")
    return list(csv.DictReader(open(p))) if os.path.exists(p) else None


def size_block(n, rows):
    gap = [r for r in rows if r["ours_status"] != "no gap at root"]
    both = [r for r in gap if r["ro_status"] == "proved" and r["ours_status"] == "proved"]
    only_us = [r["instance"] for r in gap if r["ours_status"] == "proved" and r["ro_status"] != "proved"]
    only_ro = [r["instance"] for r in gap if r["ro_status"] == "proved" and r["ours_status"] != "proved"]
    neither = [r["instance"] for r in gap if r["ro_status"] != "proved" and r["ours_status"] != "proved"]
    faster = sum(1 for r in both if float(r["ours_after_root_sec"]) < float(r["ro_after_root_sec"]))
    ro_ok = sum(1 for r in gap if r["ro_status"] == "proved")
    us_ok = sum(1 for r in gap if r["ours_status"] == "proved")
    s = dict(n=n, total=len(rows), nogap=len(rows) - len(gap), gap=len(gap), ro_ok=ro_ok, us_ok=us_ok, both=len(both),
             faster=faster, only_us=only_us, only_ro=only_ro, neither=neither)
    def med(rs, k):                      # median over the rows that have a value (time-limit rows have no node count)
        v = [float(r[k]) for r in rs if r.get(k) not in ("", None)]
        return st.median(v) if v else None
    if both:
        s.update(med_ro_nodes=med(both, "ro_bb_nodes"), med_ro_sec=med(both, "ro_after_root_sec"),
                 med_us_sec=med(both, "ours_after_root_sec"), med_list=med(both, "list_routes"), med_gap=med(both, "root_gap_pct"))
        s["time_cut_pct"] = 100 * (s["med_ro_sec"] - s["med_us_sec"]) / s["med_ro_sec"] if s["med_ro_sec"] > 0 else None
        s["speedup"] = s["med_ro_sec"] / s["med_us_sec"] if s["med_us_sec"] > 0 else None
    table = []
    for r in gap:
        ro_nodes = r["ro_bb_nodes"] if r["ro_status"] == "proved" else f"{r['ro_bb_nodes'] or '?'} ({r['ro_status']})"
        us_nodes = "0" if r["ours_status"] == "proved" else r["ours_status"]
        lst = f"{int(float(r['list_routes'])):,}" if r["list_routes"] not in ("", None) else "–"
        if r["ours_status"] == "list not finished":
            lst = f"not finished ({int(float(r['labels'])) // 1_000_000} M labels)" if r["labels"] else "not finished"
        table.append([r["instance"], f(r["root_gap_pct"]) + "%", ro_nodes, us_nodes, f(r["ro_after_root_sec"]), lst,
                      f(r["ours_after_root_sec"], 3) if r["ours_status"] == "proved" else "–"])
    extra = []
    if gap:
        extra.append(["Median, all with a gap (RO columns: the ones RO proved)", f(med(gap, "root_gap_pct")) + "%", f(med(gap, "ro_bb_nodes"), 0), "–",
                      f(med(gap, "ro_after_root_sec")), "–", "–"])
    if both:
        extra.append([f"Median, the {len(both)} both proved", f(s["med_gap"]) + "%", f(s["med_ro_nodes"], 0), "0", f(s["med_ro_sec"]),
                      f(s["med_list"], 0), f(s["med_us_sec"], 3)])
        extra.append([f"Improvement at the median ({len(both)} both proved)", "same root",
                      f"{f(s['med_ro_nodes'], 0)} → 0", "100% fewer B&B nodes" if s["med_ro_nodes"] > 0 else "–",
                      f"{f(s['med_ro_sec'])} s → {f(s['med_us_sec'], 3)} s", "–",
                      (f"{s['time_cut_pct']:.1f}% less time ({s['speedup']:.0f}× faster)" if s.get("speedup") else "–")])
        extra.append([f"Total, the {len(both)} both proved", "–", f"{sum(int(float(r['ro_bb_nodes'])) for r in both):,}", "0",
                      f(sum(float(r["ro_after_root_sec"]) for r in both)), f"{sum(int(float(r['list_routes'])) for r in both):,}",
                      f(sum(float(r["ours_after_root_sec"]) for r in both))])
    # incremental ladder, median over the instances with a gap that every method listed here proved
    ladder = None
    full_ok = [r for r in gap if r.get("ro_full_status") == "proved"]
    if full_ok:
        common = [r for r in full_ok if r["ro_status"] == "proved" and r["ours_status"] == "proved" and r.get("ours_total_sec")]
        if common:
            ladder = dict(k=len(common), rows=[
                ["1. RO basic (no cuts, no enumeration, no learned branching)", f(med(common, "ro_bb_nodes"), 0), f(med(common, "ro_sec"))],
                ["2. RO as published (cuts, enumeration, learned branching)", f(med(common, "ro_full_bb_nodes"), 0), f(med(common, "ro_full_sec"))],
                ["3. Ours without cuts (list + DP from the no-cut root)", "0", f(med(common, "ours_total_sec"), 3)],
                ["4. Ours with RO's cut prices", "next version", "next version"]],
                proved=dict(ro=sum(1 for r in gap if r["ro_status"] == "proved"), full=len(full_ok),
                            ours=sum(1 for r in gap if r["ours_status"] == "proved")))
    s["ladder"] = ladder
    return s, table, extra


HEAD = ["Instance", "Root gap", "RO B&B nodes", "Our B&B nodes", "RO time after root (s)", "Our list (routes)", "Our time after root (s)"]


def headline(s):
    cn = (f"{s['n']} 个客户：{s['total']} 个算例里 {s['nogap']} 个不加割根节点就没有间隙。其余 {s['gap']} 个：RO 基础版证出 {s['ro_ok']} 个；"
          f"我们用 0 个分支节点证出 {s['us_ok']} 个。两边都证出的 {s['both']} 个里，我们快的有 {s['faster']} 个。")
    en = (f"{s['n']} customers: {s['nogap']} of {s['total']} have no gap at the root without cuts. On the other {s['gap']}, RO basic "
          f"proves {s['ro_ok']}; we prove {s['us_ok']} with 0 B&B nodes. Of the {s['both']} both prove, we are faster on {s['faster']}.")
    if s.get("speedup"):
        cn += f" 中位数：RO {s['med_ro_nodes']:.0f} 个节点、{s['med_ro_sec']:.2f} 秒，我们 0 个节点、{s['med_us_sec']:.3f} 秒（快 {s['speedup']:.0f} 倍）。"
        en += f" Median: RO {s['med_ro_nodes']:.0f} nodes and {s['med_ro_sec']:.2f} s; we 0 nodes and {s['med_us_sec']:.3f} s ({s['speedup']:.0f}× faster)."
    notes = []
    if s["only_us"]: notes.append("We proved, RO did not: " + ", ".join(s["only_us"]))
    if s["only_ro"]: notes.append("RO proved, we did not: " + ", ".join(s["only_ro"]))
    if s["neither"]: notes.append("Neither proved: " + ", ".join(s["neither"]))
    return cn, en, notes


def main():
    md, ht, summary = [], [], []
    md.append("# 不加割对比报告 / No-cut comparison report\n")
    ht.append("<!DOCTYPE html><html><head><meta charset='utf-8'><title>No-cut comparison</title><style>"
              "body{font-family:system-ui,sans-serif;max-width:1100px;margin:24px auto;padding:0 16px}"
              "table{border-collapse:collapse;margin:8px 0 20px}td,th{border:1px solid #ccc;padding:4px 8px;text-align:right}"
              "td:first-child,th:first-child{text-align:left}th{background:#f2f2f2}tr.imp td{background:#f9bebe;font-weight:bold}"
              "blockquote{border-left:4px solid #888;margin:8px 0;padding:4px 12px;background:#fafafa}</style></head><body>"
              "<h1>不加割对比报告 / No-cut comparison report</h1>")
    for n in SIZES:
        rows = load(n)
        if rows is None:
            continue
        s, table, extra = size_block(n, rows)
        summary.append(s)
        cn, en, notes = headline(s)
        md += [f"## {n} customers\n", f"> **{cn}**\n>\n> **{en}**\n"]
        md.append("| " + " | ".join(HEAD) + " |"); md.append("| " + " | ".join("---" for _ in HEAD) + " |")
        for r in table + extra:
            md.append("| " + " | ".join(str(x) for x in r) + " |")
        md += [""] + [f"- {x}" for x in notes] + [""]
        ht.append(f"<h2>{n} customers</h2><blockquote><b>{html.escape(cn)}</b><br><b>{html.escape(en)}</b></blockquote><table><tr>"
                  + "".join(f"<th>{html.escape(h)}</th>" for h in HEAD) + "</tr>")
        for r in table + extra:
            cls = " class='imp'" if str(r[0]).startswith("Improvement") else ""
            ht.append(f"<tr{cls}>" + "".join(f"<td>{html.escape(str(x))}</td>" for x in r) + "</tr>")
        ht.append("</table>" + "".join(f"<p>{html.escape(x)}</p>" for x in notes))
        L = s.get("ladder")
        if L:
            LH = ["Method", "Median B&B nodes", "Median total seconds (root included)"]
            cap = (f"Step by step, median over the {L['k']} instances with a gap that methods 1 to 3 all proved. Proved: RO basic "
                   f"{L['proved']['ro']}, RO as published {L['proved']['full']}, ours without cuts {L['proved']['ours']} (of {s['gap']}).")
            md += ["Incremental comparison\n", cap + "\n", "| " + " | ".join(LH) + " |", "| --- | --- | --- |"]
            md += ["| " + " | ".join(r) + " |" for r in L["rows"]] + [""]
            ht.append("<h3>Incremental comparison</h3><p>" + html.escape(cap) + "</p><table><tr>" + "".join(f"<th>{h}</th>" for h in LH)
                      + "</tr>" + "".join("<tr>" + "".join(f"<td>{html.escape(x)}</td>" for x in r) + "</tr>" for r in L["rows"]) + "</table>")
    if summary:
        H = ["Customers", "Instances", "No gap at root", "With a gap", "RO proved", "We proved (0 B&B nodes)", "Both proved",
             "We faster", "Median RO nodes", "Median RO s after root", "Median our s after root", "Speed-up at the median"]
        rows = [[s["n"], s["total"], s["nogap"], s["gap"], s["ro_ok"], s["us_ok"], s["both"], s["faster"],
                 f(s.get("med_ro_nodes"), 0), f(s.get("med_ro_sec")), f(s.get("med_us_sec"), 3),
                 (f"{s['speedup']:.0f}×" if s.get("speedup") else "–")] for s in summary]
        md += ["## All sizes\n", "| " + " | ".join(H) + " |", "| " + " | ".join("---" for _ in H) + " |"]
        md += ["| " + " | ".join(str(x) for x in r) + " |" for r in rows]
        ht.append("<h2>All sizes</h2><table><tr>" + "".join(f"<th>{html.escape(h)}</th>" for h in H) + "</tr>"
                  + "".join("<tr>" + "".join(f"<td>{html.escape(str(x))}</td>" for x in r) + "</tr>" for r in rows) + "</table>")
    # by class (C1, C2, R1, R2, RC1, RC2) and size: medians over the instances of that class with a gap
    bc = []
    for n in SIZES:
        rows_n = load(n)
        if not rows_n:
            continue
        for cls in ["C1", "C2", "R1", "R2", "RC1", "RC2"]:
            rs = [r for r in rows_n if r["cls"] == cls]
            g = [r for r in rs if r["ours_status"] != "no gap at root"]
            if not rs:
                continue
            md_ = lambda xs, k, nd=2: f(st.median(float(r[k]) for r in xs), nd) if xs else "\u2013"
            ro_ok = [r for r in g if r["ro_status"] == "proved"]
            full_ok = [r for r in g if r.get("ro_full_status") == "proved"]
            us_ok = [r for r in g if r["ours_status"] == "proved" and r.get("ours_total_sec")]
            bc.append([n, cls, len(rs), len(g), f"{len(ro_ok)}", md_(ro_ok, "ro_bb_nodes", 0), md_(ro_ok, "ro_sec"),
                       f"{len(full_ok)}" if any(r.get("ro_full_status") not in ("", "no result", None) for r in g) else "\u2013",
                       md_(full_ok, "ro_full_bb_nodes", 0), md_(full_ok, "ro_full_sec"), f"{len(us_ok)}", md_(us_ok, "ours_total_sec", 3)])
    if bc:
        H = ["Customers", "Class", "Instances", "With a gap", "RO basic: proved", "median nodes", "median s",
             "RO as published: proved", "median nodes", "median s", "Ours no cuts: proved (0 nodes)", "median s"]
        md += ["## By class\n", "Medians over each class's instances with a gap; seconds include the root.\n",
               "| " + " | ".join(H) + " |", "| " + " | ".join("---" for _ in H) + " |"]
        md += ["| " + " | ".join(str(x) for x in r) + " |" for r in bc]
        ht.append("<h2>By class</h2><p>Medians over each class's instances with a gap; seconds include the root.</p><table><tr>"
                  + "".join(f"<th>{html.escape(h)}</th>" for h in H) + "</tr>"
                  + "".join("<tr>" + "".join(f"<td>{html.escape(str(x))}</td>" for x in r) + "</tr>" for r in bc) + "</table>")
    md.append("\nRO basic = RouteOpt with no cuts, no enumeration and no learned branching (plain branch-and-price); RO's node counts include the root. Ours = list of every route "
              "under the gap + cover DP from the same root LP, no B&B tree. Times start after the shared root LP.\n")
    ht.append("<p>RO basic = RouteOpt with no cuts, no enumeration and no learned branching (plain branch-and-price); RO's node counts include the root. Ours = list of every route "
              "under the gap + cover DP from the same root LP, no B&B tree. Times start after the shared root LP.</p></body></html>")
    os.makedirs(os.path.join(PKG, "out"), exist_ok=True)
    open(os.path.join(PKG, "out", "report.md"), "w").write("\n".join(md))
    open(os.path.join(PKG, "out", "report.html"), "w").write("".join(ht))
    print("report: out/report.md and out/report.html")
    for s in summary:
        print("  " + headline(s)[0])


if __name__ == "__main__":
    main()
