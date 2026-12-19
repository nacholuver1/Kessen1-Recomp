import csv, re, collections
ROOT = r"E:\Kessen\k1proj"
rows = list(csv.DictReader(open(ROOT+r"\analysis\kessen1_ghidra.merged.csv", newline='', encoding='utf-8', errors='replace')))
pref = ('FUN_','entry_','caseD_','gap_','ptr_','thunk','case_','xref_','default')
named = [r for r in rows if not r['Name'].startswith(pref)]
print("named/other rows:", len(named))
for r in named:
    print(r['Name'], r['Start'], r['End'], r['Size'])
# stubs list in analyzer toml
txt = open(ROOT+r"\analysis\kessen1_analyzer.toml", encoding='utf-8', errors='replace').read()
stub_names = set(re.findall(r'name\s*=\s*"([^"]+)"', txt))
print("analyzer names:", len(stub_names))
hits = [r['Name'] for r in named if r['Name'] in stub_names]
print("named rows present in analyzer toml:", len(hits))
miss = [r['Name'] for r in named if r['Name'] not in stub_names]
print("named rows not in analyzer toml:", miss)
