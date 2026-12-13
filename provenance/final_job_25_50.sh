#!/bin/bash
# one instance, ours without cuts, final settings: ng 12 completion bound, pruned cover DP
N=$1; I=$2; B=../sop_nocut_v1; OUT=n$N; mkdir -p $OUT
L=$TMPDIR/list_${N}_$I.txt
s=$(date +%s.%N)
$B/ours/bin/route_list $B/data/n$N/$I.txt $N $B/out/n$N/dumps/$I.txt $L --ng 12 --max-labels 40000000 --time-limit 600 > $OUT/${I}_list.json 2> $OUT/${I}_list.err
e=$(date +%s.%N); echo "list_wall $(python3 -c "print(round($e-$s,3))")" >> $OUT/${I}_list.err
if grep -q '"complete": true' $OUT/${I}_list.json; then
  s=$(date +%s.%N)
  ../cuts50/route_item_dp $L --prune --time-limit 600 > $OUT/${I}_dp.txt 2>&1
  e=$(date +%s.%N); echo "dp_wall $(python3 -c "print(round($e-$s,3))")" >> $OUT/${I}_dp.txt
fi
rm -f $L
echo "done $N $I"
