"""usage: a3_callers.py hexaddr... -- list jal/j sites targeting each address, with containing function"""
import sys,bisect
sys.path.insert(0,'.')
from k1lib import *
e=Elf(K1); fs=fstarts(e,toml_names(r'F:/Kessen/work/cmp/an/k1_analyzer.toml'))
tg=[int(a,16) for a in sys.argv[1:]]
for v in range(TEXT0,TEXT1,4):
    w=e.w(v)
    if w>>26 in (2,3) and ((w&0x3ffffff)<<2|0)&0x0fffffff in [t&0x0fffffff for t in tg]:
        t=((w&0x3ffffff)<<2)|(v&0xf0000000)
        if t in tg: print(f'{t:08x} <- {v:08x} ({"jal" if w>>26==3 else "j"}) in {fs[bisect.bisect_right(fs,v)-1]:08x}')
