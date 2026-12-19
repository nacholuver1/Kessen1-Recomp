"""CHECK1 part C: K1 ELF - syscalls, FlushCache neighbourhood, pointers/jump targets vs bss. Read-only."""
import struct,sys,collections
P=r'E:\Kessen\work\k1\files\SLUS_200.98'
e=open(P,'rb').read()
phoff=struct.unpack_from('<I',e,0x1c)[0]; phn=struct.unpack_from('<H',e,0x2c)[0]
segs=[struct.unpack_from('<8I',e,phoff+i*32) for i in range(phn)]
TEXT0=0x200000; TEXT1=0x200000+0x19f37c; VUT=(0x39f380,0x39ff70)
DATA0=0x3a0000; FILEEND=0x3a0000+0x112318; BSS0=FILEEND; BSS1=0xa952bc
def rd(va):
    for t,o,v,p,fs,ms,fl,al in segs:
        if v<=va<v+fs: return struct.unpack_from('<I',e,o+va-v)[0]
    return None
N=(TEXT1-TEXT0)//4
W=[struct.unpack_from('<I',e,TEXT0-0x200000+i*4)[0] for i in range(N)]  # ph0 offset 0 -> va 0x200000
assert segs[0][1]==0 and segs[0][2]==0x200000
SYS={0x01:'ResetEE',0x02:'SetGsCrt',0x04:'Exit',0x06:'LoadExecPS2',0x07:'ExecPS2',0x0A:'AddSbusIntcHandler',0x0B:'RemoveSbusIntcHandler',0x0C:'Interrupt2Iop',0x0D:'SetVTLBRefillHandler',0x0E:'SetVCommonHandler',0x0F:'SetVInterruptHandler',
0x10:'AddIntcHandler',0x11:'RemoveIntcHandler',0x12:'AddDmacHandler',0x13:'RemoveDmacHandler',0x14:'_EnableIntc',0x15:'_DisableIntc',0x16:'_EnableDmac',0x17:'_DisableDmac',0x18:'_SetAlarm',0x19:'_iSetAlarm',0x1A:'_ReleaseAlarm',0x1B:'_iReleaseAlarm',0x1C:'_iEnableIntc',0x1D:'_iDisableIntc',0x1E:'_iEnableDmac',0x1F:'_iDisableDmac',
0x20:'CreateThread',0x21:'DeleteThread',0x22:'StartThread',0x23:'ExitThread',0x24:'ExitDeleteThread',0x25:'TerminateThread',0x26:'iTerminateThread',0x27:'DisableDispatchThread',0x28:'EnableDispatchThread',0x29:'ChangeThreadPriority',0x2A:'iChangeThreadPriority',0x2B:'RotateThreadReadyQueue',0x2C:'iRotateThreadReadyQueue',0x2D:'ReleaseWaitThread',0x2E:'iReleaseWaitThread',0x2F:'GetThreadId',0x30:'ReferThreadStatus',0x31:'iReferThreadStatus',0x32:'SleepThread',0x33:'WakeupThread',0x34:'iWakeupThread',0x35:'CancelWakeupThread',0x36:'iCancelWakeupThread',0x37:'SuspendThread',0x38:'iSuspendThread',0x39:'ResumeThread',0x3A:'iResumeThread',0x3B:'JoinThread',0x3C:'SetupThread/InitMainThread',0x3D:'SetupHeap/InitHeap',0x3E:'EndOfHeap',
0x40:'CreateSema',0x41:'DeleteSema',0x42:'SignalSema',0x43:'iSignalSema',0x44:'WaitSema',0x45:'PollSema',0x46:'iPollSema',0x47:'ReferSemaStatus',0x48:'iReferSemaStatus',0x4A:'SetOsdConfigParam',0x4B:'GetOsdConfigParam',0x4C:'GetGsHParam',0x4D:'GetGsVParam',0x4E:'SetGsHParam',0x4F:'SetGsVParam',
0x50:'CreateEventFlag',0x51:'DeleteEventFlag',0x52:'SetEventFlag',0x53:'iSetEventFlag',0x54:'ClearEventFlag',0x55:'iClearEventFlag',0x56:'WaitEventFlag',0x57:'PollEventFlag',0x58:'iPollEventFlag',0x59:'ReferEventFlagStatus',0x5A:'iReferEventFlagStatus',0x5C:'EnableIntcHandler',0x5D:'DisableIntcHandler',0x5E:'EnableDmacHandler',0x5F:'DisableDmacHandler',
0x60:'KSeg0',0x61:'EnableCache',0x62:'DisableCache',0x63:'GetCop0',0x64:'FlushCache',0x66:'CpuConfig',0x67:'iGetCop0',0x68:'iFlushCache',0x6A:'iCpuConfig',0x6B:'sceSifStopDma',0x6C:'SetCPUTimerHandler',0x6D:'SetCPUTimer',0x6E:'SetOsdConfigParam2',0x6F:'GetMemorySize',
0x70:'GetGsHParam?',0x71:'GsGetIMR',0x72:'GsPutIMR',0x73:'SetPgifHandler',0x74:'SetVSyncFlag',0x75:'SetSyscall/RegisterExceptionHandler?',0x76:'SetSyscall',0x77:'sceSifDmaStat?',0x78:'sceSifSetDma',0x79:'sceSifDmaStat',0x7A:'isceSifSetDma',0x7B:'isceSifDmaStat',0x7C:'Deci2Call',0x7D:'PSMode',0x7E:'MachineType',0x7F:'GetMemorySize'}
# syscalls
sy=[]
for i,w in enumerate(W):
    if w==0x0000000C or (w&0xFC00003F)==0x0000000C:
        n=None
        for k in range(1,5):
            if i-k<0: break
            v=W[i-k]
            if (v>>26)==9 and ((v>>21)&31)==0 and ((v>>16)&31)==3:   # addiu v1,zero,imm
                imm=v&0xffff; imm=imm-0x10000 if imm&0x8000 else imm; n=imm; break
        sy.append((TEXT0+i*4,n))
