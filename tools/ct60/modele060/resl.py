import sys,glob
R=sys.argv[1]
for t in sys.argv[2:]:
    a=[tuple(map(float,l.split()[1:3])) for f in sorted(glob.glob('r_%sL%s.300.?.1/r.img'%(t,R))) for l in open(f)]
    n=len(a);v=sorted((x+y)/89150 for x,y in a);k=int(n*.9)
    print('%-5s R=%-4s rendu %.2f ecran %.2f total %.2f | 10%% lourdes %.2f | sous 13,5 ms %d%% | %d images'%(t,R,sum(x for x,_ in a)/n/89150,sum(y for _,y in a)/n/89150,sum(v)/n,sum(v[k:])/(n-k),100*sum(x<13.5 for x in v)/n,n))
