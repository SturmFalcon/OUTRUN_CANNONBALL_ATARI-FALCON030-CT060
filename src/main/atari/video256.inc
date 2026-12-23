/***************************************************************************
    [EXPÉRIMENTAL, -DECR256] 256-colour screen, see video256.hpp.

    A pen is one of the 256 screen colours. A colour keeps its pen for as long as one of the
    three screen buffers may show it, so loading the colour of a new pen never touches a
    picture on display. Pens are given when a picture first needs a colour, and taken back
    (collect()) only when none is left.

    Copyright (c) port authors. See license.txt for more details.
***************************************************************************/
#if defined(PLATFORM_FALCON) && defined(ECR256)
#include <cstring>
#include <cstdlib>
#include "atari/video.hpp"
#include "atari/video256.hpp"
#ifdef OCTETS
#include "atari/octets.hpp"
#endif

extern "C" uint32_t atari_c2p8_row(const uint16_t* px, uint16_t* shadow, const uint8_t* pen, uint8_t* dst, uint32_t groups, long copy);

bool g_e256 = false;
uint32_t g_e256_gc = 0, g_e256_short = 0, g_e256_pens = 0, g_e256_groups = 0;

static const int NONE = 255;                    // no pen (atari_c2p8_row stops on it)
static const int COLS = S16_WIDTH / 16;
static const uint16_t* rgb = 0;                 // the engine's palette, 0x2000 colours
static uint16_t extra[E256_ENTRIES - 0x2000];
#ifndef OCTETS
static uint8_t  pen[E256_ENTRIES];              // entry -> pen
static uint8_t* pen_of = 0;                     // colour -> pen (65536)
static uint32_t pen_pic[256];                   // picture it was given in
static uint32_t pic = 1, pen_ver = 1;
static bool stale = false;                      // pens changed since cur was drawn
static bool recoloured = false;                 // ... for an entry it may show
#endif
static uint16_t pen_rgb[256];
static bool     pen_used[256];
static int      pens = 0;                       // how many are used

#ifndef OCTETS
static struct Buf
{
    uint16_t* sh;                               // the indices it shows, 0xFFFF = unknown
    uint8_t*  planes;                           // the screen itself, copied in fast RAM
    uint8_t   pen[E256_ENTRIES];                // pens it was drawn with
    uint32_t  ver;                              // pen_ver they were copied at
    uint32_t  dirty[S16_HEIGHT];                // columns changed since it was last drawn
} buf[3];
static Buf* cur = 0;
#endif
static bool drawing = false;                    // between e256_begin and e256_end
static uint8_t* scr = 0;
static int row_bytes = 0;
static uint8_t rev[256];

// Colours on their way to the Videl: written by the main program, read by the VBL routine.
static uint32_t load_col[256];
static uint8_t  load_pen[256];
static volatile uint8_t load_w = 0, load_r = 0;
#ifdef BANDEPAL
static uint32_t pair_col[2][256];               // Videl colours of the pens that have two
static volatile bool pen_pair[256];
static volatile int  side_on = 0;               // side of the screen on display
int g_e256_side = 0;

static inline void videl_colour(int p, uint32_t v)
{
#ifndef E256_SIM
    ((volatile uint32_t*)0xFFFF9800L)[p] = v;
#else
    extern uint32_t g_sim_pal[256];
    g_sim_pal[p] = v;
#endif
}

void e256_shown(int side)
{
    if (side == side_on) return;
    side_on = side;
    for (int p = 0; p < 256; p++) if (pen_pair[p]) videl_colour(rev[p], pair_col[side][p]);
}
#endif

void e256_vbl()
{
    uint8_t r = load_r;
    while (r != load_w)
    {
#ifndef E256_SIM
        ((volatile uint32_t*)0xFFFF9800L)[load_pen[r]] = load_col[r];
#else
        extern uint32_t g_sim_pal[256];
        g_sim_pal[load_pen[r]] = load_col[r];
#endif
        r++;
    }
    load_r = r;
}

