import re,sys,statistics
# usage: vps_stats.py runDir [skip_seconds]
d=sys.argv[1]; skip=float(sys.argv[2]) if len(sys.argv)>2 else 60
txt=open(d+'/stdout.log',errors='replace').read()+open(d+'/stderr.log',errors='replace').read()
v=[(int(m.group(1)),float(m.group(2))) for m in re.finditer(r'\[perf\] vsync=(\d+) guest_vps=([\d.]+)',txt)]
v=[x for x in v if x[0]/60.0>=skip]
vals=sorted(x[1] for x in v)
hb=[(int(m.group(1)),float(m.group(2))) for m in re.finditer(r'hb (\d+) cpu=([\d.]+)',open(d+'/hb.txt').read())]
if not vals: print('no data'); sys.exit(1)
p5=vals[max(0,int(len(vals)*0.05)-0 if len(vals)<20 else int(len(vals)*0.05))]
print(f"{d}: windows={len(vals)} median_vps={statistics.median(vals):.2f} p5_vps={p5:.2f} min={vals[0]:.2f} cpu_cores_busy={((hb[-1][1]-hb[10][1])/(hb[-1][0]-hb[10][0]) if len(hb)>12 else float('nan')):.2f}")
