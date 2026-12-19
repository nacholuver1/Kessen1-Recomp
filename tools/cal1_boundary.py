"""Calibration (i): score K1's function-start heuristic (sp-decrement prologue OR jal target) against K2's Ghidra rows on K2's ELF."""
import csv,struct,sys,collections,json
sys.path.insert(0,'.')
from k1lib import *
K2P=r'D:/Kessen II/game/analysis/SLUS_202.75.app.elf'
e=Elf(K2P)
rows=list(csv.DictReader(open(r'D:/Kessen II/analysis/rows/resident.csv')))
import re
def kind(n):
    if n.startswith('entry_') : return 'entry'
    if re.match(r'(caseD_|default$|switchD)',n): return 'case'
    if n.startswith('gap_'): return 'gap'
    return 'func'
VAR=sys.argv[1] if len(sys.argv)>1 else 'func'
T={int(r['Start'],16):(int(r['End'],16)-int(r['Start'],16))//4 for r in rows if VAR=='all' or kind(r['Name'])=='func'}
print('truth variant',VAR,len(T))
segs=[(0x100000,0x100000+0x14c580),(0x5a4800,0x5a4800+0xd10c0)]
def score(lo,hi,tag):
    t={a:n for a,n in T.items() if lo<=a<hi}
    # code extent from rows
    cl=min(t); ch=max(a+4*n for a,n in t.items()); 
    pro=set();jal=set()
    for v in range(cl&~3,ch,4):
        w=e.w(v)
        if w is None: continue
        if (w&0xffff0000) in (0x27bd0000,0x67bd0000) and w&0x8000: pro.add(v)
        elif w>>26==3:
            tg=(w&0x3ffffff)<<2
            if cl<=tg<ch: jal.add(tg)
    # jal targets can also be from instructions that are "pro" - include both
    def res(P,name):
        tp=len(P&set(t)); 
        big={a for a in t if t[a]>=16}; tpb=len(P&big)
        return dict(set=name,pred=len(P),truth=len(t),tp=tp,precision=round(tp/len(P),3),recall=round(tp/len(t),3),
                    truth_ge16=len(big),recall_ge16=round(tpb/len(big),3))
    out=[res(pro,'prologue'),res(jal,'jal-target'),res(pro|jal,'union (K1 method)')]
    # precision split: predicted-but-not-truth: how many fall inside a truth function (interior) 
    U=pro|jal; import bisect; ts=sorted(t)
    interior=0;gap=0
    for a in U-set(t):
        i=bisect.bisect_right(ts,a)-1
        if i>=0 and ts[i]<=a<ts[i]+4*t[ts[i]]: interior+=1
        else: gap+=1
    out.append({'false_pos_inside_truth_function':interior,'false_pos_outside_any_row':gap})
    # missed truth: breakdown by size
    miss=[a for a in t if a not in U]; mc=collections.Counter('<8' if t[a]<8 else '8-15' if t[a]<16 else '16-63' if t[a]<64 else '>=64' for a in miss)
    out.append({'missed_by_size':dict(mc),'n_missed':len(miss)})
    # is missed truth start referenced by pointer in data (vtable)? count words in whole ELF equal to the address
    return tag,(cl,ch),out
res=[score(lo,hi,f'seg{i}') for i,(lo,hi) in enumerate(segs)]
for tag,(cl,ch),o in res:
    print(tag,hex(cl),hex(ch))
    for x in o: print('  ',x)
json.dump(res,open('F:/Kessen/k1proj/work/cal1_boundary.json','w'),indent=1,default=list)
