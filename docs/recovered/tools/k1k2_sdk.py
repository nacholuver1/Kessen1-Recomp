import re,sys
paths={'K1':'E:/Kessen/work/k1/files/SLUS_200.98','K2':'D:/Kessen II/game/disc/SLUS_202.75','K2app':'D:/Kessen II/game/overlays/001_app.bin'}
for t,p in paths.items():
    d=open(p,'rb').read()
    print('==',t,len(d))
    seen=set()
    for m in re.finditer(rb'[\x20-\x7e]{6,}',d):
        s=m.group().decode()
        if re.search(r'(PsIIlib|PS2 ?lib|Library|SCE|sce\w+ ?ver|lib\w+ \d|Ver\.? ?\d|\bver\b|\$Id|\(c\)|Metrowerks|GCC|gcc)',s,re.I) and ('lib' in s.lower() or 'Ver' in s or 'Metrow' in s) and s not in seen and len(s)<140:
            seen.add(s); print(hex(m.start()),s)
