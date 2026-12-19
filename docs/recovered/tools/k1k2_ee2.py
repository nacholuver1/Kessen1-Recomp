import sys,csv,collections,hashlib
import numpy as np
sys.path.insert(0,'E:/Kessen/work/tools')
from k1k2_ee import *
w1,va1=k1(); (wb,vab),(wa,vaa),ovl=k2()
f1=funcs(w1,va1); fb=funcs(wb,vab); fa=funcs(wa,vaa)
# exact >=64 matches, list
n1=norm_arr(w1,'reg'); nb=norm_arr(wb,'reg'); na=norm_arr(wa,'reg')
idx={}
for nm,arr,fl,va in (('boot',nb,fb,vab),('app',na,fa,vaa)):
    for a,b in fl:
        if b-a>=64: idx.setdefault(hashlib.md5(arr[a:b].tobytes()).digest(),[]).append((nm,va+a*4,b-a))
print('Exact (reg-normalized) whole-function matches, K1 >=64 instr -> K2 (boot/app):')
rows=[]
for a,b in f1:
    if b-a>=64:
        h=hashlib.md5(n1[a:b].tobytes()).digest()
        if h in idx: rows.append((va1+a*4,b-a,idx[h]))
for r in rows: print('  K1 %#x (%d instr) -> %s'%(r[0],r[1],[(x[0],hex(x[1])) for x in r[2]]))
tot=sum(r[1] for r in rows); print('matched instr total',tot,'= %.2f%% of K1 text (%d)'%(100*tot/len(w1),len(w1)))
# hooked K2 functions vs best K1 function by n-gram Jaccard
rows2=list(csv.DictReader(open('D:/Kessen II/analysis/rows/resident.csv')))
bystart={int(x['Start'],16):(int(x['End'],16),x['Name']) for x in rows2}
hooks={0x14D960:'frame-busy getter',0x14D8A0:'frame-interval setter',0x13FDD0:'object update',0x16CA40:'cloth update',0x156F10:'projection builder',0x127928:'sceVu0MulMatrix',0x127B58:'vec-scale',0x111618:'sceSifFreeSysMemory',0x114C80:'cdvd bind (CDVDFSV)',0x14D754:'main loop',0x166F10:'cloth springs',0x16A920:'cloth step',0x1466A4:'soldier dist(inside fn)',0x16EFB0:'COP2 MAC (inside fn)'}
def kfun(w,va0,va):
    """function containing va via prologue/jal starts"""
    return None
G=4
def gm(arr): return gramset(arr,G)
from bisect import bisect_right
for mode in ('reg','op'):
    n1m=norm_arr(w1,mode)
    inv=collections.defaultdict(set)
    k1g=[]
    for fi,(a,b) in enumerate(f1):
        g=set(gm(n1m[a:b]).tolist()); k1g.append(g)
        if b-a>=16:
            for x in g: inv[x].add(fi)
    wbm=norm_arr(wb,mode); wam=norm_arr(wa,mode)
    print('\n[%s-normalized, %d-gram Jaccard] K2 hook -> best K1 function'%(mode,G))
    for addr,nm in hooks.items():
        if addr in bystart: e,name=bystart[addr]; a=(addr-vab)//4; b=(e-vab)//4
        else:
            # containing function by our starts
            st=[x[0] for x in fb]; i=bisect_right(st,(addr-vab)//4)-1; a,b=fb[i]
        g=set(gm(wbm[a:b]).tolist())
        if not g: print('  %#x %s: too small'%(addr,nm)); continue
        votes=collections.Counter()
        for x in g:
            for fi in inv.get(x,()): votes[fi]+=1
        best=None
        for fi,v in votes.most_common(5):
            j=v/len(g|k1g[fi]) if False else len(g&k1g[fi])/len(g|k1g[fi])
            if best is None or j>best[0]: best=(j,fi)
        if best: print('  K2 %#x %-24s (%3d instr): best K1 %#x (%3d instr) Jaccard %.2f'%(va0:=vab+a*4,nm,b-a,va1+f1[best[1]][0]*4,f1[best[1]][1]-f1[best[1]][0],best[0]))
        else: print('  K2 %#x %-24s (%3d instr): no K1 candidate'%(vab+a*4,nm,b-a))
