"""MIPS R5900 code-density detector (read-only). Importable + CLI.
score(window) = strong code markers per 1024 words (jr ra, sp-adjust, ra save/restore, jal into range,
sp-relative lw/sw), zeroed when >40% words are 0 or >40% are one repeated value."""
import numpy as np, struct, sys
W=4096; NW=W//4
JAL_LO=0x100000; JAL_HI=0xB00000
def feats(a):
    """a: (n, NW) uint32 -> score float array (n,), plus counts dict"""
    hi=a>>16; op=a>>26
    jrra=(a==0x03E00008)
    spadj=(((hi==0x27BD)|(hi==0x67BD))&((a&0x8000)!=0))          # addiu/daddiu sp,sp,-N
    spadj_up=(((hi==0x27BD)|(hi==0x67BD))&((a&0x8000)==0))
    rasave=((hi==0xAFBF)|(hi==0xFFBF)); raload=((hi==0x8FBF)|(hi==0xDFBF))
    tgt=((a&0x03FFFFFF)<<2)
    jal=((op==3)&(tgt>=JAL_LO)&(tgt<JAL_HI))
    sprel=(((op==0x23)|(op==0x2B)|(op==0x37)|(op==0x3F)|(op==0x1E)|(op==0x1F))&(((a>>21)&31)==29))  # lw sw ld sd lq sq via sp
    nop=(a==0)
    cnt=(jrra.sum(1)+spadj.sum(1)+rasave.sum(1)+raload.sum(1)+jal.sum(1)+spadj_up.sum(1)+sprel.sum(1)*0.5)
    sc=cnt*1024.0/NW
    # penalties
    zf=nop.mean(1)
    srt=np.sort(a,axis=1); rep=(srt[:,1:]==srt[:,:-1]).mean(1)  # fraction equal-neighbour after sort ~ repetition
    bad=(zf>0.4)|(rep>0.6)
    sc=np.where(bad,0.0,sc)
    return sc,dict(jrra=jrra.sum(1),spadj=spadj.sum(1),rasave=rasave.sum(1),raload=raload.sum(1),jal=jal.sum(1),zeros=zf)
def scan(f,off,size,chunk_win=4096):
    """yield (offset, score, counts) per aligned 4KB window of f[off:off+size]"""
    n=size//W
    f.seek(off)
    done=0
    out_s=[];out_c=[]
    while done<n:
        k=min(chunk_win,n-done)
        buf=f.read(k*W)
        k=len(buf)//W
        if k==0: break
        a=np.frombuffer(buf[:k*W],dtype='<u4').reshape(k,NW)
        s,c=feats(a)
        out_s.append(s); out_c.append(np.stack([c['jrra'],c['spadj'],c['rasave'],c['raload'],c['jal']],1))
        done+=k
    return (np.concatenate(out_s) if out_s else np.zeros(0)),(np.concatenate(out_c) if out_c else np.zeros((0,5),int))
def iso_files(iso):
    S=2048; f=open(iso,'rb')
    def rd(l,s): f.seek(l*S); return f.read(s)
    res=[]
    def walk(l,s,p):
        d=rd(l,s); pos=0
        while pos<len(d):
            ln=d[pos]
            if ln==0: pos=(pos//S+1)*S; continue
            rec=d[pos:pos+ln]; el=struct.unpack_from('<I',rec,2)[0]; es=struct.unpack_from('<I',rec,10)[0]
            fl=rec[25]; nl=rec[32]; nm=rec[33:33+nl].decode('ascii','replace'); pos+=ln
            if nm in('\0','\1'): continue
            if nm.endswith(';1'): nm=nm[:-2]
            if fl&2: walk(el,es,p+nm+'/')
            else: res.append((p+nm,el*S,es))
    pvd=rd(16,S); root=pvd[156:190]
    walk(struct.unpack_from('<I',root,2)[0],struct.unpack_from('<I',root,10)[0],'')
    return res
def hist(s):
    bins=[0,1,2,4,8,12,16,24,32,48,64,1e9]
    h,_=np.histogram(s,bins=bins)
    return ' '.join(f'[{bins[i]:g},{bins[i+1] if bins[i+1]<1e8 else "inf"}):{h[i]}' for i in range(len(h)))