static uint32_t videl_rgb(uint16_t c)
{
    const uint32_t r = (c >> 11) << 3, g = ((c >> 5) & 0x3f) << 2, b = (c & 0x1f) << 3;
    return (r << 24) | (g << 16) | b;
}

static void load(int p, uint16_t c)
{
    if ((uint8_t)(load_w + 1) == load_r) e256_vbl();   // full (never seen): now, dashes or not
    load_col[load_w] = videl_rgb(c);
    load_pen[load_w] = rev[p];
    load_w = (uint8_t)(load_w + 1);
}

#ifndef OCTETS
static void give(int p, uint16_t c)
{
    pen_used[p] = true;
    pens++;
    pen_rgb[p] = c;
    pen_pic[p] = pic;
    pen_of[c] = (uint8_t)p;
    load(p, c);
}
#endif

static uint16_t colour(uint32_t e) { return e < 0x2000 ? rgb[e] : extra[e - 0x2000]; }

#ifdef OCTETS
#include "octets.inc"
#else
// Which pens does each buffer show? Rows are read into mark[] (one byte per entry), then turned
// into shows[]. A buffer keeps its answer until it is drawn again.
static uint8_t* mark = 0;                       // 65536: 0xFFFF (unknown) needs no test
static bool     shows[3][256];
static bool     known[3];
static int      scan_buf = -1, scan_row = 0;
static uint32_t gc_pic = 0;                     // picture of the last collection

static void scan(int i, int rows)
{
    if (scan_buf != i) { scan_buf = i; scan_row = 0; std::memset(mark, 0, E256_ENTRIES); }
    if (rows > S16_HEIGHT - scan_row) rows = S16_HEIGHT - scan_row;
    const uint16_t* s = buf[i].sh + scan_row * S16_WIDTH;
    for (int k = rows * S16_WIDTH / 4; k > 0; k--) { mark[*s++] = 1; mark[*s++] = 1; mark[*s++] = 1; mark[*s++] = 1; }
    scan_row += rows;
    if (scan_row < S16_HEIGHT) return;
    std::memset(shows[i], 0, sizeof(shows[i]));
    for (int e = 0; e < E256_ENTRIES; e++)
        if (mark[e])
        {
            shows[i][buf[i].pen[e]] = true;
            if (drawing && &buf[i] == cur) shows[i][pen[e]] = true;     // rows already done use the new pens
        }
    known[i] = !drawing || &buf[i] != cur;
    scan_buf = -1;
}

// Takes back the pens no screen buffer shows and this picture has not been given.
static void collect()
{
    bool keep[256];
    for (int i = 0; i < 3; i++) if (!known[i]) scan(i, S16_HEIGHT);
    for (int p = 0; p < 256; p++) keep[p] = shows[0][p] || shows[1][p] || shows[2][p];
    keep[0] = keep[NONE] = true;
    for (int i = 0; i < 3; i++) if (extra[i] || !i) keep[pen[0x2000 + i]] = true;
    for (int p = 0; p < 256; p++)
        if (pen_used[p] && !keep[p] && pen_pic[p] != pic)
        {
            pen_used[p] = false;
            pens--;
            pen_of[pen_rgb[p]] = NONE;
        }
        else keep[p] = true;
    for (int e = 0; e < E256_ENTRIES; e++) if (!keep[pen[e]]) pen[e] = NONE;
    pen_ver++;
    gc_pic = pic;
}

// Called again and again while the game waits: the pens are sorted out before they run short,
// a few rows at a time, so that no picture has to stop for it.
void e256_idle()
{
    if (!g_e256 || drawing || pens < 176 || pic - gc_pic < 8) return;
    for (int i = 0; i < 3; i++) if (!known[i]) { scan(i, 4); return; }
    collect();
}

