/***************************************************************************
    [EXPÉRIMENTAL, -DOCTETS] sprcache.inc for a picture in pens (atari/octets.hpp).
    Runs hold pens: int16 skip, int16 n, then n bytes (one more if n is odd); -n = n pixels in the
    shade; n = 0 ends the row. A shape is made again when its palette lost a pen (g_pal_ver).
    direct() draws a shape that is not ready.
    Copyright (c) port authors. See license.txt for more details.
***************************************************************************/
namespace sprcache8
{
    struct Key { uint32_t a, b, c, d; };
    struct Row { uint32_t runs; int16_t left, right; };     // offset of its runs / 2 in the pool; first and last pixel (left > right: none)
    struct Shape { Key k; uint32_t rows, ver; int16_t height; uint8_t state, seen; };   // state 0 free, 1 kept, 2 not yet, 3 never
    enum { SLOTS = 32768, LIMIT = 24576 };

    static Shape*    tab = 0;
    static uint8_t*  pool = 0;
    static uint32_t  size = 0, used = 0, count = 0;
    static bool      tried = false;
    uint32_t g_hit = 0, g_built = 0, g_direct = 0, g_flush = 0, g_peak = 0;     // statistics

#ifdef DIRECT2
    // [-DDIRECT2] What a row needs to know, from its first word on, in one long instead of three
    // tables: first opaque pixel << 16 | last one, already cut at the end of the row. NO_END: no
    // end mark. Negative: nothing to draw. One table for each way of reading.
    enum { NO_END = 0xffff, WORDS = 0x100000 >> 2 };     // (hwsprites::SPRITES_LENGTH)
    static uint32_t* edges[2] = { 0, 0 };

    static void edges_build()
    {
        const uint32_t n = WORDS;
        for (int w = 0; w < 2; w++)
        {
            uint32_t* e = (uint32_t*)std::malloc(n * 4);
            if (!e) { std::free(edges[0]); edges[0] = 0; return; }
            const uint16_t* endt = w ? spr_endb : spr_endf;
            const int16_t* lead = w ? spr_leadb : spr_leadf;
            const int16_t* last = w ? spr_lastb : spr_lastf;
            for (uint32_t i = 0; i < n; i++)
            {
                const int32_t words = endt[i], f = lead[i];
                int32_t l = last[i];
                if (l >= words * 8) l = words * 8 - 1;
                e[i] = words >= SPR_ENDCAP ? (uint32_t)NO_END : f < 0 ? 0xffffffffu : (uint32_t)f << 16 | (uint32_t)l;
            }
            edges[w] = e;
        }
    }

    // The smallest k with k * hzoom >= f * 0x200, recip = 0x800000 / hzoom: no division.
    static inline int32_t first_at(int32_t f, int32_t hzoom, uint32_t recip)
    {
        int32_t k = (int32_t)(((uint32_t)f * recip) >> 14);
        while (k * hzoom < f * 0x200) k++;
        return k;
    }
#endif

    static bool start()
    {
        if (tried) return pool != 0;
        tried = true;
        if (!spr_dec || !spr_leadf) return false;
#ifdef DIRECT2
        edges_build();
#endif
#ifndef SPRCACHE_MB
#define SPRCACHE_MB 48
#endif
        // Not more than a third of what is free, and not worth it below 4 MB.
        for (size = (uint32_t)SPRCACHE_MB << 20; size >= (4u << 20) && !pool; )
        {
            void* reserve = std::malloc(size * 2);
            if (reserve) { std::free(reserve); pool = (uint8_t*)std::malloc(size + 16); }
            if (!pool) size >>= 1;
        }
        if (pool) tab = (Shape*)std::calloc(SLOTS, sizeof(Shape));
        if (!tab) { std::free(pool); pool = 0; return false; }
        pool = (uint8_t*)(((unsigned long)pool + 15) & ~15UL);
        return true;
    }

