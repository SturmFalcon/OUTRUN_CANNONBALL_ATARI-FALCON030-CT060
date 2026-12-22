/***************************************************************************
    [EXPÉRIMENTAL, -DSPRCACHE] Sprites kept ready at the size they are drawn (68060, fast RAM).

    The game shows the same trees, signs and cars again and again at the same 128 zoom steps:
    about 90 % of the sprite surface is a shape already drawn earlier (measured, three drives).
    The first time, it is drawn the ordinary way; it is then worked out while the game waits for
    the next step (idle(), a few rows at a time, so it costs the picture nothing) and kept as runs of pixels in their final colours,
    left to right; drawing it again is a plain copy: no zoom, no transparency test, no colour
    table per pixel.

    A shape = everything its pixels depend on except its position (struct Key). Kept as:
      rows:  one Row per row, in drawing order
      runs:  int16 skip * 2, int16 n, then n colours   (n > 0: opaque)
             int16 skip * 2, int16 -n                (n pixels darkened)
             int16 any,  int16 0                   (end of the row)
    When the memory reserved for them is full, everything is forgotten and it starts again.

    Copyright (c) port authors. See license.txt for more details.
***************************************************************************/
namespace sprcache
{
    struct Key { uint32_t a, b, c, d; };
    struct Row { uint32_t runs; int16_t left, right; };     // offset of its runs / 2 in the pool; first and last pixel (left > right: none)
    struct Shape { Key k; uint32_t rows; int16_t height; uint8_t state, seen; };   // state 0 free, 1 kept, 2 not yet, 3 never
    enum { SLOTS = 32768, LIMIT = 24576 };

    static Shape*    tab = 0;
    static uint8_t*  pool = 0;
    static uint32_t  size = 0, used = 0, count = 0;
    static bool      tried = false;
    uint32_t g_hit = 0, g_built = 0, g_direct = 0, g_flush = 0, g_peak = 0;     // statistics

