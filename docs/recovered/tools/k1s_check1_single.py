"""Single-window sensitivity: windows with jr ra>=2 AND sp-adjust>=2 (no score threshold, no run rule). K1 data files + K2 non-code control."""
import sys,os,numpy as np
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import k1s_code as C
def go(iso,skip,label):
    tot=0
    with open(iso,'rb') as f:
        for p,o,sz in sorted(C.iso_files(iso)):
            if skip(p): continue
            s,c=C.scan(f,o,sz)
            if not len(s): continue
            m=(c[:,0]>=2)&(c[:,1]>=2); tot+=len(s)
            if m.sum(): print(f'{label} {p}: {m.sum()}/{len(s)} windows at',[hex(int(i)*4096) for i in np.nonzero(m)[0][:6]])
    print(label,'windows scanned',tot)
go(r'F:\Kessen\Kessen (USA).iso',lambda p: p.startswith('MODULES') or p.endswith('.IRX') or p=='SLUS_200.98','K1')
go(r'D:\Kessen II\game\Kessen II (USA).iso',lambda p: not p.endswith('ANS') and not p.endswith('CNS'),'K2ctl')
