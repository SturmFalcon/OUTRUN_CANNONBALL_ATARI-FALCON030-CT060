#ifdef ECR256
void e256_idle();
#else
static void e256_idle() { }
#endif
// Banc QEMU-user : le moteur et le rendu de Cannonball, sans son ni machine Atari.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/mman.h>
#include <new>
#include <unistd.h>
#include "video.hpp"
#include "romloader.hpp"
#include "trackloader.hpp"
#include "main.hpp"
#include "engine/outrun.hpp"
#include "engine/oroad.hpp"
#include "engine/ostats.hpp"
#include "engine/omusic.hpp"
#include "engine/oinitengine.hpp"
#include "engine/ocrash.hpp"
#include "engine/oferrari.hpp"
#include "engine/otraffic.hpp"
#include "engine/oinputs.hpp"
#include "engine/audio/osoundint.hpp"
#include "frontend/config.hpp"
#include "atari/input.hpp"
#include "atari/options.hpp"
#include "atari/modplayer.hpp"
#include "atari/fmdsp.hpp"
#include "atari/vsync.hpp"
#include <mint/osbind.h>
#include <mint/falcon.h>
using namespace cannonball;
#ifdef SPRCACHE
#ifdef OCTETS
#define sprcache sprcache8
#endif
namespace sprcache { void idle(); extern uint32_t g_hit,g_built,g_direct,g_flush,g_peak; }
#endif

#ifdef ECR256
#include "atari/video256.hpp"
uint32_t g_sim_pal[256]; static uint16_t dec[320*240];
static const uint16_t* decode(const void*p){ const uint16_t*s=(const uint16_t*)p; if(!g_e256) return s; uint16_t pc[256]; for(int i=0;i<256;i++){uint32_t c=g_sim_pal[i]; pc[i]=((c>>27)&31)<<11|((c>>18)&63)<<5|((c>>3)&31);} for(int g=0;g<4800;g++,s+=8) for(int k=0;k<16;k++){int v=0; for(int b=0;b<8;b++) v|=((s[b]>>(15-k))&1)<<b; dec[g*16+k]=pc[v];} return dec; }
#else
#define decode(p) ((const uint16_t*)(p))
static uint32_t g_e256_gc,g_e256_short;
#endif

void* operator new(std::size_t n){ return calloc(1, n?n:1); }
void* operator new[](std::size_t n){ return calloc(1, n?n:1); }
void operator delete(void*p) noexcept { free(p);} void operator delete[](void*p) noexcept { free(p);}
void operator delete(void*p,std::size_t) noexcept { free(p);} void operator delete[](void*p,std::size_t) noexcept { free(p);}
int cannonball::state=STATE_INIT_GAME; double cannonball::frame_ms=0; int cannonball::frame=0; bool cannonball::tick_frame=true; int cannonball::fps_counter=0;
Audio cannonball::audio; bool pause_engine,g_take_screenshot,g_quit_confirm;
Audio::Audio(){} Audio::~Audio(){} void Audio::load_wav(const char*){} void Audio::clear_wav(){}
void Audio::init(){} 
void atari_sound_lock(){} void atari_sound_unlock(){}
static uint8_t* st_next=0; static const void* phys=0;
extern "C" {
long Mxalloc(long n,int mode){ if(mode==3) return (long)malloc(n); if(!st_next){ st_next=(uint8_t*)mmap((void*)0x50000000,0x400000,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0);} long r=(long)st_next; st_next+=(n+15)&~15; return r; }
void* Physbase(void){ return (void*)phys; } long VsetMode(int){return 0;} long VgetMonitor(void){return getenv("MON")?atoi(getenv("MON")):2;} long VgetSize(int){return 320*240*2;}
void VsetScreen(long,long p,short,short){ if(p!=-1) phys=(void*)p; }
void __attribute__((noinline)) m_deb(void){__asm__ volatile("nop");} void __attribute__((noinline)) m_compose(void){__asm__ volatile("nop");}
void __attribute__((noinline)) m_c2p(void){__asm__ volatile("nop");} void __attribute__((noinline)) m_fin(void){__asm__ volatile("nop");}
}
bool g_vsync_on=true; uint32_t g_present_vbl=0; void(*g_vsync_idle)()=0; volatile uint32_t g_vbl=0;
void vsync_queue(const void*b,uint32_t,void(*)()){ phys=b;
#ifdef ECR256
 e256_vbl();
#ifdef BANDEPAL
 e256_shown(g_e256_side);
#endif
#endif
}
#ifdef FAISCEAU
bool g_beam_on=true,g_beam_in_time=true; uint32_t g_beam_vbl,g_beam_waited,g_beam_pics,g_beam_missed,g_beam_torn,g_beam_stalls;
#ifdef SPRCACHE
bool beam_start(){ static int k=0; k++; static int at=getenv("ATT")?atoi(getenv("ATT")):30; for(int i=0;i<at;i++){ sprcache::idle(); e256_idle(); }
#ifdef ECR256
 e256_vbl();
#endif
 return k%200<170||!at; } void beam_row(int){} void beam_end(){}
