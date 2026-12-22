import sys,numpy as np
for f in sys.argv[1:]:
    d=np.fromfile(f,'>u2').reshape(-1,320*464); ix=d[:,:320*224].reshape(-1,224,320); rg=d[:,320*224:].reshape(-1,240,320)[:,8:232]
    n=len(ix); r=[]
    for k in range(3,n):
        a,b,p=ix[k],ix[k-3],ix[k-1]; A,B,P=rg[k],rg[k-3],rg[k-1]
        l=lambda m:(m.reshape(224,160,2).any(2)).sum()
        blk=lambda m:(m.reshape(224,40,8).any(2)).sum()
        c=a!=b; C=A!=B
        # coût bus: long=1, mot=.55
        m=C.reshape(224,160,2); w=(m.all(2).sum()+.55*(m.any(2)&~m.all(2)).sum())
        m2=(A!=P).reshape(224,160,2); w2=(m2.all(2).sum()+.55*(m2.any(2)&~m2.all(2)).sum())
        m3=(A!=rg[k-2]).reshape(224,160,2); w3=(m3.all(2).sum()+.55*(m3.any(2)&~m3.all(2)).sum())
        r.append([l(c),l(C),w,l(a!=p),l(A!=P),w2,w3,blk(C)])
    r=np.array(r,float).mean(0); print(f'{f:14s} longs indices/3tamp {r[0]:6.0f}  couleurs {r[1]:6.0f}  +mots {r[2]:6.0f} | vs img preced. ind {r[3]:6.0f} coul {r[4]:6.0f} +mots {r[5]:6.0f} | 2 tampons +mots {r[6]:6.0f} | blocs16 {r[7]:5.0f}/8960')
