import struct,re,sys
def text_of(d):
    shoff,=struct.unpack_from('<I',d,0x20); shes,shn,shstr=struct.unpack_from('<HHH',d,0x2e)
    secs={}
    so=struct.unpack_from('<I',d,shoff+shstr*shes+16)[0]
    for i in range(shn):
        nm,t,fl,addr,off,sz,lk,inf,al,es=struct.unpack_from('<IIIIIIIIII',d,shoff+i*shes)
        n=d[so+nm:d.index(b'\0',so+nm)].decode(); secs[n]=(off,sz,t,lk,es)
    return secs
def consts(d):
    off,sz,*_=text_of(d)['.text']
    out={}; lui={}
    for i in range(0,sz,4):
        w,=struct.unpack_from('<I',d,off+i); op=w>>26; rs=(w>>21)&31; rt=(w>>16)&31; imm=w&0xffff
        if op==0x0f: lui[rt]=imm
        elif op==0x0d and rs in lui and rt==rs: out[(lui[rs]<<16)|imm]=out.get((lui[rs]<<16)|imm,0)+1
        elif op==0x09 and rs in lui: v=((lui[rs]<<16)+(imm if imm<0x8000 else imm-0x10000))&0xffffffff; out[v]=out.get(v,0)+1
    return out
def syms(d):
    s=text_of(d)
    if '.symtab' not in s: return []
    off,sz,t,lk,es=s['.symtab']; stroff=None
    names=list(s.keys())
    # find .strtab
    so,ssz=s['.strtab'][0],s['.strtab'][1]
    r=[]
    for i in range(1,sz//16):
        nm,val,size,info,oth,shn=struct.unpack_from('<IIIBBH',d,off+i*16)
        r.append((d[so+nm:d.index(b'\0',so+nm)].decode(),val,size,info))
    return r
if __name__=='__main__':
    for p in sys.argv[1:]:
        d=open(p,'rb').read()
        print('==',p); sy=syms(d); print('symbols',len(sy),[x[0] for x in sy][:60])
        c=consts(d); print('consts>=0x10000:',sorted(hex(k) for k in c if 0x10000<=k<0xffffffff and (k&0xffff0000)!=0x1f800000)[:80])