#endif
#endif
Input input; Input::Input(){memset(this,0,sizeof *this);} Input::~Input(){}
bool Input::is_pressed(presses p){return keys[p];} bool Input::is_pressed_clear(presses p){bool r=keys[p];keys[p]=false;return r;} bool Input::has_pressed(presses p){return keys[p]&&!keys_old[p];}
static int conduite=0;
void Input::frame_done(){ memcpy(keys_old,keys,sizeof keys); int f=cannonball::frame; memset(keys,0,sizeof keys);
  keys[COIN]=(f%40)<3&&f<200; keys[START]=(f%40)>=20&&(f%40)<23; keys[ACCEL]=f>10;
  if(conduite==2) keys[RIGHT]=f>900&&(f%400)<90;
  if(conduite==1&&f>300){ int x=oinitengine.car_x_pos; int c=0; /* rester pres du centre */ if(x>40)keys[RIGHT]=false; (void)c; int e=oroad.car_x_bak; (void)e;
    if(x>60) keys[LEFT]=false,keys[RIGHT]=true; else if(x<-60) keys[LEFT]=true; } }
int main(int ac,char**av){ // h N0 N1 conduite pas [dump]
  int n0=atoi(av[1]),n1=atoi(av[2]); conduite=atoi(av[3]); int pas=atoi(av[4]); const char*d=ac>5?av[5]:0;
  config.load(); atari_load_options(getenv("INI")?getenv("INI"):"outrun.ini"); config.data.rom_path=ROMD "/"; config.data.res_path=RESD "/";
  if(conduite==2) config.engine.dip_traffic=3;
  if(!roms.load_revb_roms(config.sound.fix_samples)){puts("roms");return 1;}
  config.set_fps(config.video.fps); if(!video.init(&roms,&config.video)){puts("video");return 1;}
  omusic.load_widescreen_map(config.data.res_path);
  input.init(0,0,0,0,0,0,0);
  if(getenv("SANSTEMPS")) config.engine.freeze_timer=true;
  if(getenv("TOUT")) outrun.cannonball_mode=Outrun::MODE_CONT;
  FILE*fe=getenv("DUMPE")?fopen(getenv("DUMPE"),"wb"):0; int vue=0;
  uint32_t crc=0; int n=0;
  for(;;){ frame++; tick_frame=config.fps==60?(frame&1):true; 
    static bool lg=getenv("LOGIQUE")!=0; if(lg&&frame>n0+1&&frame%pas==1%pas){m_deb();m_compose();}
    if(tick_frame){oinputs.tick();oinputs.do_gear();}
    if(state==STATE_INIT_GAME){ outrun.init(); state=STATE_GAME; }
    else { outrun.tick(tick_frame); } if(tick_frame) input.frame_done();
    if(frame%pas) continue; if(lg&&frame>n0+1){m_c2p();m_fin();} if(frame>n1) break;
    if(getenv("SCR")){ static int o[4]; int v[4]; for(int i=0;i<4;i++) v[i]=video.read_text8(0xe90+(i>1?8:0)+(i&1)*2)*256+video.read_text8(0xe91+(i>1?8:0)+(i&1)*2); printf("S %d %d %d %d %d\n",frame,v[0]-o[0],v[1]-o[1],v[2]-o[2],v[3]-o[3]); for(int i=0;i<4;i++)o[i]=v[i]; }
    if(getenv("SAUTE")&&(frame/pas)%50>3) continue;
    if(getenv("PAUSE")){ pause_engine=(frame/20)%7==3; g_quit_confirm=(frame/20)%7==5; }
    if(getenv("MENU")){ extern int8_t g_text_dx[28]; extern int g_text_scroll_top,g_text_scroll_bot,g_text_scroll_y; const int k=(frame/pas)%64; const bool on=(frame/200)&1; for(int i=0;i<28;i++) g_text_dx[i]=on&&(i&1)?k-32:0; g_text_scroll_top=on&&k>20?5:-1; g_text_scroll_bot=on&&k>20?22:-1; g_text_scroll_y=on&&k>20?(k&7):0; }
    int m=frame>n0&&!lg&&!getenv("MIDLE"); static int ech=getenv("ECH")?atoi(getenv("ECH")):0; if(ech&&frame%ech!=7%ech) m=0; if(m) {m_deb(); m_compose();} video.prepare_frame(); if(m) m_c2p(); const uint16_t*px=video.pixels; video.render_frame(); if(m) m_fin();
    if(fe){ if(oroad.stage_lookup_off!=vue||frame%600==0){fprintf(stderr,"pas %d etape %d etat %d pos %lx\n",frame,(int)oroad.stage_lookup_off,(int)outrun.game_state,(unsigned long)oroad.road_pos>>16); vue=oroad.stage_lookup_off;}
      const int w=(frame/pas)%50; if(frame>300&&(w==0||w==3)){ const uint16_t*s=decode(phys); fwrite(px,2,320*224,fe); fwrite(s+8*320,2,320*224,fe);} }
#ifdef SPRCACHE
    { static int nb=getenv("REPOS")?atoi(getenv("REPOS")):400; static int mi=getenv("MIDLE")?atoi(getenv("MIDLE")):0; if(mi&&frame>n0){m_deb();m_compose();if(mi==2)m_c2p();} for(int i=0;i<nb;i++){ sprcache::idle(); e256_idle(); } if(mi&&frame>n0){m_c2p();m_fin();} }
#endif

    { static int df=getenv("DUMPF")?atoi(getenv("DUMPF")):-1; if(frame==df){ FILE*q=fopen(getenv("DUMPN"),"wb"); fwrite(decode(phys),2,320*240,q);
#ifdef OCTETS
 extern uint8_t* g_px8; fwrite(g_px8,1,320*224,q);
#endif
 fclose(q); fprintf(stderr,"pens gc %lu manques %lu\n",(unsigned long)g_e256_gc,(unsigned long)g_e256_short); _exit(0);} }
    if(m){ n++; const uint32_t*q=(const uint32_t*)px; const uint32_t*s=(const uint32_t*)decode(phys); for(int i=0;i<320*120;i++){crc^=s[i];crc=(crc<<5|crc>>27)*0x9E3779B1u;}
      if(getenv("CRCP")){ uint32_t c=0; for(int i=0;i<320*120;i++){c^=s[i];c=(c<<5|c>>27)*0x9E3779B1u;} printf("P %d %08lx gs %d\n",frame,(unsigned long)c,(int)outrun.game_state);}
      if(d){ static FILE*f=fopen(d,"wb"); 
#ifdef OCTETS
 extern uint8_t* g_px8; fwrite(g_px8,1,320*224,f);
#else
 fwrite(px,2,320*224,f); fwrite(phys,2,320*240,f);
#endif
} }
  }
  
#ifdef ECR256
  fprintf(stderr,"e256 collectes %lu manques %lu\n",(unsigned long)g_e256_gc,(unsigned long)g_e256_short);
#endif
#ifdef SPRCACHE
  { using namespace sprcache; fprintf(stderr,"sprites tenus %lu construits %lu directs %lu vidages %lu pic %lu Ko\n",(unsigned long)g_hit,(unsigned long)g_built,(unsigned long)g_direct,(unsigned long)g_flush,(unsigned long)g_peak/1024); }
#endif

  printf("images %d crc %08lx pos %lx x %d score %lu crash %d\n",n,(unsigned long)crc,(unsigned long)oroad.road_pos,oinitengine.car_x_pos,(unsigned long)ostats.score,ocrash.crash_state); fflush(stdout); _exit(0); }
void Input::init(int,int*,int*,const int,int*,bool*,int*){}
