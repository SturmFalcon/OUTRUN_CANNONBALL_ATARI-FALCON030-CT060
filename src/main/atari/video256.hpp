#pragma once
/***************************************************************************
    [EXPÉRIMENTAL, -DECR256] The Falcon's 256-colour screen for the 68060.

    The game never shows more than about 150 colours at once (measured: 152 over 8700
    pictures), so the same picture, colour for colour, fits 8 bitplanes: half the
    bytes of the 16-bit mode in ST-RAM, and half the memory cycles for the Videl.
    The engine still draws 16-bit colour indices; only the last step changes.

    VGA only: elsewhere e256_init() says no and the 16-bit screen is used.
***************************************************************************/
#include "../stdint.hpp"

bool e256_init(const uint16_t* rgb565, int stride, int lines);  // after the 320x240 16-bit mode is set
void e256_quit();                                               // before the old mode is put back
extern bool g_e256;                                             // in use

void e256_colour(uint32_t entry, uint16_t rgb);                 // the engine changed a palette entry
// Extra entries, for what is drawn over the game's picture.
enum { E256_BLACK = 0x2000, E256_WHITE = 0x2001, E256_YELLOW = 0x2002, E256_ENTRIES = 0x2010 };

void e256_begin(int buffer, uint8_t* screen);                   // picture -> screen: first, ...
void e256_forget(int buffer);                                   // (its content is unknown)
// ... then every row (cols: the 16-pixel columns that may have changed), ...
void e256_row(const uint16_t* px, int row, uint32_t cols);
#ifdef OCTETS
void e256_row8(const uint8_t* px, int row, uint32_t cols);      // the same with pens (octets.hpp)
uint16_t e256_rgb(uint8_t pen);
bool e256_check8(const uint8_t* px, int row, const uint8_t* screen);
#endif
#ifdef BANDEPAL
// [-DBANDEPAL] The stripes of the road by the colours, see octets.inc.
extern int  g_e256_side;                                        // which of its two colours a pen shows in the picture being drawn
int  e256_side_for(const uint8_t* stripe);                      // chooses it: stripe[row] = 0, 1 or 2 (no road)
int  e256_target();                                             // video_falcon.cpp: the screen that will receive the picture
void e256_shown(int side);                                      // from the VBL routine: a screen drawn that way appears
#endif
void e256_end();                                                // ... last

void e256_idle();           // while the game waits: sorts the colours out ahead of need
void e256_vbl();            // from the VBL routine: loads the colours the next pictures need
extern uint32_t g_e256_gc, g_e256_short, g_e256_pens, g_e256_groups;   // test aid
bool e256_check(const uint16_t* px, int row, const uint8_t* screen);   // test aid: the row shows exactly px
