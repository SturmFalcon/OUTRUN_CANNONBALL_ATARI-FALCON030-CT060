/***************************************************************************
    [EXPÉRIMENTAL, -DOCTETS] The road in pens (atari/octets.hpp). Included by hwroad.cpp.
    Same pixels as render_foreground_lores(), at full resolution.
    Copyright (c) port authors. See license.txt for more details.
***************************************************************************/
#include <cstdlib>
#include <cstring>

// d[i] = tab[s[i]]
static inline void road8_one(uint8_t* d, const uint8_t* s, const uint8_t* tab, int n)
{
    uint32_t v = 0, w, k;
    if (n >= 4)
    {
        k = (n >> 2) - 1;
        __asm__ volatile (
            "1:  move.l  (%1)+,%3        \n"
            "    .rept   4               \n"
            "    rol.l   #8,%3           \n"
            "    move.b  %3,%2           \n"
            "    move.b  (%5,%2.l),(%0)+ \n"
            "    .endr                   \n"
            "    dbra    %4,1b           \n"
            : "+a" (d), "+a" (s), "+d" (v), "=&d" (w), "+d" (k) : "a" (tab) : "cc", "memory");
    }
    for (n &= 3; n > 0; n--) *d++ = tab[*s++];
}

// d[i] = lut[a[i] * 8 + b[i]], values 0..7
static inline void road8_two(uint8_t* d, const uint8_t* a, const uint8_t* b, const uint8_t* lut, int n)
{
    uint32_t v = 0, w, x, k;
    if (n >= 4)
    {
        k = (n >> 2) - 1;
        __asm__ volatile (
            "1:  move.l  (%1)+,%4        \n"
            "    move.l  (%2)+,%5        \n"
            "    lsl.l   #3,%4           \n"        // no carry from one byte to the next
            "    or.l    %5,%4           \n"
            "    .rept   4               \n"
            "    rol.l   #8,%4           \n"
            "    move.b  %4,%3           \n"
            "    move.b  (%7,%3.l),(%0)+ \n"
            "    .endr                   \n"
            "    dbra    %6,1b           \n"
            : "+a" (d), "+a" (a), "+a" (b), "+d" (v), "=&d" (w), "=&d" (x), "+d" (k) : "a" (lut) : "cc", "memory");
    }
    for (n &= 3; n > 0; n--) *d++ = lut[*a++ * 8 + *b++];
}

#ifdef ROUTEPLATS
// [-DROUTEPLATS] A row of 320 road pixels holds only 8 or 9 stretches of one colour: every row of
// the road graphics is kept as the list of its stretches, and a row of the picture is filled
// stretch by stretch instead of being looked up pixel by pixel.
struct Flat { int16_t end, value; };            // up to this pixel of the 512, this value
#ifdef ROUTE_ASM
// [-DROUTE_ASM] Kept as what it adds to an offset in the table of pens: as road 0, and as road 1.
#define FLAT(v) ((int16_t)((v) << 13 | (v) << 2))
#else
#define FLAT(v) ((int16_t)(v))
#endif
static Flat*    flats = 0;
static uint32_t flat_row[513];                  // where the list of a row starts

void HWRoad::flats_build()
{
    std::free(flats);
    flats = 0;
    for (int turn = 0; turn < 2; turn++)        // count, then write
    {
        uint32_t n = 0;
        for (int r = 0; r < 513; r++)
        {
            const uint8_t* s = roads + r * 512;
            if (turn) flat_row[r] = n;
            // Both sides of the strip show value 3.
            for (int x = 0, v = 3; ; x++)
            {
                const int now = x < 512 ? s[x] : 3;
                if (now != v)
                {
                    if (turn) { flats[n].end = (int16_t)x; flats[n].value = FLAT(v); }
                    n++;
                    v = now;
                }
                if (x == 512) break;
            }
            if (turn) { flats[n].end = 0x7fff; flats[n].value = FLAT(3); }
            n++;
        }
        if (!turn && !(flats = (Flat*)std::malloc(n * sizeof(Flat)))) return;
    }
}

