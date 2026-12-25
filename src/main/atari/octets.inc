/***************************************************************************
    [EXPÉRIMENTAL, -DOCTETS] The 256-colour screen fed with pens, see octets.hpp.
    Included by video256.inc in place of the part that works with indices.
    Copyright (c) port authors. See license.txt for more details.
***************************************************************************/
extern "C" void atari_c2p8b_cols(const uint8_t* px, uint8_t* shadow, uint8_t* dst, uint32_t cols);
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

static struct Buf
{
    uint8_t*  sh;                               // the pens it shows, NO_PEN = unknown
    uint8_t*  planes;                           // the screen itself, copied in fast RAM
    uint32_t  dirty[S16_HEIGHT];                // columns changed since it was last drawn
#ifdef ECRANS6
    uint32_t  drawn;                            // picture it holds
#endif
} buf[E256_SCREENS];
static Buf* cur = 0;

// Which pens are to be seen in the screens, in the picture and in the background alone?
// Each keeps its answer until it is drawn again.
enum { PICTURE = E256_SCREENS, FOND, SHEETS };
static bool     mark[256], shows[SHEETS][256], known[SHEETS];
static int      scan_sheet = -1, scan_row = 0;
static uint32_t gc_pic = 0;                     // picture of the last collection

static const uint8_t* sheet(int i) { return i < E256_SCREENS ? buf[i].sh : i == PICTURE ? g_px8 : g_fond8; }

#ifdef ECRANS6
// Only the last pictures can be on display, or waiting for it, or being drawn. The pens of an
// older screen may change colour: nobody sees it, and it is compared pen for pen when used again.
static uint32_t seq = 1000;                     // pictures sent to the screens
static inline bool live(int i) { return i >= E256_SCREENS || seq - buf[i].drawn <= 3; }
#else
static inline bool live(int) { return true; }
#endif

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
    for (int i = 0; i < SHEETS; i++) if (live(i) && !known[i]) scan(i, S16_HEIGHT);
    known[PICTURE] = false;                     // may be in the middle of being drawn
    for (int p = 0; p < 256; p++)
    {
        freed[p] = pen_used[p] && p && p != NONE && g_pen_pic[p] != g_pen_now;
        for (int i = 0; i < SHEETS; i++) if (live(i) && shows[i][p]) freed[p] = false;
        if (!freed[p]) continue;
        pen_used[p] = false;
        pens--;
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
#ifdef DIRECT2
    // The same choice, nearest first instead of all of them: a new scene asks for a hundred pens at once.
    static uint8_t order[256];                  // the differences, from none to all four pairs
    if (!order[1])
        for (int d = 0, n = 0; d <= 4; d++)
            for (int x = 0; x < 256; x++)
                if (((x & 0xc0) != 0) + ((x & 0x30) != 0) + ((x & 0x0c) != 0) + ((x & 0x03) != 0) == d) order[n++] = (uint8_t)x;
    static const short upto[5] = { 1, 13, 67, 175, 256 };       // how many with 0, 1 ... pairs that differ
    for (int d = 0, k = 0; d <= 4; d++)
    {
        int low = NONE;                         // the lowest one, as below
        for (; k < upto[d]; k++)
        {
            const int p = want ^ order[k];
            if (!pen_used[p] && p && p < low) low = p;
        }
        if (low != NONE) return low;
    }
    return NONE;
#endif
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

static uint8_t new_pen(uint16_t c, bool shade, uint32_t e)     // e: the index it is for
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
    (shade ? pen_shaded : pen_lit)[c] = (uint8_t)p;
    g_dark[p] = shade ? (uint8_t)p : (uint8_t)NONE;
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
    (shade ? pen_shaded : pen_lit)[c] = (uint8_t)w;
    g_dark[w] = shade ? (uint8_t)w : g_dark[p];
    load(w, c);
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
    for (int i = 0; i < SHEETS; i++) if (live(i) && !known[i]) { scan(i, 8); return; }
    collect();
}

uint8_t e256_need(uint32_t e)
{
    const uint16_t c = colour(e);
    uint8_t p = pen_lit[c];
    if (p == NONE) p = new_pen(c, false, e < 0x1000 ? e : 0);
    return g_pen[e] = p;
}

