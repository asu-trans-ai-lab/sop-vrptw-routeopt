#!/bin/bash
# ours from RO's cut root at 100 customers: cut-price list (ng 12 bound with cut penalties), then the DP that compares true cost
W=$WORK; P=$W/sop_nocut_v1; D=$W/cuts100
I=$1; TL=${TL:-600}; L=$TMPDIR/cut100_$I.txt
s=$(date +%s.%N)
$W/cuts50/route_list_cutsng $P/data/n100/$I.txt 100 $D/dumps/$I.txt $L --cuts --ng 12 --max-labels ${MAXLAB:-15000000} --time-limit $TL > $D/ours/${I}_list.json 2> $D/ours/${I}_list.err
e=$(date +%s.%N); echo "list_wall $(awk -v a=$s -v b=$e 'BEGIN{printf "%.3f", b-a}')" >> $D/ours/${I}_list.err
if grep -q '"complete": true' $D/ours/${I}_list.json; then
  s=$(date +%s.%N)
  $W/cuts50/route_item_dp $L --prune --memo-cost --time-limit $TL > $D/ours/${I}_dp.txt 2>&1
  e=$(date +%s.%N); echo "dp_wall $(awk -v a=$s -v b=$e 'BEGIN{printf "%.3f", b-a}')" >> $D/ours/${I}_dp.txt
fi
rm -f $L
python3 - "$I" <<'PY'
import json, re, sys
I = sys.argv[1]; D = '$WORK/cuts100/ours/'
j = json.loads(open(D + I + '_list.json').read().strip().splitlines()[-1])
lw = re.search(r'list_wall ([\d.]+)', open(D + I + '_list.err').read())
try: dp = open(D + I + '_dp.txt').read()
except OSError: dp = ''
h = re.search(r'ub ([\d.]+) lp_with_cuts ([\d.]+) gap ([\d.]+)', dp)
m = re.search(r'dp_nodes (\d+) covers_within_gap \d+ seconds ([\d.e+-]+) complete (\d)', dp); dw = re.search(r'dp_wall ([\d.]+)', dp)
print(I, 'rccs', j['rccs'], 'r1cs', j['r1cs'], 'max_rc_diff', j['max_rc_diff'], 'labels', j['labels'], 'routes', j['routes'], 'complete', j['complete'],
      'list_wall', lw.group(1) if lw else None, 'peak_mb', j['peak_mb'], '| gap', h.group(3) if h else None,
      '| dp nodes', m.group(1) if m else None, 'dp_wall', dw.group(1) if dw else None, 'complete', m.group(3) if m else None)
PY
