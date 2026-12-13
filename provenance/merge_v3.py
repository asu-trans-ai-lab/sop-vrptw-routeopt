"""Merge the 25/50 results: RO columns from the older table, ours from the final no-cut run
(ng 12 + pruned DP, second machine), plus the cut layer (RO's cut root, our cut-price list + DP)."""
import sys, json
import pandas as pd

old = pd.read_csv('/home/claude/results/pkg_v2_check/results_25_50.csv')
fin = pd.read_csv('/home/claude/results/final25_50/final_nocut_25_50.csv')
cut = pd.read_csv('/home/claude/results/final25_50/cut_layer_25_50.csv')

d = old.copy()
key = ['customers', 'instance']
f = fin.set_index(key)
for i, r in d.iterrows():
    k = (r.customers, r.instance)
    if k not in f.index:
        continue
    x = f.loc[k]
    d.at[i, 'labels'] = x.labels
    d.at[i, 'list_routes'] = x.list_routes
    d.at[i, 'list_sec'] = x.list_wall
    d.at[i, 'list_peak_mb'] = x.list_peak_mb
    d.at[i, 'dp_nodes'] = x.dp_nodes if pd.notna(x.dp_nodes) else None
    d.at[i, 'dp_sec'] = x.dp_wall if pd.notna(x.dp_wall) else None
    d.at[i, 'dp_best'] = x.dp_best if pd.notna(x.dp_best) else None
    d.at[i, 'ours_status'] = x.status
    d.at[i, 'ours_bb_nodes'] = 0 if x.status == 'proved' else None
    after = x.list_wall + (x.dp_wall if pd.notna(x.dp_wall) else 0)
    d.at[i, 'ours_after_root_sec'] = round(after, 3) if x.status == 'proved' else None
    d.at[i, 'ours_total_sec'] = round(r.ro_root_sec + after, 3) if x.status == 'proved' else None

c = cut.set_index(key)
cols = ['cut_lp', 'cut_gap_pct', 'cut_r1cs', 'cut_labels', 'cut_list_routes', 'cut_list_sec',
        'cut_peak_mb', 'cut_dp_sec', 'cut_after_root_sec', 'cut_status']
for col in cols:
    d[col] = None
d['cut_added'] = 0
for i, r in d.iterrows():
    k = (r.customers, r.instance)
    if k in c.index:
        x = c.loc[k]
        d.at[i, 'cut_added'] = 1
        for col in cols:
            d.at[i, col] = x[col]

d.to_csv(sys.argv[1] if len(sys.argv) > 1 else 'results_25_50_v3.csv', index=False)
g = d[d.root_gap_pct > 1e-9]
print('rows', len(d), 'gap rows', len(g))
print(g.groupby('customers').ours_status.value_counts().to_string())
print(d[d.cut_added == 1][key + ['root_gap_pct'] + cols].to_string())
