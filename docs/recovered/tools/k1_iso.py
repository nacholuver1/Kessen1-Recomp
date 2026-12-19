"""Read-only ISO9660 walker for Kessen I. Usage: python -I k1_iso.py <iso> <outdir>
Writes filelist2.txt (path,lba,size,first16 hex) and extracts small/key files (read-only on the ISO)."""
import os, struct, sys, hashlib
S=2048
iso, out = sys.argv[1], sys.argv[2]
f=open(iso,'rb')
def rd(lba,size):
    f.seek(lba*S); return f.read(size)
def walk(lba,size,path,res):
    d=rd(lba,size); pos=0
    while pos<len(d):
        ln=d[pos]
        if ln==0: pos=(pos//S+1)*S; continue
        rec=d[pos:pos+ln]
        el=struct.unpack_from('<I',rec,2)[0]; es=struct.unpack_from('<I',rec,10)[0]
        fl=rec[25]; nl=rec[32]; nm=rec[33:33+nl].decode('ascii','replace')
        pos+=ln
        if nm in('\0','\1'): continue
        if nm.endswith(';1'): nm=nm[:-2]
        p=path+nm
        if fl&2: walk(el,es,p+'/',res)
        else: res.append((p,el,es,fl))
pvd=rd(16,S)
assert pvd[1:6]==b'CD001'
root=pvd[156:190]
res=[]
walk(struct.unpack_from('<I',root,2)[0],struct.unpack_from('<I',root,10)[0],'',res)
os.makedirs(out,exist_ok=True)
with open(os.path.join(out,'filelist2.txt'),'w') as o:
    o.write('path\tlba\tsize\tmultiextent\tfirst16hex\tfirst16ascii\n')
    for p,l,s,fl in sorted(res):
        h=rd(l,16)
        o.write(f'{p}\t{l}\t{s}\t{fl&0x80>>7}\t{h.hex()}\t{"".join(chr(c) if 32<=c<127 else "." for c in h)}\n')
LIMIT=int(sys.argv[3]) if len(sys.argv)>3 else 300000
for p,l,s,fl in res:
    if s<=LIMIT or p in ('SLUS_200.98',):
        dest=os.path.join(out,'files',p)
        os.makedirs(os.path.dirname(dest),exist_ok=True)
        open(dest,'wb').write(rd(l,s))
print(len(res),'files')
