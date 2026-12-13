#!/bin/bash
# SOP from a saved root LP, with the settings of the reported runs:
#   step 1  route list: every elementary route with reduced cost <= UB - L (ng-route completion bound, 12 neighbours)
#   step 2  cumulative-service cover DP over that list (--prune; with cuts also --memo-cost)
# Usage: bash run_sop.sh <N customers: 25|50|100> <instance, e.g. R112> [nocut|cuts]
#   nocut: starts from inputs/root_lp/n<N>/<instance>.txt   (RouteOpt basic's root LP)
#   cuts:  starts from inputs/cut_root/n<N>/<instance>.txt  (RouteOpt's root LP after its own cuts)
#   ROOT=<file> starts from another root file instead (e.g. one you produced with run_one.sh or run_ro_cutroot.sh).
# Settings (environment): TLIM seconds per step (default 600), MAXLABELS for the list (default 40000000).
# Output: out/sop_<mode>/n<N>/<instance>_list.json, _list.err, _dp.txt
source "$(dirname "${BASH_SOURCE[0]}")/env.sh"
N=$1; I=$2; MODE=${3:-nocut}
[ -z "$I" ] && { echo "usage: bash run_sop.sh <N> <instance> [nocut|cuts]"; exit 1; }
TLIM=${TLIM:-600}; MAXLABELS=${MAXLABELS:-40000000}
INST="$PKG/data/n$N/$I.txt"
if [ "$MODE" = cuts ]; then
  ROOT=${ROOT:-$PKG/inputs/cut_root/n$N/$I.txt}; LIST="$PKG/ours/bin/route_list_cutsng"; LOPT="--cuts --ng 12"; DOPT="--prune --memo-cost"
else
  ROOT=${ROOT:-$PKG/inputs/root_lp/n$N/$I.txt}; LIST="$PKG/ours/bin/route_list"; LOPT="--ng 12"; DOPT="--prune"
fi
[ -s "$ROOT" ] || { echo "no saved root for $I at $N ($MODE): no gap at the root, or RouteOpt did not finish its root"; exit 0; }
[ -x "$LIST" ] || { echo "build our tools first: make -C ours"; exit 1; }
OUT="$PKG/out/sop_$MODE/n$N"; mkdir -p "$OUT"
L="${TMPDIR:-/tmp}/sop_${MODE}_${N}_$I.txt"

s=$(date +%s.%N)
timeout $((TLIM + 120)) "$LIST" "$INST" "$N" "$ROOT" "$L" $LOPT --max-labels "$MAXLABELS" --time-limit "$TLIM" \
    > "$OUT/${I}_list.json" 2> "$OUT/${I}_list.err"
e=$(date +%s.%N); echo "list_wall $(awk -v a="$s" -v b="$e" 'BEGIN{printf "%.3f", b-a}')" >> "$OUT/${I}_list.err"
if grep -q '"complete": true' "$OUT/${I}_list.json"; then
  s=$(date +%s.%N)
  timeout $((TLIM + 120)) "$PKG/ours/bin/route_item_dp" "$L" $DOPT --time-limit "$TLIM" > "$OUT/${I}_dp.txt" 2>&1
  e=$(date +%s.%N); echo "dp_wall $(awk -v a="$s" -v b="$e" 'BEGIN{printf "%.3f", b-a}')" >> "$OUT/${I}_dp.txt"
  echo "$MODE $N $I: list $(grep -o '"routes": [0-9]*' "$OUT/${I}_list.json" | tail -1) | DP: $(grep -E '^(best|dp_nodes)' "$OUT/${I}_dp.txt" | tr '\n' ' ')"
else
  echo "$MODE $N $I: list not finished (label cap or time limit); nothing proved"
fi
rm -f "$L"