uint8_t e256_shade(uint8_t p)
{
    const uint16_t c = shade_rgb[pen_rgb[p]];
    uint8_t q = pen_shaded[c];
    if (q == NONE) q = new_pen(c, true, (pen_entry[p] & 0xfff) | 0x1000);
    return g_dark[p] = q;
}

void e256_shade_of(uint16_t c, uint16_t shaded)
{
    if (!pen_lit || shade_rgb[c] == shaded) return;
    shade_rgb[c] = shaded;
    if (pen_lit[c] != NONE) g_dark[pen_lit[c]] = NONE;
}

void e256_colour(uint32_t e, uint16_t c)
{
    if (!pen_lit || e >= 0x1000) return;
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
    known[PICTURE] = false;
    if (scan_sheet == PICTURE) scan_sheet = -1;
}

void e256_fond_drawn()
{
    known[FOND] = false;
    if (scan_sheet == FOND) scan_sheet = -1;
}

void e256_forget(int i)
{
#ifndef C2PXOR                  // there `sh` is always what the screen shows: compare again, no more
    std::memset(buf[i].sh, NONE, PX8_SIZE);
#endif
    for (int y = 0; y < S16_HEIGHT; y++) buf[i].dirty[y] = 0xFFFFF;
}

#ifdef ECRANS6
// Only what differs from the picture a screen still holds is written. The stripes of the road come
// back after a few pictures, how many depends on the speed: a screen a little older but with the
// same stripes needs less than the last one. `lag` is the age that has paid best lately; the
// screens are used in turn so that one of that age is always there. A row whose stripe has
// changed costs about STRIPE_COST longs, being a picture older AGE_COST.
#ifndef STRIPE_COST
#define STRIPE_COST 16
#endif
#ifndef AGE_COST
#define AGE_COST 100
#endif
#ifndef LAG_GAIN                        // what a change of age must bring, a picture
#define LAG_GAIN 100
#endif
uint8_t g_e256_stripe[S16_HEIGHT] __attribute__((aligned(4)));
enum { LAG_MIN = 2, LAG_MAX = E256_SCREENS - 1 };
static uint8_t past[8][S16_HEIGHT] __attribute__((aligned(4)));     // the stripes of the last pictures
static int32_t lag_cost[LAG_MAX + 1];                               // x 8, smoothed
static int     lag = LAG_MIN;

static uint32_t stripes_changed(const uint8_t* now, const uint8_t* old)
{
    const long8* a = (const long8*)now;
    const long8* b = (const long8*)old;
    uint32_t n = 0;                             // four rows at a time: 0, 1 or 2 each
    for (int k = S16_HEIGHT / 4; k > 0; k--) n += (*a++ ^ *b++) & 0x01010101;
    n = (n & 0x00ff00ff) + ((n >> 8) & 0x00ff00ff);
    return (n >> 16) + (n & 0xffff);
}

int e256_nearest(int shown, int waiting)
{
    int want = lag;
    for (int l = LAG_MIN; l <= LAG_MAX && !(seq & 3); l++)      // one picture in four is enough to choose
    {
        const int32_t c = stripes_changed(g_e256_stripe, past[(seq - l) & 7]) * STRIPE_COST + l * AGE_COST;
        lag_cost[l] += (c - lag_cost[l] / 8) * 2;
        if (lag_cost[l] < lag_cost[want]) want = l;
    }
    if (lag_cost[lag] - lag_cost[want] > LAG_GAIN * 8) lag = want;
    std::memcpy(past[seq & 7], g_e256_stripe, S16_HEIGHT);

    // The youngest screen that is at least that old, or else the oldest one.
    int best = -1, oldest = -1;
    uint32_t age = 0, best_age = 0, old_age = 0;
    for (int i = 0; i < E256_SCREENS; i++)
    {
        if (i == shown || i == waiting) continue;
        age = seq - buf[i].drawn;
        if (oldest < 0 || age > old_age) { oldest = i; old_age = age; }
        if (age >= (uint32_t)lag && (best < 0 || age < best_age)) { best = i; best_age = age; }
    }
    return best >= 0 ? best : oldest;
}
#endif

void e256_begin(int i, uint8_t* screen)
{
    extern uint32_t g_dirty[232];               // ../video.cpp: columns that may have changed since the last picture
    extern bool g_dirty_on;
#ifdef ECRANS6
    // What has changed is kept picture by picture, and added up for the one screen being drawn.
    static uint32_t changed[8][S16_HEIGHT];
    uint32_t* const now = changed[seq & 7];
    if (g_dirty_on) std::memcpy(now, g_dirty, sizeof(changed[0])); else for (int y = 0; y < S16_HEIGHT; y++) now[y] = 0xFFFFF;
    cur = &buf[i];
    const uint32_t age = seq - cur->drawn;
    if (age > 8) for (int y = 0; y < S16_HEIGHT; y++) cur->dirty[y] = 0xFFFFF;
    else for (uint32_t a = 0; a < age; a++)
    {
        const uint32_t* from = changed[(seq - a) & 7];
        uint32_t* d = cur->dirty;
        for (int y = S16_HEIGHT / 4; y > 0; y--) { *d++ |= *from++; *d++ |= *from++; *d++ |= *from++; *d++ |= *from++; }
    }
#else
    for (int k = 0; k < E256_SCREENS; k++)
        for (int y = 0; y < S16_HEIGHT; y++) buf[k].dirty[y] |= g_dirty_on ? g_dirty[y] : 0xFFFFF;
    cur = &buf[i];
#endif
    scr = screen;
    drawing = true;
    known[i] = false;
    if (scan_sheet == i) scan_sheet = -1;
#ifdef ECRANS6
    cur->drawn = seq++;
#endif
}

#ifdef C2PBLOC
// [-DC2PBLOC, read_ahead=n in outrun.ini] A read that is not in the cache waits until the ST-RAM has taken all that was written
// to it. So of the n rows to come, those to be converted whole (the picture, and what the screen
// shows) are read into the cache in one go, before the first of them is written; nothing waits then.
// C2PAHEAD does the same two groups at a time. Model, ms per picture in heavy scenes, without / with
// n = 4: 16.41 / 16.2 if a read waits for ALL pending writes, 15.7 / 16.0 if only for the one under way.
void e256_ahead(int row, int n)
{
    for (; n > 0; n--, row++)
    {
        uint32_t cols = cur->dirty[row];
        const uint8_t* a = g_px8 + g_row_src[row] * S16_WIDTH;
        const uint8_t* b = cur->sh + row * S16_WIDTH;
        if (cols == 0xFFFFF)
        {
            int k = COLS / 4;
            __asm__ volatile (
                "1:  tst.b   (%0)        \n"
                "    tst.b   (%1)        \n"
                "    tst.b   16(%0)      \n"
                "    tst.b   16(%1)      \n"
                "    tst.b   32(%0)      \n"
                "    tst.b   32(%1)      \n"
                "    tst.b   48(%0)      \n"
                "    tst.b   48(%1)      \n"
                "    lea     64(%0),%0   \n"
                "    lea     64(%1),%1   \n"
                "    subq.l  #1,%2       \n"
                "    bne.s   1b          \n"
                : "+a" (a), "+a" (b), "+d" (k) : : "cc");
        }
    }
}
#endif

void e256_row8(const uint8_t* px, int row, uint32_t cols)
{
    uint8_t* sh = cur->sh + row * S16_WIDTH;
    uint8_t* d = scr + row * row_bytes;
    cols |= cur->dirty[row];
    cur->dirty[row] = 0;
    if (cols == 0xFFFFF) { atari_c2p8b_row(px, sh, d, COLS, cur->planes - scr); return; }
#if defined(C2PCOLS) && defined(C2PXOR)
    if (cols) atari_c2p8b_cols(px, sh, d, cols);
    return;
#endif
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

uint16_t e256_rgb(uint8_t p) { return pen_rgb[p]; }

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
    for (int i = 0; i < E256_SCREENS; i++) { buf[i].sh = sheet_alloc(0); buf[i].planes = sheet_alloc(0); }
    if (!m || !g_px8 || !g_fond8) return false;
    for (int i = 0; i < E256_SCREENS; i++)
    {
        if (!buf[i].sh || !buf[i].planes) return false;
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