print('syscall instructions:',len(sy),' with no addiu v1 found within 4 instrs:',sum(1 for _,n in sy if n is None))
cnt=collections.Counter(abs(n) if n is not None else None for _,n in sy)
for n,c in sorted(cnt.items(),key=lambda x:(x[0] is None,x[0] or 0)):
    print(f'  syscall {n if n is None else hex(n)} {SYS.get(n,"?") if n is not None else "(number not static)"} x{c}  at',[hex(a) for a,m in sy if (abs(m) if m is not None else None)==n][:4])
# stub functions: each syscall is in a stub 'addiu v1; syscall; jr ra; nop'
def stub_start(a):
    # stub = addiu v1,zero,N at a-4; syscall a; jr ra
    return a-4
stubs={}
for a,n in sy:
    if n is not None and W[(a-TEXT0)//4+1]==0x03E00008: stubs[a-4]=abs(n)
print('SDK-style stubs (addiu v1; syscall; jr ra):',len(stubs),' inline/other:',len(sy)-len(stubs))
# callers
calls=collections.defaultdict(list)   # target -> callers
for i,w in enumerate(W):
    if (w>>26)==3: calls[(w&0x3ffffff)<<2].append(TEXT0+i*4)
for name,nums in (('FlushCache/iFlushCache',(0x64,0x68)),('ExecPS2/LoadExecPS2',(0x06,0x07)),('EnableCache/DisableCache',(0x61,0x62)),('SetSyscall',(0x76,))):
    for s,n in stubs.items():
        if n in nums:
            cl=calls.get(s,[])
            print(f'{name} stub {s:#x} (syscall {n:#x}) callers: {len(cl)}',[hex(c) for c in cl[:12]])
# FlushCache neighbourhood: jal targets within +-48 instrs of each caller; summarize by target
fl=[s for s,n in stubs.items() if n in (0x64,0x68)]
near=collections.Counter(); ncall=0
for s in fl:
    for c in calls.get(s,[]):
        ncall+=1
        i=(c-TEXT0)//4
        for j in range(max(0,i-48),min(N,i+49)):
            if (W[j]>>26)==3 and ((W[j]&0x3ffffff)<<2) not in fl: near[(W[j]&0x3ffffff)<<2]+=1
print('FlushCache call sites:',ncall,'; most common jal targets within +-48 instrs:',[(hex(a),n) for a,n in near.most_common(10)])
# funcs: find caller function start roughly (previous addiu sp,sp,-N)
def fstart(a):
    i=(a-TEXT0)//4
    while i>0 and not ((W[i]>>16)==0x27BD and W[i]&0x8000): i-=1
    return TEXT0+i*4
for s in fl:
    for c in calls.get(s,[]): print('  FlushCache caller',hex(c),'in func ~',hex(fstart(c)))
# jalr / jr
jalr=[];jr=[]
for i,w in enumerate(W):
    if (w>>26)==0 and (w&0x3f)==9: jalr.append(i)
    if (w>>26)==0 and (w&0x3f)==8 and ((w>>21)&31)!=31: jr.append(i)
print('jalr:',len(jalr),' jr(non-ra):',len(jr))
def resolve(i,reg):
    """look back up to 14 instrs for lui/ori/addiu constant or lw from constant on reg"""
    for k in range(1,15):
        if i-k<0: return None
        v=W[i-k]; op=v>>26; rt=(v>>16)&31; rs=(v>>21)&31; imm=v&0xffff; simm=imm-0x10000 if imm&0x8000 else imm
        if rt==reg and op in (0x0f,):                  # lui
            return ('const',imm<<16)
        if rt==reg and op in (9,0x0d) and rs!=reg:
            return None
        if rt==reg and op==9 and rs==reg:
            for k2 in range(k+1,k+8):
                if i-k2<0: return None
                u=W[i-k2]
                if (u>>26)==0x0f and ((u>>16)&31)==reg: return ('const',((u&0xffff)<<16)+simm)
            return None
        if rt==reg and op==0x23:                      # lw reg,off(base)
            return ('lw',rs,simm)
        if (v>>26)==0 and (v&0x3f) in (0x21,0x25) and ((v>>11)&31)==reg: return ('alu',)
    return None
res=collections.Counter(); consts=[]
for i in jalr+jr:
    w=W[i]; reg=(w>>21)&31; r=resolve(i,reg)
    key=r[0] if r else 'unresolved'; res[key]+=1
    if r and r[0]=='const': consts.append((TEXT0+i*4,r[1]))
print('jalr/jr target resolution (heuristic):',dict(res))
print('constant targets:',[(hex(a),hex(t)) for a,t in consts[:20]])
outside=[(a,t) for a,t in consts if not (TEXT0<=t<TEXT1)]
print('constant targets outside .text:',[(hex(a),hex(t)) for a,t in outside])
# lw-from-constant-address targets: resolve source address into .data/.bss
gp=0x4b77f0
# data words
import itertools
def scan(lo,hi,name):
    inb=0;intxt=0;ind=0;n=0; ex=[]
    for va in range(lo,hi,4):
        v=rd(va)
        if v is None: continue
        n+=1
        if BSS0<=v<BSS1 and v%4==0: inb+=1; 
        if TEXT0<=v<TEXT1 and v%4==0: intxt+=1
        if inb and BSS0<=v<BSS1 and len(ex)<0: ex.append((va,v))
    print(f'{name}: words={n} ->text {intxt} ->bss(>=0x{BSS0:x}) {inb}')
scan(0x3a0000,0x454410,'.data'); scan(0x455c80,FILEEND,'.rodata..sbss(file part)')
# .text words that look like pointers into bss in data-in-text (jump tables) - rodata only
# function-pointer-like words in data that point OUTSIDE text but in [0x100000,0x200000) or vutext
oth=0
for va in range(0x3a0000,FILEEND,4):
    v=rd(va)
    if v and ((0x39f380<=v<0x3a0000)): oth+=1
print('data words pointing into .vutext:',oth)
# bss references from text: lui+addiu constants in bss that are later used as jr/jalr operand register directly (checked above). Count lui constants hi in bss range:
