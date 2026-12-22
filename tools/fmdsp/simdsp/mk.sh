cd /home/user/w/dsim; H=${1:-/home/user/outrun_cannonball_atari-falcon030-ct060/src/main/atari/snd_dsp_p56.h}
(cat $H; echo '#define PROG snd_dsp_p56'; echo '#define NW SND_DSP_P56_WORDS') > prog.h; g++ -O2 -w -Ist -I. sim.cpp dsp_cpu.o dsp_core.o dsp_disasm.o pf.o -o ${2:-sim}
