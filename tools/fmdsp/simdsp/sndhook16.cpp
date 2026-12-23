#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <cstdint>
#define private public
#include "hwaudio/segapcm.hpp"
#include "hwaudio/ym2151.hpp"

#include "engine/audio/osoundint.hpp"
#include "engine/audio/osound.hpp"
#include "atari/fmdsp.hpp"
#undef private
#include "roms.hpp"
uint8_t sim_icr; int16_t sim_rx16=(int16_t)0x5e00; static std::vector<uint32_t> W; static FILE*f; static long bad,steps,act;
void sim_tx(uint32_t v){ W.push_back(v&0xffffff); }
void atari_fm_restart(){ fmdsp.stop(); W.push_back(0xffffffff); fmdsp.start(); }
void snd_step(){
  if(!osoundint.ym||!osoundint.pcm) return;
  if(!f) f=fopen(getenv("SNDLOG"),"wb");
  extern int g_snd_forced; if(g_snd_forced>=0){ osoundint.has_booted=true; osoundint.add_to_queue(g_snd_forced); g_snd_forced=-1; }
  osoundint.tick();
  SegaPCM*p=osoundint.pcm; const int n=p->buffer_size/2;
  uint8_t r0[256],l0[16],r1[256],l1[16]; memcpy(r0,p->ram,256);memcpy(l0,p->low,16);
  p->stream_update(); static int16_t ref[8192]; memcpy(ref,p->get_buffer(),n*4); memcpy(r1,p->ram,256);memcpy(l1,p->low,16);
  memcpy(p->ram,r0,256);memcpy(p->low,l0,16);
  const int32_t*q=p->stream_update32();
  if(memcmp(r1,p->ram,256)||memcmp(l1,p->low,16)) bad++;
  bool pb=false; for(int i=0;i<n;i++){ int32_t s=q?q[i]:0; int16_t r=(int16_t)s,l=(int16_t)((s-r)>>16); if(l!=ref[2*i]||r!=ref[2*i+1]) pb=true; } if(pb) bad++;
  for(int i=0;i<n;i++){ int32_t s=q?q[i]:0; int16_t r=(int16_t)s; ref[2*i]=(int16_t)((s-r)>>16); ref[2*i+1]=r; }
  if(q) act++; steps++;
  osoundint.ym->stream_update(); const int16_t*y=osoundint.ym->get_buffer();
  fmdsp.play(n,q);
  uint32_t h[2]={(uint32_t)W.size(),(uint32_t)n}; fwrite(h,4,2,f); fwrite(W.data(),4,W.size(),f); W.clear();
  static int16_t o[8192]; for(int i=0;i<2*n;i++){ int v=(ref[i]&~15)+y[i]; o[i]=v>32767?32767:v<-32768?-32768:v; } fwrite(o,2,2*n,f);
}
void snd_fin(){ printf("SON pas %ld avec PCM %ld, PCM faux %ld\n",steps,act,bad); if(f) fclose(f); }
int g_snd_forced=-1;
