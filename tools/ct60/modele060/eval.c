#include <stdio.h>
#include <string.h>
#include <stdlib.h>
// eval TABLE fichier(e.*) debut n : longs/img avec la table brute (sans conflits) ; et repartition par classe d'entree
static unsigned short im[4][71680];static unsigned char tab[0x2010];
int main(int ac,char**av){FILE*f=fopen(av[1],"rb");fread(tab,1,0x2010,f);fclose(f);f=fopen(av[2],"rb");int w=0;long tg=0,tl=0;
int PL[4]={0xc0,0x30,0x0c,3};while(fread(im,143360,4,f)==4){long g=0,l=0;int z=0;for(int q=0;q<4480;q++){unsigned short*a=im[0]+q*16,*b=im[2]+q*16;if(!memcmp(a,b,32))continue;g++;unsigned x=0;for(int k=0;k<16;k++){int u=tab[__builtin_bswap16(a[k])],v=tab[__builtin_bswap16(b[k])];if(!u||!v)z++;x|=u^v;}for(int i=0;i<4;i++)l+=(x&PL[i])!=0;}
tg+=g;tl+=l;w++;if(w%12==1)printf("fen %d g %ld l %ld sansvoeu %d\n",w,g,l,z);}printf("moy g %ld l %ld\n",tg/w,tl/w);}
