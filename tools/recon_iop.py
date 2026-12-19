import os, re, struct, collections
W = r"F:\Kessen\work\k1\files"
ELF = open(W+r"\SLUS_200.98","rb").read()
elf_lower = ELF.lower()
rows = []
def elf_names(name):
    # names as the ELF would spell them, with the \MODULES\ prefix or bare for root drivers
    base = name.upper()
    return base in ELF.upper()
mods = sorted(os.listdir(W+r"\MODULES"))
for f in mods:
    data = open(W+r"\MODULES\\"+f,"rb").read()
    stem = os.path.splitext(f)[0].upper()
    if f.upper().endswith(".IRX"):
        kind = "IRX (ELF magic)" if data[:4]==b'\x7fELF' else "IRX?"
        loaded = (("\\MODULES\\"+f.upper()) .encode() in ELF.upper()) or ((f.upper()+";1").encode() in ELF.upper())
        rows.append((f, kind, len(data), "loaded by ELF" if loaded else "not named in ELF"))
    else:
        rows.append((f, "IOP image (container, not an IRX)", len(data), "named in ELF: " + str(b"IOPRP16" in ELF.upper())))
for f in ["KESSOUND.IRX","KOEIADS.IRX"]:
    data = open(W+r"\\"+f,"rb").read()
    loaded = (("\\"+f+";1").encode() in ELF.upper()) or (("\\"+f).encode() in ELF.upper())
    rows.append((f, "root driver (ELF magic)" if data[:4]==b'\x7fELF' else "?", len(data), "loaded by ELF" if loaded else "not named in ELF"))
print("files in MODULES:", len(mods), " root drivers: 2")
for r in rows: print(f"  {r[0]:14s} {r[1]:32s} {r[2]:>7d}  {r[3]}")
c = collections.Counter(r[3] for r in rows)
print("status counts:", dict(c))
# IOPRP16 ROMDIR
img = open(W+r"\MODULES\IOPRP16.IMG","rb").read()
print("IOPRP16 header:", img[:16])
members=[]
off=0
while True:
    e = img[off:off+16]
    name = e[:10].split(b'\0')[0].decode('latin1')
    if not name: break
    ext, size = struct.unpack_from('<HI', e, 10)
    members.append((name, ext, size))
    off+=16
print("IOPRP16 ROMDIR members:", len(members))
for m in members: print("  ", m)
print("ELF names with IOPRP member:", [m[0] for m in members if m[0].encode() in ELF.upper() or m[0].upper().encode() in ELF.upper()])
