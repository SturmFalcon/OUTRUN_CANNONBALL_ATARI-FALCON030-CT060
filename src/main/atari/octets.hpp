#pragma once
/***************************************************************************
    [EXPÉRIMENTAL, -DOCTETS, needs ECR256 and CIELFIXE] The picture is composed in bytes.

    With ECR256 alone the engine still draws 16-bit colour indices, and the conversion looks up the
    pen (screen colour number) of every pixel. Here the layers draw pens straight away, in g_px8,
    one byte per pixel: half the memory traffic in every layer, nothing to look up at the end.

    An index gets its pen when something is about to be drawn with it (PEN). Things kept from one
    picture to the next (tiles, scaled sprites) remember g_pal_ver of their palette: it changes when
    one of its indices loses the pen it had. A pen's colour never changes while it may be seen.
    Shadows: g_dark[pen] = the pen of the same colour in the shade.

    Copyright (c) port authors. See license.txt for more details.
***************************************************************************/
#include <stdint.h>
#include "atari/video256.hpp"

enum { NO_PEN = 255, PX8_SIZE = 320 * 224 };
extern uint8_t* g_px8;                          // the picture
extern uint8_t* g_fond8;                        // the background alone (video.cpp)
extern uint8_t  g_pen[E256_ENTRIES];
extern uint8_t  g_dark[256];
extern uint32_t g_pen_pic[256], g_pen_now;      // picture a pen was last asked for in; this picture
extern uint32_t g_pal_ver[E256_ENTRIES / 8];
extern uint32_t g_back_ver;                     // changes when a colour of the background does

uint8_t e256_need(uint32_t entry);
uint8_t e256_shade(uint8_t pen);
void    e256_shade_of(uint16_t rgb, uint16_t shaded);   // the engine's palette: a colour and its shaded one
void    e256_picture();                         // a picture is about to be drawn in g_px8
void    e256_rows_ready(int y0, int y1);        // before e256_row8() for these rows
extern void (*g_picture_rows)(int y0, int y1);  // not 0: draws rows of the picture that is to be shown, from
                                                // top to bottom, multiples of 8 (video.cpp, -DBANDES8=n)
void    e256_fond_drawn();                      // g_fond8 has changed
void    octets_tiles_changed();                 // hwtiles.cpp: the tile patterns were changed

static inline uint8_t PEN(uint32_t e)
{
    uint8_t p = g_pen[e];
    if (p == NO_PEN) p = e256_need(e);
    g_pen_pic[p] = g_pen_now;
    return p;
}

static inline uint8_t DARK(uint8_t p)
{
    const uint8_t q = g_dark[p];
    return q != NO_PEN ? q : e256_shade(p);
}

typedef uint32_t __attribute__((may_alias)) long8;

static inline void fill8(uint8_t* d, uint8_t pen, int n)
{
    uint32_t c = pen; c |= c << 8; c |= c << 16;
    while (n > 0 && ((unsigned long)d & 3)) { *d++ = pen; n--; }
    for (int k = n >> 4; k > 0; k--) { long8* l = (long8*)d; l[0] = c; l[1] = c; l[2] = c; l[3] = c; d += 16; }
    for (int k = (n & 15) >> 2; k > 0; k--) { *(long8*)d = c; d += 4; }
    for (n &= 3; n > 0; n--) *d++ = pen;
}