#ifdef ROUTE_ASM
// road8_flats() below for W = 320, all its state in registers.
//   a0 a1 the stretches, d1 d2 where they end, d3 d4 p0 p1, a2 pens, a3 the row
//   d0 the pen from pixel d7 to a6, d5 the next one, a4 a5 what is being filled
static void __attribute__((noinline)) road8_flats320(uint8_t* d, const Flat* a, int32_t p0, const Flat* b, int32_t p1, const uint32_t* pen)
{
    const void* q[6] = { a, b, pen, d, (const void*)p0, (const void*)p1 };
    __asm__ volatile (
        "    movem.l %%d2-%%d7/%%a2-%%a6,-(%%sp) \n"
        "    move.l  %0,%%a4         \n"
        "    movem.l (%%a4)+,%%a0-%%a3 \n"
        "    movem.l (%%a4),%%d3-%%d4 \n"
        "    subq.l  #4,%%a0         \n"
        "    subq.l  #4,%%a1         \n"
        "1:  addq.l  #4,%%a0         \n"
        "    cmp.w   (%%a0),%%d3     \n"
        "    bge.s   1b              \n"
        "2:  addq.l  #4,%%a1         \n"
        "    cmp.w   (%%a1),%%d4     \n"
        "    bge.s   2b              \n"
        "    move.w  (%%a0),%%d1     \n"
        "    ext.l   %%d1            \n"
        "    move.w  (%%a1),%%d2     \n"
        "    sub.l   %%d3,%%d1       \n"
        "    ext.l   %%d2            \n"
        "    moveq   #0,%%d6         \n"
        "    move.b  2(%%a0),%%d6    \n"
        "    sub.l   %%d4,%%d2       \n"
        "    add.b   3(%%a1),%%d6    \n"
        "    moveq   #0,%%d7         \n"
        "    move.l  (%%a2,%%d6.l),%%d0 \n"
        // how far does this pen go?
        "10: cmp.l   %%d1,%%d2       \n"
        "    blt.s   12f             \n"
        "    bgt.s   11f             \n"
        "    addq.l  #4,%%a1         \n"       // both end here
        "    move.w  (%%a1),%%d2     \n"
        "    ext.l   %%d2            \n"
        "    sub.l   %%d4,%%d2       \n"
        "11: cmp.l   #320,%%d1       \n"
        "    bge     19f             \n"
        "    addq.l  #4,%%a0         \n"
        "    move.l  %%d1,%%a6       \n"
        "    move.b  2(%%a0),%%d6    \n"
        "    move.w  (%%a0),%%d1     \n"
        "    add.b   3(%%a1),%%d6    \n"
        "    ext.l   %%d1            \n"
        "    sub.l   %%d3,%%d1       \n"
        "    move.l  (%%a2,%%d6.l),%%d5 \n"
        "    cmp.l   %%d0,%%d5       \n"
        "    beq.s   10b             \n"
        "    bra.s   20f             \n"
        "12: cmp.l   #320,%%d2       \n"
        "    bge.s   19f             \n"
        "    addq.l  #4,%%a1         \n"
        "    move.l  %%d2,%%a6       \n"
        "    move.b  2(%%a0),%%d6    \n"
        "    move.w  (%%a1),%%d2     \n"
        "    add.b   3(%%a1),%%d6    \n"
        "    ext.l   %%d2            \n"
        "    sub.l   %%d4,%%d2       \n"
        "    move.l  (%%a2,%%d6.l),%%d5 \n"
        "    cmp.l   %%d0,%%d5       \n"
        "    beq.s   10b             \n"
        // The last long may go beyond the end: what follows is drawn over it. The first one is not aligned.
        "20: moveq   #3,%%d6         \n"
        "    lea     3(%%a6),%%a5    \n"
        "    and.l   %%d7,%%d6       \n"
        "    lea     (%%a3,%%d7.l),%%a4 \n"
        "    beq.s   21f             \n"
        "    cmp.l   #316,%%d7       \n"
        "    bgt.s   30f             \n"
        "    move.l  %%d0,(%%a4)+    \n"
        "    sub.l   %%d6,%%a4       \n"
        "21: move.l  %%a5,%%d6       \n"
        "    move.l  %%a6,%%d7       \n"
        "    and.l   #-4,%%d6        \n"
        "    add.l   %%a3,%%d6       \n"
        "    sub.l   %%a4,%%d6       \n"
        "    lsr.l   #3,%%d6         \n"
        "    bcc.s   22f             \n"
        "    move.l  %%d0,(%%a4)+    \n"
        "22: lsr.l   #1,%%d6         \n"
        "    bcc.s   23f             \n"
        "    move.l  %%d0,(%%a4)+    \n"
        "    move.l  %%d0,(%%a4)+    \n"
        "23: tst.l   %%d6            \n"
        "    beq.s   25f             \n"
        "24: move.l  %%d0,(%%a4)+    \n"
        "    move.l  %%d0,(%%a4)+    \n"
        "    move.l  %%d0,(%%a4)+    \n"
        "    move.l  %%d0,(%%a4)+    \n"
        "    subq.l  #1,%%d6         \n"
        "    bne.s   24b             \n"
        "25: move.l  %%d5,%%d0       \n"
        "    cmp.l   #320,%%d7       \n"
        "    bne     10b             \n"
        "    bra.s   40f             \n"
        "19: move.l  #320,%%a6       \n"
        "    bra.s   20b             \n"
        "30: move.b  %%d0,(%%a4)+    \n"       // the last three pixels at most
        "    addq.l  #1,%%d7         \n"
        "    cmp.l   %%a6,%%d7       \n"
        "    bne.s   30b             \n"
        "    moveq   #0,%%d6         \n"
        "    bra.s   25b             \n"
        "40: movem.l (%%sp)+,%%d2-%%d7/%%a2-%%a6 \n"
        : : "a" (q) : "d0", "d1", "a0", "a1", "cc", "memory");
}
#endif

