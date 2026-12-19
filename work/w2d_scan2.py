import struct,sys
f=open(sys.argv[1],'rb'); vs=0; lo_vs=int(sys.argv[2]); hi_vs=int(sys.argv[3]); shown=0
xyo=[None,None]
while True:
    h=f.read(12)
    if len(h)<12: break
    t,a,n=struct.unpack('<III',h); d=f.read(n)
    if t==2: vs+=1; continue
    if t!=1: continue
    o=0
    while o+16<=len(d):
        lo,hi=struct.unpack_from('<QQ',d,o); o+=16
        nloop=lo&0x7fff; pre=(lo>>46)&1; prim=(lo>>47)&0x7ff; flg=(lo>>58)&3; nreg=(lo>>60)&15 or 16
        regs=[(hi>>(4*i))&15 for i in range(nreg)]
        if flg==0: size=nloop*nreg*16
        elif flg==1: size=((nloop*nreg+1)//2)*16
        else: size=nloop*16
        if flg==0 and regs==[14]:
            for k in range(nloop):
                dd,ad=struct.unpack_from('<QQ',d,o+16*k)
                if (ad&0xff) in (0x18,0x19) and a==1 and vs>=lo_vs and shown<60: print(vs,'path',a,'XYOFFSET',ad&0xff,hex(dd))
        if flg==0 and regs==[3,1,4] and vs>=lo_vs and vs<=hi_vs and shown<25:
            shown+=1
            xs=[]
            for k in range(nloop):
                x1,y1=struct.unpack_from('<QQ',d,o+16*k*3+32)
                xs.append(((x1&0xffff),((x1>>32)&0xffff)))
            print(vs,'path',a,'nloop',nloop,'prim',hex(prim),'pre',pre,[(round((x-27648)/16,1),round((y-29184)/16,1)) for x,y in xs][:6])
        o+=size
