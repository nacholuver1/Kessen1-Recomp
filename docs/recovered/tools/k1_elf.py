import struct, sys, re, collections
p=sys.argv[1]; d=open(p,'rb').read()
print('size',len(d))
e_type,e_mach,_,entry,phoff,shoff,flags,ehs,phes,phn,shes,shn,shstr=struct.unpack_from('<HHIIIIIHHHHHH',d,16)
print(f'type={e_type} machine={e_mach} entry={entry:#x} flags={flags:#x} phnum={phn} shnum={shn}')
segs=[]
for i in range(phn):
    t,off,va,pa,fs,ms,fl,al=struct.unpack_from('<IIIIIIII',d,phoff+i*phes)
    print(f'PH{i}: type={t:#x} off={off:#x} va={va:#010x} filesz={fs:#x} memsz={ms:#x} flags={fl} align={al:#x}'); segs.append((t,off,va,fs,ms,fl))
secs=[]
if shn:
    so=struct.unpack_from('<I',d,shoff+shstr*shes+16)[0]
    for i in range(shn):
        nm,t,fl,addr,off,sz,lk,inf,al,es=struct.unpack_from('<IIIIIIIIII',d,shoff+i*shes)
        n=d[so+nm:d.index(b'\0',so+nm)].decode()
        secs.append((n,t,fl,addr,off,sz)); print(f'SH{i}: {n:14s} type={t:#x} addr={addr:#010x} off={off:#x} size={sz:#x}')
