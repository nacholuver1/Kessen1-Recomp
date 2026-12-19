import sys,struct,glob,hashlib,collections
import numpy as np
sys.path.insert(0,'E:/Kessen/work/tools')
from k1k2_lib import *
def scan(buf,label):
    w=np.frombuffer(buf[:len(buf)//4*4],dtype='<u4')
    cand=np.where(((w>>24)&0x7f)==0x4a)[0]
    out=[]
    for i in cand:
        num=int((w[i]>>16)&0xff) or 256
        n32=num*2
        if i+1+n32>len(w): continue
        blk=w[i+1:i+1+n32]
        low=blk[0::2]; up=blk[1::2]
        nl=int((low==0x8000033c).sum()); nu=int((up==0x000002ff).sum())
        if (nl+nu)>=0.12*num*1.0 and nu>=3 and nl>=3:
            out.append((int(i)*4,num,int(w[i]&0xffff),nl,nu,hashlib.sha1(blk.tobytes()).hexdigest()[:12],blk))
    return out
def run(label,files):
    res=[]
    for nm,b in files:
        for o,num,imm,nl,nu,h,blk in scan(b,nm): res.append((nm,o,num,imm,nl,nu,h,blk))
    return res
if __name__=='__main__':
    d1=open('E:/Kessen/work/k1/files/SLUS_200.98','rb').read()
    r1=run('K1',[('K1elf',d1)])
    print('K1 MPG candidates in ELF:',len(r1))
    for x in r1: print('  ',x[0],hex(x[1]),'num',x[2],'imm',hex(x[3]),'nopL',x[4],'nopU',x[5],x[6])
    f2=[('boot',open('D:/Kessen II/game/disc/SLUS_202.75','rb').read())]+[(p.split('/')[-1],open(p,'rb').read()) for p in sorted(glob.glob('D:/Kessen II/game/overlays/*.bin'))]
    r2=run('K2',f2)
    print('K2 MPG candidates (boot+app+114 overlays):',len(r2),'distinct blocks',len({x[6] for x in r2}))
    byh=collections.OrderedDict()
    for x in r2: byh.setdefault(x[6],[]).append(x)
    for h,l in byh.items(): print('  ',h,'num',l[0][2],'imm',hex(l[0][3]),'nopL',l[0][4],'nopU',l[0][5],'found in',sorted({y[0] for y in l})[:3],len(l))
    # instruction-level similarity: K1 programs vs K2 candidate programs
    k1blocks=[x[7] for x in r1]
    # also K1 vudata progs
    d,segs=load_elf('E:/Kessen/work/k1/files/SLUS_200.98')
    for s,e in [(0x454af0,0x4552f0),(0x4552f8,0x455458),(0x455460,0x455c20),(0x39f398,0x39fb98),(0x39fba0,0x39ff70)]:
        k1blocks.append(np.frombuffer(mem_bytes(d,segs,s,e),dtype='<u4'))
    def g(blk,n=4): 
        q=blk[:len(blk)//2*2].view('<u8') if False else np.frombuffer(blk.tobytes(),dtype='<u8')
        return {tuple(q[i:i+n]) for i in range(len(q)-n+1)}
    def gm(blk,n=4):  # mask: ignore lower-word imm/branch fields? raw exact only
        return g(blk,n)
    k2blocks=[v[0][7] for v in byh.values()]
    print('\nK1 program vs K2 program: best exact 4-instruction (64-bit) n-gram containment of K1 prog in any K2 prog / in the union')
    k2all=set()
    for b in k2blocks: k2all|=g(b)
    for i,b in enumerate(k1blocks):
        a=g(b); best=max(((len(a&g(c))/max(1,len(a))),j) for j,c in enumerate(k2blocks)) if k2blocks else (0,0)
        print('  K1 prog %d (%d instr): best %.3f (K2 prog #%d), vs union of all K2 progs %.3f'%(i,len(b)//2,best[0],best[1],len(a&k2all)/max(1,len(a))))
