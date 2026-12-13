#!/bin/bash
# RO with its cuts (ML_NO_USE build that writes its root LP with cuts to ROUTEOPT_CUT_DUMP); stopped as soon as the
# tree moves past the root (the dump is only written at the root), or at TL seconds.
W=$WORK; source $W/sop_nocut_v1/env.sh
I=$1; TL=${TL:-900}; D=$W/cuts100
UB=$(awk -v k="$I" '$1==k{print $2}' $PKG/data/ub_100.txt)
LOG=$D/ro/$I.txt; rm -f $D/dumps/$I.txt
s=$(date +%s.%N)
( cd $PKG/ro && ROUTEOPT_CUT_DUMP=$D/dumps/$I.txt exec $D/ro_cutdump $PKG/data/n100/$I.txt -u $UB > $LOG 2>&1 ) &
pid=$!; why=done
while kill -0 $pid 2>/dev/null; do
  sleep 1
  if grep -qE "^idx= [1-9]" $LOG; then why=past_root; kill $pid; break; fi
  if [ $(awk -v a=$s -v b=$(date +%s.%N) 'BEGIN{print int(b-a)}') -ge $TL ]; then why=time_limit; kill $pid; break; fi
done
wait $pid 2>/dev/null
e=$(date +%s.%N)
echo "CUTROOT_END $why WALL $(awk -v a=$s -v b=$e 'BEGIN{printf "%.2f", b-a}')" >> $LOG
echo "$I $why $(head -1 $D/dumps/$I.txt 2>/dev/null | cut -d' ' -f1-4,11-14)"
