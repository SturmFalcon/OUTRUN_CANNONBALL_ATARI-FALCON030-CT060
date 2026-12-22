# prof.sh TAG : profil moyen des six scenes
python3 - $1 <<'P'
import glob,re,collections,sys
t=collections.Counter();m=collections.Counter();ins=collections.Counter()
fs=glob.glob('r_%s.*/r.txt'%sys.argv[1]);s=0
for f in fs:
    for l in open(f,errors='replace'):
        w=re.match(r'\s*[\d.]+%\s+(\d+) cy\s+(\d+) instr\s+(\d+) manques\s+(.*)',l)
        if w: t[w[4]]+=int(w[1]);ins[w[4]]+=int(w[2]);m[w[4]]+=int(w[3])
        w=re.search(r'attente ST (\d+) cy, manques D (\d+)',l)
        if w: s+=int(w[1])
n=len(fs)
for k,v in t.most_common(20): print("%.2f ms  instr %d manques %d  %s"%(v/n/89150,ins[k]/n,m[k]/n,k))
print("total %.2f attente ST %.2f ms"%(sum(t.values())/n/89150,s/n/89150))
P
