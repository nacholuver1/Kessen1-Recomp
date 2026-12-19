"""Build the K1 import/export matrix and K2-interpreter coverage. Reads ../work/a4_modules.json and ../work/a4_k2_hle_ordinals.json.
Resolution order follows K2 IopEmulator::dispatchImport: HLE library ordinal handler -> loaded physical IRX export (major-version match) -> Missing."""
import json,collections
M=json.load(open('F:/Kessen/k1proj/work/a4_modules.json')); H=json.load(open('F:/Kessen/k1proj/work/a4_k2_hle_ordinals.json'))
HLE_FALLTHRU={'sysmem','loadcore','intrman','ioman','vblank','timrman','dmacman','stdio','heaplib','cdvdman'}   # on false -> imports.resolve
HLE_NOFALL={'thbase','thsemap','thevent','sifcmd','sifman','sysclib'}   # false -> Missing (sifman default accepts all)
ALIAS={'threadman':'thbase'}
SPECIAL={'secrman':{4,5,6,7},'modload':{13}}
# K1 modules K2's loader would run physically (cdrom0:\MODULES and the two root drivers); IOPRP16 members are HLE built-ins (not executed)
LOADED=['SIO2MAN.IRX','MCMAN.IRX','MCSERV.IRX','PADMAN.IRX','LIBSD.IRX','MODHSYN.IRX','MODMIDI.IRX','MODMSIN.IRX','KOEIADS.IRX','KESSOUND.IRX']
IMG=[k for k in M['K1'] if k.startswith('IOPRP16')]
NOTLOADED=['MODDELAY.IRX','MODMONO.IRX','MODSSYN.IRX','MTAPMAN.IRX','SDRDRV.IRX']
def provider_exports(mods):
    ex={}
    for m in mods:
        for e in M['K1'][m]['exports']: ex.setdefault(e['lib'].lower(),[]).append((m,int(e['ver'],16),e['nfunc']))
    return ex
EX=provider_exports(LOADED)
def resolve(lib,ver,o,ex):
    l=ALIAS.get(lib.lower(),lib.lower())
    if l in H:
        hl=set(H[l]['ordinals'])
        if o in hl: return ('HLE',l)
        if H[l]['default'] and H[l]['default'].startswith('setV0'): return ('HLE-default',l)
    if l in SPECIAL and o in SPECIAL[l]: return ('HLE',l)
    if l in HLE_NOFALL and not (H.get(l,{}).get('default') or '').startswith('setV0'): return ('MISSING-HLE',l)
    cand=[c for c in ex.get(l,[]) if (c[1]>>8)==(ver>>8)]
    if cand:
        c=max(cand,key=lambda c:c[1])
        return ('IRX:'+c[0],l) if o<c[2] else ('MISSING-ORD',l+f'(>= nfunc {c[2]})')
    return ('MISSING-LIB',l)
rows=[];summary=collections.Counter();missing=[]
def run(mods,tag,ex=EX,ds='K1'):
    for m in mods:
        for im in M[ds][m]['imports']:
            ver=int(im['ver'],16)
            for o in im['ords']:
                r,w=resolve(im['lib'],ver,o,ex)
                rows.append((tag,m,im['lib'],im['ver'],o,r,w)); summary[(tag,m,r.split(':')[0])]+=1
                if r.startswith('MISSING'): missing.append((tag,m,im['lib'],im['ver'],o,r,w))
LOADED2=['SIO2MAN.IRX','MCMAN.IRX','MCSERV.IRX','PADMAN.IRX','LIBSD.IRX','MODHSYN.IRX','MODMSIN.IRX','KOEISND.IRX']
EX2={}
for m in LOADED2:
    for e in M['K2'][m]['exports']: EX2.setdefault(e['lib'].lower(),[]).append((m,int(e['ver'],16),e['nfunc']))
run(LOADED2,'K2-control',EX2,'K2')
run(LOADED,'loaded'); run(IMG,'img-HLE-builtin'); run(NOTLOADED,'not-loaded-by-ELF')
json.dump(rows,open('F:/Kessen/k1proj/work/a4_matrix_rows.json','w'))
print('module / status counts')
for k,v in sorted(summary.items()): print(k,v)
print('MISSING list (loaded + K2 control only)')
for x in missing:
    if x[0] in ('loaded','K2-control'): print(x)
hd=[r for r in rows if r[5].startswith('HLE-default')]
print('HLE-default (stub v0=0) in loaded:',[r for r in hd if r[0] in('loaded','K2-control')][:20])
