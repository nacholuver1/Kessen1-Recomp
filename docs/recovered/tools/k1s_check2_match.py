"""CHECK2b: normalized-body matching of K2's analyzer-named SDK/libc functions against K1 functions the analyzer left as sub_*.
Also string-xref naming: K1 .rodata strings that look like SDK function names."""
import re,struct,collections,sys
def load(elf):
    e=open(elf,'rb').read()
    po=struct.unpack_from('<I',e,0x1c)[0]; pn=struct.unpack_from('<H',e,0x2c)[0]
    segs=[struct.unpack_from('<8I',e,po+i*32) for i in range(pn)]
    return e,segs
def word(e,segs,v):
    for t,o,va,pa,fs,ms,fl,al in segs:
        if va<=v<va+fs: return struct.unpack_from('<I',e,o+v-va)[0]
def norm(w):
    op=w>>26
    if op in (2,3): return (op<<26)         # j/jal target
    if op==0x0f: return w&0xffe00000|0       # lui: keep reg rt, drop imm  (keep op,rs,rt)
    if op in (9,0x0d,0x0c,0x18,0x19) and False: return w
    rs=(w>>21)&31
    if op in (0x20,0x21,0x23,0x24,0x25,0x28,0x29,0x2b,0x37,0x3f,0x31,0x39,0x1e,0x1f,0xf) and rs==28: return w&0xffff0000   # gp-relative offset dropped
    if op in (9,0x0d) and rs!=29 and rs!=0: return w&0xffff0000  # addiu/ori low-half of an address (keep reg fields)
    return w
def body(e,segs,a,limit=24):
    out=[]
    for i in range(limit):
        w=word(e,segs,a+4*i)
        if w is None: break
        out.append(norm(w))
        if w==0x03e00008: out.append(norm(word(e,segs,a+4*i+4) or 0)); break
    return tuple(out)
def names(toml,log):
    t=open(toml,errors='replace').read()
    d={}
    for n,a in re.findall(r'"([A-Za-z_][\w$]*)@0x([0-9A-Fa-f]+)"',t): d[int(a,16)]=n
    l=open(log,errors='replace').read()
    unnamed=set(int(a,16) for a in re.findall(r'^Function sub_([0-9A-Fa-f]{8}) signature',l,re.M))
    named_log=set(re.findall(r'^Function (\S+) signature',l,re.M))
    return d,unnamed,named_log
K1='E:/Kessen/work/k1/files/SLUS_200.98'; K2='D:/Kessen II/game/analysis/SLUS_202.75.app.elf'
e1,s1=load(K1); e2,s2=load(K2)
d1,u1,nl1=names('E:/Kessen/work/cmp/an/k1_analyzer.toml','E:/Kessen/work/cmp/an/analyzer.log')
d2,u2,nl2=names('D:/Kessen II/game/analysis/kessen2_analyzer.toml','D:/Kessen II/work/analyzer.log')
print('K1: toml named addrs',len(d1),'unnamed sub_ in log',len(u1),'| K2: toml named addrs',len(d2),'unnamed',len(u2))
# K2 reference: named functions with body >=8 insns (skip tiny)
ref=collections.defaultdict(set)
for a,n in d2.items():
    b=body(e2,s2,a)
    if len(b)>=10 and n not in ('main',): ref[b].add(n)
# also the unnamed K1 functions
hits=collections.defaultdict(set)
for a in u1:
    b=body(e1,s1,a)
    if b in ref: hits[a]=ref[b]
print('K2 reference bodies (>=10 insns, named):',len(ref))
print('K1 unnamed (sub_*) functions that match a K2-named SDK/libc body by normalized pattern:',len(hits))
for a,n in sorted(hits.items())[:60]: print(f'  sub_{a:08x} ~ {sorted(n)[:3]}')
# also compare K1 named-by-analyzer sanity: how many K1 names also match their K2 same-named body (pattern validity)
agree=0;tot=0
byname={n:a for a,n in d2.items()}
for a,n in d1.items():
    if n in byname:
        tot+=1
        if body(e1,s1,a)==body(e2,s2,byname[n]): agree+=1
print(f'sanity: same-named function in K1 and K2 with identical normalized first<=24 insns: {agree}/{tot}')
# strings naming functions
import re as _r
s=open('E:/Kessen/work/k1/strings.txt',errors='replace').read()
cands=set(_r.findall(r'\b(sce[A-Z][A-Za-z0-9]{2,30})\b',s))
print('distinct sceXxx identifiers appearing in K1 strings.txt:',len(cands))
named_in_k1={n for n in (set(d1.values())|nl1)}
print('  of which the analyzer also names as a function:',len(cands&named_in_k1),' not named as functions:',len(cands-named_in_k1))
print('  sample not-named:',sorted(cands-named_in_k1)[:40])
