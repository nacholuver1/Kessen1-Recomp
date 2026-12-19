"""Apply the strict region filter to K2 (code overlay windows vs non-code) to measure its recall / false-positive rate."""
import sys,os,json,numpy as np
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import k1s_code as C
K2=r'D:\Kessen II'; ISO=K2+r'\game\Kessen II (USA).iso'; T=32
def regions(s,c):
    m=s>=T;r=[];i=0
    while i<len(m):
        if m[i]:
            j=i
            while j<len(m) and m[j]: j+=1
            if j-i>=2: r.append((i,j-i,c[i:j].sum(0)))
            i=j
        else: i+=1
    return r
def strict(c): return c[0]>=4 and c[1]>=4 and sum(1 for i in range(4) if c[i]>=3)>=3
files={p:(o,s) for p,o,s in C.iso_files(ISO)}
ov=json.load(open(K2+r'\game\overlays\overlays.json'))
code_regions=0; code_ok=0
f=open(ISO,'rb')
for o in ov:
    s,c=C.scan(f,files['LINKDATA.BNS'][0]+o['bns_sector']*2048,int(o['image_size'],16))
    rr=regions(s,c); code_regions+=1; code_ok+= any(strict(x[2]) for x in rr)
print(f'K2 overlays whose code image contains >=1 strict region: {code_ok}/{code_regions}')
for p in ('LINKDATA.BNS','LINKDATA.ANS','LINKDATA.CNS'):
    o,sz=files[p]; s,c=C.scan(f,o,sz); rr=regions(s,c)
    if p.endswith('BNS'):
        # mask overlay code windows
        iv=[(x['bns_sector']*2048//4096, (x['bns_sector']*2048+int(x['image_size'],16))//4096+1) for x in ov]
        rr=[x for x in rr if not any(a<=x[0]<=b for a,b in iv)]
    st=[x for x in rr if strict(x[2])]
    print(f'K2 {p} (non-overlay-code): regions(T>=32,>=2win)={len(rr)} strict={len(st)} windows in strict={sum(x[1] for x in st)} of {len(s)}; first: {[(hex(x[0]*4096),x[1]) for x in st[:12]]}')
