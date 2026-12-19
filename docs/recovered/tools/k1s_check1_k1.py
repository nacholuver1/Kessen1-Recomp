"""CHECK1 step B: run validated detector (T>=32, runs>=2 windows) over every K1 file on the ISO (read-only)."""
import sys,os,numpy as np
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import k1s_code as C
ISO=r'F:\Kessen\Kessen (USA).iso'; T=32; ML=2
def runs(m,minlen):
    r=[];i=0
    while i<len(m):
        if m[i]:
            j=i
            while j<len(m) and m[j]: j+=1
            if j-i>=minlen: r.append((i,j-i))
            i=j
        else: i+=1
    return r
files=sorted(C.iso_files(ISO))
print('file | size | windows | win>=T | in-runs(>=2) | #regions | max score | p50')
allreg=[]
with open(ISO,'rb') as f:
    for p,o,sz in files:
        s,c=C.scan(f,o,sz)
        if len(s)==0: continue
        rr=runs(s>=T,ML)
        inr=sum(l for _,l in rr)
        print(f'{p} | {sz} | {len(s)} | {(s>=T).sum()} | {inr} | {len(rr)} | {s.max():.0f} | {np.median(s):.1f}',flush=True)
        for i,l in rr:
            seg=c[i:i+l]
            allreg.append((p,i*4096,l,float(s[i:i+l].mean()),seg.sum(0).tolist()))
print('\nREGIONS (file, file offset, windows, mean score, [jr ra, sp-adjust-, ra save, ra load, jal-in-range] counts):')
for r in allreg: print(f'{r[0]} +{r[1]:#x} n={r[2]} mean={r[3]:.1f} counts={r[4]}')