#ifndef ROUTE_ASM
// The stretches of road 0 and road 1 from pixels p0 and p1 of their strips on (negative: left of it).
// pen[value0 * 8 + value1] = the pen, four times.
static inline void road8_flats(uint8_t* d, const Flat* a, int p0, const Flat* b, int p1, const uint32_t* pen, int W)
{
    while (a->end <= p0) a++;
    while (b->end <= p1) b++;
    int ea = a->end - p0, eb = b->end - p1;
    int x = 0;
    uint32_t c = pen[a->value * 8 + b->value];
    for (;;)
    {
        int e;
        uint32_t next = c;
        do                                      // how far does this pen go?
        {
            e = ea < eb ? ea : eb;
            if (e >= W) { e = W; break; }
            if (ea == e) { a++; ea = a->end - p0; }
            if (eb == e) { b++; eb = b->end - p1; }
            next = pen[a->value * 8 + b->value];
        }
        while (next == c);
        // The last long may go beyond e: what follows is drawn over it.
        uint8_t* l = d + (x & ~3);
        uint8_t* end = d + ((e + 3) & ~3);
        uint32_t k = x & 3;
        __asm__ ("" : "+d" (k));             // no bit field instruction, 7 cycles on a 68060
        if (k)                                  // k pixels of the first long are kept
        {
            const uint32_t m = 0xffffffffu << (32 - 8 * k);
            *(long8*)l = (*(long8*)l & m) | (c & ~m);
            l += 4;
        }
        __asm__ volatile (
            "    move.l  %1,%2       \n"
            "    sub.l   %0,%2       \n"
            "    lsr.l   #4,%2       \n"
            "    beq.s   2f          \n"
            "1:  move.l  %3,(%0)+    \n"
            "    move.l  %3,(%0)+    \n"
            "    move.l  %3,(%0)+    \n"
            "    move.l  %3,(%0)+    \n"
            "    subq.l  #1,%2       \n"
            "    bne.s   1b          \n"
            "    bra.s   2f          \n"
            "3:  move.l  %3,(%0)+    \n"
            "2:  cmp.l   %1,%0       \n"
            "    bcs.s   3b          \n"
            : "+a" (l), "+a" (end), "=&d" (k) : "d" (c) : "cc", "memory");
        if (e == W) return;
        x = e;
        c = next;
    }
}
#endif
#endif

