import struct,sys
def rd_iso_file(iso,wanted,n):
    f=open(iso,'rb'); f.seek(16*2048); pvd=f.read(2048)
    rlba,rsize=struct.unpack_from('<I',pvd,158)[0],struct.unpack_from('<I',pvd,166)[0]
    f.seek(rlba*2048); data=f.read(rsize); pos=0
    while pos<len(data):
        ln=data[pos]
        if ln==0: pos=(pos//2048+1)*2048; continue
        nm=data[pos+33:pos+33+data[pos+32]].decode('ascii','replace')
        lba,size=struct.unpack_from('<I',data,pos+2)[0],struct.unpack_from('<I',data,pos+10)[0]
        if nm.split(';')[0]==wanted:
            f.seek(lba*2048); return lba,size,f.read(n)
        pos+=ln
    raise SystemExit('not found '+wanted)
