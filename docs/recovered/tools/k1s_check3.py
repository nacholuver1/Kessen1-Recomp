"""CHECK3 support: callers of Add/Remove/Enable Intc/Dmac stubs, VIF i-bit scan (rough). Read-only."""
import struct,collections
e=open(r'E:\Kessen\work\k1\files\SLUS_200.98','rb').read()
T0=0x200000;T1=0x200000+0x19f37c
N=(T1-T0)//4
W=[struct.unpack_from('<I',e,0x1000+i*4)[0] for i in range(N)]
calls=collections.defaultdict(list)
for i,w in enumerate(W):
    if (w>>26) in (2,3): calls[(w&0x3ffffff)<<2].append((T0+i*4,w>>26))
def stub(n):
    return [T0+i*4-4 for i,w in enumerate(W) if w==0x0000000C and (W[i-1]&0xffff)==(0x10000-n)&0xffff and W[i-1]>>16==0x2403] 
def callers(a): return [hex(c) for c,_ in calls.get(a,[])]
for nm,n in (('AddIntcHandler',0x10),('RemoveIntcHandler',0x11),('AddDmacHandler',0x12),('RemoveDmacHandler',0x13),('_EnableIntc',0x14),('_DisableIntc',0x15),('_EnableDmac',0x16),('_DisableDmac',0x17),('EnableIntcHandler',0x5c),('EnableDmacHandler',0x5e)):
    # syscall numbers appear as positive (n) in this ELF? find stubs either sign
    st=[T0+i*4-4 for i,w in enumerate(W) if w==0x0000000C and W[i-1]>>16==0x2403 and (W[i-1]&0xffff) in (n,(0x10000-n)&0xffff)]
    for s in st: print(nm,hex(s),'callers',len(calls.get(s,[])),callers(s)[:12])
# VIF i-bit: lui constants whose high halfword top byte has bit7 and low7 in VIF cmd set, followed within 2 instr by ori/addiu (making full word)
cmds={0:'NOP',1:'STCYCL',2:'OFFSET',3:'BASE',4:'ITOP',5:'STMOD',6:'MSKPATH3',7:'MARK',0x10:'FLUSHE',0x11:'FLUSH',0x13:'FLUSHA',0x14:'MSCAL',0x15:'MSCALF',0x17:'MSCNT',0x20:'STMASK',0x30:'STROW',0x31:'STCOL',0x4a:'MPG',0x50:'DIRECT',0x51:'DIRECTHL'}
cnt=collections.Counter(); ex=collections.defaultdict(list)
for i,w in enumerate(W):
    if (w>>26)==0x0f:
        imm=w&0xffff; top=imm>>8
        if top&0x80 and (top&0x7f) in cmds and (top&0x7f) not in (0,):
            cnt[cmds[top&0x7f]]+=1
            if len(ex[cmds[top&0x7f]])<6: ex[cmds[top&0x7f]].append(hex(T0+i*4))
print('lui constants with VIF-cmd + i-bit (0x80|cmd) in .text (rough, includes false positives):',dict(cnt))
for k,v in ex.items(): print('  ',k,v)
# same for non-i-bit, for reference scale
cnt2=collections.Counter()
for i,w in enumerate(W):
    if (w>>26)==0x0f:
        top=(w&0xffff)>>8
        if not top&0x80 and top in cmds and top: cnt2[cmds[top]]+=1
print('lui constants with VIF-cmd, i-bit CLEAR (reference):',dict(cnt2))
# data words: 4-aligned words in .data/.vudata/.rodata with top byte 0x80|cmd and preceded by a DMA tag-looking qword (word0 id in bits 28..30, qwc<256)
def rd(v):
    return struct.unpack_from('<I',e,0x1a1000+v-0x3a0000)[0]
hits=collections.Counter(); exs=[]
for v in range(0x3a0000,0x3a0000+0x112318-8,4):
    w=rd(v); top=w>>24
    if top&0x80 and (top&0x7f) in cmds and (top&0x7f)>0: 
        hits[cmds[top&0x7f]]+=1
        if len(exs)<12 and (top&0x7f) in (7,0x14,0x17,0x11,0x4a,0x50): exs.append((hex(v),hex(w)))
print('data/rodata words that decode as VIF cmd with i-bit:',dict(hits)); print(exs)
