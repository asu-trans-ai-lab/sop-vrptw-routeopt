"""One CSV for cuts100: RO with its cuts (the ML_NO_USE cut-dump build; stopped once past the root), and ours from its cut root."""
import os, re, json, csv, glob
W = '$WORK'; D = W + '/cuts100'
ub = dict(l.split()[:2] for l in open(W + '/sop_nocut_v1/data/ub_100.txt') if l.strip())
rows = []
for f in sorted(glob.glob(D + '/ro/*.txt')):
    I = os.path.basename(f)[:-4]; t = open(f, errors='replace').read()
    r = dict(instance=I, customers=100, ub=float(ub[I]))
    m = re.search(r'CUTROOT_END (\w+) WALL ([\d.]+)', t); r['rocut_end'] = m.group(1) if m else ''; r['rocut_wall'] = float(m.group(2)) if m else ''
    m = re.search(r'Elapsed Time= ([\d.]+)', t); r['rocut_sec'] = float(m.group(1)) if m else ''
    m = re.search(r'Nodes Explored= (\d+)', t); r['rocut_nodes'] = int(m.group(1)) if m else ''
    m = re.search(r'Global Gap= ([\d.]+)%', t); r['rocut_status'] = 'proved' if m and float(m.group(1)) < 1e-9 else ('stopped past root' if r['rocut_end'] == 'past_root' else 'not proved')
    # RO's root time: elapsed time printed just before "Try Enumeration" the last time (the root's cut rounds end there)
    el = [(mm.start(), float(mm.group(1))) for mm in re.finditer(r'elapsed time= ([\d.]+) s', t)]
    te = [mm.start() for mm in re.finditer(r'Try Enumeration', t)]
    if te:
        before = [v for p, v in el if p < te[-1]]; r['rocut_root_sec'] = before[-1] if before else ''
    dump = D + '/dumps/' + I + '.txt'
    if os.path.exists(dump) and os.path.getsize(dump) > 0:
        h = open(dump).readline().split(); r['cut_lp'] = float(h[3]); r['cut_gap_pct'] = round(100 * (r['ub'] - r['cut_lp']) / r['ub'], 4)
        r['cut_rccs'] = int(h[11]); r['cut_r1cs'] = int(h[13])
    try:
        j = json.loads(open(D + '/ours/' + I + '_list.json').read().strip().splitlines()[-1])
        lw = float(re.search(r'list_wall ([\d.]+)', open(D + '/ours/' + I + '_list.err').read()).group(1))
        r.update(cut_labels=j['labels'], cut_list_routes=j['routes'], cut_list_sec=lw, cut_peak_mb=j['peak_mb'], cut_max_rc_diff=j['max_rc_diff'])
        if not j['complete']: r['cut_status'] = 'list not finished'
        else:
            dp = open(D + '/ours/' + I + '_dp.txt').read()
            m = re.search(r'dp_nodes (\d+) covers_within_gap \d+ seconds ([\d.e+-]+) complete (\d)', dp); dw = float(re.search(r'dp_wall ([\d.]+)', dp).group(1))
            r.update(cut_dp_nodes=int(m.group(1)), cut_dp_sec=dw)
            r['cut_status'] = 'proved' if m.group(3) == '1' else 'dp not finished'
            if r['cut_status'] == 'proved': r['cut_after_root_sec'] = round(lw + dw, 3)
    except Exception as e:
        r['cut_status'] = r.get('cut_status', 'no list')
    rows.append(r)
cols = ['instance', 'customers', 'ub', 'rocut_status', 'rocut_nodes', 'rocut_sec', 'rocut_root_sec', 'rocut_end', 'rocut_wall', 'cut_lp', 'cut_gap_pct', 'cut_rccs', 'cut_r1cs',
        'cut_labels', 'cut_list_routes', 'cut_list_sec', 'cut_peak_mb', 'cut_max_rc_diff', 'cut_dp_nodes', 'cut_dp_sec', 'cut_after_root_sec', 'cut_status']
with open(W + '/cuts100/cut_layer_n100.csv', 'w', newline='') as f:
    w = csv.DictWriter(f, fieldnames=cols, extrasaction='ignore'); w.writeheader(); w.writerows(rows)
for r in rows: print(','.join(str(r.get(c, '')) for c in cols))
