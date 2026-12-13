# Changes to RouteOpt (GPL-3.0)

- `routeopt_changes.diff`: our changes to RouteOpt (You and Yang 2026), against commit `b0ce6340c` of
  https://github.com/Zhengzhong-You/IJOC_JUN20_2025. Every change is behind an environment switch.
- `routeopt_adapter/`: the HiGHS adapter used in place of Gurobi.
- `basic_tw_capmain.txt`, `basic_tw_single.txt`: RouteOpt build settings for the runs without learned branching.

RouteOpt is GPL-3.0, so these files are too; the licence text is in `COPYING`. The rest of the repository is GPL-3.0
as well (`../LICENSE`).
