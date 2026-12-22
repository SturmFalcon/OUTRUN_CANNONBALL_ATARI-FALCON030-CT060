// Rejoue ce que le 68060 envoie (sndhook.cpp) dans le coeur DSP de Hatari, sur sa propre horloge.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <algorithm>
#include <cstdint>
#include "dsp_core.h"
#include "dsp_cpu.h"
extern "C" { void DSP_SsiTransmit_SC1(void){} void DSP_SsiTransmit_SC2(uint32_t){} void DebugUI_Exceptions(int,long){} }
static void hi(int){}
#include "prog.h"
static double CLK=32.0e6, FR=25175000.0/256/8; static int MOT=32, POLL=533333;
static std::vector<int16_t> out; static uint64_t now,idle; static double nssi; static int slot; static int GA,GB;
static long hist[0x1000];
static void load(){ dsp_core_init(hi); dsp_core_reset(); const unsigned char*p=PROG; int n=NW; int i=0; auto w=[&](){int v=p[3*i]<<16|p[3*i+1]<<8|p[3*i+2];i++;return v;};
  while(i<n){int sp=w(),a=w(),c=w(); for(int k=0;k<c;k++){int v=w(); if(sp==0){ if(a+k<0x200) dsp_core.ramint[DSP_SPACE_P][a+k]=v; else dsp_core.ramext[a+k]=v;} else abort();}}
  dsp_core.pc=0; dsp_core.running=1; }
static void step(){ if(now>=nssi){ slot^=1; dsp_core_ssi_Receive_SC2(slot); dsp_core_ssi_Receive_SCK(); out.push_back((int16_t)dsp_core.ssi.transmit_value); nssi+=CLK/FR/2; }
  int pc=dsp_core.pc; dsp56k_execute_instruction(); now+=dsp_core.instr_cycle; if(pc>=GA&&pc<GB) idle+=dsp_core.instr_cycle; hist[pc&0xfff]+=dsp_core.instr_cycle; static uint32_t U=0; if(dsp_core.ramint[0][0x29]!=U){ U=dsp_core.ramint[0][0x29]; if(getenv("UND")) printf("manque %u t=%.1f ms wp %x r7 %x qr %x r6 %x\n",U,now/CLK*1e3,dsp_core.ramint[0][0x25],dsp_core.registers[DSP_REG_R0+7],dsp_core.ramint[0][0x27],dsp_core.registers[DSP_REG_R0+6]); } }
