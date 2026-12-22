/***************************************************************************
    [EXPÉRIMENTAL, -DOCTETS] The road in pens (atari/octets.hpp). Included by hwroad.cpp.
    Same pixels as render_foreground_lores(), at full resolution.
    Copyright (c) port authors. See license.txt for more details.
***************************************************************************/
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
        const int h0 = ((roadram[0x200 + i0] & 0xfff) - shift) & 0xfff;
        const int h1 = ((roadram[0x400 + i1] & 0xfff) - shift) & 0xfff;

        const uint32_t now0 = control == 3 ? none - 1 : (col0 << 1) | ((data0 >> 9) & 1);
        const uint32_t now1 = control == 0 ? none - 1 : (col1 << 1) | ((data1 >> 9) & 1);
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
            last0 = now0; last1 = now1;
        }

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
