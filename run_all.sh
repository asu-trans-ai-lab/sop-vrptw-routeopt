#!/bin/bash
# Step by step, small to large: 25 customers, then 50, then 100. After each size the report is rewritten
# (out/report.md and out/report.html), so you can look at it before the next size finishes.
# Usage: bash run_all.sh            (all three sizes)
#        SIZES="25 50" bash run_all.sh
# The settings of run_nocut.sh apply (JOBS, TLIM, MAXLABELS, RO_FULL).
source "$(dirname "${BASH_SOURCE[0]}")/env.sh"
# by default also run RO as published (cuts + enumeration), for the step-by-step comparison; RO_FULL=0 to skip it
export RO_FULL="${RO_FULL:-1}"
for N in ${SIZES:-25 50 100}; do
  echo "================ $N customers  ($(date))"
  bash "$PKG/run_nocut.sh" "$N"
  python3 "$PKG/report.py"
  # also put the report where Windows (and the chat, through the connected folder) can see it
  WIN="${WIN_REPORT_DIR:-/mnt/c/source_codes/routeopt_sop_screen/sop_nocut_report}"
  if [ -d "$(dirname "$WIN")" ]; then
    mkdir -p "$WIN" && cp "$PKG"/out/report.html "$PKG"/out/report.md "$PKG"/out/results_n*.csv "$WIN"/ && echo "report copied to $WIN"
    # the logs too (without the route lists), so problems can be read from Windows or from the chat
    tar czf "$WIN/logs_n$N.tgz" -C "$PKG/out" --exclude="n$N/lists" "n$N" 2>/dev/null && echo "logs copied to $WIN/logs_n$N.tgz"
  fi
done
echo "all done ($(date)). Send back: tar czf sop_nocut_results.tgz out"
