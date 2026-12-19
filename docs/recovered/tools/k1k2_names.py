import re,glob,collections
d1=open('E:/Kessen/work/k1/files/SLUS_200.98','rb').read()
rt=sorted({m.group().decode() for m in re.finditer(rb'(?:Q\d)?(?:\d{1,2}[A-Za-z_]\w+)+',d1[0x255000:0x2b0000]) if re.match(r'^(Q\d)?\d{1,2}C[A-Z]',m.group().decode())})
print('K1 RTTI-like names',len(rt)); print(rt[:200])
# base identifiers
ids=set()
for n in rt:
    for p in re.findall(r'\d{1,2}(C[A-Za-z_]\w*)',n):
        pass
# strip length prefixes
def parts(n):
    out=[];i=0
    s=re.sub(r'^Q\d','',n)
    while i<len(s) and s[i].isdigit():
        j=i
        while j<len(s) and s[j].isdigit(): j+=1
        L=int(s[i:j]); out.append(s[j:j+L]); i=j+L
    return out
base=set()
for n in rt: base.update(parts(n))
print(len(base),sorted(base)[:150])
files=[('boot',open('D:/Kessen II/game/disc/SLUS_202.75','rb').read())]+[(p.split('\\')[-1],open(p,'rb').read()) for p in sorted(glob.glob('D:/Kessen II/game/overlays/*.bin'))]
allk2=b'\0'.join(b for _,b in files)
hits={}
for b in sorted(base):
    if len(b)>=6 and b.encode() in allk2: hits[b]=allk2.count(b.encode())
print('K1 class identifiers (len>=6) found as substring in K2 (boot+app+overlays):',len(hits),'of',len([b for b in base if len(b)>=6]))
print(hits)
# K2 string-ish C names
k2names=collections.Counter(m.group().decode() for m in re.finditer(rb'\bC[A-Z][A-Za-z]{4,24}\b',files[0][1]+files[1][1]))
print('K2 C* identifiers in boot+app:',len(k2names),list(k2names)[:40])
