import struct
T=b'\x00\x00\x0a\x0f\x0c\x0c\x1a\xe9'
def entry(mode,size,name):
    b=struct.pack('<HHI',mode,0,size)+T+struct.pack('<II',0,0)+T+b'\0'*(64-32)
    b+=name.encode().ljust(32,b'\0')
    return b.ljust(512,b'\0')
files={'BASLUS-20098DATA':bytes((i*7)%256 for i in range(3000)),'icon.sys':bytes(range(256))*4}
out=entry(0x8427,len(files)+2,'BASLUS-20098DATA')+entry(0x8427,0,'.')+entry(0x8427,0,'..')
for n,d in files.items():
    out+=entry(0x8497,len(d),n)+d+b'\0'*((1024-len(d)%1024)%1024)
assert len(entry(0x8427,0,'x'))==512
open('importtest/save.psu','wb').write(out)
