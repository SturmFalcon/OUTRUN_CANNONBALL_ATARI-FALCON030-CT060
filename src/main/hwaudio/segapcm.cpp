/***************************************************************************
    Sega 8-Bit PCM Driver.
    
    This driver is based upon the MAME source code, with some minor 
    modifications to integrate it into the Cannonball framework.

    Note, that I've altered this driver to output at a fixed 44,100Hz.
    This is to avoid the need for downsampling.  
    
    See http://mamedev.org/source/docs/license.txt for more details.
***************************************************************************/

/**
 * RAM DESCRIPTION ===============
 * 
 * 0x00 - 0x07, 0x80 - 0x87 : CHANNEL #1  
 * 0x08 - 0x0F, 0x88 - 0x8F : CHANNEL #2
 * 0x10 - 0x17, 0x90 - 0x97 : CHANNEL #3  
 * 0x18 - 0x1F, 0x98 - 0x9F : CHANNEL #4
 * 0x20 - 0x27, 0xA0 - 0xA7 : CHANNEL #5  
 * 0x28 - 0x2F, 0xA8 - 0xAF : CHANNEL #6
 * 0x30 - 0x37, 0xB0 - 0xB7 : CHANNEL #7  
 * 0x38 - 0x3F, 0xB8 - 0xBF : CHANNEL #8
 * 0x40 - 0x47, 0xC0 - 0xC7 : CHANNEL #9  
 * 0x48 - 0x4F, 0xC8 - 0xCF : CHANNEL #10
 * 0x50 - 0x57, 0xD0 - 0xD7 : CHANNEL #11 
 * 0x58 - 0x5F, 0xD8 - 0xDF : CHANNEL #12
 * 0x60 - 0x67, 0xE0 - 0xE7 : CHANNEL #13 
 * 0x68 - 0x6F, 0xE8 - 0xEF : CHANNEL #14
 * 0x70 - 0x77, 0xF0 - 0xF7 : CHANNEL #15 
 * 0x78 - 0x7F, 0xF8 - 0xFF : CHANNEL #16
 * 
 * 
 * CHANNEL DESCRIPTION ===================
 * 
 * OFFS | BITS     | DESCRIPTION 
 * -----+----------+---------------------------------
 * 0x00 | -------- | (unknown) 
 * 0x01 | -------- | (unknown) 
 * 0x02 | vvvvvvvv | Volume LEFT 
 * 0x03 | vvvvvvvv | Volume RIGHT 
 * 0x04 | aaaaaaaa | Wave Start Address LOW 8 bits 
 * 0x05 | aaaaaaaa | Wave Start Address HIGH 8 bits 
 * 0x06 | eeeeeeee | Wave End Address HIGH 8 bits 
 * 0x07 | dddddddd | Delta (pitch) 
 * 0x80 | -------- | (unknown) 
 * 0x81 | -------- | (unknown) 
 * 0x82 | -------- | (unknown)
 * 0x83 | -------- | (unknown) 
 * 0x84 | llllllll | Wave Loop Address LOW 8 bits
 * 0x85 | llllllll | Wave Loop Address HIGH 8 bits 
 * 0x86 | ------la | Flags: a = active (0 = active,  1 = inactive) 
 *      |          |        l = loop   (0 = enabled, 1 = disabled)
 * 
 */

#include "hwaudio/segapcm.hpp"
#ifdef PLATFORM_ATARI
#include <cstring>
#include <cstdio>
#include <cstdlib>
#ifdef PCMFIN
#include <cmath>
#include "frontend/config.hpp"
#endif
#include "atari/options.hpp"
#include "stdint.hpp"   // PERF_NOW/PERF_PRINTF (Test aid: -DPERF_PRINT, see below)
struct PcmCh
{
    const uint8_t* rom;  int16_t* buf;  uint32_t count, addr, loop, end, inc, lvol, rvol, oneshot;
    int16_t* tab;  uint32_t stopped;
};
extern "C" uint32_t atari_pcm_channel(PcmCh* c);
#ifdef SNDDSP
extern "C" void atari_pcm_run32(const uint8_t* rom, int32_t* buf, uint32_t addr, uint32_t inc, int32_t vol, uint32_t count);
#endif
#endif

