#!/usr/bin/env python3
"""Rejoue la regle AUTO de main_loop_vsync() avec le cout de chaque image donne par le modele 060.
   (un r.img par troncon : run.sh avec DS=L)
   auto.py [echelle] : echelle = vrai temps / temps du modele (1,18 sur R-Type)"""
import sys,glob
V=1000/60.; TAG='n7'
def couts(drive):
    C={}
    for f in glob.glob('r_%sL.*.%d.1/r.img'%(TAG,drive)):
        n0=int(f.split('.')[1]); k=0
        for l in open(f):
            a,b,c=map(float,l.split())
            if b>0: C[n0+k]=(b+c)/89150; k+=1
    return [C[i] for i in sorted(C)]
def joue(C,ech,delai=180,recul=False,lat=1,cap=90,logique=(1.4,.3),son=.7,detail=False,n0=2,file=1,fixe=0):
    L=lat if callable(lat) else (lambda n:lat)
    t=0.;S=0;n=fixe or n0;R=Lh=Rp=Lp=0.;dv=up=gr=0;h=0;phase=0;i=0
    aff=[];sauts=0;ch=[];att=delai;monte=-1e9;dernier=-1
    while i+n<=len(C):
        t=max(t,S*V); g0=t
        for _ in range(n): t+=(logique[0]+son if phase==0 else logique[1])*ech; phase^=1
        lh=(t-g0)/n; Lh=(3*Lh+lh)/4; Lp-=Lp/16; Lp=max(Lp,lh); S+=n; i+=n
        if t/V-S>=n: sauts+=1; h=h<<1|1
        else:
            cible=S+L(n); r=C[i-1]*ech; t+=r
            t=max(t,dernier*V)
            vu=max(cible,int(t/V)+1) if t/V>=cible else cible
            vu=max(vu,dernier+1); dernier=vu
            tard=t/V>=cible; h=h<<1|tard; aff.append((vu,n,tard))
            R=(3*R+r)/4; Rp-=Rp/16; Rp=max(Rp,r)
        if fixe: continue
        if gr>0: gr-=1; h=0
        m=bin(h&0xffff).count('1')
        if R+n*Lh>n*V or m>=2:
            dv+=1
            if dv>=6 or m>=2:
                if n<6:
                    n+=1; ch.append((i,n))
                    if recul: att=min(att*2,3600) if i-monte<recul else delai
                dv=up=0;h=0;gr=8
        else: dv=0
        k=n-1
        if n>1 and R+k*Lh<=cap/100*k*V and Rp+k*Lp<=(k+L(k))*V:
            up+=n
            if up>=att: n-=1; up=dv=0;h=0;gr=8; monte=i; ch.append((i,n))
        else: up=0
    d=[b[0]-a[0] for a,b in zip(aff,aff[1:])]
    # a-coup : une image tenue une autre duree que la precedente
    ac=sum(x!=y for x,y in zip(d,d[1:]))
    s=len(C)/60.
    return dict(ips=len(aff)/s,changes=len(ch)/s*60,acoups=ac/s*60,tard=sum(a[2] for a in aff),sauts=sauts,ch=ch,part60=d.count(1)/s/60.)
if __name__=='__main__':
    for ech in [float(x) for x in sys.argv[1:]] or [1.,1.18]:
        for nom,kw in (('actuel',{}),('recul',dict(recul=1200)),('lat 2 a 60',dict(lat=lambda n:2 if n==1 else 1)),('les deux',dict(lat=lambda n:2 if n==1 else 1,recul=1200)),('les deux+95',dict(lat=lambda n:2 if n==1 else 1,recul=1200,cap=95)),('30 fixe',dict(fixe=2))):
            T=[joue(couts(d),ech,**kw) for d in (0,1,2)]
            print('x%.2f %-11s'%(ech,nom),' | '.join('%4.1f i/s 60:%3d%% chg/min %4.1f a-coups/min %5.1f tard %3d sauts %2d'%(r['ips'],100*r['part60'],r['changes'],r['acoups'],r['tard'],r['sauts']) for r in T))
