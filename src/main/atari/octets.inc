/***************************************************************************
    [EXPÉRIMENTAL, -DOCTETS] The 256-colour screen fed with pens, see octets.hpp.
    Included by video256.inc in place of the part that works with indices.
    Copyright (c) port authors. See license.txt for more details.
***************************************************************************/
extern "C" void atari_c2p8b_row(const uint8_t* px, uint8_t* shadow, uint8_t* dst, uint32_t groups, long copy);

uint8_t* g_px8 = 0;
uint8_t* g_fond8 = 0;
uint8_t  g_pen[E256_ENTRIES], g_dark[256];
uint32_t g_pen_pic[256], g_pen_now = 1;
uint32_t g_pal_ver[E256_ENTRIES / 8];
uint32_t g_back_ver = 0;

static uint8_t*  pen_lit = 0;                   // colour -> pen, 65536...
static uint8_t*  pen_shaded = 0;                // ... and among the shaded ones
static uint16_t* shade_rgb = 0;                 // colour -> the same in the shade
static bool      pen_is_shade[256];
static uint16_t  pen_entry[256];                // the index it was given for
#ifdef BANDEPAL
// [-DBANDEPAL] The road is made of stripes in two sets of colours that take turns as it goes by. At
// speed, two rows out of three have changed stripe since the screen being redrawn was last drawn,
// and every such row had to be written again from one side to the other. But then nearly all of
// them have changed together: exchanging the two sets of colours in the Videl does the same for nothing.
// A road pen has two colours, the one it shows in a screen of side 0 and the one of side 1
// (pen_rgb, pen_alt); index e is drawn with the pen of e in a picture of side 0, of e ^ 1 in a
// picture of side 1. The colours are exchanged by the VBL routine, with the screen (e256_shown()).
static uint16_t  pen_alt[256];
static bool      pen_left[256];                 // its colours have moved to a better pen

static inline bool striped(uint32_t e) { return (e & ~0xfu) == 0x400 || (e & ~0x11u) == 0x42e; }

static uint8_t pair_find(uint16_t c, uint16_t a, bool shade)
{
    for (int p = 1; p < 255; p++)
        if (pen_used[p] && pen_pair[p] && !pen_left[p] && pen_rgb[p] == c && pen_alt[p] == a && pen_is_shade[p] == shade) return (uint8_t)p;
    return 255;
}

static void pair_load(int p)
{
    pair_col[0][p] = videl_rgb(pen_rgb[p]);
    pair_col[1][p] = videl_rgb(pen_alt[p]);
    pen_pair[p] = true;
}
#endif

static struct Buf
{
    uint8_t*  sh;                               // the pens it shows, NO_PEN = unknown
    uint8_t*  planes;                           // the screen itself, copied in fast RAM
    uint32_t  dirty[S16_HEIGHT];                // columns changed since it was last drawn
#ifdef BANDEPAL
    uint8_t   stripe[S16_HEIGHT];               // rows: the set of pens the road has, 2 = no road
#endif
} buf[3];
static Buf* cur = 0;

// Which pens are to be seen in the three screens, in the picture and in the background alone?
// Each keeps its answer until it is drawn again.
enum { SHEETS = 5 };
static bool     mark[256], shows[SHEETS][256], known[SHEETS];
static int      scan_sheet = -1, scan_row = 0;
static uint32_t gc_pic = 0;                     // picture of the last collection

static const uint8_t* sheet(int i) { return i < 3 ? buf[i].sh : i == 3 ? g_px8 : g_fond8; }

static void scan(int i, int rows)
{
    if (scan_sheet != i) { scan_sheet = i; scan_row = 0; std::memset(mark, 0, sizeof(mark)); }
    if (rows > S16_HEIGHT - scan_row) rows = S16_HEIGHT - scan_row;
    const uint8_t* s = sheet(i) + scan_row * S16_WIDTH;
    uint32_t last = ~*(const uint32_t*)s;
    for (int k = rows * S16_WIDTH / 4; k > 0; k--, s += 4)
    {
        const uint32_t v = *(const uint32_t*)s;
        if (v == last) continue;
        last = v;
        mark[s[0]] = true; mark[s[1]] = true; mark[s[2]] = true; mark[s[3]] = true;
    }
    scan_row += rows;
    if (scan_row < S16_HEIGHT) return;
    std::memcpy(shows[i], mark, sizeof(mark));
    known[i] = true;
    scan_sheet = -1;
}

