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
static bool horl=true; static void step(){ if(!horl) nssi=now; else if(now>=nssi){ slot^=1; dsp_core_ssi_Receive_SC2(slot); dsp_core_ssi_Receive_SCK(); out.push_back((int16_t)dsp_core.ssi.transmit_value); nssi+=CLK/FR/2; }
  int pc=dsp_core.pc; dsp56k_execute_instruction(); now+=dsp_core.instr_cycle; if(pc>=GA&&pc<GB) idle+=dsp_core.instr_cycle; hist[pc&0xfff]+=dsp_core.instr_cycle; static uint32_t U=0; if(dsp_core.ramint[0][0x29]!=U){ U=dsp_core.ramint[0][0x29]; if(getenv("UND")) printf("manque %u t=%.1f ms wp %x r7 %x qr %x r6 %x\n",U,now/CLK*1e3,dsp_core.ramint[0][0x25],dsp_core.registers[DSP_REG_R0+7],dsp_core.ramint[0][0x27],dsp_core.registers[DSP_REG_R0+6]); } }
static void run(uint64_t t){ while(now<t) step(); }
static uint8_t isr(){ return dsp_core_read_host(CPU_HOST_ISR); }
static bool tx(uint32_t v){ uint64_t t0=now; while(!(isr()&2)){ step(); if(now-t0>CLK) {printf("TX bloque pc %x\n",dsp_core.pc);return false;} } run(now+MOT/2); dsp_core_write_host(5,v>>16);dsp_core_write_host(6,v>>8);dsp_core_write_host(7,v); run(now+MOT/2); return true; }

static void boot(const char*fn){ dsp_core_reset(); FILE*f=fopen(fn,"r"); unsigned v; while(fscanf(f,"%x",&v)==1){dsp_core_write_host(5,v>>16);dsp_core_write_host(6,v>>8);dsp_core_write_host(7,v);} fclose(f);}
static void trace(const char*t){ printf("%s\n",t); for(int k=0;k<60;k++){ printf("%x:%06x/sp%x/sr%x ",dsp_core.pc,dsp_core.pc<0x200?dsp_core.ramint[DSP_SPACE_P][dsp_core.pc]:dsp_core.ramext[dsp_core.pc],dsp_core.registers[DSP_REG_SP],dsp_core.registers[DSP_REG_SR]); step(); } puts(""); }

int main(int c,char**v){ dsp_core_init(hi); horl=false; load(); FILE*f=fopen(v[1],"rb"); uint32_t h[2];
 for(int a=0x3e00;a<0x4000;a++) dsp_core.ramext[a+0x4000]=0xABC000+a; 
 auto be=[](uint32_t x){return __builtin_bswap32(x);}; long st=0; bool first=true; int seen=0;
 auto chk=[&](const char*w){ for(int a=0x3e00;a<0x4000;a++) if(dsp_core.ramext[a+0x4000]!=0xABC000u+a){ if(seen++<12) printf("ecrase X:%x = %06x (%s, pas %ld, pc %x r6 %x r7 %x)\n",a,dsp_core.ramext[a+0x4000],w,st,dsp_core.pc,dsp_core.registers[DSP_REG_R0+6],dsp_core.registers[DSP_REG_R0+7]); dsp_core.ramext[a+0x4000]=0xABC000+a; } };
 long sent=0;
 while(fread(h,4,2,f)==2&&st<600){ uint32_t n=be(h[0]),fr=be(h[1]); std::vector<uint32_t> w(n); fread(w.data(),4,n,f); fseek(f,4*fr,SEEK_CUR); size_t i=0; for(size_t k=0;k<n;k++) if(be(w[k])==0xffffffff) i=k+1;
  if(first){ first=false; size_t nt=1+1024+6656+152+2; for(size_t k=0;k<nt;k++){ if(!tx(be(w[i+k])&0xffffff)) return 1; chk("tables");} i+=nt; while(!(isr()&1)) step(); for(int k=5;k<8;k++) dsp_core_read_host(k); run(now+CLK*.01); chk("prete"); horl=true; nssi=now; sent=0; }
  for(int q=0;q<100000&&!((isr()&8)&&(((isr()>>4)^sent)&1)==0);q++) run(now+3000);
  for(;i<n;i++) if(!tx(be(w[i])&0xffffff)) return 1; chk("pas"); st++; sent++; }
 printf("pas %ld, mots ecrases %d\n",st,seen); }