    static inline Shape* find(const Key& k)
    {
        uint32_t h = k.a * 0x9E3779B1u ^ (k.b + (k.c << 7)) * 0x85EBCA6Bu ^ k.d * 0xC2B2AE35u;
        h ^= h >> 15;
        for (;; h++)
        {
            Shape* s = &tab[h & (SLOTS - 1)];
            if (!s->state) return s;
            if (s->k.a == k.a && s->k.b == k.b && s->k.c == k.c && s->k.d == k.d) return s;
        }
    }

    // Shapes waiting to be worked out, and the one being worked out (always the oldest).
    struct Job
    {
        Shape* s; int16_t bank, flip; int32_t addr, pitch, vzoom, hzoom, xdelta, height;
        uint32_t color; uint8_t shadow;
    };
    enum { JOBS = 128, LATE = 4 };
    static Job       job[JOBS];
    static uint32_t  job_w = 0, job_r = 0;
    static int32_t   at_row = -1, at_yacc, at_addr;             // progress of the current one, -1 = not begun
    static uint32_t  at_rows, at_byte, at_ver;
    static int16_t   at_pen[16];                // pixel value -> pen, or:
    enum { HOLE = -1, SHADE = -2, ASK = -3 };   // nothing drawn, darkened, pen not asked for yet

    // The state of a 16-colour palette.
    static inline uint32_t pal_ver(uint32_t color) { return g_pal_ver[color >> 3] + g_pal_ver[(color >> 3) + 1]; }

    static void pens_of(int16_t* t, uint8_t shadow)
    {
        for (int q = 0; q < 16; q++) t[q] = ASK;
        t[0] = t[15] = HOLE;
        if (shadow) t[10] = SHADE;
    }

    static void flush()
    {
        std::memset(tab, 0, SLOTS * sizeof(Shape));
        used = count = 0;
        job_w = job_r = 0;
        at_row = -1;
        g_flush++;
    }

    static void finish(int state)
    {
        Shape* s = job[job_r % JOBS].s;
        if (state == 1)
        {
            s->rows = at_rows;
            s->height = (int16_t)job[job_r % JOBS].height;
            s->ver = at_ver;
            used = at_byte;
            if (used > g_peak) g_peak = used;
            g_built++;
        }
        s->state = (uint8_t)state;
        job_r++;
        at_row = -1;
    }

