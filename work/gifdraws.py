"""List the draws in a GS packet capture: python -I gifdraws.py <file.gstrace> [frame] [x0 y0 x1 y1]
Per (texture, palette, prim, TEST, frame buffer): vertices, kicked (drawn) vertices, no-draw vertices,
screen box, and whether the texture / palette was uploaded earlier in the capture. Counts only."""
import struct
import sys
from collections import OrderedDict

REG_AD = {0: 0x00, 1: 0x01, 2: 0x02, 3: 0x03, 4: 0x04, 5: 0x05, 6: 0x06, 7: 0x07, 8: 0x08, 9: 0x09,
          10: 0x0A, 12: 0x0C, 13: 0x0D}


class GS:
    def __init__(self):
        self.r = {}
        self.prim = 0
        self.uploaded = set()
        self.groups = OrderedDict()
        self.frame = 0

    def write(self, a, v):
        if a == 0x00:
            self.prim = v & 0x7FF
        elif a in (0x04, 0x05, 0x0C, 0x0D):
            x, y = v & 0xFFFF, (v >> 16) & 0xFFFF
            self.vertex(x, y, a in (0x0C, 0x0D))
        elif a == 0x53:
            if v & 3 in (0, 2):
                b = self.r.get(0x50, 0)
                self.uploaded.add((b >> 32) & 0x3FFF)
        else:
            if a in (0x16, 0x17):  # TEX2 changes only the palette fields of TEX0
                m = 0xFFFFFFE003F00000
                t = a - 0x10
                self.r[t] = (self.r.get(t, 0) & ~m) | (v & m)
            self.r[a] = v

    def vertex(self, x, y, nodraw):
        ctx = (self.prim >> 9) & 1
        tex0 = self.r.get(0x06 + ctx, 0)
        tme = (self.prim >> 4) & 1
        tbp, psm, cbp = tex0 & 0x3FFF, (tex0 >> 20) & 0x3F, (tex0 >> 37) & 0x3FFF
        if not tme:
            tbp = psm = cbp = -1
        off = self.r.get(0x18 + ctx, 0)
        sx = (x - (off & 0xFFFF)) / 16.0
        sy = (y - ((off >> 32) & 0xFFFF)) / 16.0
        fbp = self.r.get(0x4C + ctx, 0) & 0x1FF
        key = (self.frame, fbp, tbp, cbp, psm, self.prim & 7, self.r.get(0x47 + ctx, 0))
        g = self.groups.get(key)
        if g is None:
            g = self.groups[key] = {"v": 0, "kick": 0, "skip": 0, "box": [1e9, 1e9, -1e9, -1e9],
                                    "up": tbp in self.uploaded, "clut": cbp in self.uploaded}
        g["v"] += 1
        if nodraw:
            g["skip"] += 1
        else:
            g["kick"] += 1
            b = g["box"]
            b[0], b[1] = min(b[0], sx), min(b[1], sy)
            b[2], b[3] = max(b[2], sx), max(b[3], sy)


def run(path):
    gs = GS()
    state = {p: None for p in (0, 1, 2, 3)}  # GIFtag in progress per path: [loops_left, regs, flg, regindex]
    data = open(path, "rb").read()
    pos = 0
    while pos + 12 <= len(data):
        typ, arg, size = struct.unpack_from("<III", data, pos)
        pos += 12
        buf = data[pos:pos + size]
        pos += size
        if typ == 2:
            gs.frame += 1
            continue
        p = arg & 3
        i = 0
        while i + 16 <= len(buf):
            s = state[p]
            if s is None:
                lo, hi = struct.unpack_from("<QQ", buf, i)
                i += 16
                nloop, flg = lo & 0x7FFF, (lo >> 58) & 3
                nreg = (lo >> 60) or 16
                if flg == 0 and (lo >> 46) & 1:
                    gs.write(0x00, (lo >> 47) & 0x7FF)
                regs = [(hi >> (4 * k)) & 15 for k in range(nreg)]
                if nloop:
                    state[p] = [nloop, regs, flg, 0]
                continue
            loops, regs, flg, ri = s
            if flg == 0:
                lo, hi = struct.unpack_from("<QQ", buf, i)
                i += 16
                reg = regs[ri]
                if reg == 14:
                    gs.write(hi & 0xFF, lo)
                elif reg in (4, 5, 12, 13):
                    x, y = lo & 0xFFFF, (lo >> 32) & 0xFFFF
                    gs.vertex(x, y, reg in (12, 13) or bool((hi >> 47) & 1))
                elif reg == 0:
                    gs.write(0x00, lo & 0x7FF)
                elif reg in (6, 7, 8, 9):
                    gs.write(REG_AD[reg], lo)
                ri += 1
                if ri == len(regs):
                    ri, loops = 0, loops - 1
                state[p] = [loops, regs, flg, ri] if loops else None
            elif flg == 1:
                for half in struct.unpack_from("<QQ", buf, i):
                    if not loops:
                        break
                    if regs[ri] in REG_AD:
                        gs.write(REG_AD[regs[ri]], half)
                    ri += 1
                    if ri == len(regs):
                        ri, loops = 0, loops - 1
                i += 16
                state[p] = [loops, regs, flg, ri] if loops else None
            else:
                n = min(loops, (len(buf) - i) // 16)
                i += 16 * n
                loops -= n
                state[p] = [loops, regs, flg, ri] if loops else None
    return gs


if __name__ == "__main__":
    gs = run(sys.argv[1])
    frame = int(sys.argv[2]) if len(sys.argv) > 2 else 3
    box = [float(a) for a in sys.argv[3:7]] if len(sys.argv) > 6 else None
    per = {}
    for k, g in gs.groups.items():
        t = per.setdefault(k[0], [0, 0, 0])
        t[0] += 1
        t[1] += g["kick"]
        t[2] += g["skip"]
    print("vsyncs", gs.frame, "per frame (groups, kicked, skipped):", per)
    print(" fbp   tbp   cbp psm prm  test      verts  kick  skip  up clut  box")
    for k, g in gs.groups.items():
        if k[0] != frame or not g["kick"]:
            continue
        b = g["box"]
        if box:
            cx, cy = (b[0] + b[2]) / 2, (b[1] + b[3]) / 2
            if not (box[0] <= cx <= box[2] and box[1] <= cy <= box[3]):
                continue
        print("%4x %5x %5x %3x %3d %6x %7d %5d %5d  %d %d  %4.0f %4.0f %4.0f %4.0f" % (
            k[1], k[2] & 0xFFFFF, k[3] & 0xFFFFF, k[4] & 0xFF, k[5], k[6], g["v"], g["kick"], g["skip"],
            g["up"], g["clut"], *b))
