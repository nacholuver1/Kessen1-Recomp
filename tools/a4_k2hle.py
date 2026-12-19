"""Extract, from K2's IOP HLE sources, which import ordinals each HLE library handles (read-only parse; superset-safe: top-level switch cases).
Writes ../work/a4_k2_hle_ordinals.json"""
import re,json
B=r'D:/Kessen II/external/PS2Recomp/ps2xIOP/src/emulator/'
SRC={'sysmem':('imports/iop_sysmem.cpp','IopSysmem::dispatchImport'),'loadcore':('imports/iop_loadcore.cpp','IopLoadcore::dispatchImport'),
'intrman':('imports/iop_intrman.cpp','IopIntrman::dispatchImport'),'stdio':('imports/iop_stdio.cpp','IopStdio::dispatchImport'),
'heaplib':('imports/iop_heaplib.cpp','IopHeaplib::dispatchImport'),'ioman':('imports/iop_ioman.cpp','IopIoman::dispatchImport'),
'vblank':('imports/iop_vblank.cpp','IopVblank::dispatchImport'),'dmacman':('imports/iop_dmacman.cpp','IopDmacman::dispatchImport'),
'sysclib':('imports/iop_sysclib.cpp','IopSysclib::dispatchImport'),'timrman':('imports/iop_timrman.cpp','IopTimrman::dispatchImport'),
'cdvdman':('imports/iop_cdvd.cpp','bool dispatchImport(uint16_t ordinal, IopCpuState &cpu)\n        {'),'thbase':('core/iop_kernel.cpp','IopKernel::dispatchThreadImport'),
'thsemap':('core/iop_kernel.cpp','IopKernel::dispatchSemaphoreImport'),'thevent':('core/iop_kernel.cpp','IopKernel::dispatchEventImport'),
'sifcmd':('services/iop_rpc.cpp','IopRpcBridge::dispatchSifCmdImport'),'sifman':('services/iop_rpc.cpp','IopRpcBridge::dispatchSifManImport')}
def body(txt,sig):
    i=txt.index(sig); j=txt.index('{',txt.index(')',i)); d=0
    for k in range(j,len(txt)):
        if txt[k]=='{': d+=1
        elif txt[k]=='}':
            d-=1
            if d==0: return txt[j:k+1]
res={}
for lib,(f,sig) in SRC.items():
    t=open(B+f,errors='replace').read(); b=body(t,sig)
    # remove comments
    b2=re.sub(r'//[^\n]*','',b)
    # top-level switch: depth of the first 'switch (ordinal' ; take cases at depth+1
    cases=set(); d=0; sw=None; default=None
    for m in re.finditer(r'\{|\}|switch\s*\(\s*ordinal\s*\)|case\s+(\d+)\s*:|default\s*:|(?:ordinal\s*==\s*(\d+))',b2):
        s=m.group()
        if s=='{': d+=1
        elif s=='}': d-=1
        elif s.startswith('switch'):
            if sw is None: sw=d
        elif s.startswith('case') and sw is not None and d==sw+1: cases.add(int(m.group(1)))
        elif s.startswith('default') and sw is not None and d==sw+1:
            default=b2[m.end():m.end()+80].strip().split(';')[0]
        elif m.group(2): cases.add(int(m.group(2)))
    res[lib]={'ordinals':sorted(cases),'default':default,'src':f}
    print(f'{lib:8s} {len(cases):3d} default={default!r}  {sorted(cases)}')
json.dump(res,open('F:/Kessen/k1proj/work/a4_k2_hle_ordinals.json','w'),indent=1)