static void run(uint64_t t){ while(now<t) step(); }
static uint8_t isr(){ return dsp_core_read_host(CPU_HOST_ISR); }
static bool tx(uint32_t v){ uint64_t t0=now; while(!(isr()&2)){ step(); if(now-t0>CLK) {printf("TX bloque pc %x\n",dsp_core.pc);return false;} } run(now+MOT/2); dsp_core_write_host(5,v>>16);dsp_core_write_host(6,v>>8);dsp_core_write_host(7,v); run(now+MOT/2); return true; }
int main(int c,char**v){ // sim LOG GA GB [raw]
  FILE*f=fopen(v[1],"rb"); GA=strtol(v[2],0,16);GB=strtol(v[3],0,16); if(getenv("MOT"))MOT=atoi(getenv("MOT")); double fac=getenv("CLK")?atof(getenv("CLK")):32; CLK=fac*1e6; POLL=CLK/59.9;
  std::vector<int16_t> ref; uint32_t h[2]; auto be=[](uint32_t x){return __builtin_bswap32(x);}; bool on=false; long steps=0,late=0,mw=0; double mload=0,sl=0; uint64_t tp=0; long restarts=0; std::vector<double> loads; uint64_t la=0,lb=0; size_t start=0; 
  while(fread(h,4,2,f)==2){ uint32_t n=be(h[0]),fr=be(h[1]); std::vector<uint32_t> w(n); fread(w.data(),4,n,f); std::vector<int16_t> r(2*fr); fread(r.data(),2,2*fr,f);
    size_t i=0; for(size_t k=0;k<n;k++) if(be(w[k])==0xffffffff) i=k+1;
    if(i||!on){ if(!on||i){ load(); restarts++; on=true; ref.clear(); out.clear(); start=0; now=0; nssi=0; idle=0; slot=0; tp=0; if(!i){} 
        // tables : jusqu'a l'accuse
        size_t nt=1+1024+6656+152+2; for(size_t k=0;k<nt;k++) if(!tx(be(w[i+k])&0xffffff)) return 1; i+=nt; uint64_t t0=now; while(!(isr()&1)){step(); if(now-t0>CLK){puts("pas d'accuse");return 1;}}
        int a=dsp_core_read_host(5)<<16; a|=dsp_core_read_host(6)<<8; a|=dsp_core_read_host(7); if(a!=0xfa5e00){printf("accuse %x\n",a);return 1;} tp=now; la=lb=now; } }
    static long sent; if(i>100) sent=0;
    // attendre HF2 aux tops de 60 Hz
    for(;;){ tp+=POLL; if(now<tp) run(tp); if((isr()&8)&&(((isr()>>4)^sent)&1)==0) break; if(now-la>4*CLK){printf("jamais HF2 pc %x pas %ld\n",dsp_core.pc,steps);return 1;} }
    if(steps>3&&now>lb){ double l=((now-lb)-(double)idle)/CLK*1e3; loads.push_back(l);} if(getenv("LOURD")&&loads.size()&&loads.back()>atof(getenv("LOURD"))){ printf("lourd pas %ld %.1f ms:",steps-1,loads.back()); std::vector<std::pair<long,int>> z; for(int k=0;k<0x600;k+=16){long q=0;for(int j=0;j<16;j++)q+=hist[k+j]; z.push_back({q,k});} std::sort(z.rbegin(),z.rend()); for(int k=0;k<14;k++)printf(" %03x:%.1f",z[k].second,z[k].first/CLK*1e3); puts(""); } memset(hist,0,sizeof hist); idle=0; lb=now; la=now;
    for(;i<n;i++) if(!tx(be(w[i])&0xffffff)) return 1; if((long)n>mw&&n<8000)mw=n; steps++; sent++;
    for(auto x:r) ref.push_back((int16_t)__builtin_bswap16(x)); }
  run(now+CLK/4);
  // comparer
  size_t a=0,b=0; while(a<ref.size()&&!ref[a])a++; while(b<out.size()&&!out[b])b++; size_t pa=a&1; printf("decalage canaux %s\n",((a^b)&1)?"INVERSE":"ok"); size_t bad=0,first=0,cmp=0; int md=0;
  for(;a<ref.size()&&b<out.size();a++,b++,cmp++) if(ref[a]!=out[b]){ if(!bad++)first=cmp; int d=abs(ref[a]-out[b]); if(d>md)md=d; }
  uint32_t u=dsp_core.ramint[0][0x29]; double m=0,s=0; for(double l:loads){s+=l; if(l>m)m=l;} std::vector<double> t=loads; 
  printf("pas %ld redemarrages %ld mots max %ld ; compares %zu faux %zu (premier %zu, ecart %d) ; manques DSP %u ; calcul par pas (ms, 33,3 possibles) moy %.1f max %.1f\n",steps,restarts,mw,cmp,bad,first,md,u,s/loads.size(),m);
  if(getenv("HIST")){ long tot=0; for(long x:hist)tot+=x; for(int k=0;k<0x600;k+=8){long q=0; for(int j=0;j<8;j++)q+=hist[k+j]; if(q*200>tot) printf("%03x %.1f%%\n",k,100.0*q/tot);} }
  if(getenv("CH")){ int q=0; for(size_t k=0;k<loads.size();k++) if(loads[k]>30) q++; std::vector<double> z=loads; std::sort(z.begin(),z.end()); printf("p50 %.1f p90 %.1f p99 %.1f ; %d pas > 30 ms\n",z[z.size()/2],z[z.size()*9/10],z[z.size()*99/100],q);} if(c>4){FILE*o=fopen(v[4],"wb");fwrite(out.data(),2,out.size(),o);fclose(o);} }
