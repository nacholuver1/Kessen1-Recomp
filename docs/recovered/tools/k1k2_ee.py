# EE code similarity K1 vs K2 on normalized instruction streams (read-only, local only)
import sys,struct,glob,csv,collections,hashlib
import numpy as np
sys.path.insert(0,'E:/Kessen/work/tools')
from k1k2_lib import load_elf
def norm_arr(w,mode):
    op=w>>26
    if mode=='reg':   # keep opcode + rs + rt (+R-type full), drop imm/targets
        r=np.where(op==0,w,w&0xffff0000)
        r=np.where((op==2)|(op==3),op<<26,r)
        return r.astype(np.uint32)
    else:             # opcode only (R-type: funct)
        r=np.where(op==0,(w&0x3f)|0x100,op)
        return r.astype(np.uint32)
def starts_of(w,va0):
    # w: uint32 array of code words at va0
    op=w>>26
    pro=np.where((op==0x09)|(op==0x19))[0]
    pro=[i for i in pro if ((w[i]>>21)&31)==29 and ((w[i]>>16)&31)==29 and (w[i]&0x8000)]
    jal=np.where(op==3)[0]
    tg=((w[jal]&0x3ffffff).astype(np.uint64)<<2)|0  # low 28 bits; region bits from va0
    base=va0&0xf0000000
    tgt=set()
    for t in tg:
        a=int(t)|base
        if va0<=a<va0+len(w)*4: tgt.add((a-va0)//4)
    return sorted(set(pro)|tgt)
def funcs(w,va0):
    s=starts_of(w,va0); s.append(len(w)); return [(s[i],s[i+1]) for i in range(len(s)-1)]
def k1():
    d,segs=load_elf('E:/Kessen/work/k1/files/SLUS_200.98')
    va,off,fs,ms,fl=segs[0]; n=0x19f37c//4
    return np.frombuffer(d[off:off+n*4],dtype='<u4').copy(),va
def k2():
    d,segs=load_elf('D:/Kessen II/game/disc/SLUS_202.75')
    va,off,fs,ms,fl=segs[0]
    # code part of boot ELF: up to .text end; find via section headers if available else FUN rows
    rows=list(csv.DictReader(open('D:/Kessen II/analysis/rows/resident.csv')))
    end=max(int(x['End'],16) for x in rows if int(x['Start'],16)<0x200000 and x['Name'].startswith('FUN'))
    n=(end-va)//4
    boot=np.frombuffer(d[off:off+n*4],dtype='<u4').copy()
    app=open('D:/Kessen II/game/overlays/001_app.bin','rb').read()
    ts=struct.unpack_from('<I',app,12)[0]; la=struct.unpack_from('<I',app,8)[0]
    appw=np.frombuffer(app[:ts//4*4],dtype='<u4').copy()
    ovl=[]
    for p in sorted(glob.glob('D:/Kessen II/game/overlays/*.bin'))[1:]:
        o=open(p,'rb').read(); h=struct.unpack_from('<4sIIII',o,0)
        if h[0]!=b'MWo3': continue
        ovl.append((p.split('/')[-1],h[2],np.frombuffer(o[:h[3]//4*4],dtype='<u4').copy()))
    return (boot,va),(appw,la),ovl
def gramset(a,n):
    if len(a)<n: return np.zeros(0,np.uint64)
    h=np.zeros(len(a)-n+1,np.uint64)
    for k in range(n):
        h=h*np.uint64(0x100000001b3)+a[k:len(a)-n+1+k].astype(np.uint64)+np.uint64(k)
    return h
if __name__=='__main__':
    out=[]
    w1,va1=k1(); (wb,vab),(wa,vaa),ovl=k2()
    print('K1 text words',len(w1),'K2 boot words',len(wb),'K2 app words',len(wa),'K2 overlay count',len(ovl),'overlay words',sum(len(o[2]) for o in ovl))
    f1=funcs(w1,va1); fb=funcs(wb,vab); fa=funcs(wa,vaa)
    fo=[(nm,funcs(w,la)) for nm,la,w in ovl]
    nfo=sum(len(x[1]) for x in fo)
    print('functions (prologue+jal-target starts): K1 %d, K2 boot %d, K2 app %d, K2 overlays %d'%(len(f1),len(fb),len(fa),nfo))
    def sz(f): return [b-a for a,b in f]
    s1=np.array(sz(f1)); print('K1 size dist: >=16:',(s1>=16).sum(),' >=64:',(s1>=64).sum(),' >=256:',(s1>=256).sum())
    for mode in ('reg','op'):
        n1=norm_arr(w1,mode); nb=norm_arr(wb,mode); na=norm_arr(wa,mode)
        nos=[(nm,norm_arr(w,mode)) for nm,la,w in ovl]
        # exact function hashes K2 (boot+app) and overlays
        def hashes(arr,fl): return {hashlib.md5(arr[a:b].tobytes()).digest() for a,b in fl if b-a>=8}
        H2=hashes(nb,fb)|hashes(na,fa)
        H2o=set()
        for (nm,arr),(nm2,fl) in zip(nos,fo): H2o|=hashes(arr,fl)
        res={}
        for lo,hi,label in ((8,16,'8-15'),(16,64,'16-63'),(64,10**9,'>=64')):
            tot=ex=exo=0
            for a,b in f1:
                if lo<=b-a<hi:
                    tot+=1; h=hashlib.md5(n1[a:b].tobytes()).digest()
                    ex+= h in H2; exo+= (h in H2 or h in H2o)
            res[label]=(tot,ex,exo)
        print('\n[mode=%s] exact normalized whole-function matches K1->K2 (boot+app) / (+overlays):'%mode)
        for k,v in res.items(): print('   size %-6s K1 funcs %5d  exact boot+app %4d  +overlays %4d'%(k,v[0],v[1],v[2]))
        # near: gram coverage vs entire K2 pool
        G=int(5 if mode=='reg' else 8)
        pool=np.unique(np.concatenate([gramset(nb,G),gramset(na,G)]+[gramset(a,G) for _,a in nos]))
        poolr=np.unique(np.concatenate([gramset(nb,G),gramset(na,G)]))
        cov=[];covr=[]
        for a,b in f1:
            if b-a>=64:
                g=gramset(n1[a:b],G)
                if len(g)==0: continue
                cov.append(np.isin(g,pool).mean()); covr.append(np.isin(g,poolr).mean())
        cov=np.array(cov);covr=np.array(covr)
        print('   [%d-gram coverage of K1 funcs >=64 instr (n=%d)] by any K2 code (boot+app+overlays): median %.3f, >=0.9: %d, >=0.5: %d ; boot+app only: median %.3f, >=0.9: %d, >=0.5: %d'%(G,len(cov),np.median(cov),(cov>=0.9).sum(),(cov>=0.5).sum(),np.median(covr),(covr>=0.9).sum(),(covr>=0.5).sum()))
