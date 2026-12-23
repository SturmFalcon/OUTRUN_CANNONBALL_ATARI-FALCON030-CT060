// ren LOG FM_RATE PCM_RATE MODE out : float32 stereo FM puis PCM (rate / 30 par pas)
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <vector>
#include "hwaudio/ym2151.hpp"
static uint8_t rom[0x90000];
static uint8_t big[8*0x80000],eng[4*0x800]; int main(int c,char**v){
  const char*R[6]={"O10193.66","O10192.67","O10191.68","O10190.69","O10189.70","O10188.71"};
  for(int i=0;i<6;i++){char p[99];sprintf(p,"/home/user/w/roms/%s",R[i]);FILE*f=fopen(p,"rb");if(!f||fread(rom+i*0x10000,1,0x8000,f)!=0x8000)return 1;fclose(f);}
  if(atoi(v[4])>=2){ static double t[0x10000]; for(int k=0;k<6;k++){uint8_t*z=rom+k*0x10000; const int H=15; double fc=5700.0/16500, w[2*H+1],su=0; for(int i=-H;i<=H;i++){double q=i?sin(2*M_PI*fc*i)/(M_PI*i):2*fc; w[i+H]=q*(.54+.46*cos(M_PI*i/H)); su+=w[i+H];}
    for(int i=0;i<0x8000;i++){double q=0;for(int j=-H;j<=H;j++){int u=i+j;q+=w[j+H]/su*(((u<0||u>=0x8000)?128:z[u])-128);}t[i]=q;}
    for(int i=0;i<0x8000;i++){int q=(int)floor(t[i]+128.5);z[i]=q<0?0:q>255?255:q;}}}
  int OS=0; if(atoi(v[4])>=100){ OS=atoi(v[4])/100; double fc=(atoi(v[4])%100)/100.0; const int H=8; std::vector<double> w((2*H)*OS);
    for(int p=0;p<OS;p++){double su=0;for(int j=0;j<2*H;j++){double q=j-H+1-(p+.5)/OS+0.0; double y=fabs(q)<1e-9?2*fc:sin(2*M_PI*fc*q)/(M_PI*q); y*=.54+.46*cos(M_PI*q/(H+.5)); w[p*2*H+j]=y;su+=y;} for(int j=0;j<2*H;j++)w[p*2*H+j]/=su;}
    for(int k=0;k<6;k++)for(int i=0;i<0x8000;i++)for(int p=0;p<OS;p++){double q=0;for(int j=0;j<2*H;j++){int u=i+j-H+1;q+=w[p*2*H+j]*(((u<0||u>=0x8000)?128:rom[k*0x10000+u])-128);}int z=(int)floor(q+128.5);big[(k*0x10000+i)*OS+p]=z<0?0:z>255?255:z;}}
  int VAR=atoi(getenv("VAR")?getenv("VAR"):"0"); double ec=atof(getenv("EC")?getenv("EC"):"0.1");
  { const int H=40; const int n=0x700; const uint8_t*z=rom+0x10000; for(int i=0;i<n;i++)for(int p=0;p<4;p++){double a=0,su=0;for(int j=-H;j<=H;j++){double q=j-(p+.5)/4; double y=sin(2*M_PI*ec*q)/(M_PI*q)*(.54+.46*cos(M_PI*q/(H+1)));su+=y;a+=y*(z[((i+j)%n+n)%n]-128);}int t=(int)floor(a/su+128.5);eng[i*4+p]=t<0?0:t>255?255:t;}}
  FILE*f=fopen(v[1],"rb");std::vector<uint8_t>d(8<<20);size_t L=fread(&d[0],1,d.size(),f),o=0;fclose(f);
  int fr=atoi(v[2]),pr=atoi(v[3]),mode=atoi(v[4]);char n[99];
  YM2151 ym(0.5f,4000000);ym.init(fr,30);sprintf(n,"%s.fm",v[5]);FILE*a=fopen(n,"wb");sprintf(n,"%s.pcm",v[5]);FILE*b=fopen(n,"wb");
  uint8_t prev[256];memset(prev,0xff,256);double ad[16]={0};bool on[16]={0};int N=pr/30;std::vector<float>P(N*2);
  double ds=32000.0/12300.0; int it[256];for(int i=0;i<256;i++)it[i]=(int)(i*ds);
  while(o<L){uint8_t r=d[o],w=d[o+1];o+=2;
    if(r!=255||w!=255){ym.write_reg(r,w);continue;}
    const uint8_t*m=&d[o],*q=&d[o+256];o+=512;
    ym.stream_update();std::vector<float>F(fr/30*2);for(int i=0;i<fr/30*2;i++)F[i]=ym.get_buffer()[i];fwrite(&F[0],4,F.size(),a);
    std::fill(P.begin(),P.end(),0.f);
    for(int h=0;h<16;h++){const uint8_t*g=m+8*h;const uint8_t*e=prev+8*h;
      if(g[0x84]!=e[0x84]||g[0x85]!=e[0x85]||((e[0x86]&1)&&!(g[0x86]&1))){ad[h]=((g[0x85]<<16)|(g[0x84]<<8))+((int)ad[h]&255);on[h]=true;}
      if(g[0x86]&1)on[h]=false; if(!on[h])continue; int mu=getenv("CLS")&&(g[7]>=96)!=atoi(getenv("CLS"));
      const uint8_t*s=rom+((g[0x86]&0x70)<<12);double lp=(g[5]<<16)|(g[4]<<8);int en=(uint8_t)(g[6]+1);
      double inc=it[g[7]]*12300.0/pr;
      for(int i=0;i<N;i++){if(((int)ad[h]>>16)==en){if(g[0x86]&2){on[h]=false;ad[h]=0;break;}ad[h]=lp;}
        int k=(int)ad[h]>>8;double x; bool en1=((g[0x86]&0x70)==0x10)&&k<0x700&&g[6]<=6; if(en1&&VAR==2)x=0; else if(en1&&VAR==1)x=eng[k*4+(int)((ad[h]/256-k)*4)]-128; else if(OS&&g[7]>=96){x=big[((s-rom)+(k&0xffff))*OS+(int)((ad[h]/256-k)*OS)]-128;} else
        if(mode==4)x=s[(k+(ad[h]/256-k>=.5))&0xffff]-128; else if(mode==0||mode==2)x=s[k&0xffff]-128;
        else{double t=ad[h]/256-k;x=(s[k&0xffff]-128)*(1-t)+(s[(k+1)&0xffff]-128)*t;}
        if(!mu){P[2*i]+=x*g[2];P[2*i+1]+=x*g[3];}ad[h]+=inc;if(ad[h]>=16777216)ad[h]-=16777216;}}
    fwrite(&P[0],4,P.size(),b);memcpy(prev,q,256);}
}
