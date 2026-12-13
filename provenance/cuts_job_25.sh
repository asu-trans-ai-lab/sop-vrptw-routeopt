#!/bin/bash
I=$1; SRC=../host/mnt/c/source_codes/routeopt_sop_screen/src_update/cuts; DATA=../sop_nocut_v1/data/n25; L=$TMPDIR/cut25_$I.txt
../cuts50/route_list_cutsng $DATA/$I.txt 25 $SRC/${I}_25_cutdump.txt $L --cuts --ng 12 --max-labels 100000000 --time-limit 600 > ${I}_list.json 2> ${I}_list.err
if grep -q '"complete": true' ${I}_list.json; then ../cuts50/route_item_dp $L --prune --memo-cost --time-limit 600 > ${I}_dp.txt 2>&1; fi
rm -f $L; echo "done $I"