    // Works out up to `rows` rows of the oldest shape waiting.
    static void work(int32_t rows)
    {
        const Job& j = job[job_r % JOBS];
        const uint8_t*  dec  = spr_dec + 0x10000 * 8 * j.bank;
        const uint16_t* endt = (j.flip ? spr_endb : spr_endf) + 0x10000 * j.bank;
        const int16_t*  lead = (j.flip ? spr_leadb : spr_leadf) + 0x10000 * j.bank;
        const int16_t*  last = (j.flip ? spr_lastb : spr_lastf) + 0x10000 * j.bank;
        const int32_t hzoom = j.hzoom;
        if (at_row >= 0 && at_ver != pal_ver(j.color)) at_row = -1;
        if (at_row < 0)
        {
            pens_of(at_pen, j.shadow);
            at_ver = pal_ver(j.color);
            at_row = at_yacc = 0;
            at_addr = j.addr;
            at_rows = (used + 3) & ~3u;
            at_byte = at_rows + j.height * sizeof(Row);
            if (at_byte > size) { finish(3); return; }
        }
        for (; rows > 0 && at_row < j.height; rows--, at_row++)
        {
            Row* r = (Row*)(pool + at_rows) + at_row;
            r->runs = at_byte >> 1;
            r->left = 1; r->right = 0;
            const int32_t words = endt[at_addr], f = lead[at_addr];
            int32_t l = last[at_addr];
            if (words >= SPR_ENDCAP) { finish(3); return; }         // no end mark: always drawn the ordinary way
            int32_t k0 = 0, k1 = 0;                                 // screen pixels k0..k1-1 (see span_row)
            if (f >= 0)
            {
                if (l >= words * 8) l = words * 8 - 1;
                k0 = (f * 0x200 + hzoom - 1) / hzoom;
                k1 = ((l + 1) * 0x200 + hzoom - 1) / hzoom;
                if (k1 > 2000) { finish(3); return; }
            }
            const int32_t n = k1 - k0;
            if (at_byte + (n > 0 ? n * 6 : 0) + 16 > size) { finish(3); return; }
            int16_t* o = (int16_t*)(pool + at_byte);
            if (n > 0)
            {
                const uint8_t* src = dec + at_addr * 8 + (j.flip ? 7 : 0);
                const int32_t k = j.xdelta > 0 ? k0 : k1 - 1;       // always from left to right
                const int32_t dk = j.xdelta > 0 ? 1 : -1;
                int32_t pos = k * hzoom, dpos = dk * hzoom;
                int32_t x = k * dk, end = x;                        // relative to the sprite's x
                int kind = 0;                                       // 1 opaque, 2 darkened
                int16_t* len = 0;
                uint8_t* w = 0;                                     // where the next pen goes
                bool any = false;
                for (int32_t i = 0; i < n; i++, x++, pos += dpos)
                {
                    const int32_t q = pos >> 9;
                    const int v = src[j.flip ? -q : q];
                    int c = at_pen[v];
                    if (c == ASK) c = at_pen[v] = PEN(j.color + v);
                    const int now = c == HOLE ? 0 : c == SHADE ? 2 : 1;
                    if (now)
                    {
                        if (now != kind)
                        {
                            if (w) { o = (int16_t*)(((unsigned long)w + 1) & ~1UL); w = 0; }
                            *o++ = (int16_t)(any ? x - end : 0);
                            if (!any) { r->left = (int16_t)x; any = true; }
                            len = o++;
                            *len = 0;
                            if (now == 1) w = (uint8_t*)o;
                        }
                        if (now == 1) { *w++ = (uint8_t)c; ++*len; } else --*len;
                        end = x + 1;
                        r->right = (int16_t)x;
                    }
                    kind = now;
                }
                if (w) o = (int16_t*)(((unsigned long)w + 1) & ~1UL);
            }
            *o++ = 0; *o++ = 0;
            at_byte = (uint32_t)((uint8_t*)o - pool);
            at_yacc += j.vzoom;
            at_addr += j.pitch * (at_yacc >> 9);
            at_yacc &= 0x1ff;
        }
        if (at_row >= j.height) finish(1);
    }

    // Called again and again while the game waits.
    void idle()
    {
        if (job_r != job_w) work(4);
    }

    static void ask(Shape* s, int bank, int32_t addr, int32_t pitch, int32_t vzoom, int32_t hzoom, int flip, int32_t xdelta, int32_t height, uint32_t color, uint8_t shadow)
    {
        if (job_w - job_r >= JOBS)                                  // full: the oldest gives way,
        {                                                           // it is asked for again if it comes back
            job[job_r++ % JOBS].s->seen = 255;
            at_row = -1;
        }
        Job& j = job[job_w++ % JOBS];
        j.s = s; j.bank = bank; j.flip = flip; j.addr = addr; j.pitch = pitch;
        j.vzoom = vzoom; j.hzoom = hzoom; j.xdelta = xdelta; j.height = height;
        j.color = color; j.shadow = shadow;
        s->seen = 0;
    }

