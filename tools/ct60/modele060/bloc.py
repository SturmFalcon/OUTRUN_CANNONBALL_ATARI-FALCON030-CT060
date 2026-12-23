import bisect,sys
T,D,sym=sys.argv[1:4]
S=sorted((int(l.split()[0],16),l.split()[2]) for l in open('h_%s.sym'%T)); A=[a for a,_ in S]; R=[]
for l in open(D+'/adrcy.txt'):
    p=l.split(None,3); a=int(p[0],16); f=S[bisect.bisect_right(A,a)-1][1]
    if sym in f: R.append((a,int(p[1]),int(p[2]),p[3].strip()))
R.sort(); T=sum(r[2] for r in R); b=[]
for r in R:
    if b and abs(b[-1][1]-r[1])<=r[1]*.02 and r[0]-b[-1][3]<=10: b[-1][2]+=r[2];b[-1][3]=r[0];b[-1][4].append(r[3]+':'+str(r[2]//max(1,r[1])))
    else: b.append([r[0],r[1],r[2],r[0],[r[3]+':'+str(r[2]//max(1,r[1]))]])
for x in sorted(b,key=lambda x:-x[2])[:14]: print('%x n=%d %.1f%%'%(x[0],x[1]//8,100*x[2]/T),' ; '.join(x[4])[:420].replace('\t',' '))
