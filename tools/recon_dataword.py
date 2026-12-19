"""Item 4: section-specific census of data words pointing into .text, and features of the unresolved (306) words.
Reuses Img/sx16 from k1_jumptables.py (imported without running main). Read-only. Writes work\\recon_dataword.json."""
import importlib.util, json, bisect, os, struct, collections
T = r"F:\Kessen\k1proj"
spec = importlib.util.spec_from_file_location("k1jt", os.path.join(T, "tools", "k1_jumptables.py"))
jt = importlib.util.module_from_spec(spec); spec.loader.exec_module(jt)
ELF = r"F:\Kessen\work\k1\files\SLUS_200.98"
img = jt.Img(ELF)
TEXT_LO, TEXT_HI = jt.TEXT_LO, jt.TEXT_HI
# ---- function rows (same rule as k1_jumptables.main: merged CSV, containing() scan back 8 rows)
import csv
rows = [r for r in csv.reader(open(os.path.join(T, "analysis", "kessen1_ghidra.merged.csv"), newline='')) ][1:]
rows = sorted((int(r[1], 16), int(r[2], 16), r[0]) for r in rows if r)
starts = [r[0] for r in rows]; fnstarts = set(starts)
def containing(addr):
    i = bisect.bisect_right(starts, addr) - 1
    for k in range(i, max(i - 8, -1), -1):
        if rows[k][0] <= addr < rows[k][1] or (rows[k][0] <= addr < rows[k][1] + 4):
            return rows[k]
    return None
# ---- recovered table words (same as main: resolved + unbounded(clipped), longest list per table, resolved wins)
J = json.load(open(os.path.join(T, "analysis", "k1_jumptables.json")))
resolved, heur = {}, {}
for s in J['sites']:
    if s['status'] not in ('resolved', 'unbounded'): continue
    tab = int(s['table'], 16); tg = [int(x, 16) for x in s['targets']]
    d = resolved if s['status'] == 'resolved' else heur
    if tab not in d or len(tg) > len(d[tab]): d[tab] = tg
seen = {**heur, **resolved}
table_words = {tab + 4 * i for tab, tg in seen.items() for i in range(len(tg))}
# ---- ELF sections (data-segment sections by address; names from the section table)
SECTS = [('.data', 0x3A0000, 0x3A0000 + 0xB4408), ('.vudata', 0x454410, 0x454410 + 0x1810),
         ('.rodata', 0x455C80, 0x455C80 + 0x59AC9), ('.gcc_except_table', 0x4AF780, 0x4AF780 + 0x5C),
         ('.lit4', 0x4AF800, 0x4AF800 + 0x196C), ('.sdata', 0x4B1180, 0x4B1180 + 0x1198)]
def section_of(a):
    for n, lo, hi in SECTS:
        if lo <= a < hi: return n
    return 'padding/other'
DV, DF = 0x3A0000, 0x112318
W = lambda a: img.word(a)
# ---- census (reproduce k1_jumptables.main logic)
words = []
for a in range(DV, DV + DF - 3, 4):
    w = W(a)
    if w is not None and TEXT_LO <= w < TEXT_HI and not (w & 3):
        words.append((a, w))
wset = {a for a, _ in words}
print("data words pointing into .text:", len(words))
cls_of = {}
unres = []
for a, w in words:
    if a in table_words: c = 'in_recovered_table'
    elif w in fnstarts: c = 'function_row_start'
    elif w in set(seen_t for tg in seen.values() for seen_t in tg): c = 'jump_target_of_other_table'
    else:
        c = 'inside_function_not_start' if containing(w) else 'no_row'
    cls_of[a] = c
    if c in ('inside_function_not_start', 'no_row'): unres.append((a, w))
print("classes:", dict(collections.Counter(cls_of.values())))
print("unresolved:", len(unres))
# ---- per-section totals
sec_tot = collections.Counter(section_of(a) for a, _ in words)
sec_unres = collections.Counter(section_of(a) for a, _ in unres)
sec_all = collections.Counter(section_of(a) for a in range(DV, DV + DF - 3, 4))
for n, *_ in SECTS + [('padding/other',)]:
    print(f"  {n:18s} unresolved {sec_unres[n]:4d} / pointing-into-text {sec_tot[n]:5d}   (aligned words in section: {sec_all[n]})")
print("  total unresolved / pointing:", sum(sec_unres.values()), sum(sec_tot.values()))
# ---- GP value from the entry code (lui/ori or addiu into register 28)
gp = None
for p in range(0x200008, 0x200008 + 0x100, 4):
    w = W(p); 
    if w is not None and (w >> 26) == 0x0F and ((w >> 16) & 31) == 28:
        hi = w & 0xffff
        for q in range(p + 4, p + 16, 4):
            x = W(q)
            if x is not None and (x >> 26) in (0x09, 0x0D) and ((x >> 21) & 31) == 28 and ((x >> 16) & 31) == 28:
                imm = x & 0xffff
                gp = ((hi << 16) + (jt.sx16(imm) if (x >> 26) == 0x09 else imm)) & 0xffffffff
                break
        if gp: break
