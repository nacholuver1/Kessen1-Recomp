"""K1 jump-table recovery (Stage A1).  python -I k1_jumptables.py <elf> <out_dir> [ghidra_csv]

Finds every `jr rs` (rs != ra) in .text and recovers the switch tables of the gcc idiom
    sltiu t,idx,N ; beq t,zero,default ; lui a,hi ; sll b,idx,2 ; addiu a,a,lo ; addu c,b,a ; lw r,off(c) ; jr r
(also with the lui folded into the lw offset, and with register moves in between).
Table address = hi + lo + off. Entry count N comes from the sltiu/slti bound check on the unshifted
index register. Every entry must be a 4-aligned word inside .text.

Outputs (out_dir):
  k1_jumptables.toml   [[jump_tables.table]] declarations in the format PS2Recomp's config accepts
                       (address, base_register, entries = [{index, target}]), bounded sites only
  k1_jumptables.json   per-site result (status, table address, N, targets, reason)
  k1_dataptrs.json     classification of every aligned data word that points into .text
With ghidra_csv (Name,Start,End,Size) also checks each target against function rows.
"""
import bisect, csv, json, os, struct, sys

TEXT_LO, TEXT_HI = 0x200000, 0x39F37C     # stripped ELF: code at 0x200000, .text size 0x19f37c


def load(path):
    e = open(path, 'rb').read()
    po = struct.unpack_from('<I', e, 0x1C)[0]
    pn = struct.unpack_from('<H', e, 0x2C)[0]
    segs = [struct.unpack_from('<8I', e, po + i * 32) for i in range(pn)]
    return e, [s for s in segs if s[0] == 1]


class Img:
    def __init__(self, path):
        self.e, self.segs = load(path)

    def word(self, v):
        for t, o, va, pa, fs, ms, fl, al in self.segs:
            if va <= v < va + fs and v + 4 <= va + fs:
                return struct.unpack_from('<I', self.e, o + v - va)[0]
        return None


def sx16(x):
    return x - 0x10000 if x & 0x8000 else x


def writer(w):
    """Destination GPR of an instruction, or None (only what matters for the backward scan)."""
    op = w >> 26
    rt, rd = (w >> 16) & 31, (w >> 11) & 31
    if op == 0:
        f = w & 63
        if f in (0x08, 0x0C, 0x0D, 0x0F, 0x18, 0x19, 0x1A, 0x1B, 0x11, 0x13):   # jr syscall break sync mult*/div* mthi mtlo
            return None
        if f in (0x09,):
            return rd
        return rd
    if 0x08 <= op <= 0x0F or op in (0x18, 0x19) or 0x20 <= op <= 0x27 or op in (0x1A, 0x1B, 0x37, 0x1E):
        return rt
    if op == 3:
        return 31
    if op == 0x11 and ((w >> 21) & 31) in (0, 2):          # mfc1 / cfc1
        return rt
    if op == 0x12 and ((w >> 21) & 31) in (0, 2):          # mfc2 / cfc2
        return rt
    if op == 0x1C and (w & 63) in (0x12, 0x10, 0x00, 0x04, 0x28, 0x29) :
        return rd
    return None


def find_writer(img, pos, reg, limit=160):
    """Address of the closest instruction before `pos` (exclusive) that writes `reg`."""
    a = pos - 4
    for _ in range(limit):
        w = img.word(a)
        if w is None:
            return None
        if writer(w) == reg:
            return a
        a -= 4
    return None


def evaluate(img, pos, reg, depth=0):
    """Constant value of `reg` just before `pos`, following lui/addiu/ori/move chains. None if not constant."""
    if reg == 0:
        return 0
    if depth > 6:
        return None
    a = find_writer(img, pos, reg, 40)
    if a is None:
        return None
    w = img.word(a)
    op, rs, rt, imm = w >> 26, (w >> 21) & 31, (w >> 16) & 31, w & 0xFFFF
    if op == 0x0F:
        return (imm << 16) & 0xFFFFFFFF
    if op in (0x09, 0x19):      # addiu / daddiu
        v = evaluate(img, a, rs, depth + 1)
        return None if v is None else (v + sx16(imm)) & 0xFFFFFFFF
    if op == 0x0D:              # ori
        v = evaluate(img, a, rs, depth + 1)
        return None if v is None else v | imm
    if op == 0 and (w & 63) in (0x21, 0x2D, 0x25) and ((w >> 16) & 31) == 0:   # move
        return evaluate(img, a, rs, depth + 1)
    return None


