// borne : longs ecrits selon la numerotation des couleurs (image N contre N-3), recuit simule
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static unsigned char *px; static int nf;
typedef struct{unsigned char d[16];int n;} G; // ensembles de xor : on garde les paires (a,b)
static int cnt=0; static unsigned char (*pa)[16],(*pb)[16];
static int *occ[256],nocc[256];
static unsigned char P[256]; static int nl[4],PL[4]={0x03,0x0c,0x30,0xc0};
static int costg(int g){unsigned x=0;for(int k=0;k<16;k++)x|=P[pa[g][k]]^P[pb[g][k]];int c=0;for(int i=0;i<4;i++)c+=(x&PL[i])!=0;return c;}
int main(int ac,char**av){for(int q=0;q<4;q++)PL[q]=strtol(av[2+q],0,16);FILE*f=fopen(av[1],"rb");px=malloc(71680*64);nf=fread(px,71680,64,f);
 pa=malloc(16*4480*nf);pb=malloc(16*4480*nf);
 for(int t=3;t<nf;t+=2)for(int g=0;g<4480;g++){unsigned char*a=px+t*71680+g*16,*b=a-3*71680;if(memcmp(a,b,16)){memcpy(pa[cnt],a,16);memcpy(pb[cnt],b,16);cnt++;}}
 int ni=(nf-3+1)/2;for(int i=0;i<256;i++){P[i]=i;occ[i]=malloc(4*cnt+4);}
 for(int g=0;g<cnt;g++){char s[256]={0};for(int k=0;k<16;k++)s[pa[g][k]]=s[pb[g][k]]=1;for(int i=0;i<256;i++)if(s[i])occ[i][nocc[i]++]=g;}
 long c=0;int used=0;unsigned char*cg=malloc(cnt);for(int g=0;g<cnt;g++)c+=cg[g]=costg(g);for(int i=0;i<256;i++)used+=nocc[i]>0;
 printf("%s images %d groupes changes %d couleurs %d longs %ld",av[1],nf,cnt/ni,used,c/ni);
 double T=cnt/200.;long it=atol(av[6]);srand(1);
 for(long i=0;i<it;i++,T*=pow(0.5/(cnt/200.),1./it)){int a=rand()&255,b=rand()&255;if(a==b||(!nocc[a]&&!nocc[b]))continue;
  unsigned char t=P[a];P[a]=P[b];P[b]=t;long d=0;
  for(int s=0;s<2;s++){int q=s?b:a;for(int k=0;k<nocc[q];k++){int g=occ[q][k];int n=costg(g);d+=n-cg[g];cg[g]=n;}}
  if(d>0&&exp(-d/T)<rand()/(double)RAND_MAX){t=P[a];P[a]=P[b];P[b]=t;for(int s=0;s<2;s++){int q=s?b:a;for(int k=0;k<nocc[q];k++){int g=occ[q][k];cg[g]=costg(g);}}}else c+=d;}
 printf(" -> recuit %ld\n",c/ni);}
