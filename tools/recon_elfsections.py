import struct, sys
d = open(r"F:\Kessen\work\k1\files\SLUS_200.98","rb").read()
print("size", len(d), "entry", hex(struct.unpack_from('<I', d, 0x18)[0]), "flags", hex(struct.unpack_from('<I', d, 0x24)[0]))
phoff, = struct.unpack_from('<I', d, 0x1c); phes, phn = struct.unpack_from('<HH', d, 0x2a)
shoff, = struct.unpack_from('<I', d, 0x20); shes, shn, shstr = struct.unpack_from('<HHH', d, 0x2e)
print("PT_LOAD:")
for i in range(phn):
    t, o, va, pa, fs, ms, fl, al = struct.unpack_from('<8I', d, phoff + i*phes)
    print(f"  type {hex(t)} off {hex(o)} va {hex(va)} filesz {hex(fs)} memsz {hex(ms)} flags {fl}")
sh = [struct.unpack_from('<10I', d, shoff + i*shes) for i in range(shn)]
strtab = sh[shstr]
def nm(x): return d[strtab[4]+x:d.index(b'\0', strtab[4]+x)].decode('latin1')
print("SECTIONS:")
for s in sh:
    name = nm(s[0]); print(f"  {name:12s} type {s[1]} flags {s[2]:#x} addr {s[3]:#010x} off {s[4]:#x} size {s[5]:#x} entsize {s[9]}")
