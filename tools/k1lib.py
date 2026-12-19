"""Shared helpers: ELF loading, R5900 disassembly (rabbitizer), function starts. Read-only."""
import sys,struct,re,bisect,collections
sys.path.insert(0,r'D:\Tools\spimdisasm')
import rabbitizer
import os
K1=os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),'game','SLUS_200.98')
K2=r'D:/Kessen II/game/analysis/SLUS_202.75.app.elf'
TEXT0=0x200000; TEXT1=0x200000+0x19f37c
GP=0x4b77f0
class Elf:
    def __init__(s,path):
        s.e=open(path,'rb').read(); e=s.e
        po=struct.unpack_from('<I',e,0x1c)[0]; pn=struct.unpack_from('<H',e,0x2c)[0]
        s.segs=[struct.unpack_from('<8I',e,po+i*32) for i in range(pn)]
        s.entry=struct.unpack_from('<I',e,0x18)[0]
    def w(s,v):
        for t,o,va,pa,fs,ms,fl,al in s.segs:
            if t==1 and va<=v<va+fs: return struct.unpack_from('<I',e:=s.e,o+v-va)[0]
        return None
    def bytes(s,v,n):
        for t,o,va,pa,fs,ms,fl,al in s.segs:
            if t==1 and va<=v and v+n<=va+fs: return s.e[o+v-va:o+v-va+n]
    def cstr(s,v):
        for t,o,va,pa,fs,ms,fl,al in s.segs:
            if t==1 and va<=v<va+fs:
                b=s.e[o+v-va:o+v-va+200]; return b.split(b'\0')[0].decode('latin1')
    def ins(s,v):
        w=s.w(v)
        return rabbitizer.Instruction(w,v,category=rabbitizer.InstrCategory.R5900)
    def dis(s,v,n):
        return [f'{v+4*i:08x}: {s.w(v+4*i):08x}  {s.ins(v+4*i).disassemble()}' for i in range(n)]
def toml_names(toml):
    t=open(toml,errors='replace').read()
    return {int(a,16):n for n,a in re.findall(r'"([A-Za-z_][\w$]*)@0x([0-9A-Fa-f]+)"',t)}
def fstarts(el,names=None):
    """function starts: sp-prologue (addiu/daddiu sp,sp,-N) + jal targets + named"""
    st=set()
    for v in range(TEXT0,TEXT1,4):
        w=el.w(v)
        if (w&0xffff0000) in (0x27bd0000,0x67bd0000) and w&0x8000: st.add(v)
        elif w>>26==3:
            t=(w&0x3ffffff)<<2
            if TEXT0<=t<TEXT1: st.add(t)
    if names: st|=set(names)
    return sorted(st)