// Takes back the pens that are not to be seen and that this picture has not asked for.
static void collect()
{
    bool freed[256];
    for (int i = 0; i < SHEETS; i++) if (!known[i]) scan(i, S16_HEIGHT);
    known[3] = false;                           // may be in the middle of being drawn
    for (int p = 0; p < 256; p++)
    {
        freed[p] = pen_used[p] && p && p != NONE && g_pen_pic[p] != g_pen_now
                && !shows[0][p] && !shows[1][p] && !shows[2][p] && !shows[3][p] && !shows[4][p];
        if (!freed[p]) continue;
        pen_used[p] = false;
        pens--;
#ifdef BANDEPAL
        if (pen_pair[p]) { pen_pair[p] = false; g_dark[p] = NONE; continue; }
#endif
        uint8_t* const t = pen_is_shade[p] ? pen_shaded : pen_lit;
        if (t[pen_rgb[p]] == p) t[pen_rgb[p]] = NONE;       // (it may have moved to another pen)
        g_dark[p] = NONE;
    }
    for (int p = 0; p < 256; p++) if (g_dark[p] != NONE && freed[g_dark[p]]) g_dark[p] = NONE;
    for (int e = 0; e < E256_ENTRIES; e++)
        if (g_pen[e] != NONE && freed[g_pen[e]]) { g_pen[e] = NONE; g_pal_ver[e >> 3]++; }
    gc_pic = g_pen_now;
}

#ifndef PENS_GC                 // pens in use before the search starts
#define PENS_GC 176
#endif

// Which free pen? A long of the screen holds two of the eight bitplanes: where a pen takes the
// place of another one, only the longs of the planes that differ need writing. octets_pens.inc
// says, for every index of the engine and for its shade, the pen that suits it best (learned from
// the pictures of the 15 stages, tools/ct60/modele060/appr.c); if it is taken, the nearest one.
#include "octets_pens.inc"

static int free_pen(int want)
{
    int best = NONE, least = 99;
    for (int p = 1; p < NONE; p++)
    {
        if (pen_used[p]) continue;
        const int x = p ^ want;
        const int d = ((x & 0xc0) != 0) + ((x & 0x30) != 0) + ((x & 0x0c) != 0) + ((x & 0x03) != 0);
        if (d < least) { least = d; best = p; if (!d) break; }
    }
    return best;
}

#ifdef BANDEPAL
static uint8_t new_pen(uint16_t c, bool shade, uint32_t e, uint16_t alt)       // alt: its colour on the other side
#else
static uint8_t new_pen(uint16_t c, bool shade, uint32_t e)     // e: the index it is for
#endif
{
    int p = NONE;
    for (int turn = 0; turn < 2 && p == NONE; turn++)
    {
        p = free_pen(pen_wish[e]);
        if (p == NONE && !turn) { collect(); g_e256_gc++; }
    }
    if (p == NONE)
    {
        // More than 254 colours in sight: the nearest one (never seen, counted).
        int best = 0x7fffffff;
        g_e256_short++;
        for (int i = 0; i < NONE; i++)
        {
            const int dr = (pen_rgb[i] >> 11) - (c >> 11), dg = ((pen_rgb[i] >> 5) & 63) - ((c >> 5) & 63), db = (pen_rgb[i] & 31) - (c & 31);
            const int d = dr * dr * 4 + dg * dg + db * db * 4;
            if (d < best) { best = d; p = i; }
        }
        return (uint8_t)p;
    }
    pen_used[p] = true;
    pens++;
    pen_rgb[p] = c;
    pen_is_shade[p] = shade;
    pen_entry[p] = (uint16_t)e;
    g_pen_pic[p] = g_pen_now;
    g_dark[p] = shade ? (uint8_t)p : (uint8_t)NONE;
#ifdef BANDEPAL
    pen_alt[p] = alt;
    pen_left[p] = false;
    if (alt != c) { pair_load(p); load(p, side_on ? alt : c); return (uint8_t)p; }
#endif
    (shade ? pen_shaded : pen_lit)[c] = (uint8_t)p;
    load(p, c);
    return (uint8_t)p;
}

#ifdef PENS_MOVE
// [-DPENS_MOVE] A colour seldom gets the pen that suits it (pen_wish): another one, often no longer
// to be seen, still has it. When it is free at last the colour moves there, one per picture and
// while the game waits: the next pictures are drawn with the new pen, the old one goes away with
// the last screen that shows it. Nothing changes to the eye, both have the same colour.
uint32_t g_pens_moved = 0;
static void move_pen(int p, int w)
{
    const uint16_t c = pen_rgb[p];
    const bool shade = pen_is_shade[p];
    pen_used[w] = true;
    pens++;
    pen_rgb[w] = c;
    pen_is_shade[w] = shade;
    pen_entry[w] = pen_entry[p];
    g_pen_pic[w] = g_pen_now;
    g_dark[w] = shade ? (uint8_t)w : g_dark[p];
#ifdef BANDEPAL
    pen_alt[w] = pen_alt[p];
    pen_left[w] = false;
    pen_left[p] = true;
    if (pen_pair[p]) { pair_load(w); load(w, side_on ? pen_alt[p] : c); }
    else
#endif
    {
        (shade ? pen_shaded : pen_lit)[c] = (uint8_t)w;
        load(w, c);
    }
    if (shade) { for (int q = 0; q < 256; q++) if (g_dark[q] == p) g_dark[q] = NONE; }
    for (int e = 0; e < E256_ENTRIES; e++)
        if (g_pen[e] == p)
        {
            g_pen[e] = (uint8_t)w;
            g_pal_ver[e >> 3]++;
            if (e < 0x400 || (e >= 0x780 && e < 0x800)) g_back_ver++;
        }
    g_pens_moved++;
}