    static bool start()
    {
        if (tried) return pool != 0;
        tried = true;
        if (!spr_dec || !spr_leadf) return false;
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
        uint16_t ttab[16];
    };
    enum { JOBS = 128, LATE = 4 };
    static Job       job[JOBS];
    static uint32_t  job_w = 0, job_r = 0;
    static int32_t   at_row = -1, at_yacc, at_addr;             // progress of the current one, -1 = not begun
    static uint32_t  at_rows, at_byte;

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
        if (at_row < 0)
        {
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
            const int32_t words = endt[at_addr], f = lead[at_addr], l = last[at_addr];
            if (words >= SPR_ENDCAP) { finish(3); return; }         // no end mark: always drawn the ordinary way
            int32_t k0 = 0, k1 = 0;                                 // screen pixels k0..k1-1 (see span_row)
            if (f >= 0)
            {
                k0 = (f * 0x200 + hzoom - 1) / hzoom;
                k1 = ((l + 1) * 0x200 + hzoom - 1) / hzoom;
                const int32_t kk = (words * 8 * 0x200 + hzoom - 1) / hzoom;
                if (k1 > kk) k1 = kk;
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
                bool any = false;
                for (int32_t i = 0; i < n; i++, x++, pos += dpos)
                {
                    const int32_t q = pos >> 9;
                    const uint16_t c = j.ttab[src[j.flip ? -q : q]];
                    const int now = !c ? 0 : c == 0x8000 ? 2 : 1;
                    if (now)
                    {
                        if (now != kind)
                        {
                            *o++ = (int16_t)(any ? (x - end) * 2 : 0);
                            if (!any) { r->left = (int16_t)x; any = true; }
                            len = o++;
                            *len = 0;
                        }
                        if (now == 1) { *o++ = (int16_t)c; ++*len; } else --*len;
                        end = x + 1;
                        r->right = (int16_t)x;
                    }
                    kind = now;
                }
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

    static void ask(Shape* s, int bank, int32_t addr, int32_t pitch, int32_t vzoom, int32_t hzoom, int flip, int32_t xdelta, int32_t height, const uint16_t* ttab)
    {
        if (job_w - job_r >= JOBS)                                  // full: the oldest gives way,
        {                                                           // it is asked for again if it comes back
            job[job_r++ % JOBS].s->seen = 255;
            at_row = -1;
        }
        Job& j = job[job_w++ % JOBS];
        j.s = s; j.bank = bank; j.flip = flip; j.addr = addr; j.pitch = pitch;
        j.vzoom = vzoom; j.hzoom = hzoom; j.xdelta = xdelta; j.height = height;
        std::memcpy(j.ttab, ttab, sizeof(j.ttab));
        s->seen = 0;
    }

    static inline void copy(uint16_t* d, const int16_t* s, int n)
    {
        if (n & 1) *d++ = *s++;
        for (n >>= 1; n > 0; n--) { *(uint32_t*)d = *(const uint32_t*)s; d += 2; s += 2; }
    }
    static inline void darken(uint16_t* d, int n)
    {
        for (; n > 0; n--, d++) *d = (uint16_t)((*d & 0x0fff) + 0x1000);
    }
    // All the runs of a row that is wholly inside the window.
    static inline void whole_row(uint16_t* d, const int16_t* o)
    {
        uint32_t n, c;
        const uint32_t m = 0x0fff0fff, a = 0x10001000;
        __asm__ volatile (
            "1:  adda.w  (%1)+,%0        \n"
            "    move.w  (%1)+,%2        \n"
            "    ble.s   5f              \n"
            "    lsr.w   #1,%2           \n"
            "    bcc.s   2f              \n"
            "    move.w  (%1)+,(%0)+     \n"
            "    tst.w   %2              \n"
            "    beq.s   1b              \n"
            "2:  subq.w  #1,%2           \n"
            "3:  move.l  (%1)+,%3        \n"
            "    move.l  %3,(%0)+        \n"
            "    dbra    %2,3b           \n"
            "    bra.s   1b              \n"
            "5:  beq.s   9f              \n"
            "    neg.w   %2              \n"
            "    lsr.w   #1,%2           \n"
            "    bcc.s   6f              \n"
            "    move.w  (%0),%3         \n"
            "    and.w   %4,%3           \n"
            "    add.w   %5,%3           \n"
            "    move.w  %3,(%0)+        \n"
            "    tst.w   %2              \n"
            "    beq.s   1b              \n"
            "6:  subq.w  #1,%2           \n"
            "7:  move.l  (%0),%3         \n"
            "    and.l   %4,%3           \n"
            "    add.l   %5,%3           \n"
            "    move.l  %3,(%0)+        \n"
            "    dbra    %2,7b           \n"
            "    bra.s   1b              \n"
            "9:                          \n"
            : "+a" (d), "+a" (o), "=&d" (n), "=&d" (c) : "d" (m), "d" (a) : "cc", "memory");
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
    static void draw(const Shape* s, uint16_t* pixels, int32_t width, int32_t h, int32_t x, int32_t top, int32_t ydelta, int32_t x1, int32_t x2)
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
        uint16_t* row = pixels + y * width;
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
                    p += o[0] >> 1;
                    const int c = o[1];
                    o += 2;
                    if (!c || p >= x2) break;
                    const int m = c > 0 ? c : -c;
                    const int32_t from = p < x1 ? x1 : p, to = p + m > x2 ? x2 : p + m;
                    if (to > from)
                    {
                        if (c > 0) copy(row + from, o + (from - p), to - from);
                        else darken(row + from, to - from);
                    }
                    p += m;
                    if (c > 0) o += c;
                }
                if (a < x1) a = x1;
                if (b >= x2) b = x2 - 1;
            }
#ifdef CIELFIXE
            g_touch[y] |= (0xffffffffu << (a >> 4)) & ~(0xfffffffeu << (b >> 4));
#endif
        }
    }
}
