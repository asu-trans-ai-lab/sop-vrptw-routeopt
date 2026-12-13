# Columns of the result tables

`results_25_50_v3.csv`: one row per Solomon instance and size (25 and 50 customers, 56 instances each).

| Column | Meaning |
|---|---|
| instance, cls, customers | Solomon instance, its class (C1, C2, R1, R2, RC1, RC2), number of customers |
| ub | upper bound given to both sides (published optimum) |
| root_lp, root_gap_pct | RouteOpt basic's root LP value; gap (ub - root_lp) / ub in % |
| ro_status, ro_bb_nodes | RouteOpt basic (no cuts): proved / time limit; B&B nodes, root counted as 1 |
| ro_sec, ro_root_sec, ro_after_root_sec | RouteOpt basic: total seconds, seconds to the root LP, seconds after the root |
| ours_status, ours_bb_nodes | SOP without cuts: proved, list not finished, dp not finished, or no gap at root; 0 nodes when proved |
| list_routes, labels, list_sec, list_peak_mb | SOP step 1: routes listed within the gap, labels created, seconds, peak memory (MB) |
| dp_nodes, dp_sec, dp_best | SOP step 2: DP states expanded, seconds, best cost found (equals ub when the bound is proved tight) |
| ours_after_root_sec, ours_total_sec | SOP seconds after the root (list + DP); plus RouteOpt basic's root time |
| ro_full_status, ro_full_bb_nodes, ro_full_sec | RouteOpt as published (cuts, enumeration, learned branching): status, nodes, total seconds |
| cut_added | 1 where the cut layer was run (RouteOpt added cuts at the root) |
| cut_lp, cut_gap_pct, cut_r1cs | RouteOpt's root after its cuts: LP value, gap in %, number of rank-1 cuts |
| cut_labels, cut_list_routes, cut_list_sec, cut_peak_mb, cut_dp_sec, cut_after_root_sec, cut_status | SOP from that cut root: list and DP as above |

`results_100_v1.csv`: one row per instance at 100 customers; `windows` is tight (C1, R1, RC1) or wide (C2, R2, RC2).
The no-cut columns (`ro_*`, `ours_*`, `list_routes`) are filled for tight windows only. `cut_rccs` counts capacity
cuts. `rocut_status` and `rocut_after_root_sec` are RouteOpt with cuts (cut-dump build) at its root; `rocut_note`
says why it did not prove (went on to branch, out of memory, crashed, 900 s limit at the root).
