import re,sys
sys.path.insert(0,'.')
from k1lib import *
k2t=open(r'D:/Kessen II/work/recomp/kessen2.toml',errors='replace').read()
m=re.search(r'^stubs\s*=\s*\[(.*?)\]',k2t,re.S|re.M)
k2=[re.match(r'"([^"@]+)(?:@0x([0-9A-Fa-f]+))?"',x.strip()).groups() for x in m.group(1).split(',') if x.strip().startswith('"')]
k1=toml_names(r'F:/Kessen/work/cmp/an/k1_analyzer.toml')
byname={}
for a,n in k1.items(): byname.setdefault(n,[]).append(a)
# also names in analyzer.log
log=open(r'F:/Kessen/work/cmp/an/analyzer.log',errors='replace').read()
logn=set(re.findall(r'^Function (\S+) signature',log,re.M))
print(len(k2),'K2 bound names')
fnd=[(n,byname[n][0]) for n,a in k2 if n in byname]; nf=[(n,a) for n,a in k2 if n not in byname]
print('found',len(fnd),'not found',len(nf), f'{100*len(fnd)/len(k2):.1f}%')
print('NOT FOUND:')
for n,a in nf: print(f'  {n} (K2 {a}) in log-named: {n in logn}')