def follow_move(img, pos, reg):
    """If `reg` was last set by a plain move, return (source reg, position of the move), else (reg, pos)."""
    a = find_writer(img, pos, reg, 12)
    if a is None:
        return reg, pos
    w = img.word(a)
    if (w >> 26) == 0 and (w & 63) in (0x21, 0x2D, 0x25) and ((w >> 16) & 31) == 0:
        return (w >> 21) & 31, a
    return reg, pos


def spill_slot(img, reg, pos):
    """(base, offset) if `reg` was last loaded by `lw reg,off(sp)` before pos, else None."""
    a = find_writer(img, pos, reg, 60)
    if a is None:
        return None
    w = img.word(a)
    if (w >> 26) == 0x23 and ((w >> 21) & 31) == 29:
        return (29, sx16(w & 0xFFFF))
    return None


def find_bound(img, sll_pos, idx):
    """Case count N from an sltiu/slti on the index register before the `sll idx,2` at sll_pos.
    Equivalent registers: the register idx was copied from by a plain move, and a register
    loaded from the same stack slot (spilled index, K1 0x2ed3f0). Returns N or None."""
    target = origin(img, idx, sll_pos)
    if target is None:
        return None
    a = sll_pos - 4
    for _ in range(300):
        wb = img.word(a)
        if wb is None:
            return None
        if (wb >> 26) in (0x0A, 0x0B):                      # slti / sltiu
            if origin(img, (wb >> 21) & 31, a) == target:
                n = wb & 0xFFFF
                return None if n & 0x8000 else n
        a -= 4
    return None


def origin(img, reg, pos):
    """Identity of the value in `reg` just before `pos`: the defining instruction, looking through plain
    moves, with a stack reload (lw reg,off(sp)) identified by its slot so a spilled index matches."""
    for _ in range(5):
        a = find_writer(img, pos, reg, 80)
        if a is None:
            return None
        w = img.word(a)
        if (w >> 26) == 0 and (w & 63) in (0x21, 0x2D, 0x25) and ((w >> 16) & 31) == 0:
            reg, pos = (w >> 21) & 31, a
            continue
        if (w >> 26) == 0x23 and ((w >> 21) & 31) == 29:
            return ('slot', sx16(w & 0xFFFF))
        return ('def', a)
    return None


def recover(img, j):
    """Recover the table for the jr at address j. Returns dict."""
    res = {'jr': j, 'status': 'unresolved', 'reason': ''}
    w = img.word(j)
    r = (w >> 21) & 31
    # lw r, off(c)
    a_lw = find_writer(img, j, r, 12)
    if a_lw is None:
        res['reason'] = 'no writer of jr register nearby'
        return res
    wl = img.word(a_lw)
    if (wl >> 26) not in (0x23, 0x27):
        res['reason'] = f'jr register not loaded by lw (op {wl >> 26:#x} at {a_lw:#x})'
        res['kind'] = 'other'
        return res
    c, off = (wl >> 21) & 31, sx16(wl & 0xFFFF)
    res['lw'] = a_lw
    # c = addu x, y
    a_add = find_writer(img, a_lw, c, 12)
    if a_add is None:
        res['reason'] = 'no writer of lw base'
        return res
    wa = img.word(a_add)
    if not ((wa >> 26) == 0 and (wa & 63) in (0x21, 0x2D)):
        res['reason'] = f'lw base not set by addu (word {wa:08x} at {a_add:#x})'
        return res
    x, y = (wa >> 21) & 31, (wa >> 16) & 31
    # one operand is sll idx,2 (possibly through a move), the other the table base constant
    sll_pos = idx = None
    base_val = None
    for s, t in ((x, y), (y, x)):
        a_s = find_writer(img, a_add, s, 60)
        if a_s is None:
            continue
        ws = img.word(a_s)
        if (ws >> 26) == 0 and (ws & 63) == 0 and ((ws >> 6) & 31) == 2 and ((ws >> 11) & 31) == s:
            tv = evaluate(img, a_add, t)
            if tv is not None:
                sll_pos, idx, base_val = a_s, (ws >> 16) & 31, tv
                break
    if sll_pos is None:
        res['reason'] = 'no sll-by-2 + constant base pair feeding the addu'
        return res
    table = (base_val + off) & 0xFFFFFFFF
    res['table'] = table
    # bound check: sltiu/slti on the index register (or the register it was moved from) before the sll
    n = find_bound(img, sll_pos, idx)
    entries = []
    if n is not None and 0 < n <= 1000:
        res['bound'] = n
        for i in range(n):
            tw = img.word(table + 4 * i)
            if tw is None or not (TEXT_LO <= tw < TEXT_HI) or tw & 3:
                res['reason'] = f'entry {i} at {table + 4 * i:#x} is not a text address ({tw if tw is None else hex(tw)})'
                return res
            entries.append(tw)
        res['status'] = 'resolved'
        res['targets'] = entries
        return res
    # no usable bound: report the extent that looks like a table (not counted as resolved)
    i = 0
    while True:
        tw = img.word(table + 4 * i)
        if tw is None or not (TEXT_LO <= tw < TEXT_HI) or tw & 3 or i >= 1000:
            break
        entries.append(tw)
        i += 1
    res['reason'] = 'no sltiu/slti bound found'
    res['heuristic_extent'] = len(entries)
    res['targets'] = entries
    res['status'] = 'unbounded'
    return res


