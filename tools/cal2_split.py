"""Calibration (ii): rerun the K1->K2 5-gram near-match with SDK/engine split at several boundaries; list engine-side functions with coverage >= 0.5."""
import sys,numpy as np
sys.path.insert(0,'E:/Kessen/work/tools')
from k1k2_ee import *
w1,va1=k1(); (wb,vab),(wa,vaa),ovl=k2()
f1=funcs(w1,va1); n1=norm_arr(w1,'reg'); G=5
pool=np.unique(np.concatenate([gramset(norm_arr(wb,'reg'),G),gramset(norm_arr(wa,'reg'),G)]+[gramset(norm_arr(a,'reg'),G) for _,_,a in ovl]))
rec=[]
for a,b in f1:
    if b-a>=16:
        g=gramset(n1[a:b],G)
        if len(g)==0: continue
        rec.append((va1+a*4,b-a,float(np.isin(g,pool).mean())))
print('functions >=16 instr with >=1 gram:',len(rec))
out={}
for SPLIT in (0x372000,0x375000,0x378000):
    for name,sel in (('engine(<%#x)'%SPLIT,[r for r in rec if r[0]<SPLIT]),('SDK(>=%#x)'%SPLIT,[r for r in rec if r[0]>=SPLIT])):
        c=np.array([r[2] for r in sel]); s=np.array([r[1] for r in sel])
        print('%-16s funcs %5d instr %7d | cov>=0.9: %4d (%.1f%%) cov>=0.5: %4d (%.1f%%) | instr-weighted mean %.3f'%(name,len(sel),s.sum(),(c>=.9).sum(),100*(c>=.9).mean(),(c>=.5).sum(),100*(c>=.5).mean(),float((c*s).sum()/s.sum())))
        out[name]=sel
# histogram of boundaries: coverage by 0x4000 window around the 0x372000..0x37a000 range
print('\nper-0x1000 window mean coverage (funcs>=16) 0x36e000..0x37c000')
for lo in range(0x36e000,0x37c000,0x1000):
    sel=[r[2] for r in rec if lo<=r[0]<lo+0x1000]
    print(hex(lo),len(sel),round(float(np.mean(sel)),3) if sel else None)
print('\nengine-side (addr < 0x372000) functions with coverage >= 0.5:')
for a,n,c in sorted(r for r in rec if r[0]<0x372000 and r[2]>=0.5): print(f'  {a:08x} {n:5d} instr cov {c:.2f}')
print('\nfunctions with coverage>=0.5 in 0x372000..0x378000 (ambiguous band):')
for a,n,c in sorted(r for r in rec if 0x372000<=r[0]<0x378000 and r[2]>=0.5): print(f'  {a:08x} {n:5d} instr cov {c:.2f}')
