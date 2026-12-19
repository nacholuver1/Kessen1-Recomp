import sys,collections,re
f=open(sys.argv[1],'rb'); off=int(sys.argv[2]); size=int(sys.argv[3])
f.seek(off); 
mags={b'TIM2':'TIM2',b'VAGp':'VAGp',b'SShd':'SShd',b'SSbd':'SSbd',b'IECS':'IECS',b'RIFF':'RIFF',b'\x00\x00\x01\xba':'MPEG-PS pack',b'\x00\x00\x01\xb3':'MPEG seq hdr',b'Vag':'Vag',b'MThd':'MThd',b'SCEI':'SCEI',b'\x7fELF':'ELF',b'ADXF':'ADXF',b'PK\x03\x04':'zip',b'\x1f\x8b':'gz'}
cnt=collections.Counter(); first={}
pos=0; CH=1<<24
while pos<size:
    b=f.read(min(CH,size-pos))
    if not b:break
    for m,n in mags.items():
        # sector aligned only (2048)
        for s in range(0,len(b),2048):
            if b[s:s+len(m)]==m:
                cnt[n]+=1; first.setdefault(n,[]).append(pos+s)
    # ADX: 0x80 0x00 then offset then 0x03 ... check "(c)CRI" within first 64
    for mm in re.finditer(rb'\(c\)CRI',b): cnt['(c)CRI']+=1; first.setdefault('(c)CRI',[]).append(pos+mm.start())
    pos+=len(b)
for k,v in cnt.items(): print(k,v,[hex(x) for x in first[k][:6]])
