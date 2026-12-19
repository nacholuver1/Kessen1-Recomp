"""Scan the generated code for dropped / unreachable branch targets (Stage A2).
python -I tools/k1_scan_generated.py [--write-extra]   (run from k1proj; reads generated/, writes work/scan_generated.json)

K2's standard is "0 // ERROR markers". This toolkit version does not drop an unknown branch: it emits either a direct
call, a local goto, or a runtime dispatch (dispatchGuestBranch) / `ctx->pc = T; return;` hand-over. What can still be lost is a
hand-over whose literal target T is not a registered guest address (register_functions.cpp), or T == 0. This scan lists:
  1. `// ERROR` markers;
  2. literal dispatchGuestBranch targets and `ctx->pc = T; return;` targets that are not registered, or zero;
  3. counts of the indirect (register) dispatches, which are resolved at run time (not checkable statically).
--write-extra writes the unregistered targets to analysis/k1_extra_targets.txt (input of k1_merge_rows.py).
"""
import collections, glob, json, os, re, sys

reg = {int(m.group(1), 16) for m in re.finditer(r'\{0x([0-9a-f]+)u, &', open('generated/register_functions.cpp').read())}
lit = re.compile(r'dispatchGuestBranch\(rdram, ctx, 0x([0-9A-Fa-f]+)u, 0x([0-9A-Fa-f]+)u, 0x[0-9A-Fa-f]+u, ::ps2guest::GuestBranchKind::(\w+)')
dyn = re.compile(r'dispatchGuestBranch\(rdram, ctx, (?!0x)(\S+?), 0x[0-9A-Fa-f]+u, \S+, ::ps2guest::GuestBranchKind::(\w+)')
errors = 0
kinds = collections.Counter()
dyn_kinds = collections.Counter()
miss = collections.defaultdict(list)
pc_ret = zero = 0
for f in glob.glob('generated/*_0x*.cpp'):
    t = open(f, errors='replace').read()
    errors += t.count('// ERROR')
    for m in lit.finditer(t):
        a = int(m.group(1), 16)
        kinds[m.group(3)] += 1
        if a not in reg or a == 0:
            miss[a].append((os.path.basename(f), 'dispatch-' + m.group(3)))
    for m in dyn.finditer(t):
        dyn_kinds[m.group(2) + (':return' if 'jumpTarget' not in m.group(1) else ':jumpTarget')] += 1
    L = t.split('\n')
    for i, l in enumerate(L):
        if l.strip() == 'return;':
            m = re.match(r'\s*ctx->pc = 0x([0-9A-Fa-f]+)u;', L[i - 1])
            if m:
                pc_ret += 1
                a = int(m.group(1), 16)
                if a == 0:
                    zero += 1
                if a not in reg:
                    miss[a].append((os.path.basename(f), 'pc-return'))
out = {'registered_addresses': len(reg), 'error_markers': errors, 'literal_dispatch': dict(kinds),
       'dynamic_dispatch': dict(dyn_kinds), 'pc_then_return_sites': pc_ret, 'target_zero': zero,
       'unregistered_targets': {hex(a): v for a, v in sorted(miss.items())}}
json.dump(out, open('work/scan_generated.json', 'w'), indent=1)
print(json.dumps({k: v for k, v in out.items() if k != 'unregistered_targets'}))
print('unregistered targets:', len(miss), [hex(a) for a in sorted(miss)])
if '--write-extra' in sys.argv:
    prev = set(open('analysis/k1_extra_targets.txt').read().split()) if os.path.exists('analysis/k1_extra_targets.txt') else set()
    new = prev | {hex(a) for a in miss if a != 0}
    open('analysis/k1_extra_targets.txt', 'w').write('\n'.join(sorted(new)) + '\n')
    print('extra target list now', len(new))
