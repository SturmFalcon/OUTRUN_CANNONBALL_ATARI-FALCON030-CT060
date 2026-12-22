#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define N (320*224)
static uint16_t px[N],ph[320*240],old[3][N]; static uint8_t io[3][N],ic[N]; static int idx[65536]; static int col[256]; static int last[256];
int main(int c,char**v){ int nb=3,f=0,maxd=0,over=0,ov2=0; long hist[9]={0}; double tl=0,tw=0,g16=0,pw=0,pl=0,pg=0,pch=0; memset(idx,-1,sizeof idx); for(int i=0;i<256;i++)col[i]=-1,last[i]=-99;
 int *cnt=malloc(sizeof(int)*200000); double lmax=0,g16max=0;
 while(fread(px,2,N,stdin)==N&&fread(ph,2,320*240,stdin)==320*240){ uint16_t*s=ph+320*8; 
  static uint32_t seen[65536]; static uint32_t t=0; t++; int d=0; for(int i=0;i<N;i++) if(seen[s[i]]!=t){seen[s[i]]=t;d++;}
  cnt[f]=d; if(d>maxd)maxd=d; hist[d>=2048?8:d/64>7?7:d/64]++;
  if(d>256) over++;
  /* index stables : reprise de l'index le plus vieux, absent des 3 tampons si possible */
  if(d<=256){ for(int i=0;i<N;i++){int k=idx[s[i]]; if(k>=0) last[k]=f;} for(int i=0;i<N;i++){ int k=idx[s[i]]; if(k<0){ int b=0; for(int j=1;j<256;j++) if(last[j]<last[b])b=j; if(last[b]>f-3)ov2++; if(col[b]>=0) idx[col[b]]=-1; col[b]=s[i]; idx[s[i]]=b; k=b; last[k]=f; } ic[i]=k; } }
  uint16_t*o=old[f%3]; uint8_t*p=io[f%3]; if(f>=3){ long L=0,W=0,G=0,P=0,PL=0;
   for(int i=0;i<N;i+=2){ int a=o[i]!=s[i],b=o[i+1]!=s[i+1]; W+=a+b; L+=a|b; }
   for(int i=0;i<N;i+=16){ uint8_t m=0; for(int j=0;j<16;j++) m|=p[i+j]^ic[i+j]; if(m){G++; P+=__builtin_popcount(m); for(int q=0;q<4;q++) PL+=((m>>(2*q))&3)!=0;} }
   tl+=L;tw+=W;g16+=G;pw+=P;pl+=PL; if(L*4>lmax)lmax=L*4; if(G*16>g16max)g16max=G*16; }
  memcpy(o,s,N*2); memcpy(p,ic,N); f++; }
 int n=f-3; int cmp(const void*a,const void*b){return *(int*)a-*(int*)b;} qsort(cnt,f,4,cmp);
 printf("%s images %d ; couleurs med %d p90 %d p99 %d max %d ; >256 : %d (%.1f%%) ; index repris trop tot %d\n",v[1],f,cnt[f/2],cnt[f*9/10],cnt[f*99/100],maxd,over,100.*over/f,ov2);
 printf("   octets ST/image : TC longs %.0f (max %.0f)  TC mots %.0f | 256 blocs entiers %.0f (max %.0f)  longs de plans changes %.0f  mots de plans %.0f\n",tl*4/n,lmax,tw*2/n,g16*16/n,g16max,pl*4/n,pw*2/n);
}
