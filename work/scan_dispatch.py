import re,glob,collections,json,sys
reg=set(int(m.group(1),16) for m in re.finditer(r'\{0x([0-9a-f]+)u, &',open('generated/register_functions.cpp').read()))
print('registered addresses',len(reg))
lit=re.compile(r'dispatchGuestBranch\(rdram, ctx, 0x([0-9A-Fa-f]+)u, 0x([0-9A-Fa-f]+)u, 0x[0-9A-Fa-f]+u, ::ps2guest::GuestBranchKind::(\w+)')
kinds=collections.Counter(); miss=collections.defaultdict(list); total=0
dyn=collections.Counter()
other_ret=0
for f in glob.glob('generated/*_0x*.cpp'):
    t=open(f,errors='replace').read()
    for m in lit.finditer(t):
        total+=1; tg=int(m.group(1),16); kinds[m.group(3)]+=1
        if tg not in reg: miss[tg].append((f.split('/')[-1],int(m.group(2),16),m.group(3)))
    for m in re.finditer(r'dispatchGuestBranch\(rdram, ctx, (?!0x)(\S+?), 0x',t): dyn['dynamic']+=1
print('literal dispatches',total,dict(kinds),'dynamic',dyn['dynamic'])
print('literal targets not registered:',len(miss),'sites',sum(len(v) for v in miss.values()))
json.dump({hex(k):v for k,v in miss.items()},open('work/unregistered_targets.json','w'),indent=1)
for k,v in sorted(miss.items())[:25]: print(hex(k),len(v),v[:2])
