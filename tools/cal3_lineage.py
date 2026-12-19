"""Calibration (iii): compiler-independent K1/K2 comparison with controls.
Measures: (1) rare 32-bit float constants in data, (2) printable-string sets, (3) COP2 lqc2/sqc2 offset histograms in COP2-heavy functions.
Controls: P = K2 vs K2 (overlays split by parity; same codebase+compiler), S = K1 SDK-region vs K2 SDK-region (same vendor library, different version/compiler),
          X = K1 engine vs K1 SDK (different origin, same compiler), I = KOEIADS/KESSOUND vs KOEISND (Koei IOP drivers, plausible lineage).
Writes ../work/cal3_lineage.json and prints a table."""
import struct,csv,glob,os,re,sys,math,json,collections,random
sys.path.insert(0,'.')
from k1lib import *
import numpy as np
K2D='D:/Kessen II/'
# ---------------- load K1
k1=Elf(K1)
# K1 data: PH1 file bytes (0x3a0000..), exclude .vudata (0x454410..0x455c20)
def seg_bytes(el,va,n): return el.bytes(va,n)
k1_data=seg_bytes(k1,0x3a0000,0x112318)
vud0=0x454410-0x3a0000; vud1=vud0+0x1810
k1_data_words=np.frombuffer(k1_data[:len(k1_data)//4*4],dtype='<u4').copy()
mask=np.ones(len(k1_data_words),bool); mask[vud0//4:vud1//4]=False
k1_dw=k1_data_words[mask]
k1_code=np.frombuffer(k1.bytes(TEXT0,TEXT1-TEXT0),dtype='<u4')
# ---------------- load K2: resident + overlays; data = outside rows
e2=open(K2D+'game/analysis/SLUS_202.75.app.elf','rb').read()
po=struct.unpack_from('<I',e2,0x1c)[0]; pn=struct.unpack_from('<H',e2,0x2c)[0]
segs=[struct.unpack_from('<8I',e2,po+i*32) for i in range(pn)]
def rows_ranges(path):
    out=[]
    for r in csv.DictReader(open(path)): out.append((int(r['Start'],16),int(r['End'],16)))
    out.sort(); m=[]
    for s,e in out:
        if m and s<=m[-1][1]: m[-1]=(m[-1][0],max(m[-1][1],e))
        else: m.append((s,e))
    return m
def split_code_data(buf,base,ranges):
    """return (list of (va,words) code chunks, data words ndarray) for a file loaded at base"""
    n=len(buf)//4; w=np.frombuffer(buf[:n*4],dtype='<u4')
    isc=np.zeros(n,bool)
    for s,e in ranges:
        a=max(0,(s-base)//4); b=min(n,(e-base+3)//4)
        if b>a: isc[a:b]=True
    return w,isc
K2={}   # name -> (words, iscode, base, group)
res=rows_ranges(K2D+'analysis/rows/resident.csv')
for i,(t,o,va,pa,fs,ms,fl,al) in enumerate(segs[:2]):
    buf=e2[o:o+fs]; rr=[(s,e) for s,e in res if va<=s<va+fs]
    w,isc=split_code_data(buf,va,rr); K2[f'res{i}']=(w,isc,va,'res')
files=sorted(glob.glob(K2D+'game/overlays/*.bin'))
for fi,fp in enumerate(files,1):
    if fi<2: continue
    cp=K2D+'analysis/rows/ovl/%03d.csv'%fi
    if not os.path.exists(cp): continue
    base=segs[fi][2]; buf=open(fp,'rb').read(); rr=rows_ranges(cp)
    w,isc=split_code_data(buf,base,rr); K2[f'ovl{fi}']=(w,isc,base,'A' if fi%2==0 else 'B')
print('K2 chunks',len(K2),'K2 code words',sum(int(v[1].sum()) for v in K2.values()),'data words',sum(int((~v[1]).sum()) for v in K2.values()))
# ---------------- measure 1: rare floats
def rare_float_mask(w):
    w=w.astype(np.uint32)
    ex=(w>>23)&0xff; mant=w&0x7fffff
    pop=np.zeros(len(w),np.int32); m=mant.copy()
    for _ in range(23): pop+= (m&1).astype(np.int32); m>>=1
    ok=(ex>=0x68)&(ex<=0x92)&(pop>=8)&(pop<=18)    # |x| in ~2^-23 .. 2^19 ; 8-18 of 23 mantissa bits set (not simple dyadics/ints, not random-full)
    # exclude words that look like pointers/ints: values with ex==0 are excluded already; also exclude 0x4xxxxxxx ints? ints >0x00800000 start at ex>=1 -> huge ints give ex>=1 but ranges above exclude small ex
    return ok
def collect(words_list):
    s=collections.Counter()
    for w in words_list:
        m=rare_float_mask(w); 
        for x in w[m].tolist(): s[x]+=1
    return s
F1=collect([k1_dw]); 
F2all=collect([v[0][~v[1]] for v in K2.values()])
F2A=collect([v[0][~v[1]] for v in K2.values() if v[3]=='A']); F2B=collect([v[0][~v[1]] for v in K2.values() if v[3]=='B'])
F2R=collect([v[0][~v[1]] for v in K2.values() if v[3]=='res'])
def overlap(a,b):
    A,B=set(a),set(b); i=len(A&B)
    return dict(nA=len(A),nB=len(B),shared=i,jaccard=round(i/len(A|B),4),over_min=round(i/min(len(A),len(B)),4),over_A=round(i/len(A),4),over_B=round(i/len(B),4))
M1={'K1_vs_K2all':overlap(F1,F2all),'P_K2A_vs_K2B':overlap(F2A,F2B),'P_K2res_vs_K2ovl':overlap(F2R,collect([v[0][~v[1]] for v in K2.values() if v[3]!='res']))}
# chance model: shuffle K2 set bits? -> random draw from K1's own empirical (exponent,popcount) cell: use K1 words XOR random mantissa low bits keeping exponent and popcount
rng=random.Random(1)
def perturb(c):
    out=set()
    for x in c:
        ex=(x>>23)&0xff; pop=bin(x&0x7fffff).count('1'); bits=rng.sample(range(23),pop); out.add((x&0x80000000)|(ex<<23)|sum(1<<b for b in bits))
    return out
M1['N_chance(K1 perturbed)_vs_K2all']=overlap(perturb(F1),F2all)
# names of shared constants: top by combined count, shown as floats
sh=sorted(set(F1)&set(F2all),key=lambda x:-(F1[x]+F2all[x]))
M1['shared_top']=[(hex(x),round(struct.unpack('<f',struct.pack('<I',x))[0],9),F1[x],F2all[x]) for x in sh[:40]]
# exclusivity: shared constants that are 'nice' decimals (<=7 significant digits) vs arbitrary
def nice(x):
    v=struct.unpack('<f',struct.pack('<I',x))[0]; s=('%.7g'%v); return len(s.replace('-','').replace('.','').lstrip('0').split('e')[0])<=5
M1['shared_nice_decimal']=sum(1 for x in sh if nice(x)); M1['shared_non_nice']=sum(1 for x in sh if not nice(x))
# ---------------- measure 2: strings
def strs(buf,minlen=6):
    return set(m.group().decode('latin1') for m in re.finditer(rb'[\x20-\x7e]{%d,}'%minlen,buf))
S1=strs(k1.e)
S2=set(); S2A=set(); S2B=set(); S2R=set()
for fi,fp in enumerate(files,1):
    s=strs(open(fp,'rb').read()); S2|=s
    (S2A if fi%2==0 else S2B).update(s)
    if fi==1: S2R=s
S2boot=strs(e2); S2|=S2boot; S2R|=S2boot
def sov(a,b):
    i=len(a&b); return dict(nA=len(a),nB=len(b),shared=i,over_min=round(i/min(len(a),len(b)),4),jaccard=round(i/len(a|b),4))
# restrict to 'content' strings: length>=8, contain a letter, not pure hex/format garbage
def content(s): return {x for x in s if len(x)>=8 and re.search(r'[A-Za-z]{4}',x) and not re.fullmatch(r'[0-9A-Fa-f ]+',x)}
C1,C2,C2A,C2B=content(S1),content(S2),content(S2A),content(S2B)
M2={'K1_vs_K2':sov(C1,C2),'P_K2A_vs_K2B':sov(C2A,C2B)}
M2['shared_sample']=sorted(C1&C2,key=len,reverse=True)[:25]
sdk=lambda x: bool(re.search(r'sce|libgraph|libdma|libcd|libpad|libmc|libipu|libmpeg|Sony|SCEI|PsIIlib|\$Id|Ver\.|Library|_ctype|NaN|Inf',x,re.I))
M2['shared_total']=len(C1&C2); M2['shared_sdk_like']=sum(1 for x in C1&C2 if sdk(x)); M2['shared_non_sdk']=M2['shared_total']-M2['shared_sdk_like']
M2['shared_non_sdk_sample']=sorted([x for x in C1&C2 if not sdk(x)],key=len,reverse=True)[:40]
# Koei IOP drivers control
def irx_strs(p): return content(strs(open(p,'rb').read()))
I1=irx_strs('E:/Kessen/work/k1/files/KOEIADS.IRX'); I1b=irx_strs('E:/Kessen/work/k1/files/KESSOUND.IRX'); I2=irx_strs(K2D+'game/disc/MODULES/KOEISND.IRX')
L1=irx_strs('E:/Kessen/work/k1/files/MODULES/LIBSD.IRX'); L2=irx_strs(K2D+'game/disc/MODULES/LIBSD.IRX')
M2['I_KOEIADS_vs_KOEISND']=sov(I1,I2); M2['I_KESSOUND_vs_KOEISND']=sov(I1b,I2); M2['I_KOEIADS_vs_KESSOUND']=sov(I1,I1b); M2['S_LIBSD_K1_vs_K2']=sov(L1,L2)
M2['I_shared_KOEI_sample']=sorted(I2&(I1|I1b),key=len,reverse=True)[:15]
# ---------------- measure 3: COP2 offset histograms
def cop2_hist(words,isc=None,lo=0,hi=None):
    """histogram over lqc2/sqc2 (op 0x36/0x3e) imm offsets, base class sp vs other, within functions having >=10 such ops"""
    w=words if hi is None else words[lo:hi]
    op=w>>26; m=(op==0x36)|(op==0x3e)
    if isc is not None: m&=isc[:len(m)] if hi is None else isc[lo:hi]
    idx=np.nonzero(m)[0]
    # group into functions by a gap > 64 instr without op => crude; use run grouping: consecutive indices with gap<=40 belong together
    groups=[];cur=[idx[0]] if len(idx) else []
    for a,b in zip(idx[:-1],idx[1:]):
        if b-a<=40: cur.append(b)
        else: groups.append(cur); cur=[b]
    if cur: groups.append(cur)
    H=collections.Counter(); nf=0
    for g in groups:
        if len(g)<10: continue
        nf+=1
        for k in g:
            x=int(w[k]); imm=x&0xffff; imm-=65536 if imm&0x8000 else 0; rs=(x>>21)&31
            H[('sp' if rs==29 else 'gp' if rs==28 else 'reg', imm)]+=1
    return H,nf
def cos(H1,H2,restrict=None):
    ks=set(H1)|set(H2)
    a=np.array([H1.get(k,0) for k in ks],float); b=np.array([H2.get(k,0) for k in ks],float)
    return float(a@b/(np.linalg.norm(a)*np.linalg.norm(b)+1e-9))
SPLIT1=0x378000   # K1 SDK start (conservative: past the 0x375000 guess)
nk1=(SPLIT1-TEXT0)//4
H1e,n1e=cop2_hist(k1_code,hi=nk1); H1s,n1s=cop2_hist(k1_code,lo=nk1)
def k2_hist(sel,sdk_end=0x135000):
    H=collections.Counter();nf=0
    for k,v in K2.items():
        if not sel(k,v): continue
        w,isc,base,grp=v
        h,n=cop2_hist(w,isc)
        H.update(h);nf+=n
    return H,nf
H2all,n2all=k2_hist(lambda k,v:True)
H2A,n2A=k2_hist(lambda k,v:v[3]=='A'); H2B,n2B=k2_hist(lambda k,v:v[3]=='B')
# K2 SDK: the resident boot segment code below 0x135000
w0,isc0,va0,_=K2['res0']; sdkn=(0x135000-va0)//4
H2s,n2s=cop2_hist(w0,isc0,hi=sdkn)
M3={'funcs(>=10 lqc2/sqc2) K1 engine / K1 SDK / K2 all / K2 A / K2 B / K2 SDK':[n1e,n1s,n2all,n2A,n2B,n2s],
    'ops K1e/K1s/K2all':[sum(H1e.values()),sum(H1s.values()),sum(H2all.values())],
    'cos K1engine vs K2all':round(cos(H1e,H2all),3),'P cos K2A vs K2B':round(cos(H2A,H2B),3),
    'S cos K1SDK vs K2SDK':round(cos(H1s,H2s),3),'X cos K1engine vs K1SDK':round(cos(H1e,H1s),3),
    'X cos K1engine vs K2SDK':round(cos(H1e,H2s),3),'X cos K2all vs K1SDK':round(cos(H2all,H1s),3)}
top=lambda H,n=10: [(k[0],k[1],c) for k,c in H.most_common(n)]
M3['top K1 engine']=top(H1e); M3['top K2 all']=top(H2all); M3['top K1 SDK']=top(H1s); M3['top K2 SDK']=top(H2s)
out={'M1_floats':M1,'M2_strings':M2,'M3_cop2':M3}
json.dump(out,open('E:/Kessen/k1proj/work/cal3_lineage.json','w'),indent=1,default=str)
print(json.dumps(out,indent=1,default=str)[:9000])