def main():
    elf, out = sys.argv[1:3]
    csvp = sys.argv[3] if len(sys.argv) > 3 else None
    os.makedirs(out, exist_ok=True)
    img = Img(elf)
    sites = []
    for v in range(TEXT_LO, TEXT_HI, 4):
        w = img.word(v)
        if (w & 0xFC1FFFFF) == 8 and ((w >> 21) & 31) != 31:
            sites.append(v)
    results = [recover(img, j) for j in sites]
    rows = None
    starts = ends = None
    if csvp:
        with open(csvp, newline='') as f:
            rows = [r for r in csv.reader(f)][1:]
        rows = sorted((int(r[1], 16), int(r[2], 16), r[0]) for r in rows if r)
        starts = [r[0] for r in rows]

    def containing(addr):
        i = bisect.bisect_right(starts, addr) - 1
        # nearest earlier row whose range covers addr (rows may nest; scan back a few)
        for k in range(i, max(i - 8, -1), -1):
            if rows[k][0] <= addr < rows[k][1] or (rows[k][0] <= addr < rows[k][1] + 4):
                return rows[k]
        return None

    sw = [r for r in results if r.get('lw')]            # lw+jr switch candidates
    # Unbounded tables (index is a function argument, no range check in the function): the extent is the
    # run of text pointers from the table address, clipped at the start of the next recovered table.
    tabs = sorted({r['table'] for r in results if r['status'] == 'resolved' or r['status'] == 'unbounded'})
    for r in results:
        if r['status'] == 'unbounded':
            nxt = [t for t in tabs if t > r['table']]
            if nxt:
                r['targets'] = r['targets'][:max(0, (nxt[0] - r['table']) // 4)]
            r['heuristic_extent'] = len(r['targets'])
    funrows = list(rows) if rows else []             # all rows: the recompiler takes every CSV row as an entry
    funstarts = [x[0] for x in funrows]
    rowstarts = set(starts) if starts else set()

    def fun_of(addr):
        i = bisect.bisect_right(funstarts, addr) - 1
        best = None
        for k in range(i, max(i - 600, -1), -1):      # rows nest (labels inside functions): take the widest cover
            if addr < funrows[k][1] and (best is None or funrows[k][1] - funrows[k][0] > best[1] - best[0]):
                best = funrows[k]
        return best
    for r in results:
        if csvp and r['status'] in ('resolved', 'unbounded'):
            fn = fun_of(r['jr'])
            bad = [t for t in r['targets'] if not (t in rowstarts or (fn is not None and fun_of(t) == fn))]
            r['target_outside_function'] = [hex(t) for t in bad]
            r['function'] = fn[2] if fn else None
    stats = {
        'jr_non_ra_sites': len(results),
        'lw_jr_sites': len(sw),
        'resolved': sum(1 for r in results if r['status'] == 'resolved'),
        'unbounded_heuristic_extent': sum(1 for r in results if r['status'] == 'unbounded'),
        'unresolved_not_a_switch': sum(1 for r in results if r['status'] == 'unresolved'),
        'distinct_tables': len({r['table'] for r in results if r['status'] == 'resolved'}),
        'total_entries': sum(len(r['targets']) for r in results if r['status'] == 'resolved'),
        'sites_with_target_outside_function': sum(1 for r in results if r.get('target_outside_function')),
    }
    json.dump({'stats': stats, 'sites': [{k: (hex(v) if k in ('jr', 'lw', 'table') else
                                               [hex(t) for t in v] if k == 'targets' else v)
                                           for k, v in r.items()} for r in results]},
              open(os.path.join(out, 'k1_jumptables.json'), 'w'), indent=1)
    # toml: one table per distinct address; sites sharing a table share the declaration
    seen, seen_h = {}, {}
    for r in results:
        if r['status'] in ('resolved', 'unbounded'):
            d = seen if r['status'] == 'resolved' else seen_h
            old = d.get(r['table'])
            if old is None or len(r['targets']) > len(old):
                d[r['table']] = r['targets']
    for name, d, what in (('k1_jumptables.toml', seen, 'sltiu-bounded gcc switch idiom'),
                          ('k1_jumptables_heuristic.toml', seen_h, 'UNBOUNDED switches: extent = run of text pointers clipped at the next table')):
        with open(os.path.join(out, name), 'w', newline='\n') as f:
            f.write(f'# K1 jump tables recovered by tools/k1_jumptables.py ({what})\n')
            f.write('[jump_tables]\n')
            for tab in sorted(d):
                f.write('[[jump_tables.table]]\n')
                f.write(f'address = "0x{tab:08X}"\n')
                f.write('base_register = 0\n')
                f.write('entries = [\n')
                for i, t in enumerate(d[tab]):
                    f.write(f'  {{ index = {i}, target = "0x{t:08X}" }},\n')
                f.write(']\n')
    seen = {**seen_h, **seen}
    # data words -> text
    dseg = [s for s in img.segs if s[2] >= 0x3A0000][0]
    va, fs = dseg[2], dseg[4]
    table_words = set()
    entry_targets = set()
    for tab, tg in seen.items():
        for i, t in enumerate(tg):
            table_words.add(tab + 4 * i)
            entry_targets.add(t)
    fnstarts = set(starts) if starts else set()
    words = []
    for a in range(va, va + fs - 3, 4):
        w = img.word(a)
        if TEXT_LO <= w < TEXT_HI and not (w & 3):
            words.append((a, w))
    wset = {a for a, _ in words}
    cls = {'in_recovered_table': 0, 'function_row_start': 0, 'jump_target_of_other_table': 0,
           'inside_function_not_start': 0, 'no_row': 0}
    unresolved = []
    for a, w in words:
        if a in table_words:
            cls['in_recovered_table'] += 1
        elif w in fnstarts:
            cls['function_row_start'] += 1
        elif w in entry_targets:
            cls['jump_target_of_other_table'] += 1
        else:
            k = 'inside_function_not_start' if csvp and containing(w) else 'no_row'
            cls[k] += 1
            unresolved.append((a, w, bool((a - 4) in wset or (a + 4) in wset)))
    summ = {'words_pointing_into_text': len(words), 'classes': cls,
            'unresolved': len(unresolved),
            'unresolved_adjacent_to_other_text_word': sum(1 for u in unresolved if u[2]),
            'unresolved_isolated': sum(1 for u in unresolved if not u[2]),
            'ghidra_rows_used': bool(csvp)}
    json.dump({'summary': summ, 'unresolved': [[hex(a), hex(w), adj] for a, w, adj in unresolved]},
              open(os.path.join(out, 'k1_dataptrs.json'), 'w'), indent=1)
    print(json.dumps(stats))
    print(json.dumps(summ))


if __name__ == '__main__':
    main()
