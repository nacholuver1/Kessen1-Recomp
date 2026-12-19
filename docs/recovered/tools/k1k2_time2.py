import sys,collections,numpy as np
sys.path.insert(0,'F:/Kessen/work/tools')
from k1k2_lib import *
from k1k2_ee import funcs
from k1k2_time import analyse,consts_hits,intc_handlers
from bisect import bisect_right
def go(lab,w,va0):
    stubs,tg,named=analyse(lab+' (re-run)',w,va0,0) if False else (None,None,None)
    import io,contextlib
    with contextlib.redirect_stdout(io.StringIO()): stubs,tg,named=analyse(lab,w,va0,0)
    F=funcs(w,va0); st=[va0+a*4 for a,b in F]
    def enc(addr): i=bisect_right(st,addr)-1; return st[i], (F[i][1]-F[i][0])
    callers=collections.defaultdict(list)
    op=w>>26
    for i in np.where(op==3)[0]:
        callers[((int(w[i])&0x3ffffff)<<2)|(va0&0xf0000000)].append(va0+int(i)*4)
    print('==',lab)
    for nm in ('SetVSyncFlag','iSignalSema','SetAlarm','AddIntcHandler','EnableIntc'):
        for s,c in named.get(nm,[]):
            sites=callers[s]; print('  %s call sites -> enclosing fn (start,size_instr):'%nm,[(hex(a),)+tuple(map(lambda x:hex(x) if x>1000 else x,enc(a))) for a in sites][:8])
    gs=consts_hits(w,va0,{0x12001000})[0x12001000]
    fns=sorted({enc(a)[0] for a in gs}); print('  fns reading GS CSR 0x12001000:',[hex(x) for x in fns])
    for f in fns:
        cs=callers[f]; print('    callers of',hex(f),'n=%d'%len(cs),[hex(x) for x in cs[:8]],' enclosing:',sorted({hex(enc(x)[0]) for x in cs})[:8])
    for a,c in intc_handlers(w,va0,named): print('  AddIntcHandler site %#x cause %s'%(a,c))
d1,s1=load_elf('F:/Kessen/work/k1/files/SLUS_200.98'); va,off,fs,ms,fl=s1[0]
w1=np.frombuffer(d1[off:off+0x19f37c//4*4],dtype='<u4')
d2,s2=load_elf('D:/Kessen II/game/disc/SLUS_202.75'); va2,off2,fs2,ms2,fl2=s2[0]
w2=np.frombuffer(d2[off2:off2+0x14c580//4*4],dtype='<u4')
go('K1',w1,va); go('K2 boot',w2,va2)
