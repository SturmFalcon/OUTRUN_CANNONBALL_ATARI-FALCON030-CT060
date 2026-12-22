// appr SORTIE GRAINE ITER fichiers... : numerotation preferee de chaque entree de palette, apprise sur des images
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define N 0x2010
#define PIX 71680
static unsigned short im[4][PIX];
typedef struct{int o;unsigned char n;} G;
static G*g;static int ng,cg_max=3000000;static unsigned short*pr;static int np,mp=40000000;
static int*occ[N],no[N];static unsigned char*cg;static int P[N];static int al[N];static unsigned char (*win)[N/8+1];static int nw;
static unsigned short *slotcount; // [fenetre*256+slot]
static int*wo[N],nwo[N];
static int PL[4]={0,0,0,0};static unsigned char CT[256];
static inline int cost(int i){unsigned x=0;unsigned short*p=pr+g[i].o*2;for(int k=0;k<g[i].n;k++)x|=P[p[2*k]]^P[p[2*k+1]];return CT[x&255];}
int main(int ac,char**av){int seed=atoi(av[2]);long it=atol(av[3]);int SUB=atoi(av[4]);
 for(int i=0;i<4;i++)PL[i]=strtol(av[5+i],0,16);
 for(int x=0;x<256;x++)for(int k=0;k<4;k++){int y=x&PL[k];if(y)CT[x]+=(y&(y-1))?20:11;}
 g=malloc(sizeof(G)*cg_max);pr=malloc(4L*mp);win=calloc(4000,sizeof*win);
 int*first=malloc(4*65536*2);
 for(int a=9;a<ac;a++){FILE*f=fopen(av[a],"rb");while(fread(im,2*PIX,4,f)==4){
  memset(first,-1,4*65536*2);
  for(int t=0;t<4;t+=2)for(int k=0;k<PIX;k++){int e=__builtin_bswap16(im[t][k]),c=__builtin_bswap16(im[t+1][k]);int*q=&first[c*2+(e>=0x1000&&e<0x2000)];unsigned h1=(e*2654435761u)^(nw*40503u*65537u),h2=(*q*2654435761u)^(nw*40503u*65537u);h1*=2246822519u;h2*=2246822519u;if(*q<0||(h1>>8)<(h2>>8))*q=e;}
  for(int t=0;t<4;t+=2)for(int k=0;k<PIX;k++){int e=__builtin_bswap16(im[t][k]),c=__builtin_bswap16(im[t+1][k]);{int e0=e;e=first[c*2+(e>=0x1000&&e<0x2000)];al[e0]=e;}im[t][k]=e;win[nw][e>>3]|=1<<(e&7);}
  for(int q=nw%SUB;q<4480;q+=SUB){unsigned short*x=im[0]+q*16,*y=im[2]+q*16;if(!memcmp(x,y,32))continue;G*z=&g[ng];z->o=np;z->n=0;
   for(int k=0;k<16;k++)if(x[k]!=y[k]){int j;for(j=0;j<z->n;j++)if((pr[(np+j)*2]==x[k]&&pr[(np+j)*2+1]==y[k])||(pr[(np+j)*2]==y[k]&&pr[(np+j)*2+1]==x[k]))break;if(j==z->n){pr[(np+j)*2]=x[k];pr[(np+j)*2+1]=y[k];z->n++;}}
   np+=z->n;ng++;}
  nw++;}fclose(f);}
 int list[N],nl=0;
 for(int e=0;e<N;e++){int c=0;for(int w=0;w<nw;w++)c+=(win[w][e>>3]>>(e&7))&1;if(c){list[nl++]=e;wo[e]=malloc(4*c);for(int w=0;w<nw;w++)if((win[w][e>>3]>>(e&7))&1)wo[e][nwo[e]++]=w;}}
 int*cnt=calloc(N,4);for(int i=0;i<ng;i++){short s[40];int m=0;for(int k=0;k<g[i].n*2;k++){int e=pr[g[i].o*2+k],j;for(j=0;j<m;j++)if(s[j]==e)break;if(j==m)s[m++]=e;}for(int j=0;j<m;j++)cnt[s[j]]++;}
 for(int e=0;e<N;e++)occ[e]=malloc(4*cnt[e]+4);
 for(int i=0;i<ng;i++){for(int k=0;k<g[i].n*2;k++){int e=pr[g[i].o*2+k];if(!no[e]||occ[e][no[e]-1]!=i)occ[e][no[e]++]=i;}}
 slotcount=calloc(nw*256,2);srand(seed);
 FILE*old=fopen(av[1],"rb");static unsigned char tab[N];
 for(int i=0;i<nl;i++){P[list[i]]=1+(i*7)%254;} P[0]=0;
 if(old){fread(tab,1,N,old);for(int i=0;i<nl;i++)P[list[i]]=tab[list[i]]?tab[list[i]]:P[list[i]];}
 if(old)fclose(old);
 for(int i=0;i<nl;i++)for(int k=0;k<nwo[list[i]];k++)slotcount[wo[list[i]][k]*256+P[list[i]]]++;
 cg=malloc(ng);long c=0,cf=0;for(int i=0;i<ng;i++)c+=cg[i]=cost(i);for(int i=0;i<nw*256;i++)if(slotcount[i]>1)cf+=slotcount[i]-1;
 fprintf(stderr,"fenetres %d entrees %d groupes/img %d longs/img %ld conflits/img %.1f\n",nw,nl,ng*SUB/nw,c*SUB/nw/20,cf/(double)nw);
 double TT=getenv("TT")?atof(getenv("TT")):15;double T0=ng/TT,T1=ng/6000.,W=1200./SUB;if(T1<6)T1=6;
 for(long i=0;i<it;i++){double T=T0*pow(T1/T0,(double)i/it);int a=list[rand()%nl];if(!a)continue;int s=1+rand()%254,o=P[a];if(rand()&1)s=o^(1<<(rand()&7));if(s==o||s<1||s>254)continue;
  int b=-1;if(rand()%3==0){for(int z=0,j=rand()%nl;z<nl;z++,j=(j+1)%nl)if(P[list[j]]==s){b=list[j];break;}if(b==0)b=-1;}
  double d=0;
  for(int z=0;z<2;z++){int e=z?b:a;if(e<0)continue;int fr=z?s:o,to=z?o:s;for(int k=0;k<nwo[e];k++){unsigned short*q=slotcount+wo[e][k]*256;if(q[fr]>1)d-=W;q[fr]--;if(q[to]>0)d+=W;q[to]++;}P[e]=to;}
  for(int z=0;z<2;z++){int e=z?b:a;if(e<0)continue;for(int k=0;k<no[e];k++){int q=occ[e][k];int n=cost(q);d+=n-cg[q];cg[q]=n;}}
  if(d>0&&exp(-d/T)<rand()/(double)RAND_MAX){for(int z=1;z>=0;z--){int e=z?b:a;if(e<0)continue;int fr=z?s:o,to=z?o:s;for(int k=0;k<nwo[e];k++){unsigned short*q=slotcount+wo[e][k]*256;q[to]--;q[fr]++;}P[e]=fr;}for(int z=0;z<2;z++){int e=z?b:a;if(e<0)continue;for(int k=0;k<no[e];k++){int q=occ[e][k];cg[q]=cost(q);}}}
 }
 c=cf=0;for(int i=0;i<ng;i++)c+=cost(i);for(int i=0;i<nw*256;i++)if(slotcount[i]>1)cf+=slotcount[i]-1;
 fprintf(stderr,"-> longs/img %ld conflits/img %.1f\n",c*SUB/nw/20,cf/(double)nw);
 if(it){for(int i=0;i<nl;i++)tab[list[i]]=P[list[i]];for(int e=0;e<N;e++)if(!tab[e]&&al[e])tab[e]=P[al[e]];FILE*f=fopen(av[1],"wb");fwrite(tab,1,N,f);fclose(f);}}
