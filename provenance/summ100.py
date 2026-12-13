"""One CSV for final/n100: RO basic (no cuts) and ours (ng 12, 40M labels, pruned DP), times after the shared root."""
import sys, os, re, json, csv, glob
W = '$WORK'
sys.path.insert(0, W + '/sop_nocut_v1')
from summarize import ro_log
D = W + '/final/n100'
ub = dict(l.split()[:2] for l in open(W + '/sop_nocut_v1/data/ub_100.txt') if l.strip())
rows = []
for f in sorted(glob.glob(D + '/ro/*.txt')):
    I = os.path.basename(f)[:-4]
    r = dict(instance=I, cls=re.match(r'[A-Z]+\d', I).group(0), customers=100, ub=float(ub[I]))
    r.update(ro_log(f))
    if r['ro_sec'] != '' and r['ro_root_sec'] not in ('', None):
        r['ro_after_root_sec'] = round(r['ro_sec'] - r['ro_root_sec'], 3)
    dump = D + '/dumps/' + I + '.txt'
    if not os.path.exists(dump) or os.path.getsize(dump) == 0:
        r.update(root_lp=r.get('ro_lb', ''), root_gap_pct=0.0, ours_status='no gap at root', ours_bb_nodes=0, ours_after_root_sec=0.0)
        rows.append(r); continue
    head = open(dump).readline().split()
    r['root_lp'] = float(head[3]); r['root_gap_pct'] = round(100 * (r['ub'] - r['root_lp']) / r['ub'], 4)
    js = D + '/ours/' + I + '_list.json'
    try: j = json.loads(open(js).read().strip().splitlines()[-1])
    except Exception: j = None
    err = open(D + '/ours/' + I + '_list.err').read() if os.path.exists(D + '/ours/' + I + '_list.err') else ''
    lw = re.search(r'list_wall ([\d.]+)', err)
    if j is None:
        r['ours_status'] = 'list failed'; rows.append(r); continue
    r.update(labels=j['labels'], list_routes=j['routes'], list_sec=float(lw.group(1)) if lw else j['list_sec'], list_peak_mb=j['peak_mb'])
    if not j['complete']:
        r['ours_status'] = 'list not finished'; rows.append(r); continue
    dp = open(D + '/ours/' + I + '_dp.txt').read() if os.path.exists(D + '/ours/' + I + '_dp.txt') else ''
    m = re.search(r'dp_nodes (\d+) covers_within_gap (\d+) seconds ([\d.e+-]+) complete (\d)', dp)
    dw = re.search(r'dp_wall ([\d.]+)', dp); b = re.search(r'best_true_cost ([\d.]+)', dp)
    if not m or m.group(4) != '1':
        r['ours_status'] = 'dp not finished'; r['dp_nodes'] = m.group(1) if m else ''; rows.append(r); continue
    r.update(dp_nodes=int(m.group(1)), dp_sec=float(dw.group(1)) if dw else float(m.group(3)), dp_best=float(b.group(1)) if b else '')
    best = r['dp_best']
    r['ours_status'] = 'proved' if best == '' or best >= r['ub'] - 1e-6 else 'cheaper cover found'
    r['ours_bb_nodes'] = 0 if r['ours_status'] == 'proved' else ''
    r['ours_after_root_sec'] = round(r['list_sec'] + r['dp_sec'], 3)
    if r.get('ro_root_sec') not in ('', None): r['ours_total_sec'] = round(float(r['ro_root_sec']) + r['ours_after_root_sec'], 3)
    rows.append(r)
cols = ['instance', 'cls', 'customers', 'ub', 'root_lp', 'root_gap_pct', 'ro_status', 'ro_bb_nodes', 'ro_sec', 'ro_root_sec', 'ro_after_root_sec',
        'ours_status', 'ours_bb_nodes', 'list_routes', 'labels', 'list_sec', 'list_peak_mb', 'dp_nodes', 'dp_sec', 'dp_best', 'ours_after_root_sec', 'ours_total_sec']
with open(W + '/final/results_n100.csv', 'w', newline='') as f:
    w = csv.DictWriter(f, fieldnames=cols, extrasaction='ignore'); w.writeheader(); w.writerows(rows)
for r in rows:
    print(f"{r['instance']:6s} gap {r['root_gap_pct']:>7}%  RO {r.get('ro_status',''):>10} {str(r.get('ro_bb_nodes','')):>5} nodes {str(r.get('ro_after_root_sec','')):>8}s after root | ours {r['ours_status']:>17} routes {str(r.get('list_routes','')):>9} {str(r.get('ours_after_root_sec','')):>8}s")
