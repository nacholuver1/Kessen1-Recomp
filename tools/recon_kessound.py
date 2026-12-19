"""Reconcile KESSOUND (and KOEIADS) import counts from the raw import tables. Read-only.
Categories are mutually exclusive, in K2 dispatch order: HLE handler, else export of a loaded module, else unhandled."""
import importlib.util, json, collections, os
T = r"F:\Kessen\k1proj\tools"
spec = importlib.util.spec_from_file_location("a4_irx", os.path.join(T, "a4_irx.py"))
a4 = importlib.util.module_from_spec(spec); spec.loader.exec_module(a4)
W = r"F:\Kessen\work\k1\files"
H = json.load(open(r"F:\Kessen\k1proj\work\a4_k2_hle_ordinals.json"))
ALIAS = {'threadman': 'thbase'}
HLE_FALLTHRU = {'sysmem','loadcore','intrman','ioman','vblank','timrman','dmacman','stdio','heaplib','cdvdman'}
HLE_NOFALL = {'thbase','thsemap','thevent','sifcmd','sifman','sysclib'}
SPECIAL = {'secrman': {4,5,6,7}, 'modload': {13}}
LOADED = ['SIO2MAN.IRX','MCMAN.IRX','MCSERV.IRX','PADMAN.IRX','LIBSD.IRX','MODHSYN.IRX','MODMIDI.IRX','MODMSIN.IRX','KOEIADS.IRX','KESSOUND.IRX']
mods = {}
for f in LOADED:
    p = os.path.join(W, f) if f.startswith(('KOEI','KESS')) else os.path.join(W, 'MODULES', f)
    mods[f] = a4.parse_irx(open(p, 'rb').read())
ex = {}
for m in LOADED:
    for e in mods[m]['exports']:
        ex.setdefault(e['lib'].lower(), []).append((m, int(e['ver'], 16), e['nfunc']))
def classify(lib, ver, o):
    l = ALIAS.get(lib.lower(), lib.lower())
    if l in H:
        if o in set(H[l]['ordinals']): return 'HLE'
        if (H[l].get('default') or '').startswith('setV0'): return 'HLE-default'
    if l in SPECIAL and o in SPECIAL[l]: return 'HLE'
    if l in HLE_NOFALL and not (H.get(l, {}).get('default') or '').startswith('setV0'): return 'unhandled'
    cand = [c for c in ex.get(l, []) if (c[1] >> 8) == (ver >> 8)]
    if cand:
        c = max(cand, key=lambda c: c[1])
        return 'IRX:' + c[0] if o < c[2] else 'unhandled'
    return 'unhandled'
for target in ['KESSOUND.IRX', 'KOEIADS.IRX']:
    d = open(os.path.join(W, target), 'rb').read()
    info = a4.parse_irx(d)
    print(f"== {target}: module {info.get('modname')} {info.get('modver')}, import entries: {len(info['imports'])}")
    total = 0; cats = collections.Counter(); bylib = collections.Counter(); seen = collections.Counter()
    for im in info['imports']:
        ver = int(im['ver'], 16)
        print(f"   import lib {im['lib']} ver {im['ver']} ordinals {len(im['ords'])}")
        for o in im['ords']:
            total += 1
            cats[classify(im['lib'], ver, o)] += 1
            bylib[(im['lib'], classify(im['lib'], ver, o))] += 1
            seen[(im['lib'], o)] += 1
    print("   total ordinal entries:", total, " distinct (lib,ordinal):", len(seen))
    for k, v in sorted(cats.items()): print(f"   {k:14s} {v}")
    print("   sum:", sum(cats.values()))
    for k, v in sorted(bylib.items()): print("     ", k, v)
    dup = [k for k, v in seen.items() if v > 1]
    print("   repeated (lib,ordinal) pairs:", dup)
    # unhandled detail
    un = []
    for im in info['imports']:
        ver = int(im['ver'], 16)
        for o in im['ords']:
            if classify(im['lib'], ver, o) == 'unhandled': un.append((im['lib'], o))
    print("   unhandled:", un)