SegaPCM::SegaPCM(uint32_t clock, RomLoader* rom, uint8_t* ram, int32_t bank)
{
    this->ram = ram;
    pcm_rom = rom->rom;  
    low = new uint8_t[16];
    max_addr = rom->length;
    bankshift = bank & 0xFF;
    rgnmask = max_addr - 1;

    int32_t mask = bank >> 16;
    if (mask == 0)
        mask = BANK_MASK7 >> 16;

    int32_t rom_mask;
    for (rom_mask = 1; rom_mask < max_addr; rom_mask *= 2);
    rom_mask--;

    bankmask = mask & (rom_mask >> bankshift);

    for (int32_t i = 0; i < 0x100; i++)
        ram[i] = 0xff;
#ifdef PCMFIN
    fine_rom = 0;
    if (!atari_opt.pcm_raw) init_fine();
#endif
}

#ifdef PCMFIN
// The drums are played at 12292 Hz (16390 with sound_rate=16400) from samples made for
// 12-24 kHz: taking the nearest sample (as the arcade chip does at 31 kHz) folds their treble back into hiss. The samples are
// therefore brought here, once, to 4 times their rate through a low-pass filter; playing them
// still takes the nearest one, so it costs nothing more.
#define FINE_TAPS 16
#define FINE_BYTE(s) ((s) < 0 ? 0 : (s) > 0xfffff ? 255 : (s) >> 12)
#define FINE_MIN_DELTA 96       // slower samples (engine, crowd...) are played as before
void SegaPCM::init_fine()
{
    fine_rom = (uint8_t*)malloc(max_addr * 4);
    if (!fine_rom) return;
    const bool high = config.sound.rate > 14000;
    const uint32_t in_size = 0x10000 + FINE_TAPS;
    uint8_t* const in = (uint8_t*)malloc(in_size);
    if (!in) { free(fine_rom); fine_rom = 0; return; }
    uint8_t* out = fine_rom;
    for (int32_t base = 0; base < max_addr; base += 0x10000)    // one bank = one sample ROM
    {
        memset(in, 0x80, in_size);
        memcpy(in + FINE_TAPS / 2 - 1, pcm_rom + base, 0x10000);
        int32_t same = 0;                                       // equal samples in a row
        for (int32_t i = 0; i < 0x10000; i++)
        {
            const uint8_t* const p = in + i;
            same = p[15] == p[14] ? same + 1 : 0;
            if (same >= FINE_TAPS - 1)                          // silence, empty ROM
            {
                out[0] = out[1] = out[2] = out[3] = p[0];
                out += 4;
                continue;
            }
            // One line per new sample; the 16 coefficients of each add up to 4096.
            int32_t s;
            if (high)                                           // (the same, up to about 7.6 kHz)
            {
                s = 2048 + 18 * p[0] - 41 * p[1] + 72 * p[2] - 101 * p[3] + 112 * p[4] - 74 * p[5] - 122 * p[6] + 3684 * p[7]
                        + 833 * p[8] - 467 * p[9] + 302 * p[10] - 189 * p[11] + 107 * p[12] - 53 * p[13] + 20 * p[14] - 5 * p[15];
                *out++ = FINE_BYTE(s);
                s = 2048 + 9 * p[0] - 15 * p[1] + 13 * p[2] + 11 * p[3] - 83 * p[4] + 246 * p[5] - 656 * p[6] + 3055 * p[7]
                        + 2000 * p[8] - 730 * p[9] + 374 * p[10] - 193 * p[11] + 90 * p[12] - 34 * p[13] + 9 * p[14];
                *out++ = FINE_BYTE(s);
                s = 2048 + 9 * p[1] - 34 * p[2] + 90 * p[3] - 193 * p[4] + 374 * p[5] - 730 * p[6] + 2000 * p[7] + 3055 * p[8]
                        - 656 * p[9] + 246 * p[10] - 83 * p[11] + 11 * p[12] + 13 * p[13] - 15 * p[14] + 9 * p[15];
                *out++ = FINE_BYTE(s);
                s = 2048 - 5 * p[0] + 20 * p[1] - 53 * p[2] + 107 * p[3] - 189 * p[4] + 302 * p[5] - 467 * p[6] + 833 * p[7]
                        + 3684 * p[8] - 122 * p[9] - 74 * p[10] + 112 * p[11] - 101 * p[12] + 72 * p[13] - 41 * p[14] + 18 * p[15];
                *out++ = FINE_BYTE(s);
                continue;
            }
            s = 2048 + p[0] + 41 * p[1] - 96 * p[2] + 61 * p[3] + 168 * p[4] - 530 * p[5] + 689 * p[6] + 2829 * p[7]
                    + 1365 * p[8] - 517 * p[9] + 14 * p[10] + 159 * p[11] - 112 * p[12] + 22 * p[13] + 17 * p[14] - 15 * p[15];
            *out++ = FINE_BYTE(s);
            s = 2048 - 10 * p[0] + 44 * p[1] - 58 * p[2] - 30 * p[3] + 241 * p[4] - 400 * p[5] + 105 * p[6] + 2542 * p[7]
                    + 2022 * p[8] - 309 * p[9] - 194 * p[10] + 231 * p[11] - 91 * p[12] - 14 * p[13] + 33 * p[14] - 16 * p[15];
            *out++ = FINE_BYTE(s);
            s = 2048 - 16 * p[0] + 33 * p[1] - 14 * p[2] - 91 * p[3] + 231 * p[4] - 194 * p[5] - 309 * p[6] + 2022 * p[7]
                    + 2542 * p[8] + 105 * p[9] - 400 * p[10] + 241 * p[11] - 30 * p[12] - 58 * p[13] + 44 * p[14] - 10 * p[15];
            *out++ = FINE_BYTE(s);
            s = 2048 - 15 * p[0] + 17 * p[1] + 22 * p[2] - 112 * p[3] + 159 * p[4] + 14 * p[5] - 517 * p[6] + 1365 * p[7]
                    + 2829 * p[8] + 689 * p[9] - 530 * p[10] + 168 * p[11] + 61 * p[12] - 96 * p[13] + 41 * p[14] + p[15];
            *out++ = FINE_BYTE(s);
        }
    }
    free(in);
    if (atari_opt.engine_soft) soften_engine();
}

