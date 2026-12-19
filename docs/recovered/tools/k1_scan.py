import struct,sys,re,collections
d=open(sys.argv[1],'rb').read()
# reginfo gp
ro=0x2b33a4; ri=struct.unpack_from('<6I',d,ro); print('reginfo gprmask %#x gp_value %#x'%(ri[0],ri[5]))
text=d[0x1000:0x1000+0x19f37c]; base=0x200000
n=len(text)//4; w=struct.unpack('<%dI'%n,text[:n*4])
jal=collections.Counter(); jalr=0; jr_nonra=0; jr_ra=0; j=0; regs=collections.Counter()
for i,x in enumerate(w):
    op=x>>26
    if op==3: jal[(x&0x3ffffff)<<2 | (0)]+=1
    elif op==2: j+=1
    elif op==0:
        f=x&0x3f
        if f==9: jalr+=1
        elif f==8:
            rs=(x>>21)&31
            if rs==31: jr_ra+=1
            else: jr_nonra+=1; regs[rs]+=1
print('words',n,'jal sites',sum(jal.values()),'unique jal targets',len(jal),'j',j,'jalr',jalr,'jr ra',jr_ra,'jr non-ra',jr_nonra,dict(regs))
# jal targets outside text
oob=[t for t in jal if not (base<=t<base+len(text))]; print('jal targets outside .text',len(oob))
# function-prologue estimate: addiu sp,sp,-N / daddiu sp
pro=sum(1 for x in w if (x&0xffff0000) in (0x27bd0000,0x67bd0000) and (x&0x8000))
print('sp-decrement prologues (approx funcs)',pro)
# vtable-ish: data words pointing into text
dat=d[0x1a1000:0x1a1000+0xb4408]
dw=struct.unpack('<%dI'%(len(dat)//4),dat[:len(dat)//4*4])
ptr=[x for x in dw if base<=x<base+len(text) and x%4==0]; print('.data words that point into .text (aligned)',len(ptr))
ro_=d[0x256c80:0x256c80+0x59ac9]; rw=struct.unpack('<%dI'%(len(ro_)//4),ro_[:len(ro_)//4*4])
print('.rodata words pointing into .text',sum(1 for x in rw if base<=x<base+len(text) and x%4==0))
# syscall count
print('syscall insns',sum(1 for x in w if x&0xfc00003f==0xc))
# MMI/COP2 usage
cop2=sum(1 for x in w if x>>26==0x12); print('COP2 (VU0 macro) insns',cop2, 'lqc2/sqc2',sum(1 for x in w if x>>26 in (0x36,0x3e)))
