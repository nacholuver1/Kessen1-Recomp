import sys,numpy as np
sys.path.insert(0,'E:/Kessen/work/tools')
from k1k2_ee import *
w1,va1=k1(); (wb,vab),(wa,vaa),ovl=k2()
f1=funcs(w1,va1)
n1=norm_arr(w1,'reg'); G=5
pool=np.unique(np.concatenate([gramset(norm_arr(wb,'reg'),G),gramset(norm_arr(wa,'reg'),G)]+[gramset(norm_arr(a,'reg'),G) for _,_,a in ovl]))
SDK=0x375000
res={'engine(<0x375000)':[], 'SDK/lib(>=0x375000)':[]}
for a,b in f1:
    if b-a>=16:
        g=gramset(n1[a:b],G)
        if len(g)==0: continue
        c=float(np.isin(g,pool).mean()); res['engine(<0x375000)' if va1+a*4<SDK else 'SDK/lib(>=0x375000)'].append((c,b-a))
for k,v in res.items():
    c=np.array([x[0] for x in v]); s=np.array([x[1] for x in v])
    ins=s.sum()
    print('%-22s funcs>=16 instr: %5d, instr %7d | 5-gram coverage by K2 pool: >=0.9: %4d funcs (%.1f%%), >=0.5: %4d (%.1f%%); instr-weighted mean coverage %.3f'%(k,len(v),ins,(c>=.9).sum(),100*(c>=.9).mean(),(c>=.5).sum(),100*(c>=.5).mean(),(c*s).sum()/ins))
# region sizes
print('K1 text: engine words %d, SDK words %d'%((SDK-va1)//4,len(w1)-(SDK-va1)//4))