// The car engine sample (bank 1, a loop of ENGINE_LEN samples, heard all the time) carries a loud
// hiss, as on the arcade machine: engine_soft=1 keeps it only up to about 2 kHz.
#define ENGINE_ROM 0x10000
#define ENGINE_LEN 0x700
void SegaPCM::soften_engine()
{
    enum { HALF = 40, TAPS = 2 * HALF };
    if (max_addr < ENGINE_ROM + 0x10000) return;
    const uint8_t* const in = pcm_rom + ENGINE_ROM;
    for (int ph = 0; ph < 4; ph++)
    {
        int32_t coef[TAPS];
        double w[TAPS], sum = 0;
        for (int t = 0; t < TAPS; t++)
        {
            const double q = t - HALF + 1 - (ph + 0.5) / 4;
            w[t] = std::sin(2 * M_PI * 0.1 * q) / q * (0.54 + 0.46 * std::cos(M_PI * q / (HALF + 1)));
            sum += w[t];
        }
        for (int t = 0; t < TAPS; t++) coef[t] = (int32_t)std::floor(w[t] / sum * 65536 + 0.5);
        for (int i = 0; i < ENGINE_LEN; i++)
        {
            int32_t s = 32768;
            int k = i - HALF + 1;
            if (k < 0) k += ENGINE_LEN;
            for (int t = 0; t < TAPS; t++)
            {
                s += coef[t] * (in[k] - 0x80);
                if (++k == ENGINE_LEN) k = 0;
            }
            s = (s >> 16) + 0x80;
            fine_rom[(ENGINE_ROM + i) * 4 + ph] = s < 0 ? 0 : s > 255 ? 255 : s;
        }
    }
}
#endif

SegaPCM::~SegaPCM()
{
    delete[] low;
#ifdef PCMFIN
    free(fine_rom);
#endif
}

void SegaPCM::init(int32_t rate, int32_t fps)
{
    this->sample_freq = rate;
    downsample = (32000.0 / (double) rate);
    for (int i = 0; i < 256; i++) inc_tab[i] = (int)((double)i * downsample);
    SoundChip::init(STEREO, rate, fps);
}

