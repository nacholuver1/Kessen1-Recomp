"""CHECK1 step A: validate detector on K2 (read-only). Writes ../cmp/k2_code_scores.npz and prints summary."""
import sys,os,json,struct,numpy as np
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import k1s_code as C
K2=r'D:\Kessen II'; ISO=K2+r'\game\Kessen II (USA).iso'
def summ(name,s):
    q=lambda p: np.percentile(s,p)
    print(f'{name}: n={len(s)} min={s.min():.1f} p1={q(1):.1f} p5={q(5):.1f} p50={q(50):.1f} p95={q(95):.1f} p99={q(99):.1f} max={s.max():.1f}\n    {C.hist(s)}',flush=True)
out={}
# ELF
e=open(K2+r'\game\disc\SLUS_202.75','rb').read()
shoff=struct.unpack_from('<I',e,0x20)[0]; shn=struct.unpack_from('<H',e,0x30)[0]; shstr=struct.unpack_from('<H',e,0x32)[0]
secs=[struct.unpack_from('<10I',e,shoff+i*40) for i in range(shn)]
so=secs[shstr][4]
def nm(o): return e[so+o:e.index(b'\0',so+o)].decode()
text=None
for s in secs:
    if nm(s[0])=='.text': text=s
print('K2 ELF .text addr=%#x off=%#x size=%#x'%(text[3],text[4],text[5]))
with open(K2+r'\game\disc\SLUS_202.75','rb') as f: s,_=C.scan(f,text[4],text[5])
out['elf_text']=s; summ('K2 ELF .text',s)
# whole file other than text (data)
with open(K2+r'\game\disc\SLUS_202.75','rb') as f: s2,_=C.scan(f,text[4]+text[5],len(e)-text[4]-text[5])
summ('K2 ELF rest (data/rodata)',s2); out['elf_rest']=s2
# BNS
files={p:(o,sz) for p,o,sz in C.iso_files(ISO)}
bo,bsz=files['LINKDATA.BNS']
ov=json.load(open(K2+r'\game\overlays\overlays.json'))
iv=[]
for o in ov:
    fsz=os.path.getsize(K2+r'\game\overlays\%s'%o['file']); iv.append((o['bns_sector']*2048,fsz,o['file']))
with open(ISO,'rb') as f: sb,_=C.scan(f,bo,bsz)
starts=np.arange(len(sb))*4096
incode=np.zeros(len(sb),bool)
for a,l,_ in iv:
    # windows fully inside overlay [a,a+l)
    i0=-(-a//4096); i1=(a+l)//4096
    incode[i0:i1]=True
print('BNS overlay regions (from overlays.json bns_sector, file size):',len(iv),'total bytes',sum(l for _,l,_ in iv),'windows',incode.sum())
summ('K2 BNS windows inside overlays (CODE+overlay data)',sb[incode]); summ('K2 BNS windows outside overlays (NON-code)',sb[~incode])
out['bns_code']=sb[incode]; out['bns_non']=sb[~incode]
for p in ('LINKDATA.ANS','LINKDATA.CNS'):
    o,sz=files[p]
    with open(ISO,'rb') as f: s,_=C.scan(f,o,sz)
    summ('K2 '+p+' (NON-code archive)',s); out[p]=s
for p in ('MODULES/KOEISND.IRX','MODULES/MCMAN.IRX'):
    o,sz=files[p]
    with open(ISO,'rb') as f: s,_=C.scan(f,o,sz)
    summ('K2 '+p+' (IOP code, R3000)',s)
np.savez(r'F:\Kessen\work\cmp\k2_code_scores.npz',**out)
code=np.concatenate([out['elf_text'],out['bns_code']]); non=np.concatenate([out['bns_non'],out['LINKDATA.ANS'],out['LINKDATA.CNS']])
print('threshold sweep (code recall / non-code false-positive):')
for t in (4,6,8,10,12,16,20,24):
    print(f'  T={t}: code>=T {100*(code>=t).mean():.1f}%  elf_text>=T {100*(out["elf_text"]>=t).mean():.1f}%  non-code>=T {100*(non>=t).mean():.4f}% ({(non>=t).sum()} of {len(non)})')
