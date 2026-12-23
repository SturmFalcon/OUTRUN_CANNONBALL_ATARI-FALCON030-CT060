import sys
R=[[int(v,16) for v in l.split()] for l in sys.stdin if len(l.split())==224][-40:]
for lag in (1,2,3):
    t=f=g=0; h={}
    for i in range(lag,len(R)):
        a=0;c=0
        for x,y in zip(R[i],R[i-lag]):
            if x and y: a+=1; c+=x!=y
        t+=a; f+=c; g+=min(c,a-c)
    print(sys.argv[1],'pas',lag,'lignes de route',t//(len(R)-lag),'changent de bande %d%%'%(100*f/max(t,1)),'avec echange global %d%%'%(100*g/max(t,1)),'couleurs',len({x for r in R for x in r if x}))