    static inline void copy(uint8_t* d, const uint8_t* s, int n)
    {
        for (int k = n >> 2; k > 0; k--) { *(long8*)d = *(const long8*)s; d += 4; s += 4; }
        if (n & 2) { *(uint16_t __attribute__((may_alias))*)d = *(const uint16_t __attribute__((may_alias))*)s; d += 2; s += 2; }
        if (n & 1) *d = *s;
    }
#ifdef DIRECT3
    // Longs that are the same as the one before cost a comparison. Returns at the end of the longs, or at
    // one with a pen whose darkened pen is not known yet.
    static inline uint8_t* dark_longs(uint8_t* d, int32_t longs)
    {
        const uint8_t* const dark = g_dark;
        uint32_t v, seen, out, i = 0, t;
        __asm__ volatile (
            "    move.l  (%0),%4         \n"
            "    not.l   %4              \n"       // anything else than the first one
            "1:  move.l  (%0),%3         \n"
            "    cmp.l   %4,%3           \n"
            "    bne.s   3f              \n"
            "2:  move.l  %5,(%0)+        \n"
            "    subq.l  #1,%1           \n"
            "    bne.s   1b              \n"
            "    bra.s   4f              \n"
            "3:  move.l  %3,%4           \n"
            "    rol.l   #8,%3           \n"
            "    move.b  %3,%2           \n"
            "    rol.l   #8,%3           \n"
            "    move.b  (%7,%2.l),%5    \n"
            "    move.b  %3,%2           \n"
            "    lsl.l   #8,%5           \n"
            "    rol.l   #8,%3           \n"
            "    move.b  (%7,%2.l),%5    \n"
            "    move.b  %3,%2           \n"
            "    lsl.l   #8,%5           \n"
            "    rol.l   #8,%3           \n"
            "    move.b  (%7,%2.l),%5    \n"
            "    move.b  %3,%2           \n"
            "    lsl.l   #8,%5           \n"
            "    move.b  (%7,%2.l),%5    \n"
            "    move.l  %5,%6           \n"       // a byte 0xff in it? (~x has a zero byte)
            "    move.l  %5,%3           \n"
            "    not.l   %6              \n"
            "    sub.l   #0x01010101,%6  \n"
            "    and.l   %3,%6           \n"
            "    and.l   #0x80808080,%6  \n"
            "    beq.s   2b              \n"
            "4:                          \n"
            : "+a" (d), "+d" (longs), "+d" (i), "=&d" (v), "=&d" (seen), "=&d" (out), "=&d" (t) : "a" (dark) : "cc", "memory");
        return d;
    }
    static inline void darken(uint8_t* d, int n)
    {
        for (; n > 0 && ((unsigned long)d & 3); n--, d++) *d = DARK(*d);
        while (n >= 4)
        {
            uint8_t* const e = dark_longs(d, n >> 2);
            n -= e - d;
            d = e;
            if (n < 4) break;
            for (int i = 0; i < 4; i++, n--, d++) *d = DARK(*d);
        }
        for (; n > 0; n--, d++) *d = DARK(*d);
    }
#else
    static inline void darken(uint8_t* d, int n)
    {
        for (; n > 0 && ((unsigned long)d & 3); n--, d++) *d = DARK(*d);
        // Mostly over the road, where long after long is the same.
        uint32_t seen = 0, dark = 0;
        for (bool any = false; n >= 4; n -= 4, d += 4)
        {
            const uint32_t v = *(const long8*)d;
            if (v != seen || !any)
            {
                seen = v; any = true;
                const uint8_t a = DARK(d[0]);
                if (v == (v & 255) * 0x01010101u) dark = a * 0x01010101u;
                else dark = (uint32_t)a << 24 | (uint32_t)DARK(d[1]) << 16 | (uint32_t)DARK(d[2]) << 8 | DARK(d[3]);
            }
            *(long8*)d = dark;
        }
        for (; n > 0; n--, d++) *d = DARK(*d);
    }
#endif
    // All the runs of a row that is wholly inside the window.
    static inline void whole_row(uint8_t* d, const int16_t* o)
    {
        for (;;)
        {
            int32_t n, c;
            __asm__ volatile (
                "1:  adda.w  (%1)+,%0        \n"
                "    moveq   #0,%2           \n"
                "    move.w  (%1)+,%2        \n"
                "    ble.s   5f              \n"
                "    move.l  %2,%3           \n"
                "    lsr.l   #2,%3           \n"
                "    beq.s   3f              \n"
                "2:  move.l  (%1)+,(%0)+     \n"
                "    subq.l  #1,%3           \n"
                "    bne.s   2b              \n"
                "3:  lsr.l   #1,%2           \n"        // C = odd
                "    bcs.s   4f              \n"
                "    lsr.l   #1,%2           \n"
                "    bcc.s   1b              \n"
                "    move.w  (%1)+,(%0)+     \n"
                "    bra.s   1b              \n"
                "4:  lsr.l   #1,%2           \n"
                "    bcc.s   6f              \n"
                "    move.w  (%1)+,(%0)+     \n"
                "6:  move.b  (%1),(%0)+      \n"
                "    addq.l  #2,%1           \n"
                "    bra.s   1b              \n"
                "5:  ext.l   %2              \n"
                : "+a" (d), "+a" (o), "=&d" (n), "=&d" (c) : : "cc", "memory");
            if (!n) return;
            darken(d, -n);
            d -= n;
        }
    }

