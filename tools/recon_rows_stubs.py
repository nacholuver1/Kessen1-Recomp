import csv, re, collections
ROOT = r"E:\Kessen\k1proj"
rows = list(csv.DictReader(open(ROOT+r"\analysis\kessen1_ghidra.merged.csv", newline='', encoding='utf-8', errors='replace')))
txt = open(ROOT+r"\analysis\kessen1_analyzer.toml", encoding='utf-8', errors='replace').read()
block = txt[txt.index('stubs = ['):]
block = block[:block.index(']')]
stubs = re.findall(r'"([^"@]+)@0x([0-9A-Fa-f]+)"', block)
print("stub entries:", len(stubs))
stub_addr = {int(a,16): n for n,a in stubs}
row_addr = {int(r['Start'],16): r['Name'] for r in rows}
pref = ('FUN_','entry_','caseD_','gap_','ptr_','thunk','case_','xref_','default')
named = [r for r in rows if not r['Name'].startswith(pref)]
named_stub = [r for r in named if int(r['Start'],16) in stub_addr]
print("named rows whose start is a stub address:", len(named_stub))
print("named rows NOT a stub address:", [r['Name']+'@'+r['Start'] for r in named if int(r['Start'],16) not in stub_addr])
mism = [(n,hex(a),row_addr.get(a)) for a,n in stub_addr.items() if row_addr.get(a)!=n]
print("stubs whose row name differs or missing:", len(mism), mism[:10])
