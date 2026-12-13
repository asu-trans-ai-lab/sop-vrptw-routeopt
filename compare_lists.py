"""Compare two route lists (route_list output): same customer sets, same costs, same reduced costs?
Usage: python3 compare_lists.py a.txt b.txt   (either may be .gz)  -> prints 'same N' or the differences."""
import gzip
import sys


def load(p):
    out = {}
    for l in (gzip.open(p, "rt") if p.endswith(".gz") else open(p)):
        if l.startswith("col"):
            a, b = l.split(":")
            _, j, c, rc = a.split()
            out[frozenset(int(x) for x in b.split())] = (round(float(c), 1), round(float(rc), 6))
    return out


a, b = load(sys.argv[1]), load(sys.argv[2])
only_a = [k for k in a if k not in b]; only_b = [k for k in b if k not in a]
diff = [k for k in a if k in b and (a[k][0] != b[k][0] or abs(a[k][1] - b[k][1]) > 1e-5)]
if not only_a and not only_b and not diff:
    print("same", len(a))
else:
    print(f"DIFFERENT: {len(a)} vs {len(b)} routes; only in first {len(only_a)}, only in second {len(only_b)}, cost differs {len(diff)}")
    for k in (only_a[:3] + only_b[:3] + diff[:3]):
        print("  ", sorted(k), a.get(k), b.get(k))
