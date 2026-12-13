#!/bin/bash
# One instance at 100 customers: RO basic (no cuts) with its root dump, then ours from that root
# (ng 12 completion bound, 40M labels, pruned cover DP). 600 s per step.
W=$WORK
source $W/sop_nocut_v1/env.sh
N=100; I=$1; TL=${TL:-600}
OUT=$W/final/n100; mkdir -p $OUT/ro $OUT/dumps $OUT/ours
UB=$(awk -v k="$I" '$1==k{print $2}' $PKG/data/ub_100.txt)
case $I in C2*|R2*|RC2*) BIN=cvrp_single;; *) BIN=cvrp_capmain;; esac
INST=$PKG/data/n100/$I.txt
cd $PKG/ro
s=$(date +%s.%N)
ROUTEOPT_NO_CUTS=1 ROUTEOPT_ROOT_DUMP=$OUT/dumps/$I.txt timeout $TL ./$RO_BASIC_BIN/$BIN $INST -u $UB > $OUT/ro/$I.txt 2>&1
rc=$?; e=$(date +%s.%N)
echo "RUN_EXIT $rc RUN_WALL $(awk -v a=$s -v b=$e 'BEGIN{printf "%.2f", b-a}')" >> $OUT/ro/$I.txt
if [ -s $OUT/dumps/$I.txt ]; then
  L=$TMPDIR/list100_$I.txt
  s=$(date +%s.%N)
  $PKG/ours/bin/route_list $INST $N $OUT/dumps/$I.txt $L --ng 12 --max-labels 40000000 --time-limit $TL > $OUT/ours/${I}_list.json 2> $OUT/ours/${I}_list.err
  e=$(date +%s.%N); echo "list_wall $(awk -v a=$s -v b=$e 'BEGIN{printf "%.3f", b-a}')" >> $OUT/ours/${I}_list.err
  if grep -q '"complete": true' $OUT/ours/${I}_list.json; then
    s=$(date +%s.%N)
    $W/cuts50/route_item_dp $L --prune --time-limit $TL > $OUT/ours/${I}_dp.txt 2>&1
    e=$(date +%s.%N); echo "dp_wall $(awk -v a=$s -v b=$e 'BEGIN{printf "%.3f", b-a}')" >> $OUT/ours/${I}_dp.txt
  fi
  rm -f $L
fi
echo "done $I $(date +%T)"
