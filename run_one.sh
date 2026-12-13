#!/bin/bash
# One instance, both sides without cuts:
#   RO basic: RouteOpt (paper snapshot + HiGHS), no cuts (ROUTEOPT_NO_CUTS=1), no enumeration, no learned branching
#             = plain branch-and-price with RouteOpt's own column generation; it exports its root LP.
#   ours: from that same root LP, route_list lists every elementary route with reduced cost <= UB - L,
#         then route_item_dp searches the list for the cheapest cover. No branch-and-bound tree.
# Usage: bash run_one.sh <N customers: 25|50|100> <instance, e.g. R101>
# Settings (environment): TLIM seconds per run (default 600), MAXLABELS for route_list (default 40000000),
#                         LIST_OPTS options for route_list (default "--ng 12"; add "--bidir" for bidirectional listing),
#                         RO_FULL=1 also runs RO as published (cuts, enumeration, learned branching).
source "$(dirname "${BASH_SOURCE[0]}")/env.sh"
N=$1; I=$2
TLIM=${TLIM:-600}; MAXLABELS=${MAXLABELS:-40000000}
LIST_OPTS=${LIST_OPTS-"--ng 12"}   # v2 default: the ng completion bound (set LIST_OPTS="" for the plain v1 bound)
OUT="$PKG/out/n$N"; mkdir -p "$OUT"/{ro,dumps,lists,ours,ro_full}
UB=$(awk -v k="$I" '$1==k{print $2}' "$PKG/data/ub_$N.txt")
[ -z "$UB" ] && { echo "no upper bound for $I at $N"; exit 1; }
case $I in C2*|R2*|RC2*) BIN=cvrp_single;; *) BIN=cvrp_capmain;; esac
INST="$PKG/data/n$N/$I.txt"

cd "$PKG/ro"
rm -f "$OUT/dumps/$I.txt"
s=$(date +%s.%N)
ROUTEOPT_NO_CUTS=1 ROUTEOPT_ROOT_DUMP="$OUT/dumps/$I.txt" timeout "$TLIM" ./$RO_BASIC_BIN/$BIN "$INST" -u "$UB" > "$OUT/ro/$I.txt" 2>&1
rc=$?; e=$(date +%s.%N)
echo "RUN_EXIT $rc RUN_WALL $(awk -v a="$s" -v b="$e" 'BEGIN{printf "%.2f", b-a}')" >> "$OUT/ro/$I.txt"

if [ -s "$OUT/dumps/$I.txt" ]; then
  timeout $((TLIM + 120)) "$PKG/ours/bin/route_list" "$INST" "$N" "$OUT/dumps/$I.txt" "$OUT/lists/$I.txt" \
      --max-labels "$MAXLABELS" --time-limit "$TLIM" $LIST_OPTS > "$OUT/ours/${I}_list.json" 2> "$OUT/ours/${I}_list.err"
  echo "RUN_EXIT $?" >> "$OUT/ours/${I}_list.err"
  if grep -q '"complete": true' "$OUT/ours/${I}_list.json"; then
    timeout $((TLIM + 120)) "$PKG/ours/bin/route_item_dp" "$OUT/lists/$I.txt" --prune --time-limit "$TLIM" > "$OUT/ours/${I}_dp.txt" 2>&1
  fi
  # the list can be large; keep it only when it is small (set KEEP_LISTS=1 to keep all)
  if [ "${KEEP_LISTS:-0}" != "1" ] && [ $(stat -c %s "$OUT/lists/$I.txt" 2>/dev/null || echo 0) -gt 50000000 ]; then gzip -f "$OUT/lists/$I.txt"; fi
fi

if [ "${RO_FULL:-0}" = "1" ]; then
  timeout "$TLIM" ./$RO_FULL_BIN/$BIN "$INST" -u "$UB" > "$OUT/ro_full/$I.txt" 2>&1
  echo "RUN_EXIT $?" >> "$OUT/ro_full/$I.txt"
fi
echo "done $N $I"