static bool move_one()
{
    static uint32_t done_pic = 0;
    if (done_pic == g_pen_now) return false;
    done_pic = g_pen_now;
    for (int p = 1; p < NONE; p++)
    {
        if (!pen_used[p] || g_pen_now - g_pen_pic[p] > 2) continue;
#ifdef BANDEPAL
        if (pen_pair[p]) { if (pen_left[p]) continue; }
        else
#endif
        if ((pen_is_shade[p] ? pen_shaded : pen_lit)[pen_rgb[p]] != p) continue;    // already moving out
        const int w = pen_wish[pen_entry[p]];
        if (!w || w == p || pen_used[w]) continue;
        move_pen(p, w);
        return true;
    }
    return false;
}
#endif

void e256_idle()
{
#ifdef PENS_MOVE
    if (g_e256 && !drawing && move_one()) return;
#endif
    if (!g_e256 || drawing || pens < PENS_GC || g_pen_now - gc_pic < 8) return;
    for (int i = 0; i < SHEETS; i++) if (!known[i]) { scan(i, 8); return; }
    collect();
}

uint8_t e256_need(uint32_t e)
{
    const uint16_t c = colour(e);
#ifdef BANDEPAL
    const uint16_t a = striped(e) ? colour(e ^ 1) : c;
    uint8_t p = a != c ? pair_find(c, a, false) : pen_lit[c];
    if (p == NONE) p = new_pen(c, false, e < 0x1000 ? e : 0, a);
#else
    uint8_t p = pen_lit[c];
    if (p == NONE) p = new_pen(c, false, e < 0x1000 ? e : 0);
#endif
    return g_pen[e] = p;
}

uint8_t e256_shade(uint8_t p)
{
    const uint16_t c = shade_rgb[pen_rgb[p]];
#ifdef BANDEPAL
    const uint16_t a = pen_pair[p] ? shade_rgb[pen_alt[p]] : c;
    uint8_t q = a != c ? pair_find(c, a, true) : pen_shaded[c];
    if (q == NONE) q = new_pen(c, true, (pen_entry[p] & 0xfff) | 0x1000, a);
#else
    uint8_t q = pen_shaded[c];
    if (q == NONE) q = new_pen(c, true, (pen_entry[p] & 0xfff) | 0x1000);
#endif
    return g_dark[p] = q;
}

void e256_shade_of(uint16_t c, uint16_t shaded)
{
    if (!pen_lit || shade_rgb[c] == shaded) return;
    shade_rgb[c] = shaded;
    if (pen_lit[c] != NONE) g_dark[pen_lit[c]] = NONE;
#ifdef BANDEPAL
    for (int p = 1; p < NONE; p++)
        if (pen_pair[p] && !pen_is_shade[p] && (pen_rgb[p] == c || pen_alt[p] == c)) g_dark[p] = NONE;
#endif
}

void e256_colour(uint32_t e, uint16_t c)
{
    if (!pen_lit || e >= 0x1000) return;
#ifdef BANDEPAL
    if (striped(e)) { g_pen[e] = g_pen[e ^ 1] = NONE; g_pal_ver[e >> 3]++; return; }   // e256_need() again
#endif
    const uint8_t old = g_pen[e];
    if (old == NONE) return;
    g_pen[e] = pen_lit[c];
    if (g_pen[e] == old) return;
    g_pal_ver[e >> 3]++;
    if (e < 0x400 || (e >= 0x780 && e < 0x800)) g_back_ver++;
}

void e256_picture()
{
    g_pen_now++;
    known[3] = false;
    if (scan_sheet == 3) scan_sheet = -1;
}

void e256_fond_drawn()
{
    known[4] = false;
    if (scan_sheet == 4) scan_sheet = -1;
}

void e256_forget(int i)
{
#ifndef C2PXOR                  // there `sh` is always what the screen shows: compare again, no more
    std::memset(buf[i].sh, NONE, PX8_SIZE);
#endif
    for (int y = 0; y < S16_HEIGHT; y++) buf[i].dirty[y] = 0xFFFFF;
}