void SegaPCM::stream_update()
{
    SoundChip::clear_buffer();

#ifdef PERF_PRINT
    // Test aid: accumulated below, printed every 50 calls to this function - see the
    // atari_pcm_channel() call further down.
    static uint32_t pcm_sum = 0, pcm_calls = 0, pcm_updates = 0;
    pcm_updates++;
#endif

    // loop over channels
    for (int ch = 0; ch < 16; ch++)
    {
        uint8_t *regs = ram + 8 * ch;

        // only process active channels
        if ((regs[0x86] & 1) == 0) 
        {             
            uint8_t *rom  = pcm_rom + ((regs[0x86] & bankmask) << bankshift);

            uint32_t addr = (regs[0x85] << 16) | (regs[0x84] << 8) | low[ch];
            uint32_t loop = (regs[0x05] << 16) | (regs[0x04] << 8);
            uint8_t end   =  regs[0x06] + 1;

            uint32_t i;

#ifdef PLATFORM_ATARI
            // Fast path (pcm_asm.S): the sample index is addr >> 8 (0..0xFFFF) when rgnmask covers 16 bits.
#ifdef PCMCHECK
            const bool fast = (rgnmask & 0xFFFF) == 0xFFFF && frame_size > 0 && buffer_size <= 4096;
#else
            const bool fast = (rgnmask & 0xFFFF) == 0xFFFF && frame_size > 0 && frame_size <= 65536;
#endif
#ifdef PCMCHECK
            static int16_t saved[4096], fbuf[4096];
            static int bad = 0, n = 0;
            const uint32_t addr0 = addr;
            const uint8_t r86 = regs[0x86];
            uint32_t fa = 0;
            uint8_t fr86 = 0;
            if (fast)
                memcpy(saved, get_buffer(), buffer_size * 2);
#endif
            if (fast)
            {
                PcmCh c;
                c.rom = rom;  c.buf = get_buffer();  c.count = frame_size;  c.addr = addr;  c.loop = loop;
                c.end = end;  c.inc = inc_tab[regs[7]];  c.lvol = regs[2];  c.rvol = regs[3];
                c.oneshot = (regs[0x86] & 2) ? 1 : 0;  c.tab = pcm_tab;  c.stopped = 0;
                // Test aid (-DPERF_PRINT): per-channel cost of one atari_pcm_channel() call
                // (frame_size samples), averaged over the active channels seen in 50 calls to
                // stream_update(). Used to estimate whether a software .mod mixer (4+ channels
                // of the same kind of PCM mixing) would fit in the CPU budget - see README_ATARI.md.
#ifdef PERF_PRINT
                uint32_t pcm_t0 = PERF_NOW();
#endif
                addr = atari_pcm_channel(&c);
#ifdef PERF_PRINT
                pcm_sum += PERF_NOW() - pcm_t0;
                pcm_calls++;
#endif
                if (c.stopped) regs[0x86] |= 1;
#ifdef PCMCHECK
                fa = addr;  fr86 = regs[0x86];
                memcpy(fbuf, get_buffer(), buffer_size * 2);
                memcpy(get_buffer(), saved, buffer_size * 2);
                addr = addr0;  regs[0x86] = r86;
#endif
            }
#ifndef PCMCHECK
            if (!fast)      // (with -DPCMCHECK the original loop always runs, to compare with the fast one)
#endif
#endif
            // loop over samples on this channel
            for (i = 0; i < frame_size; i++) 
            {
                int8_t v = 0;

                // handle looping if we've hit the end
                if ((addr >> 16) == end) 
                {
                    if ((regs[0x86] & 2) == 0) 
                    {
                        addr = loop;
                    } 
                    else 
                    {
                        regs[0x86] |= 1;
                        break;
                    }
                }

                // fetch the sample
                v = rom[(addr >> 8) & rgnmask] - 0x80;

                // apply panning
                write_buffer(LEFT,  i, read_buffer(LEFT,  i) + (v * regs[2]));
                write_buffer(RIGHT, i, read_buffer(RIGHT, i) + (v * regs[3]));

                // Advance.
                // Cannonball Change: Output at a fixed 44,100Hz. 
                addr = (addr + inc_tab[regs[7]]) & 0xffffff;
            }

#if defined(PLATFORM_ATARI) && defined(PCMCHECK)
            if (fast)
            {
                if (fa != addr || fr86 != regs[0x86] || memcmp(fbuf, get_buffer(), buffer_size * 2) != 0) bad++;
                if (++n % 500 == 0) printf("PCMCHECK n=%d bad=%d%c%c", n, bad, 13, 10);
            }
#endif
            // store back the updated address and info
            regs[0x84] = addr >> 8;
            regs[0x85] = addr >> 16;
            low[ch] = regs[0x86] & 1 ? 0 : addr;
        }
    }

#ifdef PERF_PRINT
    if (pcm_updates == 50)
    {
        PERF_PRINTF("PCMCH50 calls=%lu sum=%lu avg_x100=%lu frame=%d (200Hz ticks, /100 tick)\r\n",
                     (unsigned long)pcm_calls, (unsigned long)pcm_sum,
                     (unsigned long)(pcm_calls ? (pcm_sum * 100) / pcm_calls : 0), (int)frame_size);
        fflush(stdout);
        // Test aid (-DPCM_MEASURE_FILE): a host stdout redirected from Hatari did not reliably
        // receive this program's Cconws-routed console output while it kept running (confirmed this
        // session - fflush() did not help). Append the same measurement to a plain file on the
        // mounted GEMDOS drive instead: fclose() forces a real GEMDOS Fwrite/Fclose, so the line is
        // visible on the host filesystem immediately, no need to stop the emulator to read it.
#ifdef PCM_MEASURE_FILE
        {
            FILE* lf = fopen("PCMLOG.TXT", "a");
            if (lf)
            {
                fprintf(lf, "PCMCH50 calls=%lu sum=%lu avg_x100=%lu frame=%d\r\n",
                        (unsigned long)pcm_calls, (unsigned long)pcm_sum,
                        (unsigned long)(pcm_calls ? (pcm_sum * 100) / pcm_calls : 0), (int)frame_size);
                fclose(lf);
            }
        }
#endif
        pcm_sum = pcm_calls = pcm_updates = 0;
    }
#endif
}

