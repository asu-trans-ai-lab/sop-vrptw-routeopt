# RouteOpt builds: not included

This folder is where the scripts expect RouteOpt. Its executables, the HiGHS library and RouteOpt's learned branching
models are not redistributed in this repository. The SOP side (Section 4 of the main README) runs without them.

To rerun the RouteOpt side, build it here:

1. Get RouteOpt at the snapshot used: https://github.com/Zhengzhong-You/IJOC_JUN20_2025, commit `b0ce6340c`
   (You and Yang 2026, *INFORMS Journal on Computing*, https://doi.org/10.1287/ijoc.2025.1415).
2. Apply `../source/routeopt_changes.diff` from the root of that repository (`git apply`). It touches 8 files under
   `code/RouteOpt/packages/`; every change is behind an environment switch, so with no switch set RouteOpt behaves as
   published.
3. Use HiGHS 1.16.1 (https://github.com/ERGO-Code/HiGHS, MIT licence) as the LP and MIP solver, through the adapter in
   `../source/routeopt_adapter/` (`solver_highs.cpp`, `solver_highs.hpp`), in place of Gurobi.
4. Build the cvrp application for VRPTW with RouteOpt's own build instructions, once per setting:
   `../source/basic_tw_capmain.txt` and `../source/basic_tw_single.txt` (no learned branching, `ML_NO_USE`) for
   `bin_basic`; RouteOpt's published cut and enumeration settings with `ML_NO_USE` for `bin_cutdump` (the dump itself is
   switched on at run time by `ROUTEOPT_CUT_DUMP`, see Section 1 of the main README); the published settings, learned
   branching included, for `bin_full`.
5. Place the results as the scripts expect them:

```
ro/bin_basic/cvrp_capmain, ro/bin_basic/cvrp_single
ro/bin_cutdump/cvrp_cutdump
ro/bin_full/cvrp_capmain, ro/bin_full/cvrp_single
ro/lib/libhighs.so.1
ro/model/vrptw_model_1.1.bin, ro/model/vrptw_model_2.1.bin   (RouteOpt's models, from its repository; bin_full only)
```

RouteOpt is GPL-3.0 (Zhengzhong You and Yu Yang, 2026).