static void need_pen(uint32_t e)
{
    if (pen[e] != NONE) return;
    const uint16_t c = colour(e);
    int p = pen_of[c];
    if (p == NONE)
    {
        for (int turn = 0; turn < 2 && p == NONE; turn++)
        {
            for (int i = 1; i < NONE; i++) if (!pen_used[i]) { p = i; break; }
            if (p == NONE && !turn) { collect(); g_e256_gc++; }
        }
        if (p == NONE)
        {
            // More than 254 colours on the three pictures: the nearest one (never seen, counted).
            int best = 0x7fffffff;
            g_e256_short++;
            for (int i = 0; i < NONE; i++)
            {
                const int dr = (pen_rgb[i] >> 11) - (c >> 11), dg = ((pen_rgb[i] >> 5) & 63) - ((c >> 5) & 63), db = (pen_rgb[i] & 31) - (c & 31);
                const int d = dr * dr * 4 + dg * dg + db * db * 4;
                if (d < best) { best = d; p = i; }
            }
        }
        else give(p, c);
    }
    pen[e] = (uint8_t)p;
    pen_ver++;
}

void e256_colour(uint32_t e, uint16_t c)
{
    if (!pen_of) return;
    pen[e] = pen_of[c];
    pen_ver++;
    recoloured = true;
}

static bool recol[3];

void e256_forget(int i)
{
    std::memset(buf[i].sh, 0xff, S16_WIDTH * S16_HEIGHT * 2);
    for (int y = 0; y < S16_HEIGHT; y++) buf[i].dirty[y] = 0xFFFFF;
}

void e256_begin(int i, uint8_t* screen)
{
#ifdef CIELFIXE
    extern uint32_t g_dirty[232];               // ../video.cpp: columns that may have changed since the last picture
    extern bool g_dirty_on;
    for (int k = 0; k < 3; k++)
        for (int y = 0; y < S16_HEIGHT; y++) buf[k].dirty[y] |= g_dirty_on ? g_dirty[y] : 0xFFFFF;
#endif
    if (recoloured) { recol[0] = recol[1] = recol[2] = true; recoloured = false; }
    cur = &buf[i];
    stale = recol[i];                           // same index, other colour possible: compare the pens
    recol[i] = false;
    scr = screen;
    pic++;
    drawing = true;
    known[i] = false;
    if (scan_buf == i) scan_buf = -1;
}

void e256_row(const uint16_t* px, int row, uint32_t cols)
{
    uint16_t* sh = cur->sh + row * S16_WIDTH;
    uint8_t* d = scr + row * row_bytes;
#ifdef CIELFIXE
    if (!stale) cols |= cur->dirty[row]; else cols = 0xFFFFF;
    cur->dirty[row] = 0;
#else
    cols = 0xFFFFF;
#endif
    if (stale)
        // Groups whose pens changed are marked unknown; atari_c2p8_row then does them.
        for (int g = 0; g < COLS; g++)
        {
            const uint16_t* a = px + g * 16;
            uint16_t* s = sh + g * 16;
            for (int k = 0; k < 16; k++)
                if (s[k] == 0xffff || pen[a[k]] != cur->pen[s[k]]) { s[0] = 0xffff; goto next; }
            std::memcpy(s, a, 32);
        next:;
        }
    for (int c = 0; c < COLS; )
    {
        if (!((cols >> c) & 1)) { if (!(cols >> c)) break; c++; continue; }
        int e = c + 1;
        while ((cols >> e) & 1) e++;
        uint32_t left = e - c;
        while ((left = atari_c2p8_row(px + (e - left) * 16, sh + (e - left) * 16, pen, d + (e - left) * 16, left, cur->planes - scr)) != 0)
            for (int k = 0; k < 16; k++) need_pen(px[(e - left) * 16 + k]);
        c = e;
    }
}

void e256_end()
{
    drawing = false;
    if (cur->ver != pen_ver) { std::memcpy(cur->pen, pen, sizeof(pen)); cur->ver = pen_ver; }
}

