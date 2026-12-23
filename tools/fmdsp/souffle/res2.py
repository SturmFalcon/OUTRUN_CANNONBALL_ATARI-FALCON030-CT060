import numpy as np
def dec(x,rin,rout,fc=5900.):      # filtre passe-bas ideal par FFT puis decimation x8
    n=len(x)//65536*65536;X=np.fft.rfft(x[:n]);f=np.fft.rfftfreq(n,1/rin);X[f>fc]=0;return np.fft.irfft(X,n)[::8]
def lp(x,fc=5900.):
    X=np.fft.rfft(x);f=np.fft.rfftfreq(len(x),1/12300);X[f>fc]=0;return np.fft.irfft(X,len(x))
db=lambda x:10*np.log10(np.mean((x/32768)**2)+1e-15)
for n in 'abc':
  for k,T in(('pcm',('lo','o2','o4','o8')),):
    h=dec(np.fromfile(f'{n}.hi.{k}','f4')[::2].astype('f8'),98400,12300)
    for t in T:
        x=np.fromfile(f'{n}.{t}.{k}','f4')[::2][:len(h)].astype('f8');x=lp(x);
        # meilleure retouche de timbre (8 bandes) : ne garde que ce qui n'est pas dans l'original
        N=1024;W=np.hanning(N);A=np.fft.rfft(h[:len(h)//N*N].reshape(-1,N)*W);B=np.fft.rfft(x[:len(h)//N*N].reshape(-1,N)*W)
        f=np.fft.rfftfreq(N,1/12300);H=(A.conj()*B).sum(0)/((abs(A)**2).sum(0)+1e-9);R=(abs(B-H*A)**2);P=abs(B)**2
        o=[]
        for l,u in((100,1000),(1000,2000),(2000,4000),(4000,5800)):
            m=(f>=l)&(f<u);nb=10*np.log10(R[:,m].sum()/P[:,m].sum());ti=10*np.log10((abs(H[m])**2*(abs(A[:,m])**2).sum(0)).sum()/(abs(A[:,m])**2).sum());o.append((nb,ti))
        print(n,k,t,'son %.1f'%db(x),' bruit|timbre:','  '.join('%5.1f|%5.1f'%q for q in o))
