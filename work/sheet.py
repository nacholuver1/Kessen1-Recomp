import sys,glob,hashlib
from PIL import Image
d=sys.argv[1]; out=sys.argv[2]; start=float(sys.argv[3]) if len(sys.argv)>3 else 0
fs=sorted(glob.glob(d+'/*.png'))
seen=[];pick=[]
for f in fs:
    t=float(f.split('-')[-1][:-5].rstrip('s'))
    if t<start: continue
    h=hashlib.md5(Image.open(f).convert('RGB').tobytes()).hexdigest()
    if h in seen[-1:]: continue
    seen.append(h); pick.append((t,f))
pick=pick[:12] if len(pick)<=12 else [pick[int(i*(len(pick)-1)/11)] for i in range(12)]
W,H=320,224
sheet=Image.new('RGB',(W*4,H*3))
from PIL import ImageDraw
for k,(t,f) in enumerate(pick):
    im=Image.open(f).convert('RGB').resize((W,H)); ImageDraw.Draw(im).text((4,4),f'{t}s',fill=(255,255,0))
    sheet.paste(im,((k%4)*W,(k//4)*H))
sheet.save(out); print(len(pick),'frames')