bool e256_check(const uint16_t* px, int row, const uint8_t* screen)
{
    const uint16_t* s = (const uint16_t*)(screen + row * row_bytes);
    for (int g = 0; g < COLS; g++, s += 8)
        for (int k = 0; k < 16; k++)
        {
            int v = 0;
            for (int b = 0; b < 8; b++) v |= ((s[b] >> (15 - k)) & 1) << b;
            if (pen_rgb[rev[v]] != colour(px[g * 16 + k])) return false;
        }
    return true;
}
#endif

#define V16(a) (*(volatile uint16_t*)(0xffff0000L + (a)))

#ifndef E256_SIM
// The system stays in its 16-bit mode; only what differs between its two 320x240 VGA modes is
// changed, in the blanking. (On R-Type, leaving a program from the system's own 256-colour
// mode hung the real machine.)
static void videl(int bpp)
{
    const volatile uint32_t* vbl = (const volatile uint32_t*)0x462L;
    const uint32_t v = *vbl;
    while (*vbl == v) { }
    const bool p8 = bpp == 8;
    V16(0x8266) = p8 ? 0x0010 : 0x0100;
    V16(0x8210) = p8 ? 160 : 320;
    V16(0x8288) = p8 ? 0x29a : 0x2ac;
    V16(0x828a) = p8 ? 0x07b : 0x091;
}
static uint32_t e256_old_pal[256];
#endif

bool e256_init(const uint16_t* palette, int stride, int lines)
{
#ifndef E256_SIM
    if (stride != 320 || V16(0x8210) != 320 || V16(0x8282) != 0xc6 || V16(0x8288) != 0x2ac || V16(0x828a) != 0x91) return false;
#endif
    (void)lines;
#ifdef OCTETS
    if (!tables_init()) return false;
#else
    pen_of = (uint8_t*)std::malloc(65536 * 2);
    mark = pen_of + 65536;
    if (!pen_of) return false;
    for (int i = 0; i < 3; i++)
    {
        buf[i].sh = (uint16_t*)std::malloc(S16_WIDTH * S16_HEIGHT * 2);
        buf[i].planes = (uint8_t*)std::malloc(S16_WIDTH * S16_HEIGHT);
        if (!buf[i].sh || !buf[i].planes) { std::free(pen_of); pen_of = 0; return false; }
        std::memset(buf[i].pen, 0, sizeof(buf[i].pen));
        buf[i].ver = 0;
        std::memset(buf[i].planes, 0, S16_WIDTH * S16_HEIGHT);   // the screens are black: colour 0
        e256_forget(i);
    }
#endif
    rgb = palette;
    row_bytes = stride;
#ifndef OCTETS
    std::memset(pen_of, NONE, 65536);
    std::memset(pen, NONE, sizeof(pen));
    std::memset(pen_used, 0, sizeof(pen_used));
#endif
    for (int i = 0; i < 256; i++) { int r = 0; for (int b = 0; b < 8; b++) if (i & (1 << b)) r |= 0x80 >> b; rev[i] = (uint8_t)r; }
#ifndef E256_SIM
    for (int i = 0; i < 256; i++) e256_old_pal[i] = ((volatile uint32_t*)0xFFFF9800L)[i];
#endif
    extra[0] = 0x0000; extra[1] = 0xffff; extra[2] = 0xffe0;
#ifdef OCTETS
    first_pens();
#else
    give(0, 0x0000);                            // screen colour 0 is also the border
    for (int i = 0; i < 3; i++) need_pen(0x2000 + i);
#endif
#ifndef E256_SIM
    videl(8);
    e256_vbl();
#endif
    g_e256 = true;
    return true;
}

void e256_quit()
{
#ifndef E256_SIM
    if (!g_e256) return;
    g_e256 = false;
    videl(16);
    for (int i = 0; i < 256; i++) ((volatile uint32_t*)0xFFFF9800L)[i] = e256_old_pal[i];
#endif
}
#endif
