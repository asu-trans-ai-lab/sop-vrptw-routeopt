# Second-order pricing on VRPTW, from RouteOpt's root

**[Live explainer: see it step by step in your browser](https://asu-trans-ai-lab.github.io/sop-vrptw-routeopt/)**
&nbsp;·&nbsp; [How it works](#how-it-works)
&nbsp;·&nbsp; [Check it in ten minutes](#4-quick-check-of-the-sop-side-no-routeopt-needed)
&nbsp;·&nbsp; [Results](#7-results)

First-order prices value each customer on its own. **Second-order pricing also sees how routes fit together.**

LP prices are added up customer by customer. They cannot see two routes competing for the same customer, or a
customer that no route serves. So the root bound has a gap, and branch-and-bound closes it node by node, often with a
tree of tens or hundreds of nodes. We keep the same prices and add a squared penalty: serving a customer twice, or not
at all, is charged. Within the gap, a dynamic program then checks every combination of routes. When it finishes, it is
a certificate that no cheaper plan exists. No tree is grown: the gap is closed at the root. The step only adds reduced
costs; it never solves another LP.

This study builds on RouteOpt (You and Yang 2026, *INFORMS Journal on Computing*,
https://doi.org/10.1287/ijoc.2025.1415): SOP starts from RouteOpt's own root LP, and every RouteOpt number comes from
the code released with that paper.

## How it works

1. **Start from RouteOpt's root LP**: its value L, one price per customer, and the upper bound UB, the cost of the best
   known plan. The gap is UB - L.
2. **List every route within the gap.** A route's reduced cost is its cost minus the prices of the customers it serves
   (and the vehicle price). Any plan costs L plus the reduced costs of its routes plus a slack term that is never
   negative, so a plan cheaper than UB can only use routes whose reduced cost is at most the gap. List them all.
3. **Search their combinations once.** A dynamic program over the cumulative service state (the customers served so far
   and the routes used) adds listed routes that serve no customer twice, drops any state the gap rules out, and finds
   the cheapest plan that serves every customer exactly once. When it finishes, no cheaper plan exists: the search is
   the certificate. No tree is grown and no further LP is solved.

The [explainer](https://asu-trans-ai-lab.github.io/sop-vrptw-routeopt/) shows each step on a real instance;
Section 3 below gives the details.

## Why one square is enough

1. **Linear prices leave a gap.** It is the Lagrangian duality gap of integer programming: linear prices reach at most
   the convex hull, the LP bound.
2. **A penalty on the residual closes it.** Feizollahi, Ahmed and Sun (2017, *Mathematical Programming* 161,
   https://doi.org/10.1007/s10107-016-1012-8) proved that for integer programs an augmented Lagrangian with a norm
   penalty closes the duality gap once the penalty is large enough. Boland and Eberhard (2015, *Mathematical
   Programming* 150, https://doi.org/10.1007/s10107-014-0763-3) studied the augmented Lagrangian dual for integer
   programming.
3. **The residual is an integer.** A customer is served 0, 1 or 2 times, so its residual r sits on the integer lattice,
   and when r is not zero, r squared is at least 1. On the lattice the square is a staircase 0, 1, 4, ...: one parabola
   does the work of many linear supports. With the penalty above the gap UB - L, every plan that misses or repeats a
   customer is priced above the upper bound; only feasible plans remain. The integer lattice picks the supports for us,
   and one penalty is enough.

## What the runs show

1. **25 and 50 customers, no cuts on either side.** Median branch-and-bound nodes: RouteOpt basic 3 and 19, SOP 0;
   every SOP proof is at the root. At 25 customers SOP proves all 17 instances with a root gap; at 50, 26 of 28
   (RouteOpt basic 23).
2. **100 customers, tight windows (19 instances with a root gap).** Without cuts, RouteOpt basic proves 9 within
   600 s and SOP 6. The 9 that RouteOpt basic proves take 1,779 nodes in all (median 117). The fairest comparison is the
   5 instances both prove without cuts: median 27 nodes against 0. From RouteOpt's root after its cuts, SOP proves all
   19 with 0 nodes. But RouteOpt with cuts also closes all 19 at its root, and after the root it is faster (median
   1.4 s against 4.8 s): at this layer node counts do not separate the two.
3. **100 customers, wide windows: the limit of the method.** From RouteOpt's cut root, SOP proves 4; on 11 the list of
   routes within the gap is too long to finish, and 4 had no cut root to start from. RouteOpt with cuts goes on to
   branch on R202, R205, R206, R210 and RC206. Our build of RouteOpt crashed on several of these instances, so its
   numbers here are not yet a fair reference.

**How to read the comparison.** (1) RouteOpt is the version of its paper, with the core algorithm unchanged; only
Gurobi is replaced by the open-source HiGHS, so its seconds are slower than in the paper and node counts are the fairer
measure. (2) "RouteOpt basic" has its cuts switched off; "RouteOpt with cuts" has cuts and route enumeration, without
learned branching. (3) On wide windows our build of RouteOpt crashed on several instances; that is most likely our
problem, not RouteOpt's.

## This repository

This repository holds everything behind the result tables in `results/` (runs of December 2026): the source code of
both sides, the Solomon instances, the root LPs and cut roots that every SOP run started from, the per-instance logs,
the result tables, and the explainer (`docs/`, built by `explainer/build_explainer.py`).

You can check the SOP side in about ten minutes without RouteOpt (Section 4), or rerun everything (Section 5).
**The RouteOpt builds are not included.** The folder `ro/` (RouteOpt executables, the HiGHS library and RouteOpt's
learned branching models) is left out; `ro/README.md` says how to build it. Section 4 needs none of it.

## 1. What was compared

| Name in the results | What it is | Cuts | Route enumeration | Branching | B&B nodes counted |
|---|---|---|---|---|---|
| **RouteOpt basic** (RO basic) | RouteOpt branch-cut-and-price (You and Yang 2026), paper snapshot, run with `ROUTEOPT_NO_CUTS=1`: no capacity cuts and no rank-1 cuts at any node, so RouteOpt never enumerates routes. Built with `ml_type = ML_NO_USE`, so RouteOpt's own (non-learned) branching rule is used. Plain branch-and-price. | none | none | RouteOpt's own rule | root = 1 node |
| **RouteOpt as published** (25 and 50 customers only, reference) | The paper's configuration: cuts, route enumeration and learned branching (XGBoost 2.0.0 models `vrptw_model_1.1/2.1`). | rank-1 + capacity | yes | learned (XGBoost) | root = 1 node |
| **RouteOpt with cuts, cut-dump build** (the cut layer) | Built with `ml_type = ML_NO_USE`; cuts and enumeration as published, no learned branching. With `ROUTEOPT_CUT_DUMP=<file>` it writes its root LP after its cuts (value, all row duals, cut definitions, columns). We stop it as soon as the tree moves past the root, or at 900 s. | rank-1 + capacity | yes (at the root) | not used | root = 1 node |
| **SOP, no cuts** | Starts from RO basic's own root LP (its value L and dual prices). Step 1 lists every elementary route whose reduced cost is at most the gap UB - L. Step 2 is the cumulative-service DP (Section 3) over that list. | none | the list is the enumeration | **none: no tree** | 0 |
| **SOP from RouteOpt's cut root** | Same two steps, starting from the cut-dump build's root LP; route reduced costs include the rank-1 cut prices. | RouteOpt's, priced in | as above | none | 0 |

Every side gets the same upper bound UB: the published optimum (at 100 customers, RouteOpt's `ub_vrptw.txt`).
Time is reported **after the root**: RouteOpt's time after its root LP, SOP's list plus DP time from that same root.

## 2. Solver engines

| Part | Engine |
|---|---|
| RouteOpt LP and MIP solves | **HiGHS 1.16.1** (`ro/lib/libhighs.so.1`) through our adapter `source/routeopt_adapter/solver_highs.cpp`, in place of Gurobi. RouteOpt's core algorithm is unchanged; with HiGHS its seconds are slower than in the paper, so **B&B node counts are the fairer comparison**. |
| RouteOpt pricing | RouteOpt's own labeling on its bucket graph, ng-route relaxation, arc elimination by reduced cost (all left on). |
| RouteOpt learned branching (as published only) | XGBoost 2.0.0, downloaded by `setup.sh`. |
| SOP, steps 1 and 2 | Our C++17 code in `ours/src/`, built with `g++ -O3 -march=native`. **No LP solver and no MIP solver**: SOP reads the root LP that RouteOpt wrote and only adds reduced costs. |

All changes to RouteOpt are in `source/routeopt_changes.diff`, against commit `b0ce6340c` of
https://github.com/Zhengzhong-You/IJOC_JUN20_2025. Each change is behind an environment switch; with no switch set,
RouteOpt behaves as published. The switches: `ROUTEOPT_NO_CUTS`, `ROUTEOPT_ROOT_DUMP`, `ROUTEOPT_CUT_DUMP`,
`ROUTEOPT_NO_ENUM`, `ROUTEOPT_NO_ARCELIM`, `ROUTEOPT_NO_RCC`, `ROUTEOPT_DUMP`. Build settings for the two non-learned
builds are in `source/basic_tw_capmain.txt` and `source/basic_tw_single.txt`.

## 3. SOP setup in detail

**Input.** One root LP: its value L, one dual price per customer plus the vehicle-row dual (and, from a cut root, each
rank-1 cut's dual and definition), and UB. The gap is UB - L.

**Step 1: the route list** (`ours/src/route_list.cpp`, with cuts `ours/src/route_list_cutsng.cpp`).
List every elementary route whose reduced cost is at most UB - L, keeping one route per customer set (its cheapest
order). Depth-first labels from the depot with dominance among labels at the same customer with the same visited set.
A label is dropped when its reduced cost plus a completion bound exceeds the gap; the completion bound comes from the
ng-route relaxation with 12-customer neighbourhoods (`--ng 12`; Baldacci, Mingozzi and Roberti 2011). With cuts, each
route's reduced cost also pays the rank-1 cut duals, and the completion bound counts the cut penalties.
Limits: 40 million labels (100 million for the cut layer at 25 customers; at 100 customers with cuts, 40 million for
R202 and R203, then 15 million so that two lists and RouteOpt fit in 31 GB) and 600 s. A list that hits a limit is
reported as "list not finished"; nothing is proved for that instance.

**Step 2: the cumulative-service DP** (`ours/src/route_item_dp.cpp`).
- *State*: the set of customers already served (the cumulative service state, a 128-bit mask) and the number of routes
  used.
- *Move*: pick the unserved customer with the fewest routes still usable (fewest first); try each listed route that
  serves it and no customer already served, in order of reduced cost.
- *Value*: L + the sum of the chosen routes' reduced costs. This is a lower bound on the true cost of any plan that
  completes it.
- *Prune*: drop a state when its value plus a look-ahead bound exceeds UB. The look-ahead bound is, over the unserved
  customers, the largest of their cheapest usable reduced costs; a customer with no usable route ends the state.
- *Memo*: per (served set, number of routes), keep only the state with the least reduced-cost sum (without cuts, where
  it differs from the true cost by a constant), or with the least true cost so far (`--memo-cost`, with cuts).
- *End*: the cheapest exact cover found is optimal. If none is cheaper than UB, the plan behind UB is optimal. Either
  way the search is the certificate: no cheaper plan exists. No branch-and-bound tree is built.

**Why only exact covers are searched.** Second-order pricing adds rho * sum_i r_i^2 to the LP prices, where r_i is how
many times customer i is served minus 1. The residuals are integers, so any plan that misses or repeats a customer pays
at least rho. With rho above the gap UB - L, every such plan is priced above UB and cannot win. What is left to search
is the exact covers whose reduced cost is within the gap, and that is what Step 2 searches.

Flags used in the reported runs: no cuts `route_item_dp <list> --prune --time-limit 600`; with cuts
`route_item_dp <list> --prune --memo-cost --time-limit 600`.

## 4. Quick check of the SOP side (no RouteOpt needed)

Linux or WSL (tested on Ubuntu 26.04 under WSL), `g++` with C++17, `make`.

```bash
git clone https://github.com/asu-trans-ai-lab/sop-vrptw-routeopt.git
cd sop-vrptw-routeopt
make -C ours                       # builds route_list, route_list_cutsng, route_item_dp on this machine
bash run_sop.sh 25 R112 nocut      # from the saved RouteOpt basic root LP in inputs/root_lp/n25/
bash run_sop.sh 50 RC106 nocut     # RouteOpt basic needs 1,293 B&B nodes here; SOP none
bash run_sop.sh 50 R207 cuts       # from RouteOpt's saved cut root in inputs/cut_root/n50/
```

Each run writes `out/sop_<mode>/n<N>/<instance>_list.json` (routes listed, labels, seconds) and `<instance>_dp.txt`
(DP nodes, best cost, seconds). `python3 check_sop.py` compares every run in `out/` with the reported one in `logs/`.

To rerun every instance and compare in one step:

```bash
bash check_sop.sh smoke            # 25 customers without cuts: under a minute
bash check_sop.sh quick            # 25 and 50 customers, without and with cuts: about 10 minutes
bash check_sop.sh all              # also 100 customers: about 3 hours
```

The comparison covers what does not depend on timing: whether the route list finished, routes listed, DP nodes,
best cost and vehicles. These must match exactly; seconds will differ from machine to machine. The script ends with
`N instances checked, 0 different` and exit status 0 when everything matches.

## 5. Full rerun, both sides

```bash
bash setup.sh                       # builds our tools, downloads XGBoost 2.0.0 once, checks that RouteOpt starts
# no cuts, 25 and 50 customers: RO basic (writes its root LP) + SOP + RO as published
SIZES="25 50" JOBS=4 TLIM=600 MAXLABELS=40000000 bash run_all.sh
# one instance, both sides: bash run_one.sh <N> <instance>      (RO basic, then SOP from its root LP)
# no cuts at 100 customers (tight windows C1, R1, RC1 were run): bash run_one.sh 100 R101
# the cut layer: RouteOpt's cut root, then SOP from it
bash run_ro_cutroot.sh 100 R101     # writes out/cut_root/n100/R101.txt
ROOT=out/cut_root/n100/R101.txt bash run_sop.sh 100 R101 cuts
```

RouteOpt binaries are not included here; build them as `ro/README.md` describes (`ro/bin_basic`, `ro/bin_full`,
`ro/bin_cutdump`). Our tools are always rebuilt on your machine (`-march=native`).

## 6. Settings of the reported runs

| Setting | Value |
|---|---|
| Machine | WSL Ubuntu 26.04, 8 cores, 31 GB |
| Time limit | 600 s per step (RouteOpt run; SOP list; SOP DP); 900 s for RouteOpt's cut root at 100 customers |
| Runs at once | 4 (25 and 50 customers), 3 (100 customers, no cuts), 2 (cut layer at 100 customers) |
| Data | Solomon instances: first 25, first 50, all 100 customers; distances truncated to one decimal; travel time = distance |
| Upper bound | published optimum (100 customers: RouteOpt's `ub_vrptw.txt`), given to both sides |
| Node count | RouteOpt counts its root as 1 node; SOP's proof has 0 |
| Statistics | medians, not means; over the instances that both sides prove |

The exact job scripts as run, with the absolute paths of that machine, are in `provenance/`.

## 7. Results

| | 25 customers | 50 customers | 100, tight windows |
|---|---|---|---|
| Instances with a root gap | 17 | 28 | 19 |
| Proved without cuts: RouteOpt basic / SOP | 17 / 17 | 23 / 26 | 9 / 6 |
| **Median B&B nodes, both proved: RouteOpt basic / SOP** | **3 / 0** | **19 / 0** | **27 / 0** (5 instances) |
| Median seconds after the root, both proved: RouteOpt basic / SOP | 1.16 / 0.033 | 15.58 / 0.238 | 18.79 / 8.381 |
| Proved from RouteOpt's cut root: SOP | 8 of 9 | 2 of 2 (R207, R208) | 19 of 19 (RouteOpt with cuts: 19 at its root) |

At 100 customers with wide windows, SOP proves 4 of 19 from RouteOpt's cut root; on the others the route list did not
finish. Our cut-dump build of RouteOpt proves 5 at its root; on several it crashed or ran out of memory, which is most
likely a problem of our build (HiGHS, dump switch), not of RouteOpt itself.

Files: `results/results_25_50_v3.csv` and `results/results_100_v1.csv` (one row per instance; column guide in
`results/COLUMNS.md`), `results/final_nocut_25_50.csv`, `results/cut_layer_25_50.csv`, `results/cut_layer_n100.csv`.

The scripts in `provenance/` are kept as run; the working directory of those runs is written `$WORK`.

## 8. Folder map

```
README.md                this file
ours/src/                SOP C++ code: route_list.cpp, route_list_cutsng.cpp, route_item_dp.cpp; ours/Makefile
ro/                      not included: build RouteOpt here (see ro/README.md); expected bin_basic, bin_full, bin_cutdump, lib, model
source/                  RouteOpt changes (routeopt_changes.diff), HiGHS adapter, build settings
data/                    Solomon instances n25, n50, n100 and upper bounds ub_25/50/100.txt
inputs/root_lp/          RouteOpt basic root LPs the SOP no-cut runs started from (17, 28, 19 files)
inputs/cut_root/         RouteOpt cut roots the SOP cut-layer runs started from (9, 2, 34 files)
logs/                    per-instance outputs of the reported runs (SOP lists and DP, RouteOpt logs)
results/                 result tables
provenance/              job scripts and summarizers exactly as run
run_sop.sh               SOP from a saved root (Section 4)
run_one.sh, run_all.sh   RouteOpt basic + SOP (+ RouteOpt as published), with the reported settings
run_ro_cutroot.sh        RouteOpt with cuts to its root, writing the cut root
check_sop.sh, check_sop.py  rerun the SOP side and compare with logs/ (Section 4)
docs/                    the explainer (GitHub Pages); explainer/ builds its data and checks every number
setup.sh, env.sh         build and paths; summarize.py, report.py, compare_lists.py helpers
```

## 9. License and credit

RouteOpt is GPL-3.0 (Zhengzhong You and Yu Yang, 2026). RouteOpt binaries and models are not redistributed here. The adapter and the changes in
`source/` are distributed under GPL-3.0 (licence text in `source/COPYING`). Everything else in this repository, the SOP code in `ours/`
included, is also released under GPL-3.0 (`LICENSE`).

References: You, Z. and Yang, Y. (2026). RouteOpt: An Open-Source Modular Exact Solver for Vehicle Routing Problems. *INFORMS Journal on Computing*. https://doi.org/10.1287/ijoc.2025.1415 ; code and data repository: https://doi.org/10.1287/ijoc.2025.1415.cd. Baldacci, R., Mingozzi, A. and Roberti, R. (2011), New route
relaxation and pricing strategies for the vehicle routing problem, *Operations Research* 59(5). Jepsen, M., Petersen,
B., Spoorendonk, S. and Pisinger, D. (2008), Subset-row inequalities applied to the VRPTW, *Operations Research* 56(2).
