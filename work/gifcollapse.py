"""Collapsed draws (every drawn vertex on one screen point) per capture and frame."""
import sys
sys.path.insert(0, sys.argv[1])
from gifdraws import run
for path in sys.argv[2:]:
    gs = run(path)
    per = {}
    for k, g in gs.groups.items():
        b = g["box"]
        t = per.setdefault(k[0], [0, 0, 0, set(), {}])
        t[0] += g["kick"]
        if g["kick"] >= 3 and b[2] - b[0] < 1 and b[3] - b[1] < 1:
            t[1] += g["kick"]
            t[3].add("%x" % k[2])
            pt = (round(b[0]), round(b[1]))
            t[4][pt] = t[4].get(pt, 0) + g["kick"]
    print(path.split("/")[-1])
    for f in sorted(per):
        t = per[f]
        if f % 2 and f <= 11:
            print("  vsync %2d: drawn %6d collapsed %6d points %s textures %s" % (f, t[0], t[1], t[4], sorted(t[3])))
