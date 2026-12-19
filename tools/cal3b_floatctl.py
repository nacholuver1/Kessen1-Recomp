"""cal3 float control: matched-size subsample of K2 data vs pool of the rest of K2, to calibrate 'fraction of a ~3.6k-constant set found elsewhere'."""
import sys,random,json,collections
sys.argv=['x']
exec(open('cal3_lineage.py').read().split('F1=collect')[0])   # reuse loaders/helpers (no heavy collect yet)
import numpy as np
per={}
for k,v in K2.items():
    w=v[0][~v[1]]; m=rare_float_mask(w); per[k]=set(w[m].tolist())
cnt=collections.Counter()
for s in per.values(): cnt.update(s)          # number of K2 chunks containing each value
F1=collect([k1_dw]); S1=set(F1)
def frac(sub,exclude_key):
    # fraction of sub found in some OTHER chunk
    return sum(1 for x in sub if cnt[x]-(1 if x in per[exclude_key] else 0)>0)/len(sub)
rng=random.Random(7); n1=len(S1)
res=[]
for k,s in per.items():
    if len(s)>=n1:
        sub=rng.sample(sorted(s),n1); res.append((frac(sub,k),k))
vals=sorted(r[0] for r in res)
print('K1 distinct rare floats',n1,'found in any K2 chunk',sum(1 for x in S1 if cnt[x]>0),round(sum(1 for x in S1 if cnt[x]>0)/n1,4))
print('control: matched-size (%d) subsamples of K2 chunk vs all OTHER K2 chunks: n=%d  min %.3f  median %.3f  max %.3f'%(n1,len(vals),vals[0],vals[len(vals)//2],vals[-1]))
# chunk-level restricted: use only chunks with small data (similar to an engine .rodata): K2 resident (res0,res1) data as pool-of-one
pool_res=per['res0']|per['res1']
print('K1 found in K2 resident data only: %d/%d = %.3f'%(len(S1&pool_res),n1,len(S1&pool_res)/n1),'(resident pool size %d)'%len(pool_res))
# control: random K2 overlay chunk subsample (size n1) vs K2 resident pool
v2=[len(set(rng.sample(sorted(s),n1))&pool_res)/n1 for k,s in per.items() if len(s)>=n1 and k.startswith('ovl')]
v2.sort(); print('control: overlay subsample vs resident pool: n=%d median %.3f max %.3f'%(len(v2),v2[len(v2)//2],v2[-1]))
# generic-math fraction: K1 values that are in >= 50% of K2 chunks (ubiquitous constants)
ub=[x for x in S1 if cnt[x]>=0.5*len(per)]; print('K1 constants present in >=50%% of K2 chunks: %d; present in <5%% of chunks but >0: %d'%(len(ub),sum(1 for x in S1 if 0<cnt[x]<0.05*len(per))))