#ifdef SNDDSP
const int32_t* SegaPCM::stream_update32()
{
    int32_t* buf = (int32_t*)get_buffer();      // frame_size stereo frames = as many longs
    bool any = false;
    for (int ch = 0; ch < 16; ch++)
    {
        uint8_t* regs = ram + 8 * ch;
        if (regs[0x86] & 1) continue;
        if (!any) { SoundChip::clear_buffer(); any = true; }

        const uint8_t* rom = pcm_rom + ((regs[0x86] & bankmask) << bankshift);
        uint32_t addr = (regs[0x85] << 16) | (regs[0x84] << 8) | low[ch];
        const uint32_t loop = (regs[0x05] << 16) | (regs[0x04] << 8);
        const uint32_t end = (uint8_t)(regs[0x06] + 1);
        const uint32_t inc = inc_tab[regs[7]];
        const int32_t vol = ((int32_t)regs[2] << 16) + regs[3];
#ifdef PCMFIN
        const bool engine = atari_opt.engine_soft && rom == pcm_rom + ENGINE_ROM && !(regs[0x86] & 2) && regs[0x06] < (ENGINE_LEN >> 8);
        const uint8_t* const fine = fine_rom && (regs[7] >= FINE_MIN_DELTA || engine) && rom - pcm_rom < max_addr ? fine_rom + (rom - pcm_rom) * 4 : 0;
#endif

        // The channel is played in runs without any test inside: up to the end bank, or up to
        // where the 24-bit address wraps.
        uint32_t n = frame_size;
        int32_t* p = buf;
        while (n)
        {
            if ((addr >> 16) == end)
            {
                if (regs[0x86] & 2) { regs[0x86] |= 1; break; }
                addr = loop;     // (the sample at the loop address is played even in the end bank)
            }
            uint32_t run = 1;
            if ((addr >> 16) != end)
            {
                const uint32_t stop = (addr >> 16) < end ? end << 16 : 0x1000000;
                const uint32_t left = stop - addr;
                if (inc * n <= left) run = n;
                else run = (left + inc - 1) / inc;
            }
#ifdef PCMFIN
            if (fine) atari_pcm_run32(fine, p, addr << 2, inc << 2, vol, run);
            else
#endif
            atari_pcm_run32(rom, p, addr, inc, vol, run);
            addr = (addr + inc * run) & 0xffffff;
            p += run;
            n -= run;
        }
        regs[0x84] = addr >> 8;
        regs[0x85] = addr >> 16;
        low[ch] = regs[0x86] & 1 ? 0 : addr;
    }
    return any ? buf : 0;
}
#endif
