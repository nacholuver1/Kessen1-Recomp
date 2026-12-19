import struct,sys,collections
f=open(sys.argv[1],'rb'); 
vs=0; stats=collections.Counter(); samples=[]
want_vs=int(sys.argv[2]) if len(sys.argv)>2 else 3000
while True:
    h=f.read(12)
    if len(h)<12: break
    t,a,n=struct.unpack('<III',h); d=f.read(n)
    if t==2: vs+=1; continue
    if t!=1: continue
    path=a
    # walk GIF tags
    o=0
    while o+16<=len(d):
        lo,hi=struct.unpack_from('<QQ',d,o); o+=16
        nloop=lo&0x7fff; eop=(lo>>15)&1; pre=(lo>>46)&1; prim=(lo>>47)&0x7ff; flg=(lo>>58)&3; nreg=(lo>>60)&15 or 16
        regs=[(hi>>(4*i))&15 for i in range(nreg)]
        if flg==0: size=nloop*nreg*16
        elif flg==1: size=((nloop*nreg+1)//2)*16
        else: size=nloop*16
        stats[(path,flg,tuple(regs) if flg!=2 else (),prim&7 if pre else -1)]+=1
        if vs>=want_vs and len(samples)<40 and path!=1 and flg!=2:
            samples.append((vs,path,flg,nloop,regs,prim))
        o+=size
for k,v in stats.most_common(25): print(v,k)
for s in samples[:12]: print(s)