    static int budget = 0;                      // shapes that may still be worked out within this picture

    // The game never waits: work this one out now, before the others.
    static void now(Shape* s)
    {
        if (budget <= 0) return;
        budget--;
        for (uint32_t i = job_r; i != job_w; i++)
            if (job[i % JOBS].s == s)
            {
                if (i != job_r)
                {
                    std::swap(job[i % JOBS], job[job_r % JOBS]);
                    at_row = -1;
                }
                while (s->state == 2) work(1000);
                return;
            }
    }

    // The shape at x, rows from top on (going down or up), inside columns x1..x2-1.
    static void draw(const Shape* s, uint8_t* pixels, int32_t width, int32_t h, int32_t x, int32_t top, int32_t ydelta, int32_t x1, int32_t x2)
    {
        const Row* r = (const Row*)(pool + s->rows);
        int32_t y = top, n = s->height;
        if (ydelta > 0)
        {
            if (y < 0) { r -= y; n += y; y = 0; }
            if (n > h - y) n = h - y;
        }
        else
        {
            if (y >= h) { const int32_t c = y - (h - 1); r += c; n -= c; y = h - 1; }
            if (n > y + 1) n = y + 1;
        }
        uint8_t* row = pixels + y * width;
        const int32_t step = ydelta * width;
        for (; n > 0; n--, r++, y += ydelta, row += step)
        {
            if (!g_row_draw[y] || r->left > r->right) continue;
            int32_t a = x + r->left, b = x + r->right;
            const int16_t* o = (const int16_t*)(pool + r->runs * 2);
            if (a >= x1 && b < x2)
            {
                whole_row(row + a, o);
            }
            else
            {
                if (b < x1 || a >= x2) continue;
                int32_t p = a;
                for (;;)
                {
                    p += o[0];
                    const int c = o[1];
                    o += 2;
                    if (!c || p >= x2) break;
                    const int m = c > 0 ? c : -c;
                    const int32_t from = p < x1 ? x1 : p, to = p + m > x2 ? x2 : p + m;
                    if (to > from)
                    {
                        if (c > 0) copy(row + from, (const uint8_t*)o + (from - p), to - from);
                        else darken(row + from, to - from);
                    }
                    p += m;
                    if (c > 0) o += (c + 1) >> 1;
                }
                if (a < x1) a = x1;
                if (b >= x2) b = x2 - 1;
            }
            g_touch[y] |= (0xffffffffu << (a >> 4)) & ~(0xfffffffeu << (b >> 4));
        }
    }

    // Pixel value v.
    static inline void put(uint8_t* d, int16_t* t, int v, uint32_t color)
    {
        int c = t[v];
        if (c == HOLE) return;
        if (c == ASK) c = t[v] = PEN(color + v);
        *d = c == SHADE ? DARK(*d) : (uint8_t)c;
    }

