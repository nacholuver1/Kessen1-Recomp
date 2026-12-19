"""usage: a3_xref.py gpoff...  -- list gp-relative accesses (any load/store/addiu) with given signed offsets, with containing function start"""
import sys,bisect
sys.path.insert(0,'.')
from k1lib import *
e=Elf(K1)
fs=fstarts(e,toml_names(r'E:/Kessen/work/cmp/an/k1_analyzer.toml'))
def fn(v): i=bisect.bisect_right(fs,v)-1; return fs[i]
offs=[int(x,0) for x in sys.argv[1:]]
for v in range(TEXT0,TEXT1,4):
    w=e.w(v)
    if (w>>21)&31==28 and w>>26 in (0x20,0x21,0x23,0x24,0x25,0x28,0x29,0x2b,0x37,0x3f,0x9,0x27,0x1e,0x1f,0x31,0x39,0x31):
        imm=w&0xffff; imm-=65536 if imm&0x8000 else 0
        if imm in offs: print(f'{v:08x} in {fn(v):08x}: {e.ins(v).disassemble()}')
