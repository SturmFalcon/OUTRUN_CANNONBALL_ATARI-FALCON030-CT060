/***************************************************************************
    [EXPÉRIMENTAL, -DOCTETS] A picture in pens (atari/octets.hpp). Included by video.cpp.
    background8() = background() for g_px8, see there.
    Copyright (c) port authors. See license.txt for more details.
***************************************************************************/
static inline void copy_cols8(uint8_t* d, const uint8_t* s, uint32_t m)
{
    for (; m; m >>= 1, d += 16, s += 16)
        if (m & 1)
        {
            long8* a = (long8*)d; const long8* b = (const long8*)s;
            a[0] = b[0]; a[1] = b[1]; a[2] = b[2]; a[3] = b[3];
        }
}

#ifdef TEXTE_GARDE
static uint32_t text_change[29], text_wiped[29];    // per line of characters, see hwtiles::text_change8()
static bool     text_keep = false;                  // the text of this picture is done that way
#endif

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
#ifdef TEXTE_GARDE
    // (moved or scrolled text and rows left out: all of it is drawn, as before)
    static bool was_kept = false;
    text_keep = usable;
    if (usable)
    {
        video.tile_layer->text_change8(text_change);
        if (!was_kept) { background_forget(); g_dirty_on = false; }
    }
    was_kept = usable;
    for (int l = 0; l < 28; l++) text_wiped[l] = COLS_ALL;
#endif

    if (fond_still < 2)
    {
        video.tile_layer->background8(g_px8, col);
        for (int y = 0; y < S16_HEIGHT; y++)
        {
            g_dirty[y] = COLS_ALL;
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
    for (int y = 0; y < S16_HEIGHT; y++)
    {
        if (!g_tile_draw[y])
        {
            g_dirty[y] = COLS_ALL; prev_col[y] = -2;
#ifdef TEXTE_GARDE
            text_wiped[y >> 3] = COLS_ALL;
#endif
            continue;
        }
#ifdef TEXTE_GARDE
        if (!(y & 7)) text_wiped[y >> 3] = 0;
        const uint32_t m = prev_col[y] == col[y] ? text_keep ? g_touch[y] | text_change[y >> 3] : g_touch[y] : COLS_ALL;
        text_wiped[y >> 3] |= m;
#else
        const uint32_t m = prev_col[y] == col[y] ? g_touch[y] : COLS_ALL;
#endif
        if (m) copy_cols8(g_px8 + y * S16_WIDTH, g_fond8 + y * S16_WIDTH, m);
        g_dirty[y] = m;
        prev_col[y] = col[y];
    }
}


static void picture8(bool enabled)
{
    e256_picture();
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
    memset(g_touch, 0, sizeof(g_touch));
#ifdef STAGEPROF
    const uint32_t t2 = PERF_NOW();
#endif
    if (road_on) hwroad.foreground8(g_px8);
#ifdef STAGEPROF
    const uint32_t t3 = PERF_NOW();
#endif
    video.sprite_layer->render(8);
#ifdef STAGEPROF
    const uint32_t t4 = PERF_NOW();
#endif
#ifdef TEXTE_GARDE
    if (text_keep) video.tile_layer->text_draw8(g_px8, text_wiped);
    else
#endif
    video.tile_layer->text_layer8(g_px8, 1);
    for (int y = 0; y < S16_HEIGHT; y++) g_dirty[y] |= g_touch[y];
#ifdef STAGEPROF
    g_stage[0] += t1 - tc; g_stage[2] += t2 - t1; g_stage[4] += t3 - t2; g_stage[5] += t4 - t3; g_stage[6] += PERF_NOW() - t4;
#endif
}
