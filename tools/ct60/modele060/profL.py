import re,glob,collections,sys
t=collections.Counter();m=collections.Counter();ins=collections.Counter();g=[]
fs=glob.glob('r_%s.300.?.1/r.txt'%sys.argv[1])
for f in fs:
    L=open(f,errors='replace').read()
    for w in re.finditer(r'^\s*[\d.]+%\s+(\d+) cy\s+(\d+) instr\s+(\d+) manques\s+(.*)$',L,re.M): t[w[4]]+=int(w[1]);ins[w[4]]+=int(w[2]);m[w[4]]+=int(w[3])
    print(L.split('\n')[1]); 
n=len(fs)
for k,v in t.most_common(24): print("%.2f ms %6d instr %5d manques  %s"%(v/n/89150,ins[k]/n,m[k]/n,k))
