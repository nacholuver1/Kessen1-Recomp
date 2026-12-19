import struct
def load_elf(p):
    d=open(p,'rb').read()
    phoff,=struct.unpack_from('<I',d,0x1c); phes,phn=struct.unpack_from('<HH',d,0x2a)
    segs=[]
    for i in range(phn):
        t,off,va,pa,fs,ms,fl,al=struct.unpack_from('<IIIIIIII',d,phoff+i*phes)
        if t==1: segs.append((va,off,fs,ms,fl))
    return d,segs
def mem_bytes(d,segs,lo,hi):
    out=bytearray(hi-lo)
    for va,off,fs,ms,fl in segs:
        a=max(lo,va); b=min(hi,va+fs)
        if a<b: out[a-lo:b-lo]=d[off+a-va:off+b-va]
    return bytes(out)
def norm(w):
    op=w>>26
    if op==0: return w&0xfc1fffff if False else w  # R-type keep all (shamt, funct)
    if op in (2,3): return op<<26                # j/jal drop target
    if op==1:  return w&0xffff0000              # regimm branch: drop offset
    if op in (4,5,6,7,0x14,0x15,0x16,0x17): return w&0xffff0000  # branches drop offset
    if op==0x10 or op==0x11 or op==0x12: # cop
        return w if (w>>21)&31 not in (8,) else w&0xffff0000
    return w&0xffff0000                          # I-type: keep op,rs,rt drop imm
def norm_lo(w):  # stronger: drop registers too for I-type? keep op only
    op=w>>26
    return op if op not in (0,) else (w&0x3f)|0x100
