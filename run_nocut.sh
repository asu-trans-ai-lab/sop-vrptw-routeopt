#!/bin/bash
# All instances (or the ones named) at one size, several at a time, then one CSV.
# Usage: bash run_nocut.sh <25|50|100> [instance ...]
# Settings (environment): JOBS runs at once (default 6), TLIM seconds per run (default 3600),
#                         MAXLABELS for our list (default 50000000, about 7.5 GB at most per run),
#                         RO_FULL=1 also runs RO as published.
source "$(dirname "${BASH_SOURCE[0]}")/env.sh"
N=$1; shift
[ -z "$N" ] && { echo "usage: bash run_nocut.sh <25|50|100> [instance ...]"; exit 1; }
JOBS=${JOBS:-6}
if [ $# -gt 0 ]; then LIST="$*"; else LIST=$(awk '{print $1}' "$PKG/data/ub_$N.txt"); fi
echo "size $N, $(echo $LIST | wc -w) instances, $JOBS at once, TLIM=${TLIM:-3600}s, MAXLABELS=${MAXLABELS:-50000000}, RO_FULL=${RO_FULL:-0}"
echo $LIST | tr ' ' '\n' | xargs -P "$JOBS" -I{} bash "$PKG/run_one.sh" "$N" {}
python3 "$PKG/summarize.py" "$N"
