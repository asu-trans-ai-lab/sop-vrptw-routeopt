#!/bin/bash
cd $WORK/cuts100
r=$(./cutroot.sh $1)
if [ -s dumps/$1.txt ]; then o=$(./ours.sh $1); else o="$1 no cut dump"; fi
echo "[$(date +%T)] $r || $o"
