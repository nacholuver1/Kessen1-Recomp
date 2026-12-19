import sys,struct,collections
f=open(sys.argv[1],'rb'); d=f.read(int(sys.argv[2]) if len(sys.argv)>2 else 4<<20)
cnt=collections.Counter(); i=0; sub=collections.Counter(); seq=None
while True:
    i=d.find(b'\x00\x00\x01',i)
    if i<0 or i+4>len(d):break
    sid=d[i+3]; cnt[hex(sid)]+=1
    if sid==0xba: i+=14; continue
    if sid==0xb3 and not seq:
        v=struct.unpack_from('>I',d,i+4)[0]; seq=((v>>20),(v>>8)&0xfff,(v>>4)&0xf,v&0xf)
    if sid>=0xbd and sid!=0xb3 and i+6<len(d):
        ln=struct.unpack_from('>H',d,i+4)[0]
        if sid==0xbd:
            hl=d[i+8]; sub[hex(d[i+9+hl])]+=1
            if cnt['0xbd']==1: print('first 0xbd payload:',d[i+9+hl:i+9+hl+16].hex(' '))
        i+=6+ln
    else: i+=4
print(sys.argv[1],'stream ids',dict(cnt),'priv1 substreams',dict(sub),'seq(w,h,aspect,fps_code)',seq)
