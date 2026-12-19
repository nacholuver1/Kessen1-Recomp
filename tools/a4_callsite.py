"""usage: a4_callsite.py <irx> <lib> <ordinal> [ctx] -- disassemble around callers of an import stub (relative addresses, unrelocated IRX)"""
import sys,struct
sys.path.insert(0,r'D:\Tools\spimdisasm'); import rabbitizer
d=open(sys.argv[1],'rb').read(); lib=sys.argv[2].encode(); ordn=int(sys.argv[3]); ctx=int(sys.argv[4]) if len(sys.argv)>4 else 10
phoff,=struct.unpack_from('<I',d,0x1c); phes,phn=struct.unpack_from('<HH',d,0x2a)
segs=[struct.unpack_from('<8I',d,phoff+i*phes) for i in range(phn)]
t,o,va,pa,fs,ms,fl,al=[s for s in segs if s[0]==1][0]
img=d[o:o+fs]
def ins(p): return rabbitizer.Instruction(struct.unpack_from('<I',img,p)[0],va+p,category=rabbitizer.InstrCategory.R5900 if False else rabbitizer.InstrCategory.CPU).disassemble()
stub=None
for p in range(0,len(img)-20,4):
    if struct.unpack_from('<I',img,p)[0]==0x41e00000 and img[p+12:p+20].rstrip(b'\0')==lib:
        q=p+20
        while q+8<=len(img):
            a,b=struct.unpack_from('<II',img,q)
            if a!=0x03e00008: break
            if b&0xffff==ordn and (b>>16)==0x2400: stub=va+q
            q+=8
print('stub at',hex(stub) if stub else None)
for p in range(0,len(img)-4,4):
    w=struct.unpack_from('<I',img,p)[0]
    if w>>26==3 and ((w&0x3ffffff)<<2)==stub:
        print('--- call at',hex(va+p))
        for k in range(-ctx,ctx+1): 
            if 0<=p+4*k<len(img): print(f'{va+p+4*k:06x}: {ins(p+4*k)}')
