#include "atari/audio.hpp"
#include "atari/modplayer.hpp"
#include "directx/ffeedback.hpp"
void atari_fm_restart(){} void Audio::stop_audio(){} void Audio::start_audio(){} 
namespace forcefeedback { int set(int,int){return 0;} }
extern "C" void atari_pcm_channel(){}
