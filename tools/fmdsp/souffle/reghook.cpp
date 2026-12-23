#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#define private public
#include "hwaudio/segapcm.hpp"
#include "hwaudio/ym2151.hpp"
#include "engine/audio/osoundint.hpp"
#include "engine/audio/osound.hpp"
#include "atari/fmdsp.hpp"
#undef private
uint8_t sim_icr; int16_t sim_rx16=(int16_t)0x5e00; int g_snd_forced=-1;
void sim_tx(uint32_t){} void atari_fm_restart(){}
static FILE*f; static long steps;
void reg_log(int r,int v){ if(f){ uint8_t b[2]={(uint8_t)r,(uint8_t)v}; fwrite(b,1,2,f);} }   // r!=0xff
void snd_step(){
  if(!osoundint.ym||!osoundint.pcm) return;
  if(!f){ f=fopen(getenv("SNDLOG"),"wb"); }
  if(g_snd_forced>=0){ osoundint.has_booted=true; osoundint.add_to_queue(g_snd_forced); g_snd_forced=-1; }
  osoundint.tick(); SegaPCM*p=osoundint.pcm;
  uint8_t e[2]={0xff,0xff}; fwrite(e,1,2,f); fwrite(p->ram,1,256,f);      // PCM registers before the render
  p->stream_update(); osoundint.ym->stream_update();
  fwrite(p->ram,1,256,f); steps++;                                        // and after, for the driver's reads
}
void snd_fin(){ printf("pas %ld\n",steps); if(f) fclose(f); }