void HWRoad::foreground8(uint8_t* pixels)
{
    static const uint8_t priority_map[2][8] =
    {
        { 0x80,0x81,0x81,0x87,0,0,0,0x00 },
        { 0x81,0x81,0x81,0x8f,0,0,0,0x80 }
    };
    static const uint8_t used[5] = { 0, 1, 2, 3, 7 };       // the values a road pixel can have
    const uint16_t* roadram = ramBuff;
    const int W = S16_WIDTH, control = road_control & 3;
    const uint32_t shift = 0x5f8 + x_offset;
    const uint32_t none = 0xffffffffu;
    uint32_t last0 = none, last1 = none;                    // colours the tables were made for
    uint8_t c0[8], c1[8], lut[64], tab0[8];
#ifdef ROUTEPLATS
    // The same as lut, four times each; the stripes bring the same few pairs of colours back again and again.
    struct Pens { uint32_t now0, now1, pen[64]; };
    enum { SETS = 6 };
    static Pens set[SETS];
    int sets = 0, last_set = 0;
    Pens* cur = 0;
#endif

#ifdef ECRANS6
    std::memset(g_e256_stripe, 2, S16_HEIGHT);
#endif
    for (int y = 0; y < S16_HEIGHT; y++)
    {
        if (!g_row_draw[y]) continue;
        const uint32_t data0 = roadram[0x000 + y];
        const uint32_t data1 = roadram[0x100 + y];
        if ((data0 & 0x800) && (data1 & 0x800)) continue;                                   // both low priority
        if ((control == 0 && (data0 & 0x800)) || (control == 3 && (data1 & 0x800))) continue;

        const uint32_t i0 = (road_control & 4) ? y : (data0 & 0x1ff);
        const uint32_t i1 = (road_control & 4) ? 0x100 + y : (data1 & 0x1ff);
        const uint8_t* src0 = (data0 & 0x800) ? roads + 256 * 2 * 512 : roads + (0x000 + ((data0 >> 1) & 0xff)) * 512;
        const uint8_t* src1 = (data1 & 0x800) ? roads + 256 * 2 * 512 : roads + (0x100 + ((data1 >> 1) & 0xff)) * 512;
        const uint32_t col0 = roadram[0x600 + ((road_control & 4) ? (uint32_t)y : (data0 & 0x1ff))];
        const uint32_t col1 = roadram[0x600 + i1];
#ifdef ECRANS6
        g_e256_stripe[y] = (uint8_t)((control == 3 ? col1 : col0) & 1);
#endif
        const int h0 = ((roadram[0x200 + i0] & 0xfff) - shift) & 0xfff;
        const int h1 = ((roadram[0x400 + i1] & 0xfff) - shift) & 0xfff;

        const uint32_t now0 = control == 3 ? none - 1 : (col0 << 1) | ((data0 >> 9) & 1);
        const uint32_t now1 = control == 0 ? none - 1 : (col1 << 1) | ((data1 >> 9) & 1);
#ifdef ROUTEPLATS
        if (flats && (now0 != last0 || now1 != last1))
        {
            int k = 0;
            while (k < sets && (set[k].now0 != now0 || set[k].now1 != now1)) k++;
            if (k < sets) { cur = &set[k]; last0 = now0; last1 = now1; }
        }
#endif
        if (now0 != last0 || now1 != last1)
        {
            if (control != 3)
            {
                c0[0] = PEN(color_offset1 ^ 0x00 ^ ((col0 >> 0) & 1));
                c0[1] = PEN(color_offset1 ^ 0x02 ^ ((col0 >> 1) & 1));
                c0[2] = PEN(color_offset1 ^ 0x04 ^ ((col0 >> 2) & 1));
                c0[3] = (data0 & 0x200) ? c0[0] : PEN(color_offset2 ^ 0x00 ^ ((col0 >> 8) & 0xf));
                c0[7] = PEN(color_offset1 ^ 0x06 ^ ((col0 >> 3) & 1));
            }
            if (control != 0)
            {
                c1[0] = PEN(color_offset1 ^ 0x08 ^ ((col1 >> 4) & 1));
                c1[1] = PEN(color_offset1 ^ 0x0a ^ ((col1 >> 5) & 1));
                c1[2] = PEN(color_offset1 ^ 0x0c ^ ((col1 >> 6) & 1));
                c1[3] = (data1 & 0x200) ? c1[0] : PEN(color_offset2 ^ 0x10 ^ ((col1 >> 8) & 0xf));
                c1[7] = PEN(color_offset1 ^ 0x0e ^ ((col1 >> 7) & 1));
            }
            if (control == 1 || control == 2)
                for (int i = 0; i < 5; i++)
                {
                    const int p0 = used[i], m = priority_map[control - 1][p0];
                    for (int k = 0; k < 5; k++)
                        lut[p0 * 8 + used[k]] = ((m >> used[k]) & 1) ? c1[used[k]] : c0[p0];
                    tab0[p0] = lut[p0 * 8 + 3];
                }
#ifdef ROUTEPLATS
            if (sets < SETS) cur = &set[sets++];
            else { cur = &set[last_set]; last_set = (last_set + 1) % SETS; }
            cur->now0 = now0; cur->now1 = now1;
            uint32_t* const pen4 = cur->pen;
            for (int i = 0; i < 5; i++)
                for (int k = 0; k < 5; k++)
                {
                    const int v = used[i] * 8 + used[k];
                    pen4[v] = (control == 0 ? c0[used[i]] : control == 3 ? c1[used[k]] : lut[v]) * 0x01010101u;
                }
#endif
            last0 = now0; last1 = now1;
        }
#ifdef ROUTEPLATS
        if (flats)
        {
            const uint32_t r0 = (data0 & 0x800) || control == 3 ? 512 : (data0 >> 1) & 0xff;
            const uint32_t r1 = (data1 & 0x800) || control == 0 ? 512 : 0x100 + ((data1 >> 1) & 0xff);
#ifdef ROUTE_ASM
            road8_flats320(pixels + y * W, flats + flat_row[r0], h0 < 0x200 ? h0 : h0 - 0x1000,
                           flats + flat_row[r1], h1 < 0x200 ? h1 : h1 - 0x1000, cur->pen);
#else
            road8_flats(pixels + y * W, flats + flat_row[r0], h0 < 0x200 ? h0 : h0 - 0x1000,
                        flats + flat_row[r1], h1 < 0x200 ? h1 : h1 - 0x1000, cur->pen, W);
#endif
            continue;
        }
#endif

        uint8_t* d = pixels + y * W;
        RoadSpan r0, r1;
        if (control == 0 || control == 3)
        {
            const uint8_t* tab = control == 0 ? c0 : c1;
            road_span(control == 0 ? h0 : h1, control == 0 ? src0 : src1, W, r0);
            if (r0.ab > 0) fill8(d, tab[3], r0.ab);
            if (r0.ae > r0.ab) road8_one(d + r0.ab, r0.sp, tab, r0.ae - r0.ab);
            if (r0.ae < W) fill8(d + r0.ae, tab[3], W - r0.ae);
            continue;
        }
        road_span(h0, src0, W, r0);
        road_span(h1, src1, W, r1);
        int b[6] = { 0, r0.ab, r0.ae, r1.ab, r1.ae, W };
        for (int i = 1; i < 6; i++)
            for (int k = i; k > 0 && b[k - 1] > b[k]; k--) { const int t = b[k]; b[k] = b[k - 1]; b[k - 1] = t; }
        for (int i = 0; i < 5; i++)
        {
            const int x = b[i], e = b[i + 1];
            if (e <= x) continue;
            const bool a0 = r0.ab <= x && e <= r0.ae, a1 = r1.ab <= x && e <= r1.ae;
            if (a0 && a1) road8_two(d + x, r0.sp + (x - r0.ab), r1.sp + (x - r1.ab), lut, e - x);
            else if (a0)  road8_one(d + x, r0.sp + (x - r0.ab), tab0, e - x);
            else if (a1)  road8_one(d + x, r1.sp + (x - r1.ab), lut + 24, e - x);
            else          fill8(d + x, lut[27], e - x);
        }
    }
}