void e256_begin(int i, uint8_t* screen)
{
    extern uint32_t g_dirty[232];               // ../video.cpp: columns that may have changed since the last picture
    extern bool g_dirty_on;
    for (int k = 0; k < 3; k++)
        for (int y = 0; y < S16_HEIGHT; y++) buf[k].dirty[y] |= g_dirty_on ? g_dirty[y] : 0xFFFFF;
    cur = &buf[i];
    scr = screen;
    drawing = true;
    known[i] = false;
    if (scan_sheet == i) scan_sheet = -1;
}

void e256_row8(const uint8_t* px, int row, uint32_t cols)
{
    uint8_t* sh = cur->sh + row * S16_WIDTH;
    uint8_t* d = scr + row * row_bytes;
    cols |= cur->dirty[row];
    cur->dirty[row] = 0;
    if (cols == 0xFFFFF) { atari_c2p8b_row(px, sh, d, COLS, cur->planes - scr); return; }
    for (int c = 0; c < COLS; )
    {
        if (!((cols >> c) & 1)) { if (!(cols >> c)) break; c++; continue; }
        int e = c + 1;
        while ((cols >> e) & 1) e++;
        atari_c2p8b_row(px + c * 16, sh + c * 16, d + c * 16, e - c, cur->planes - scr);
        c = e;
    }
}

void e256_end() { drawing = false; }

#ifdef BANDEPAL
int e256_side_for(const uint8_t* stripe)
{
    uint8_t* const had = buf[e256_target()].stripe;
    int n[2] = { 0, 0 };
    for (int y = 0; y < S16_HEIGHT; y++)
        if ((stripe[y] | had[y]) < 2) n[stripe[y] ^ had[y]]++;
    extern bool g_vsync_on;                     // no exchange without our VBL routine
    const int side = !g_vsync_on ? 0 : n[0] == n[1] ? g_e256_side : n[1] > n[0];
    for (int y = 0; y < S16_HEIGHT; y++) had[y] = stripe[y] < 2 ? (uint8_t)(stripe[y] ^ side) : 2;
    return g_e256_side = side;
}
uint16_t e256_rgb(uint8_t p) { return g_e256_side && pen_pair[p] ? pen_alt[p] : pen_rgb[p]; }
#else
uint16_t e256_rgb(uint8_t p) { return pen_rgb[p]; }
#endif

bool e256_check8(const uint8_t* px, int row, const uint8_t* screen)
{
    const uint16_t* s = (const uint16_t*)(screen + row * row_bytes);
    for (int g = 0; g < COLS; g++, s += 8)
        for (int k = 0; k < 16; k++)
        {
            int v = 0;
            for (int b = 0; b < 8; b++) v |= ((s[b] >> (15 - k)) & 1) << b;
            if (rev[v] != px[g * 16 + k]) return false;
        }
    return true;
}

static uint8_t* sheet_alloc(uint8_t v)
{
    uint8_t* m = (uint8_t*)std::malloc(PX8_SIZE + 16);
    if (!m) return 0;
    m = (uint8_t*)(((unsigned long)m + 15) & ~15UL);
    std::memset(m, v, PX8_SIZE);
    return m;
}

static bool tables_init()
{
    if (pen_lit) return false;
    uint8_t* m = (uint8_t*)std::malloc(65536 * 4);
    g_px8 = sheet_alloc(0); g_fond8 = sheet_alloc(0);
    for (int i = 0; i < 3; i++) { buf[i].sh = sheet_alloc(0); buf[i].planes = sheet_alloc(0); }
    if (!m || !g_px8 || !g_fond8) return false;
    for (int i = 0; i < 3; i++)
    {
        if (!buf[i].sh || !buf[i].planes) return false;
#ifdef BANDEPAL
        std::memset(buf[i].stripe, 2, sizeof(buf[i].stripe));
#endif
        e256_forget(i);
    }
    std::memset(m, NONE, 65536 * 2);
    std::memset(m + 65536 * 2, 0, 65536 * 2);
    pen_shaded = m + 65536; shade_rgb = (uint16_t*)(m + 65536 * 2); pen_lit = m;
    std::memset(g_pen, NONE, sizeof(g_pen));
    std::memset(g_dark, NONE, sizeof(g_dark));
    std::memset(pen_used, 0, sizeof(pen_used));
    return true;
}

static void first_pens()
{
    for (int e = 0; e < 0x1000; e++) shade_rgb[rgb[e]] = rgb[e + 0x1000];
    pen_used[0] = true; pens = 1; pen_rgb[0] = 0; pen_lit[0] = 0;     // screen colour 0 is also the border
    load(0, 0);
}
