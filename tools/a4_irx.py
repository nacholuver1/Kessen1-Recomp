"""A4: parse IRX import/export tables (read-only). usage: a4_irx.py -> writes ../work/a4_modules.json
Modules: K1 = KESSOUND/KOEIADS/MODULES/*.IRX + IOPRP16.IMG members; K2 = KOEISND + MODULES + IOPRP23.IMG members."""
import struct,sys,json,os,glob,hashlib
def romdir(img):
    """IOP reset image (ROMDIR): 16-byte entries name[10],extinfo u16,size u32; data sequential, 16-aligned (ext info appended to EXTINFO file)."""
    out={};p=0
    # find 'RESET' entry
    i=img.find(b'RESET\0\0\0\0\0')
    if i<0: return out
    off=0
    while True:
        nm=img[i:i+10].rstrip(b'\0').decode('latin1'); ext,size=struct.unpack_from('<HI',img,i+10)
        if not nm: break
        out[nm]=(off,size); off+=(size+15)&~15; i+=16
    return {k:img[o:o+s] for k,(o,s) in out.items()}
def parse_irx(d):
    r={'size':len(d),'sha256':hashlib.sha256(d).hexdigest()}
    if d[:4]!=b'\x7fELF': r['err']='not ELF'; return r
    etype,=struct.unpack_from('<H',d,0x10); r['etype']=hex(etype)
    phoff,=struct.unpack_from('<I',d,0x1c); phes,phn=struct.unpack_from('<HH',d,0x2a)
    shoff,=struct.unpack_from('<I',d,0x20); shes,shn=struct.unpack_from('<HH',d,0x2e)
    segs=[];name=None
    for i in range(phn):
        t,o,va,pa,fs,ms,fl,al=struct.unpack_from('<8I',d,phoff+i*phes)
        if t==0x70000080:
            mi,ent,gp,tx,dt,bs=struct.unpack_from('<6I',d,o); ver,=struct.unpack_from('<H',d,o+24)
            nm=d[o+26:o+26+16].split(b'\0')[0].decode('latin1')
            r.update(modname=nm,modver='%d.%02d'%(ver>>8,ver&255),entry=ent,text=tx,data=dt,bss=bs)
        elif t==1: segs.append((o,fs,va))
    if 'modname' not in r:   # section-based fallback
        for i in range(shn):
            nm,t,fl,addr,off,sz=struct.unpack_from('<6I',d,shoff+i*shes)
            if t==0x70000080:
                ver,=struct.unpack_from('<H',d,off+24); r['modname']=d[off+26:off+42].split(b'\0')[0].decode('latin1'); r['modver']='%d.%02d'%(ver>>8,ver&255)
    # image = concatenation of PT_LOAD file bytes (file offsets); scan loaded bytes
    exps=[];imps=[]
    relocs=set()
    for i in range(shn):
        nm_,t,fl,addr,off,sz,lk,inf,al,es=struct.unpack_from('<10I',d,shoff+i*shes)
        if t in (9,4) and es in (8,12):
            for q in range(off,off+sz,es):
                ro,ri=struct.unpack_from('<2I',d,q)
                if (ri&0xff)==2: relocs.add(ro)
    r['nreloc32']=len(relocs)
    for (o,fs,va) in segs:
        seg=d[o:o+fs]
        for p in range(0,len(seg)-20,4):
            m,=struct.unpack_from('<I',seg,p)
            if m==0x41c00000 and struct.unpack_from('<I',seg,p+4)[0]==0:
                ver,fl=struct.unpack_from('<HH',seg,p+8); nm=seg[p+12:p+20].split(b'\0')[0]
                if not (nm and all(32<c<127 for c in nm)): continue
                n=0
                while p+20+4*n+4<=len(seg) and (struct.unpack_from('<I',seg,p+20+4*n)[0]!=0 or (va+p+20+4*n) in relocs) and n<2000: n+=1
                exps.append({'lib':nm.decode(),'ver':'0x%04x'%ver,'nfunc':n})
            elif m==0x41e00000 and struct.unpack_from('<I',seg,p+4)[0]==0:
                ver,fl=struct.unpack_from('<HH',seg,p+8); nm=seg[p+12:p+20].split(b'\0')[0]
                if not (nm and all(32<c<127 for c in nm)): continue
                ords=[];q=p+20
                while q+8<=len(seg):
                    a,b=struct.unpack_from('<II',seg,q)
                    if a==0x03e00008 and (b>>16)==0x2400: ords.append(b&0xffff); q+=8
                    else: break
                imps.append({'lib':nm.decode(),'ver':'0x%04x'%ver,'ords':ords})
    r['exports']=exps; r['imports']=imps
    return r
def collect(tag,root,extra):
    mods={}
    for p in sorted(glob.glob(root+'/*.IRX')+glob.glob(root+'/MODULES/*.IRX')+extra):
        d=open(p,'rb').read(); mods[os.path.basename(p)]=parse_irx(d)
    for img in glob.glob(root+'/MODULES/*.IMG')+glob.glob(root+'/*.IMG'):
        for n,b in romdir(open(img,'rb').read()).items():
            if b[:4]==b'\x7fELF': x=parse_irx(b); x['from']=os.path.basename(img); mods[os.path.basename(img)+':'+n]=x
    return mods
if __name__=='__main__':
    out={'K1':collect('K1','E:/Kessen/work/k1/files',[]),'K2':collect('K2','D:/Kessen II/game/disc',[])}
    json.dump(out,open('E:/Kessen/k1proj/work/a4_modules.json','w'),indent=1)
    for t in out:
        for k,v in out[t].items():
            print(t,k,v.get('modname'),v.get('modver'),'EXP',[(e['lib'],e['ver'],e['nfunc']) for e in v['exports']],'IMP',[(i['lib'],i['ver'],len(i['ords'])) for i in v['imports']])
