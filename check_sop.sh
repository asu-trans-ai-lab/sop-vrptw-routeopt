#!/bin/bash
# Rerun the SOP side from the saved root LPs and compare with the reported runs. No RouteOpt needed.
# Usage: bash check_sop.sh [smoke|quick|all]
#   smoke:           25 customers without cuts; under a minute (what the GitHub check runs)
#   quick (default): 25 and 50 customers, without and with RouteOpt's cuts; about 10 minutes on 8 cores
#   all:             also 100 customers; about 3 hours (some lists stop at the 600 s limit, as reported)
# Settings as in the reported runs: TLIM=600 s per step, label caps 40 million (100 million for the cut layer at
# 25 customers; at 100 customers with cuts, 40 million for R202 and R203 and 15 million for the rest).
# JOBS instances run at once (default 4 for quick, 2 for all, as reported; long lists need memory). Result: one line per instance from check_sop.py, and its exit status.
source "$(dirname "${BASH_SOURCE[0]}")/env.sh"
cd "$PKG"
SET=${1:-quick}
MODES="nocut cuts"
case "$SET" in smoke) SIZES="25"; MODES="nocut"; JOBS=${JOBS:-4};; quick) SIZES="25 50"; JOBS=${JOBS:-4};; all) SIZES="25 50 100"; JOBS=${JOBS:-2};;
  *) echo "usage: bash check_sop.sh [smoke|quick|all]"; exit 1;; esac
[ -x ours/bin/route_item_dp ] || make -C ours || exit 1

jobs_list() {
  for N in $SIZES; do
    for MODE in $MODES; do
      case "$MODE/$N" in nocut/25) D=nocut_n25;; nocut/50) D=nocut_n50;; nocut/100) D=nocut_n100_sop;;
                         cuts/25) D=cuts_n25;; cuts/50) D=cuts_n50;; cuts/100) D=cuts_n100_sop;; esac
      for f in logs/$D/*_list.json; do
        I=$(basename "$f" _list.json); CAP=40000000
        [ "$MODE/$N" = cuts/25 ] && CAP=100000000
        [ "$MODE/$N" = cuts/100 ] && { CAP=15000000; [ "$I" = R202 ] || [ "$I" = R203 ] && CAP=40000000; }
        echo "$N $I $MODE $CAP"
      done
    done
  done
}
export PKG
jobs_list | xargs -P "$JOBS" -L 1 bash -c 'MAXLABELS=$4 bash "$PKG/run_sop.sh" $1 $2 $3' _
echo
python3 check_sop.py
