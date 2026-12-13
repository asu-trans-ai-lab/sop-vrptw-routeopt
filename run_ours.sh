#!/bin/bash
# Our side only, again, from the root LP that RO basic already exported (out/n<N>/dumps/<instance>.txt).
# RO is not run again. Use it to try other options for our list, e.g. bidirectional listing.
# Usage: TAG=bidir LIST_OPTS="--bidir" bash run_ours.sh <N customers> <instance>
# Output goes to out/n<N>/ours_<TAG>/ (and lists to out/n<N>/lists_<TAG>/), next to the first run's out/n<N>/ours/.
# Then: python3 summarize.py <N> --tag <TAG>   ->  out/results_n<N>_<TAG>.csv
# Settings (environment): TLIM seconds (default 600), MAXLABELS (default 40000000), LIST_OPTS (default "--ng 12"), TAG (default alt).
source "$(dirname "${BASH_SOURCE[0]}")/env.sh"
N=$1; I=$2; TAG=${TAG:-alt}; LIST_OPTS=${LIST_OPTS-"--ng 12"}
TLIM=${TLIM:-600}; MAXLABELS=${MAXLABELS:-40000000}; LIST_OPTS=${LIST_OPTS-"--ng 12"}
OUT="$PKG/out/n$N"; D="$OUT/ours_$TAG"; L="$OUT/lists_$TAG"; mkdir -p "$D" "$L"
INST="$PKG/data/n$N/$I.txt"; DUMP="$OUT/dumps/$I.txt"
[ -s "$DUMP" ] || { echo "no root LP dump for $I at $N (no gap at the root, or RO did not finish its root)"; exit 0; }

timeout $((TLIM + 120)) "$PKG/ours/bin/route_list" "$INST" "$N" "$DUMP" "$L/$I.txt" \
    --max-labels "$MAXLABELS" --time-limit "$TLIM" $LIST_OPTS > "$D/${I}_list.json" 2> "$D/${I}_list.err"
echo "RUN_EXIT $?" >> "$D/${I}_list.err"
if grep -q '"complete": true' "$D/${I}_list.json"; then
  timeout $((TLIM + 120)) "$PKG/ours/bin/route_item_dp" "$L/$I.txt" --prune --time-limit "$TLIM" > "$D/${I}_dp.txt" 2>&1
fi
if [ "${KEEP_LISTS:-0}" != "1" ] && [ $(stat -c %s "$L/$I.txt" 2>/dev/null || echo 0) -gt 50000000 ]; then gzip -f "$L/$I.txt"; fi
echo "done $N $I ($TAG)"
