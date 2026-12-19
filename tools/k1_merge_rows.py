"""K1 row completion (Stage A1).  python -I k1_merge_rows.py <elf> <fixed_csv> <out_csv> <report_dir>

K1 replacement for K2's merge_resident_csv.py (no overlays). Two additions to the Ghidra rows:
  1. gap fill: code-looking chunks of .text that no row covers (K2 helpers, k1_gapfill_lib.py);
  2. data-pointer entries: every aligned data word that points into .text and is not a row start gets an
     `ptr_ADDR` row when the target looks like a block start (stack prologue in its first 4 instructions, or it
     follows a jr/j/b and its delay slot). Targets that do not look like code starts are listed, not added.
Jump-table case labels need no rows (the config's jump tables carry them).
Prints and writes (report_dir/k1_rows_added.csv, k1_rows_report.json) what was added and what was not.
"""
import bisect, csv, json, os, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import k1_gapfill_lib as G

TEXT_LO, TEXT_HI = 0x200000, 0x39F37C


def main():
    elf, src, dst, rep = sys.argv[1:5]
    os.makedirs(rep, exist_ok=True)
    e = open(elf, 'rb').read()
    po = struct.unpack_from('<I', e, 0x1C)[0]
    segs = [struct.unpack_from('<8I', e, po + i * 32) for i in range(struct.unpack_from('<H', e, 0x2C)[0])]
    t0, t1 = segs[0], segs[1]
    image = e[t0[1]:t0[1] + t0[4]]                      # text segment image at 0x200000
    def word(v):
        for t, o, va, pa, fs, ms, fl, al in (t0, t1):
            if va <= v < va + fs:
                return struct.unpack_from('<I', e, o + v - va)[0]
    rows = G.read_rows(src)
    rows = [r for r in rows if TEXT_LO <= int(r[1], 16) < TEXT_HI]
    outside = len(G.read_rows(src)) - len(rows)
    ends = {}
    for r in rows:
        s = int(r[1], 16)
        ends[s] = max(ends.get(s, 0), int(r[2], 16))
    starts = set(ends)
    # 1. gap fill
    gaps = G.gap_rows(image, TEXT_LO, TEXT_HI, sorted(starts), ends)
    gaps = [g for g in gaps if int(g[1], 16) not in starts and int(g[1], 16) >= TEXT_LO + 8]
    for g in gaps:
        starts.add(int(g[1], 16))
        ends[int(g[1], 16)] = int(g[2], 16)
    # 2. data pointers
    dseg = t1
    jt = json.load(open(os.path.join(rep, 'k1_jumptables.json')))['sites']
    table_words = {int(s['table'], 16) + 4 * i for s in jt if s['status'] in ('resolved', 'unbounded')
                   for i in range(len(s['targets']))}
    ptr_words = []
    for a in range(dseg[2], dseg[2] + dseg[4] - 3, 4):
        w = word(a)
        if TEXT_LO <= w < TEXT_HI and not (w & 3) and a not in table_words:   # case labels live in the config's tables
            ptr_words.append((a, w))
    targets = sorted({w for _, w in ptr_words})
    order = sorted(starts)

    def cover(addr):
        """(start, end) of the widest row covering addr, or None."""
        i = bisect.bisect_right(order, addr) - 1
        best = None
        for s in order[max(0, i - 600):i + 1]:
            if ends[s] > addr and (best is None or ends[s] - s > best[1] - best[0]):
                best = (s, ends[s])
        return best
    # 2b. branch/jump targets that the generated code of one row sends to another row but that are no row start
    #     (found by tools/k1_scan_generated.py after a recompile; the list is analysis/k1_extra_targets.txt).
    extra_rows = []
    xp = os.path.join(rep, 'k1_extra_targets.txt')
    for line in (open(xp).read().split() if os.path.exists(xp) else []):
        t = int(line, 16)
        if t in starts:
            continue
        i = bisect.bisect_right(order, t) - 1
        ce = cover(t)
        nxt = order[i + 1] if i + 1 < len(order) else TEXT_HI
        end = min(ce[1] if ce else nxt, TEXT_HI)
        if end <= t:
            end = min(nxt, t + 8)
        extra_rows.append([f'xref_{t:08x}', f'0x{t:08X}', f'0x{end:08X}', str(end - t)])
        starts.add(t); ends[t] = end
        order = sorted(starts)
    # 3. jump-table case labels that lie outside the row holding their `jr` (a gap chunk or Ghidra row split at an
    #    inner `j`): each becomes a row so the recompiler has an entry for the external target.
    case_rows = []
    for s in jt:
        if s['status'] not in ('resolved', 'unbounded'):
            continue
        c = cover(int(s['jr'], 16))
        for t in sorted({int(x, 16) for x in s['targets']}):
            if t in starts or (c and c[0] <= t < c[1]):
                continue
            i = bisect.bisect_right(order, t) - 1
            ce = cover(t)
            nxt = order[i + 1] if i + 1 < len(order) else TEXT_HI
            end = min(ce[1] if ce else nxt, TEXT_HI)
            if end <= t:
                end = min(nxt, t + 8)
            case_rows.append([f'case_{t:08x}', f'0x{t:08X}', f'0x{end:08X}', str(end - t)])
            starts.add(t); ends[t] = end
            order = sorted(starts)

    def block_start(t):
        ws = [word(t + 4 * i) for i in range(4)]
        if any((w >> 16) == 0x27BD and (w & 0x8000) for w in ws):
            return 'prologue'
        for pad in range(4):
            p = t - 8 - 4 * pad
            if p < TEXT_LO or any(word(x) for x in range(t - 4 * pad, t, 4)):
                break
            w = word(p)
            if (w >> 26) == 2 or ((w >> 26) == 0 and (w & 63) == 8) or w == 0x10000000 or (w >> 16) == 0x1000:
                return 'after_terminator'
        return None
    added, rejected = [], []
    for t in targets:
        if t in starts:
            continue
        why = block_start(t)
        if not why:
            rejected.append(t)
            continue
        i = bisect.bisect_right(order, t) - 1
        # the row that covers t, if any (rows nest: widest end among earlier rows)
        cover_end = max((ends[s] for s in order[max(0, i - 200):i + 1] if ends[s] > t), default=None)
        nxt = order[i + 1] if i + 1 < len(order) else TEXT_HI
        end = cover_end if cover_end else nxt
        end = min(end, TEXT_HI)
        if end <= t:
            end = min(nxt, t + 8)
        added.append([f'ptr_{t:08x}', f'0x{t:08X}', f'0x{end:08X}', str(end - t)])
        starts.add(t); ends[t] = end
        order = sorted(starts)
    merged = rows + gaps + extra_rows + case_rows + added
    merged.sort(key=lambda r: (int(r[1], 16), r[0]))
    with open(dst, 'w', newline='') as f:
        w = csv.writer(f, lineterminator='\n')
        w.writerow(['Name', 'Start', 'End', 'Size'])
        w.writerows(merged)
    with open(os.path.join(rep, 'k1_rows_added.csv'), 'w', newline='') as f:
        w = csv.writer(f, lineterminator='\n')
        w.writerow(['Source', 'Name', 'Start', 'End', 'Size'])
        w.writerows([['gap-fill'] + g for g in gaps] + [["case-label"] + c for c in case_rows] + [["xref"] + x for x in extra_rows] + [["data-pointer"] + a for a in added])
    rj = {'rows_in': len(rows), 'rows_outside_text_dropped': outside, 'gap_rows': len(gaps),
          'gap_bytes': sum(int(g[3]) for g in gaps), 'case_label_rows': len(case_rows), 'xref_rows': len(extra_rows), 'data_pointer_rows': len(added),
          'data_pointer_targets_total': len(targets), 'data_words_total': len(ptr_words),
          'targets_not_block_start': len(rejected),
          'words_to_targets_not_block_start': sum(1 for _, w in ptr_words if w in set(rejected))}
    json.dump({'summary': rj, 'rejected_targets': [hex(t) for t in rejected]}, open(os.path.join(rep, 'k1_rows_report.json'), 'w'), indent=1)
    print(json.dumps(rj))


if __name__ == '__main__':
    main()
