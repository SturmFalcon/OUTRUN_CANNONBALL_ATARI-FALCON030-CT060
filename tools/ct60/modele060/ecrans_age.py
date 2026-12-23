import numpy as np,glob
T=np.array([0,.55,.55,1]); M={}
for f in sorted(glob.glob('rg/q.*')):
    p=f.split('.')[1]
    a=np.fromfile(f,np.uint8).reshape(-1,224,20,16); n=len(a); o=[]; D={}
    for lag in range(1,9):
        x=np.bitwise_or.reduce(a[lag:]^a[:-lag],axis=3)
        c=sum(T[(x>>k)&3] for k in (0,2,4,6)).sum((1,2)); o.append(c.mean())
        for i,v in enumerate(c): D[i+lag,lag]=v
    M.setdefault(p,[]).append(o)
    # choix ideal glouton parmi N ecrans (le montre est exclu)
    r=[]
    for N in (3,4,5,6):
        b=list(range(N)); t=[]   # images contenues
        for i in range(N,n):
            sh=b.index(max(b)); c=[(D.get((i,i-b[k]),1e9),k) for k in range(N) if k!=sh]
            v,k=min(c); t.append(v); b[k]=i
        r.append(int(np.mean(t)))
    print(f,'lag1..8',[int(v) for v in o],'choix ideal 3/4/5/6 ecrans',r)
for p in M: print('pas',p,[int(v) for v in np.mean(M[p],0)])