    // A shape that is not ready, pixel by pixel; same limits as the ordinary drawing.
    static void direct_c(uint8_t* pixels, int bank, int32_t addr, int32_t pitch, int32_t vzoom, int32_t hzoom, int flip, int32_t xdelta,
                       int32_t height, uint32_t color, uint8_t shadow, int32_t xpos, int32_t top, int32_t ydelta, int32_t x1, int32_t x2)
    {
        const uint8_t*  dec  = spr_dec + 0x10000 * 8 * bank;
        const uint16_t* endt = (flip ? spr_endb : spr_endf) + 0x10000 * bank;
        const int16_t*  lead = (flip ? spr_leadb : spr_leadf) + 0x10000 * bank;
        const int16_t*  last = (flip ? spr_lastb : spr_lastf) + 0x10000 * bank;
        int16_t t[16];
        pens_of(t, shadow);
        int32_t yacc = 0;
#ifdef DIRECT2
        const uint32_t* const edge = edges[1] ? edges[flip] + 0x10000 * bank : 0;
        const uint32_t recip = 0x800000u / (uint32_t)hzoom;
#endif
        for (int32_t y = top; height > 0; height--, y += ydelta)
        {
            if (y >= 0 && y < S16_HEIGHT && g_row_draw[y])
            {
                int32_t k0 = 0, k1 = 0;
#ifdef DIRECT2
                int32_t words = 0;
                if (edge)
                {
                    const uint32_t e = edge[addr];
                    if (e == NO_END)
                    {
                        words = SPR_ENDCAP;
                        k1 = xdelta > 0 ? x2 - xpos : xpos - x1 + 1;
                    }
                    else if ((int32_t)e >= 0)
                    {
                        k0 = first_at((int32_t)(e >> 16), hzoom, recip);
                        k1 = first_at((int32_t)(e & 0xffff) + 1, hzoom, recip);
                    }
                }
                else
                {
                words = endt[addr];
                const int32_t f = lead[addr];
#else
                const int32_t words = endt[addr], f = lead[addr];
#endif
                int32_t l = last[addr];
                if (words >= SPR_ENDCAP)                        // no end mark: up to the edge
                    k1 = xdelta > 0 ? x2 - xpos : xpos - x1 + 1;
                else if (f >= 0)
                {
                    if (l >= words * 8) l = words * 8 - 1;
                    k0 = (f * 0x200 + hzoom - 1) / hzoom;
                    k1 = ((l + 1) * 0x200 + hzoom - 1) / hzoom;
                }
#ifdef DIRECT2
                }
#endif
                // k0..k1-1 inside the window
                if (xdelta > 0) { if (k0 < x1 - xpos) k0 = x1 - xpos; if (k1 > x2 - xpos) k1 = x2 - xpos; }
                else            { if (k0 < xpos - (x2 - 1)) k0 = xpos - (x2 - 1); if (k1 > xpos - x1 + 1) k1 = xpos - x1 + 1; }
                if (k1 > k0)
                {
                    uint8_t* d = pixels + y * S16_WIDTH + xpos + (xdelta > 0 ? k0 : -k0);
                    if (words >= SPR_ENDCAP)
                        for (int32_t k = k0, pos = k0 * hzoom; k < k1; k++, d += xdelta, pos += hzoom)
                        {
                            const int32_t q = pos >> 9;
                            put(d, t, dec[(((addr + (flip ? -(q >> 3) : q >> 3)) & 0xffff) << 3) + (flip ? 7 - (q & 7) : q & 7)], color);
                        }
                    else
                    {
                        // Backwards in the sprite: -(pos >> 9) = (511 - pos) >> 9.
                        const uint8_t* src = dec + addr * 8 + (flip ? 7 : 0);
                        int32_t pos = flip ? 511 - k0 * hzoom : k0 * hzoom;
                        const int32_t dpos = flip ? -hzoom : hzoom;
                        const int32_t nine = 9;
                        int32_t n = k1 - k0;
                        int32_t at = pos >> 9;          // one pixel ahead, so that no address waits for its register
                        pos += dpos;
                        const int16_t* tp = t;
                        int32_t step = dpos, shift = nine, dx = xdelta;
                        while (n > 0)
                        {
                            uint32_t v = 0;             // pixels with a pen or nothing to draw; stops on another
                            int32_t c;
                            __asm__ volatile (
                                "1:  move.b  (%5,%10.l),%2   \n"
                                "    move.l  %1,%10          \n"
                                "    add.l   %7,%1           \n"
                                "    asr.l   %8,%10          \n"
                                "    move.w  (%6,%2.l*2),%4  \n"
                                "    bmi.s   3f              \n"
                                "    move.b  %4,(%0)         \n"
                                "2:  add.l   %9,%0           \n"
                                "    subq.l  #1,%3           \n"
                                "    bne.s   1b              \n"
                                "    bra.s   4f              \n"
                                "3:  addq.w  #1,%4           \n"       // HOLE = -1
                                "    beq.s   2b              \n"
                                "4:                          \n"
                                : "+a" (d), "+d" (pos), "+d" (v), "+d" (n), "=&d" (c), "+a" (src), "+a" (tp), "+r" (step), "+d" (shift), "+r" (dx), "+d" (at)
                                : : "cc", "memory");
                            if (n <= 0) break;
                            put(d, t, v, color);
                            d += xdelta;
                            n--;
                        }
                    }
                    const int32_t xa = xdelta > 0 ? xpos + k0 : xpos - (k1 - 1), xb = xdelta > 0 ? xpos + k1 - 1 : xpos - k0;
                    g_touch[y] |= (0xffffffffu << (xa >> 4)) & ~(0xfffffffeu << (xb >> 4));
                }
            }
            yacc += vzoom;
            addr += pitch * (yacc >> 9);
            yacc &= 0x1ff;
        }
    }

#ifdef DIRECT3
    static void put_slow(uint8_t* d, int16_t* t, int32_t v, uint32_t color) { put(d, t, v, color); }
#include "spr8_asm.inc"
#endif

