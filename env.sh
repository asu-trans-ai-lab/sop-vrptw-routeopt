# Sourced by the other scripts: where the package is, and where RO finds its libraries.
PKG="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export PKG
export LD_LIBRARY_PATH="$PKG/ro/lib:$PKG/xgb/xgboost/lib:$PKG/xgb/xgboost.libs${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
# RO binaries (both start with 800,000 labels and double the pool when they need more):
#   bin_basic = RO basic: no cuts, no enumeration (run with ROUTEOPT_NO_CUTS=1) and no learned branching (built with
#               ml_type ML_NO_USE, so RouteOpt's own non-learned branching rule is used; the XGBoost model is never called,
#               although the library is still loaded);
#   bin_full  = RO as published: cuts, enumeration and the learned branching model (XGBoost), as in the paper.
export RO_BASIC_BIN="${RO_BASIC_BIN:-bin_basic}"
export RO_FULL_BIN="${RO_FULL_BIN:-bin_full}"
#   bin_cutdump = RouteOpt with cuts and enumeration, no learned branching (ML_NO_USE); with ROUTEOPT_CUT_DUMP=<file>
#               it writes its root LP after the cuts (used by run_ro_cutroot.sh).
