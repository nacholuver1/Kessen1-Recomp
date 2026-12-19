import csv, re, collections, sys
PATH = r"F:\Kessen\k1proj\analysis\kessen1_ghidra.merged.csv"
rows = list(csv.DictReader(open(PATH, newline='', encoding='utf-8', errors='replace')))
print("data rows:", len(rows))
def cat(n):
    if n.startswith('FUN_'): return 'FUN'
    if n.startswith('entry_'): return 'entry'
    if n.startswith('caseD_'): return 'caseD'
    if n.startswith('gap_'): return 'gap'
    if n.startswith('ptr_'): return 'ptr'
    if n.startswith('thunk'): return 'thunk'
    if n.startswith('case_'): return 'case'
    if n.startswith('xref_'): return 'xref'
    if n.startswith('default'): return 'default'
    return 'named/other'
c = collections.Counter(cat(r['Name']) for r in rows)
for k, v in sorted(c.items(), key=lambda x: -x[1]): print(f"  {k:12s} {v}")
print("sum of categories:", sum(c.values()))
names = collections.Counter(r['Name'] for r in rows)
dups = {k:v for k,v in names.items() if v>1}
print("duplicate names:", len(dups), "extra copies:", sum(v-1 for v in dups.values()))
starts = collections.Counter(r['Start'] for r in rows)
sd = {k:v for k,v in starts.items() if v>1}
print("duplicate start addresses:", len(sd), "extra:", sum(v-1 for v in sd.values()))
# named/other breakdown
oth = [r for r in rows if cat(r['Name'])=='named/other']
print("named/other examples:", [r['Name'] for r in oth[:20]])
pref = collections.Counter(re.sub(r'[0-9A-Fa-f]+$','',r['Name'])[:12] for r in oth)
print("named/other prefixes top:", pref.most_common(15))
