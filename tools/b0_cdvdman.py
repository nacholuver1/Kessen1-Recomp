"""B0: extract CDVDMAN from IOPRP16.IMG (local game data), list its exports and disassemble given ordinals.
usage: python -I tools/b0_cdvdman.py [ordinal ...]   (read-only; output to stdout; local reading only)"""
import sys, struct, os
sys.path.insert(0, r'D:\Tools\spimdisasm')
import rabbitizer
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from a4_irx import romdir
IMG = r'E:/Kessen/work/k1/files/MODULES/IOPRP16.IMG'
mods = romdir(open(IMG, 'rb').read())
d = mods['CDVDMAN']
phoff, = struct.unpack_from('<I', d, 0x1c); phes, phn = struct.unpack_from('<HH', d, 0x2a)
mem = bytearray(0x40000)
for i in range(phn):
    t, o, va, pa, fs, ms, fl, al = struct.unpack_from('<8I', d, phoff + i * phes)
    if t == 1:
        mem[va:va + fs] = d[o:o + fs]
        print('PT_LOAD va=%x filesz=%x memsz=%x' % (va, fs, ms), file=sys.stderr)
def w(a): return struct.unpack_from('<I', mem, a)[0]
def cstr(a):
    b = bytes(mem[a:a + 120]).split(b'\0')[0]
    return b.decode('latin1') if b and all(32 <= c < 127 or c in (9, 10) for c in b) else None
exports = {}
for p in range(0, len(mem) - 24, 4):
    if w(p) == 0x41c00000 and w(p + 4) == 0:
        nm = bytes(mem[p + 12:p + 20]).split(b'\0')[0]
        if nm and all(32 < c < 127 for c in nm):
            n = 0
            fn = []
            while True:
                v = w(p + 20 + 4 * n)
                if (v == 0 and n > 0) or v > 0x20000 or n > 200: break  # entry 0 is 0 (no _start); the table ends at the next 0
                fn.append(v); n += 1
            exports[nm.decode()] = (p, fn)
if __name__ == '__main__':
    for k, (p, fn) in exports.items():
        print('export', k, 'table@%x' % p, 'n=%d' % len(fn), 'ver=%04x' % (w(p + 8) & 0xffff))
    if 'cdvdman' in exports:
        fn = exports['cdvdman'][1]
        print('ordinals (index = ordinal; first entries are reserved 0,1,2,3):')
        for i, a in enumerate(fn): print(' #%d -> %x' % (i, a))
    for o in sys.argv[1:]:
        o = int(o)
        a = exports['cdvdman'][1][o]
        print('\n=== cdvdman#%d at %x' % (o, a))
        ptr = a; hi = {}
        for k in range(0, 160):
            pc = a + 4 * k
            ins = rabbitizer.Instruction(w(pc), pc)
            txt = ins.disassemble()
            note = ''
            if ins.isJump() and not ins.isJumpWithAddress() is False:
                pass
            print('%05x: %08x  %s%s' % (pc, w(pc), txt, note))
            if txt.startswith('jr') and txt.endswith('$ra') and k > 3:
                # print delay slot then stop
                pc2 = pc + 4
                print('%05x: %08x  %s' % (pc2, w(pc2), rabbitizer.Instruction(w(pc2), pc2).disassemble()))
                break
