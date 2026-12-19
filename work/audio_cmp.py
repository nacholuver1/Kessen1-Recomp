import wave,array,sys,math
def load(p):
    w=wave.open(p); sr=w.getframerate(); ch=w.getnchannels(); a=array.array('h'); a.frombytes(w.readframes(w.getnframes())); return sr,ch,a
def holes(sr,ch,a,min_ms=20):
    z=0;out=[];n=len(a)//ch
    for i in range(n):
        if all(a[i*ch+k]==0 for k in range(ch)): z+=1
        else:
            if z>=sr*min_ms/1000: out.append((round((i-z)/sr,2),round(z/sr*1000)))
            z=0
    return out
def bands(sr,ch,a,t0,t1):
    import numpy as np
    x=np.array(a[int(t0*sr)*ch:int(t1*sr)*ch],dtype=float).reshape(-1,ch).mean(1)
    if len(x)<4096: return None
    N=8192; acc=np.zeros(N//2+1)
    for s in range(0,len(x)-N,N):
        acc+=np.abs(np.fft.rfft(x[s:s+N]*np.hanning(N)))**2
    f=np.fft.rfftfreq(N,1/sr); edges=[63,125,250,500,1000,2000,4000,8000,16000]
    out=[]
    for lo,hi in zip([20]+edges[:-1],edges):
        out.append(10*math.log10(acc[(f>=lo)&(f<hi)].sum()+1e-9))
    return out
if __name__=='__main__':
    for p in sys.argv[1:]:
        sr,ch,a=load(p); n=len(a)//ch
        clip=sum(1 for x in a if x>=32767 or x<=-32768)
        h=[x for x in holes(sr,ch,a) ]
        print(p,'sec',round(n/sr,1),'clipped',clip,'holes>=20ms (t,ms):',h)
