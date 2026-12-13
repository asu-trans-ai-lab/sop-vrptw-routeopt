#!/bin/bash
# RouteOpt with its own cuts (cut-dump build: rank-1 and capacity cuts, route enumeration, no learned branching),
# run only to the end of its root. With ROUTEOPT_CUT_DUMP set it writes its root LP after the cuts (value, every row
# dual, cut definitions, columns) each time column generation completes at the root; the last write is the cut root.
# It is stopped as soon as the tree moves past the root, or at TL seconds (default 900).
# Usage: bash run_ro_cutroot.sh <N customers> <instance>
# Output: out/cut_root/n<N>/<instance>.txt (the cut root) and out/ro_cutroot/n<N>/<instance>.txt (RouteOpt's log)
# Then:   ROOT=out/cut_root/n<N>/<instance>.txt bash run_sop.sh <N> <instance> cuts
source "$(dirname "${BASH_SOURCE[0]}")/env.sh"
N=$1; I=$2; TL=${TL:-900}
[ -z "$I" ] && { echo "usage: bash run_ro_cutroot.sh <N> <instance>"; exit 1; }
UB=$(awk -v k="$I" '$1==k{print $2}' "$PKG/data/ub_$N.txt")
[ -z "$UB" ] && { echo "no upper bound for $I at $N"; exit 1; }
mkdir -p "$PKG/out/cut_root/n$N" "$PKG/out/ro_cutroot/n$N"
DUMP="$PKG/out/cut_root/n$N/$I.txt"; LOG="$PKG/out/ro_cutroot/n$N/$I.txt"; rm -f "$DUMP"
s=$(date +%s.%N)
( cd "$PKG/ro" && ROUTEOPT_CUT_DUMP="$DUMP" exec ./bin_cutdump/cvrp_cutdump "$PKG/data/n$N/$I.txt" -u "$UB" > "$LOG" 2>&1 ) &
pid=$!; why=done
while kill -0 $pid 2>/dev/null; do
  sleep 1
  if grep -qE "^idx= [1-9]" "$LOG"; then why=past_root; kill $pid; break; fi
  if [ $(awk -v a="$s" -v b=$(date +%s.%N) 'BEGIN{print int(b-a)}') -ge "$TL" ]; then why=time_limit; kill $pid; break; fi
done
wait $pid 2>/dev/null
e=$(date +%s.%N)
echo "CUTROOT_END $why WALL $(awk -v a="$s" -v b="$e" 'BEGIN{printf "%.2f", b-a}')" >> "$LOG"
echo "$N $I: RouteOpt with cuts ended ($why); cut root $( [ -s "$DUMP" ] && echo written to out/cut_root/n$N/$I.txt || echo not written )"
