/***************************************************************************
    [EXPÉRIMENTAL, -DOCTETS] A picture in pens (atari/octets.hpp). Included by video.cpp.
    background8() = background() for g_px8, see there.
    Copyright (c) port authors. See license.txt for more details.
***************************************************************************/
namespace sprcache8 { void rows(int from, int to); }
extern int g_text_scroll_top;

static inline void copy_cols8(uint8_t* d, const uint8_t* s, uint32_t m)
{
    for (; m; m >>= 1, d += 16, s += 16)
        if (m & 1)
        {
            long8* a = (long8*)d; const long8* b = (const long8*)s;
            a[0] = b[0]; a[1] = b[1]; a[2] = b[2]; a[3] = b[3];
        }
}

static bool    from_fond;                      // the background is to be copied from g_fond8
static int16_t row_col[232];

static void background8()
{
    int16_t col[232];
    uint32_t key[6];
    hwroad.background_colours(col);
    video.tile_layer->background_key(key);
    static uint32_t back_ver = 0;
    const bool usable = still_usable();
    if (usable && back_ver == g_back_ver && memcmp(key, fond_key, sizeof(key)) == 0) fond_still++;
    else { fond_still = 0; fond_ok = false; memcpy(fond_key, key, sizeof(key)); back_ver = g_back_ver; }
    g_dirty_on = usable;
    from_fond = false;

    if (fond_still < 2)
    {
        video.tile_layer->background8(g_px8, col);
        for (int y = 0; y < S16_HEIGHT; y++)
        {
            g_dirty[y] = COLS_ALL;
            g_touch[y] = 0;
            prev_col[y] = (usable && g_tile_draw[y]) ? col[y] : (int16_t)-2;
        }
        return;
    }
    if (!fond_ok)
    {
        for (int y = 0; y < 232; y++) fond_col[y] = -2;
        fond_ok = true;
    }
    unsigned char draw[232], mask8[232];
    int missing = 0;
    for (int y = 0; y < S16_HEIGHT; y++)
        if (g_tile_draw[y] && fond_col[y] != col[y]) missing++;
    if (missing)
    {
        memcpy(draw, g_tile_draw, sizeof(draw));
        memcpy(mask8, g_tile_mask8, sizeof(mask8));
        uint32_t m = 0;
        for (int y = 231; y >= 0; y--)
        {
            const uint32_t d = (y < S16_HEIGHT && draw[y] && fond_col[y] != col[y]) ? 1 : 0;
            if (d) fond_col[y] = col[y];
            g_tile_draw[y] = (unsigned char)d;
            m = ((m << 1) | d) & 0xff;
            g_tile_mask8[y] = (unsigned char)m;
        }
        e256_fond_drawn();
        video.tile_layer->background8(g_fond8, col);
        e256_fond_drawn();
        memcpy(g_tile_draw, draw, sizeof(draw));
        memcpy(g_tile_mask8, mask8, sizeof(mask8));
    }
    memcpy(row_col, col, sizeof(row_col));
    from_fond = true;
}

// The kept background goes back where something was drawn over it.
static void restore8(int y0, int y1)
{
    for (int y = y0; y < y1; y++)
    {
        if (!g_tile_draw[y]) { g_dirty[y] = COLS_ALL; prev_col[y] = -2; g_touch[y] = 0; continue; }
        const uint32_t m = prev_col[y] == row_col[y] ? g_touch[y] : COLS_ALL;
        if (m) copy_cols8(g_px8 + y * S16_WIDTH, g_fond8 + y * S16_WIDTH, m);
        g_dirty[y] = m;
        prev_col[y] = row_col[y];
        g_touch[y] = 0;
    }
}

// Everything over the background, rows y0..y1-1 (multiples of 8).
static bool road_on8 = false;
static void rows8(int y0, int y1)
{
    if (from_fond) restore8(y0, y1);
    if (road_on8) hwroad.foreground8(g_px8, y0, y1);
    sprcache8::rows(y0, y1);
    video.tile_layer->text_layer8(g_px8, 1, y0, y1);
    for (int y = y0; y < y1; y++) g_dirty[y] |= g_touch[y];
}

#ifndef BANDES8                 // rows composed, then converted, at a time; 224: the whole picture
#define BANDES8 224
#endif
void (*g_picture_rows)(int y0, int y1) = 0;

static void picture8(bool enabled)
{
    e256_picture();
    g_picture_rows = 0;
    if (!enabled)
    {
        memset(g_px8, 0, PX8_SIZE);             // pen 0 is black
        background_forget();
        return;
    }
#ifdef STAGEPROF
    const uint32_t tc = PERF_NOW();
#endif
    const bool road_on = !config.engine.fix_bugs || oroad.horizon_base != ORoad::HORIZON_OFF;
    if (road_on) hwroad.compute_cover(g_row_cover);
    else         memset(g_row_cover, 0, sizeof(g_row_cover));
    atari_frame_rows();
    video.tile_layer->update_tile_values();
#ifdef STAGEPROF
    const uint32_t t1 = PERF_NOW();
#endif
    background8();
#ifdef STAGEPROF
    const uint32_t t2 = PERF_NOW();
#endif
    video.sprite_layer->render(8);              // makes the list
    road_on8 = road_on;
    // A caption that scrolls has characters across the bands.
    if (BANDES8 < S16_HEIGHT && g_text_scroll_top < 0) g_picture_rows = rows8;  // draw_frame() asks for them
    else rows8(0, S16_HEIGHT);
#ifdef STAGEPROF
    g_stage[0] += t1 - tc; g_stage[2] += t2 - t1; g_stage[5] += PERF_NOW() - t2;     // road, sprites and text together
#endif
}
