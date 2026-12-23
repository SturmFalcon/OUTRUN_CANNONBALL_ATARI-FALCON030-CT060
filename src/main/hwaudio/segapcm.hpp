/***************************************************************************
    Sega 8-Bit PCM Driver
    
    This driver is based upon the MAME source code, with some minor 
    modifications to integrate it into the Cannonball framework.

    Note, that I've altered this driver to output at a fixed 44,100Hz.
    This is to avoid the need for downsampling.  
    
    See http://mamedev.org/source/docs/license.txt for more details.
***************************************************************************/

#pragma once

#include "stdint.hpp"
#include "romloader.hpp"
#include "hwaudio/soundchip.hpp"

class SegaPCM : public SoundChip
{
public:
    static const uint32_t BANK_256    = (11);
    static const uint32_t BANK_512    = (12);
    static const uint32_t BANK_12M    = (13);
    static const uint32_t BANK_MASK7  = (0x70 << 16);
    static const uint32_t BANK_MASKF  = (0xf0 << 16);
    static const uint32_t BANK_MASKF8 = (0xf8 << 16);

    SegaPCM(uint32_t clock, RomLoader* rom, uint8_t* ram, int32_t bank);
    ~SegaPCM();
    void init(int32_t rate, int32_t fps);
    void stream_update();
#ifdef SNDDSP
    // The same output as one long per frame, left * 65536 + right: one multiplication per
    // sample instead of two table look-ups. 0 when no channel plays.
    const int32_t* stream_update32();
#endif
#ifdef PCMFIN
    void init_fine();
    void soften_engine();
#endif

private:
    // PCM Chip Emulation
    uint8_t* ram;
    uint8_t* low;
    uint8_t* pcm_rom;
#ifdef PCMFIN
    uint8_t* fine_rom;    // the samples at 4 times their rate, low-passed (0 = not used)
#endif
    int32_t max_addr;
    int32_t bankshift;
    int32_t bankmask;
    int32_t rgnmask;

    double downsample;
    int16_t pcm_tab[512]; // scratch for atari_pcm_channel(): v*volume tables (left, right)
    int32_t inc_tab[256]; // (int)(regs[7] * downsample), precomputed: no floating point per sample
};