print("GP from entry code:", hex(gp) if gp else None)
# ---- code references to each unresolved word address: lui+op pairs (exact address) and gp-relative
U = {a for a, _ in unres}
refs = collections.defaultdict(list)
LOADSTORE = {0x20,0x21,0x23,0x24,0x25,0x27,0x28,0x29,0x2B,0x31,0x37,0x39,0x3F,0x1E,0x1F,0x22,0x26,0x2A,0x2E}
for p in range(TEXT_LO, TEXT_HI, 4):
    w = W(p)
    if w is None or (w >> 26) != 0x0F: continue
    rt = (w >> 16) & 31; hi = w & 0xffff
    for k in range(1, 9):
        x = W(p + 4 * k)
        if x is None: break
        op, rs, rt2, imm = x >> 26, (x >> 21) & 31, (x >> 16) & 31, x & 0xffff
        if rs == rt and (op in LOADSTORE or op == 0x09 or op == 0x0D):
            addr = ((hi << 16) + (jt.sx16(imm) if op in (0x09,) or op in LOADSTORE else imm)) & 0xffffffff
            if op == 0x0D: addr = ((hi << 16) | imm) & 0xffffffff
            if addr in U: refs[addr].append(p)
            # keep scanning: the register may be used again
        if rt2 == rt and op not in LOADSTORE and op not in (0x2B,0x29,0x28,0x2A): break
        if rt2 == rt and op in LOADSTORE: break
gp_refs = collections.defaultdict(list)
if gp is not None:
    for p in range(TEXT_LO, TEXT_HI, 4):
        x = W(p)
        if x is None or (x >> 26) not in LOADSTORE: continue
        if ((x >> 21) & 31) != 28: continue
        addr = (gp + jt.sx16(x & 0xffff)) & 0xffffffff
        if addr in U: gp_refs[addr].append(p)
print("unresolved words with a lui+op code reference:", sum(1 for a in U if refs[a]),
      " with gp-relative reference:", sum(1 for a in U if gp_refs[a]))
# ---- features
def fl_like(x):
    e = (x >> 23) & 0xFF
    return x != 0 and 0x6E <= e <= 0x8E
def kind(x):
    if x is None: return 'edge'
    if TEXT_LO <= x < TEXT_HI and not (x & 3): return 'text-ptr'
    if x == 0: return 'zero'
    if fl_like(x): return 'float-like'
    if x < 0x10000: return 'small-int'
    return 'other'
def block_start(t):
    if containing(t) is None and t not in fnstarts: pass
    p2 = W(t - 8) if t - 8 >= TEXT_LO else None
    p1 = W(t - 4) if t - 4 >= TEXT_LO else None
    after_branch = p1 is not None and p2 is not None and (
        (p2 >> 26) in (0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x01) or ((p2 >> 26) == 0 and (p2 & 63) in (0x08, 0x09)))
    w0 = W(t)
    prologue = w0 is not None and (w0 >> 26) == 0x09 and ((w0 >> 21) & 31) == 29 and ((w0 >> 16) & 31) == 29 and (w0 & 0x8000)
    return ('after-branch' if after_branch else '') + ('+prologue' if prologue else '') or None
def run_len(a):
    n = 1; b = a - 4
    while b in wset: n += 1; b -= 4
    b = a + 4
    while b in wset: n += 1; b += 4
    return n
def classify(a, w):
    # Rules fixed before reading the table (recorded in the report):
    #  code pointer     = target is a block start AND (word is in a run of >=2 text pointers OR code refers to it)
    #  not code         = target is NOT a block start AND no code refers to the word AND both neighbours are not text pointers
    #                     AND at least one neighbour is float-like or small-int/zero (packed/numeric data)
    #  ambiguous        = everything else
    bs = block_start(w) is not None
    refd = bool(refs.get(a)) or bool(gp_refs.get(a))
    nb_text = kind(W(a - 4)) == 'text-ptr' or kind(W(a + 4)) == 'text-ptr'
    nb_num = any(kind(x) in ('float-like', 'small-int', 'zero') for x in (W(a - 4), W(a + 4)))
    if bs and (run_len(a) >= 2 or refd): return 'code pointer'
    if (not bs) and (not refd) and (not nb_text) and nb_num: return 'not code (evidence)'
    return 'ambiguous'
out = []
for a, w in unres:
    f = containing(w)
    out.append({'addr': hex(a), 'section': section_of(a), 'value': hex(w),
                'target_row': f[2] if f else None, 'target_row_start': hex(f[0]) if f else None,
                'prev': kind(W(a - 4)), 'prev_val': hex(W(a - 4)) if W(a - 4) is not None else None,
                'next': kind(W(a + 4)), 'next_val': hex(W(a + 4)) if W(a + 4) is not None else None,
                'run_len_text_ptrs': run_len(a), 'block_start': block_start(w),
                'classification': classify(a, w),
                'code_refs': [hex(x) for x in refs[a]][:4], 'gp_refs': [hex(x) for x in gp_refs[a]][:4],
                'ref_count': len(refs[a]) + len(gp_refs[a])})
json.dump({'gp': hex(gp) if gp else None, 'unresolved': out}, open(os.path.join(T, 'work', 'recon_dataword.json'), 'w'), indent=1)
print("feature summary:")
print(" prev kinds", collections.Counter(o['prev'] for o in out))
print(" next kinds", collections.Counter(o['next'] for o in out))
print(" block_start True:", sum(1 for o in out if o['block_start']))
print(" with code refs:", sum(1 for o in out if o['ref_count']))
print(" run_len dist", collections.Counter(min(o['run_len_text_ptrs'], 5) for o in out))
print(" target_row None:", sum(1 for o in out if o['target_row'] is None))
print(" classification:", collections.Counter(o['classification'] for o in out))
print(" by section x class:", collections.Counter((o['section'], o['classification']) for o in out))
print(" block_start kinds:", collections.Counter(str(block_start(int(o['value'],16))) for o in out))
print(" value distribution top:", collections.Counter(o['value'] for o in out).most_common(12))
