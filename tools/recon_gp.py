import importlib.util, os, collections, struct
T = r"E:\Kessen\k1proj"
spec = importlib.util.spec_from_file_location("k1jt", os.path.join(T, "tools", "k1_jumptables.py"))
jt = importlib.util.module_from_spec(spec); spec.loader.exec_module(jt)
img = jt.Img(r"E:\Kessen\work\k1\files\SLUS_200.98")
cnt = collections.Counter()
for p in range(0x200000, 0x39F37C, 4):
    w = img.word(p)
    if w is None or (w >> 26) != 0x0F or ((w >> 16) & 31) != 28: continue
    hi = w & 0xffff
    for k in (1, 2):
        x = img.word(p + 4 * k)
        if x is not None and (x >> 26) in (0x09, 0x0D) and ((x >> 21) & 31) == 28 and ((x >> 16) & 31) == 28:
            imm = x & 0xffff
            v = ((hi << 16) + (jt.sx16(imm) if (x >> 26) == 0x09 else imm)) & 0xffffffff
            cnt[(hex(v), p < 0x200100)] += 1
            break
print("lui/ori+addiu into $gp candidates (value, in entry code):", cnt.most_common(6))
