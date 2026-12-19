import sys,struct,collections,re
import numpy as np
sys.path.insert(0,'F:/Kessen/work/tools')
from k1k2_lib import *
SYS={2:'SetGsCrt',0x10:'AddIntcHandler',0x11:'RemoveIntcHandler',0x12:'AddDmacHandler',0x14:'EnableIntc',0x15:'DisableIntc',0x16:'EnableDmac',0x18:'SetAlarm',0x20:'CreateThread',0x22:'StartThread',0x3c:'SetupThread',0x3d:'?3d',0x40:'CreateSema',0x42:'SignalSema',0x43:'iSignalSema',0x44:'WaitSema',0x45:'PollSema',0x47:'iPollSema',0x4:'Exit',0x64:'FlushCache',0x71:'GsGetIMR',0x72:'GsPutIMR',0x73:'SetVSyncFlag',0x74:'SetSyscall',0x7b:'?7b',0x30:'SetEventFlag?',0x2a:'?2a',0x29:'?29',0x2f:'GetThreadId?',0x32:'WakeupThread?',0x33:'iWakeupThread?',0x38:'SleepThread?'}
def analyse(label,w,va0,textend):
    n=len(w); op=w>>26
    # stubs: ... addiu v1,zero,imm ; syscall ; (jr ra | nop) possibly in either order
    stubs={}
    sysidx=np.where((w&0xfc00003f)==0x0000000c)[0]
    for i in sysidx:
        for k in (1,2):
            if i-k>=0:
                x=int(w[i-k])
                if (x>>26)==9 and ((x>>16)&31)==3 and ((x>>21)&31)==0:
                    imm=x&0xffff; num=(-(0x10000-imm)) if imm>=0x8000 else imm
                    stubs[va0+(i-k)*4]=num; break
    # also stubs are in function start: use start = address of the addiu or earlier
    # jal sites to each stub (stub start may be the instruction before: check 'jr ra' preceding?)
    jal=np.where(op==3)[0]
    tg=collections.Counter(((int(w[i])&0x3ffffff)<<2)|(va0&0xf0000000) for i in jal)
    named=collections.defaultdict(list)
    for a,num in stubs.items():
        nm=SYS.get(abs(num),'sys%d'%num) 
        for st in (a,a-4):
            if st in tg: named[nm].append((st,tg[st]))
    print('==',label,'syscall insns',len(sysidx),'stub candidates',len(stubs))
    for nm,l in sorted(named.items(),key=lambda x:-sum(c for _,c in x[1])):
        if nm in ('SetGsCrt','AddIntcHandler','RemoveIntcHandler','EnableIntc','DisableIntc','SetAlarm','SignalSema','iSignalSema','WaitSema','PollSema','iPollSema','CreateSema','SetVSyncFlag','FlushCache','GsGetIMR','GsPutIMR','AddDmacHandler','EnableDmac'): print('  %-16s stub@%s callsites %d'%(nm,[hex(a) for a,_ in l][:2],sum(c for _,c in l)))
    return stubs,tg,named
def consts_hits(w,va0,vals):
    lui={}; out=collections.defaultdict(list)
    for i,x in enumerate(w):
        x=int(x); op=x>>26; rs=(x>>21)&31; rt=(x>>16)&31; imm=x&0xffff
        if op==0x0f: lui[rt]=imm
        elif op in (9,0xd) and rs in lui:
            v=((lui[rs]<<16)+(imm if op==0xd else (imm-0x10000 if imm>=0x8000 else imm)))&0xffffffff
            if v in vals: out[v].append(va0+i*4)
    return out
def intc_handlers(w,va0,named,ints=(2,3)):
    # find calls to AddIntcHandler: a0=cause (li a0,N), a1=handler (lui/addiu) within 10 instrs before jal
    res=[]
    st=[a for a,_ in named.get('AddIntcHandler',[])]
    for i,x in enumerate(w):
        x=int(x)
        if (x>>26)==3 and (((x&0x3ffffff)<<2)|(va0&0xf0000000)) in st:
            a0=a1=None; 
            for k in range(1,12):
                y=int(w[i-k]); op=y>>26;rt=(y>>16)&31;rs=(y>>21)&31;imm=y&0xffff
                if op==9 and rt==4 and rs==0 and a0 is None: a0=imm
            res.append((va0+i*4,a0))
    return res
if __name__=='__main__':
    d1,s1=load_elf('F:/Kessen/work/k1/files/SLUS_200.98'); va,off,fs,ms,fl=s1[0]; n=0x19f37c//4
    w1=np.frombuffer(d1[off:off+n*4],dtype='<u4'); 
    d2,s2=load_elf('D:/Kessen II/game/disc/SLUS_202.75'); va2,off2,fs2,ms2,fl2=s2[0]
    w2=np.frombuffer(d2[off2:off2+0x14c580//4*4],dtype='<u4')
    for lab,w,v in (('K1',w1,va),('K2 boot',w2,va2)):
        stubs,tg,named=analyse(lab,w,v,0)
        print('  AddIntcHandler callsites (addr, cause):',intc_handlers(w,v,named))
        gs=consts_hits(w,v,{0x12001000,0x12000000,0x12000020,0x12000080,0x120000a0,0x12000070,0x12000090,0x1000f000,0x1000f010})
        print('  GS/INTC register constants:',{hex(k):len(x) for k,x in gs.items()}, {hex(k):[hex(a) for a in x[:4]] for k,x in gs.items() if k==0x12001000})