    static void direct(uint8_t* pixels, int bank, int32_t addr, int32_t pitch, int32_t vzoom, int32_t hzoom, int flip, int32_t xdelta,
                       int32_t height, uint32_t color, uint8_t shadow, int32_t xpos, int32_t top, int32_t ydelta, int32_t x1, int32_t x2)
    {
#ifdef DIRECT3
        if (edges[1])
        {
            int32_t y = top, yacc = 0;
            for (; height > 0 && (ydelta > 0 ? y < 0 : y >= S16_HEIGHT); height--, y += ydelta)
            {
                yacc += vzoom;
                addr += pitch * (yacc >> 9);
                yacc &= 0x1ff;
            }
            const int32_t room = ydelta > 0 ? S16_HEIGHT - y : y + 1;
            if (height > room) height = room;
            if (height <= 0) return;
            int16_t t[16];
            pens_of(t, shadow);
            Direct q;
            q.rows = height;
            q.drawn = g_row_draw + y;
            q.touch = g_touch + y;
            q.line = pixels + y * S16_WIDTH + xpos;
            q.addr = addr; q.yacc = yacc; q.vzoom = vzoom; q.pitch = pitch;
            q.ydelta = ydelta; q.ytouch = ydelta * 4; q.yline = ydelta * S16_WIDTH;
            q.edge = edges[flip] + 0x10000 * bank;
            q.src = spr_dec + 0x10000 * 8 * bank + (flip ? 7 : 0);
            q.recip = 0x800000u / (uint32_t)hzoom;
            q.hzoom = hzoom;
            q.lo = xdelta > 0 ? x1 - xpos : xpos - (x2 - 1);
            q.hi = xdelta > 0 ? x2 - xpos : xpos - x1 + 1;
            q.color = color; q.xpos = xpos;
            q.sign = flip ? -1 : 0; q.bias = flip ? 512 : 0; q.step = flip ? -hzoom : hzoom;
            q.put = put_slow; q.t = t; q.dark = g_dark;
            for (;;)
            {
                if (xdelta > 0) direct_right(&q); else direct_left(&q);
                if (q.rows <= 0) return;
                // A row without an end mark.
                const int32_t at = q.drawn - g_row_draw;
                direct_c(pixels, bank, q.addr, pitch, vzoom, hzoom, flip, xdelta, 1, color, shadow, xpos, at, ydelta, x1, x2);
                if (!--q.rows) return;
                q.drawn += q.ydelta; q.touch += ydelta; q.line += q.yline;
                q.yacc += vzoom;
                q.addr += pitch * (q.yacc >> 9);
                q.yacc &= 0x1ff;
            }
        }
#endif
        direct_c(pixels, bank, addr, pitch, vzoom, hzoom, flip, xdelta, height, color, shadow, xpos, top, ydelta, x1, x2);
    }
}
