#!/usr/bin/env python3
"""simule.py : le vrai code de src/main/atari/vsync.cpp (-DFAISCEAU) avec une horloge et un faisceau simules.
Chaque ligne ecrite dans l'ecran affiche doit l'etre apres son passage et avant le suivant."""
import re,subprocess,sys,os,tempfile
ici=os.path.dirname(os.path.abspath(__file__)); src=os.path.join(ici,'../../../src/main/atari')
s=open(src+'/vsync.cpp').read()
s=s.replace('#include <mint/osbind.h>','').replace('#include "atari/vsync.hpp"','#include "vsync.hpp"')
i=s.index('    volatile uint32_t* hz200 = (volatile uint32_t*)0x4BA;\n    volatile uint8_t* tcdr'); j=s.index('}\n',s.index('return h1 * 192',i))
s=s[:i]+'    return sim_fine();\n'+s[j:]
s=re.sub(r'\*\(volatile uint(8|32)_t\*\)0x[0-9A-Fa-f]+L = [^;]*;',';',s)
s=re.sub(r'static long install_super.*?bool vsync_installed\(\)[^\n]*\n','',s,flags=re.S)
s=re.sub(r'static volatile uint32_t m_vbls.*?(?=void vsync_queue)','',s,flags=re.S)
s='#include <cstdint>\nstatic uint32_t sim_fine();\n'+s+r'''
#include <cstdio>
#include <cstdlib>
static double now=0, next_vbl=0, T=16683, phase=0, isr=0; // us
static double rnd(){return rand()/(double)RAND_MAX;}
static bool in_vbl=false;
static void run(double us){ now+=us; while(!in_vbl&&now>=next_vbl+isr){ const double fin=now; now=next_vbl+isr; in_vbl=true; vsync_vbl(); in_vbl=false; now=fin; next_vbl+=T; isr=rnd()<.1?rnd()*300:0; } }
static uint32_t sim_fine(){ if(!in_vbl) run(1.5); return (uint32_t)(now/26.0416667); }
// passage du faisceau sur la ligne r : [vbl+phase+(8+r)*63.56, +63.56]
static bool ok(double t0,double t1,int r){ double b=phase+(8+r)*63.56; double k=(t0-b-63.56)/T; long f=(long)(k<0?k-1:k); return t1< (f+1)*T+b; }
static void repos(){ run(rnd()<.05?900*rnd():40); }
int main(){ int tot=0,bad=0; g_vsync_idle=repos;
 for(int conf=0;conf<48;conf++){ srand(conf+1); phase=(conf%4)*1430/3.; const double moy=6000+1000*(conf/4%6), conv=conf/24?9000:5000; 
  now=0; g_vbl=0; next_vbl=0; pend=false; g_beam_on=false; work=200*16; g_beam_pics=g_beam_missed=g_beam_torn=g_beam_stalls=0; uint32_t S=1; int good=0,wanted=60; uint32_t missed=0; int b=0; double wait=0; int late=0; run(1);
  for(int p=0;p<6000;p++){ while((int32_t)(g_vbl-S)<0) repos(); if((int32_t)(g_vbl-S)>36) S=g_vbl; double q=moy*(.8+.4*rnd()); if(rnd()<.01) q+=6000*rnd(); run(1400+q); S+=1; if((int32_t)(g_vbl-S)>=1){late++;continue;}
   g_present_vbl=S+1; g_beam_vbl=S; g_beam_waited=0; if(missed!=g_beam_missed){good=0;if(wanted<1920)wanted*=2;} else if(!g_beam_on){good=g_beam_in_time?good+1:0; if(good>=wanted) g_beam_on=true;} missed=g_beam_missed;
   const bool in=beam_start(); double c=conv*(.7+.6*rnd()); double w[28],sw=0; for(int i=0;i<28;i++) sw+=w[i]=rnd()+.1;
   for(int r=0;r<224;r+=8){ if(in) beam_row(r); const double t0=now; run(c*w[r/8]/sw); if(in){ tot++; for(int x=r;x<r+8;x++) if(!ok(t0,now,x)){bad++; b++; break;} } }
   if(in) beam_end(); else vsync_queue((void*)1,g_present_vbl,g_vsync_idle); wait+=g_beam_waited*26.04; }
  if(conf%4==0||b) printf("calcul %5.0f us conversion %4.0f vbl->faisceau %4.0f : directes %5u/6000 ratees %3u images sautees %d attente moy %4.0f us arrets %u dechirures reelles %d, vues par le jeu %u\n",moy+1400,conv,phase,g_beam_pics,g_beam_missed,late,wait/6000,g_beam_stalls,b,g_beam_torn); }
 printf("total : %d tranches ecrites dans l'ecran affiche, %d dechirees\n",tot,bad); return bad!=0; }
'''
d=tempfile.mkdtemp(); open(d+'/s.cpp','w').write(s)
subprocess.check_call(['g++','-O1','-w','-fpermissive','-std=gnu++11','-DFAISCEAU','-DECRANS6','-I',src,'-I',src+'/..',d+'/s.cpp','-o',d+'/s'])
sys.exit(subprocess.call([d+'/s'],timeout=100))
