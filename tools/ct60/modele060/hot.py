# hot.py TAG symbole seuil : cycles moyens par image, adresse par adresse
import sys,subprocess,glob,collections,re
T,sym,th=sys.argv[1],sys.argv[2],int(sys.argv[3])
S=[(int(l.split()[0],16),l.split()[2]) for l in open('h_%s.sym'%T)]
i=[k for k,(a,s) in enumerate(S) if sym in s][0]
a=S[i][0]; b=S[i+int(sys.argv[4]) if len(sys.argv)>4 else i+1][0]
c=collections.Counter();n=collections.Counter()
F=glob.glob('r_%s.*/adrcy.txt'%T)
for f in F:
    for l in open(f):
        w=l.split(); x=int(w[0],16)
        if a<=x<b: c[x]+=int(w[2]); n[x]+=int(w[1])
N=20*len(F)
d=subprocess.run(['m68k-linux-gnu-objdump','-d','--start-address=%d'%a,'--stop-address=%d'%b,'h_'+T],capture_output=True,text=True).stdout
print('total %.2f ms'%(sum(c.values())/N/89150))
for l in d.splitlines():
    m=re.match(r'\s*([0-9a-f]+):\t[^\t]*\t(.*)',l)
    if m and c[int(m[1],16)]/N>th: x=int(m[1],16); print("%s n=%d cy=%d  %s"%(m[1],n[x]/N,c[x]/N,m[2]))
