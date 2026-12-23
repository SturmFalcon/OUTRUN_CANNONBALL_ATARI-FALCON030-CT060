# energie par echantillon (banque, debut de boucle, fin) dans 2-6 kHz, brute, a partir du journal
import numpy as np,sys,collections
rom=np.zeros(0x80000,int)+128
for i,f in enumerate("O10193.66 O10192.67 O10191.68 O10190.69 O10189.70 O10188.71".split()): rom[i*65536:i*65536+32768]=np.frombuffer(open('../roms/'+f,'rb').read(),np.uint8)
d=open(sys.argv[1],'rb').read();o=0;s=0;E=collections.defaultdict(lambda:[0,0.,0.,set()]);W=np.hanning(1024)
f=np.fft.rfftfreq(1024,1/31250);
while o<len(d):
    a,v=d[o],d[o+1];o+=2
    if a!=255 or v!=255:continue
    m=d[o:o+256];o+=512;s+=1
    if s<450:continue
    for h in range(16):
        g=m[8*h:8*h+8];q=m[8*h+128:8*h+136]
        if q[6]&1:continue
        ad=(q[5]<<16)|(q[4]<<8);b=(q[6]&0x70)<<12;lp=(g[5]<<16)|(g[4]<<8);en=((g[6]+1)&255)<<16
        p=ad+g[7]*np.arange(1024)
        if en>lp: p=np.where(p>=en,lp+(p-en)%(en-lp),p) if not q[6]&2 else np.minimum(p,en-1)
        x=(rom[(b+((p>>8)&0xffff))]-128)*((g[2]**2+g[3]**2)/2)**.5/32768
        S=np.abs(np.fft.rfft(x*W))**2/(1024*1024*.1875);k=(hex(b>>16),hex(g[5]) if not q[6]&2 else '-',hex(g[6]),'boucle' if not q[6]&2 else 'coup')
        e=E[k];e[0]+=1;e[1]+=S[(f>=2000)&(f<6000)].sum();e[2]+=S[(f>100)&(f<2000)].sum();e[3].add(g[7])
n=s-450
for k,e in sorted(E.items(),key=lambda t:-t[1][1])[:16]: print(k,'pas %4d'%e[0],'grave %.1f aigu %.1f dB (moyenne sur tout)'%(10*np.log10(e[2]/n+1e-12),10*np.log10(e[1]/n+1e-12)),'delta',min(e[3]),max(e[3]))
