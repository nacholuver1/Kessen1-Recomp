import sys,struct,glob,os
sys.path.insert(0,'F:/Kessen/work/tools')
from k1k2_lib import norm
from k1k2_irx2 import text_of
K1='F:/Kessen/work/k1/files'; K2='D:/Kessen II/game/disc'
def words(p):
    d=open(p,'rb').read(); off,sz,*_=text_of(d)['.text']
    return [struct.unpack_from('<I',d,off+i)[0] for i in range(0,sz-3,4)]
def sh(ws,n=6,f=norm): 
    t=[f(w) for w in ws]; return {tuple(t[i:i+n]) for i in range(len(t)-n+1)}
def shr(ws,n=6): # raw
    return {tuple(ws[i:i+n]) for i in range(len(ws)-n+1)}
def cont(a,b): return len(a&b)/max(1,len(a))
def cmp(pa,pb):
    wa,wb=words(pa),words(pb)
    na,nb=sh(wa),sh(wb); ra,rb=shr(wa),shr(wb)
    return len(wa),len(wb),cont(na,nb),cont(nb,na),cont(ra,rb)
pairs=[]
for n in ('KESSOUND.IRX','KOEIADS.IRX'):
    pairs.append((K1+'/'+n,K2+'/MODULES/KOEISND.IRX'))
pairs.append((K1+'/KESSOUND.IRX',K1+'/KOEIADS.IRX'))
for n in ('LIBSD','MCMAN','MCSERV','MODHSYN','MODMSIN','PADMAN','SIO2MAN'):
    pairs.append((K1+'/MODULES/%s.IRX'%n,K2+'/MODULES/%s.IRX'%n))
print('pair | text words A,B | 6-word normalized containment A in B, B in A | raw 6-word containment A in B')
for a,b in pairs:
    r=cmp(a,b); print(os.path.basename(a),'vs',os.path.basename(b),'| %d,%d | %.3f %.3f | %.3f'%r)
