import sys,struct,hashlib,re,os,glob,difflib,zlib
K1='E:/Kessen/work/k1/files'; K2='D:/Kessen II/game/disc'
def files(root):
    out={}
    for p in glob.glob(root+'/*.IRX')+glob.glob(root+'/MODULES/*.IRX'):
        out[os.path.relpath(p,root).replace('\\','/')]=p
    return out
def parse(d):
    # iopmod via section header type 0x70000080
    shoff,=struct.unpack_from('<I',d,0x20); shes,shn=struct.unpack_from('<HH',d,0x2e)
    info={}
    for i in range(shn):
        nm,t,fl,addr,off,sz=struct.unpack_from('<IIIIII',d,shoff+i*shes)
        if t==0x70000080:
            ent,tx,dt,bs,ver,=struct.unpack_from('<IIIII',d,off)[0:5] if False else (0,0,0,0,0)
            ent,gp,tx,dt,bs=struct.unpack_from('<IIIII',d,off)
            ver,=struct.unpack_from('<H',d,off+20)
            name=d[off+22:off+22+8] if False else None
            # name is in .text? iopmod: ... then version; module name sits in the export table
            info['iopmod']=(hex(ent),tx,dt,bs,ver)
    # exports: magic 0x41c00000
    exps=[];imps=[]
    for m in re.finditer(b'\x00\x00\xc0\x41',d):
        o=m.start()
        ver,=struct.unpack_from('<I',d,o+4)
        nm=d[o+12:o+20].rstrip(b'\0')
        if not re.fullmatch(rb'[\w]{2,8}',nm): continue
        n=0
        while True:
            f,=struct.unpack_from('<I',d,o+20+4*n)
            if f==0: break
            n+=1
            if n>200: break
        exps.append((nm.decode(),hex(ver),n))
    for m in re.finditer(b'\x00\x00\xe0\x41',d):
        o=m.start()
        ver,=struct.unpack_from('<I',d,o+4)
        nm=d[o+12:o+20].rstrip(b'\0')
        if not re.fullmatch(rb'[\w]{2,8}',nm): continue
        ids=[];p=o+20
        while p+8<=len(d):
            ins,idn=struct.unpack_from('<II',d,p)
            if ins==0x24e00000+0 or (ins>>16)==0x24e0: ids.append(ins&0xffff);p+=8
            else: break
            if len(ids)>200: break
        imps.append((nm.decode(),hex(ver),ids))
    return info,exps,imps
def strs(d,n=5): return set(re.findall(rb'[\x20-\x7e]{%d,}'%n,d))
if __name__=='__main__':
    A=files(K1);B=files(K2)
    data={}
    for tag,F in (('K1',A),('K2',B)):
        for k,p in F.items():
            d=open(p,'rb').read(); data[(tag,k)]=d
            info,e,i=parse(d)
            print(f'{tag} {k:22s} size={len(d):6d} sha256={hashlib.sha256(d).hexdigest()[:16]} mod={info.get("iopmod")}')
            print('    exports:',e); print('    imports:',[(a,b,len(c)) for a,b,c in i])
    print('\n== same-name pairs: identical?')
    for k in A:
        if k in B:
            a,b=data[('K1',k)],data[('K2',k)]
            print(k,'same' if a==b else 'differ',len(a),len(b),'sm=%.3f'%difflib.SequenceMatcher(None,a[:60000],b[:60000],autojunk=False).quick_ratio())
