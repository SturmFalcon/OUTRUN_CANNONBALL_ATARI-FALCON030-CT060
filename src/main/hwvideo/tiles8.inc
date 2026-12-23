/***************************************************************************
    [EXPÉRIMENTAL, -DOCTETS] Tile and text layers in pens (atari/octets.hpp). Included by hwtiles.cpp.
    A tile is kept ready in the pens of its palette, with its mask: drawing it is two longs per row.
    Same visibility limits and same pixels as render_tile_layer() / render_text_layer().
    Copyright (c) port authors. See license.txt for more details.
***************************************************************************/
struct Tile8
{
    uint32_t key;                       // code << 8 | palette; 0 = empty slot (tile 0 is never drawn)
    uint32_t ver;
    uint8_t  full[8];                   // per row: 0 nothing to draw, 1 with holes, 2 opaque; full[0] = 3: all opaque
    uint8_t  px[64], mask[64];          // mask: 0xFF where the background shows through
};                                      // 9 cache lines: the pixels never straddle two
enum { TILE8_SLOTS = 8192 };
static Tile8* tile8_tab = 0;

void octets_tiles_changed()
{
    if (tile8_tab) for (int i = 0; i < TILE8_SLOTS; i++) tile8_tab[i].key = 0;
}

static void __attribute__((noinline)) tile8_make(Tile8* t, const uint32_t* tiles, uint32_t code, uint32_t colour)
{
    t->key = code << 8 | colour;
    uint8_t* p = t->px;
    uint8_t* m = t->mask;
    int whole = 0;
    for (int r = 0; r < 8; r++)
    {
        uint32_t w = tiles[(code << 3) + r];
        int n = 0;
        for (int i = 0; i < 8; i++, w <<= 4)
        {
            const uint32_t v = w >> 28;
            if (v) n++;
            *p++ = v ? PEN((colour << 3) + v) : 0;
            *m++ = v ? 0 : 0xff;
        }
        t->full[r] = n == 0 ? 0 : n == 8 ? 2 : 1;
        whole += n == 8;
    }
    if (whole == 8) t->full[0] = 3;
    t->ver = g_pal_ver[colour];         // after PEN(), which may have taken pens back
}

static inline const Tile8* tile8_get(const uint32_t* tiles, uint32_t code, uint32_t colour)
{
    Tile8* t = &tile8_tab[(code ^ (colour * 0x2C5)) & (TILE8_SLOTS - 1)];
    if (t->key != (code << 8 | colour) || t->ver != g_pal_ver[colour]) tile8_make(t, tiles, code, colour);
    return t;
}
static inline bool tile8_ready()
{
    if (tile8_tab) return true;
    uint8_t* m = (uint8_t*)calloc(TILE8_SLOTS + 1, sizeof(Tile8));
    if (m) tile8_tab = (Tile8*)(((unsigned long)m + 15) & ~15ul);
    return m != 0;
}
// gcc must not turn the tests with this mask into bit field instructions, 7 cycles each on a 68060.
static inline uint32_t plain(uint32_t v) { __asm__ ("" : "+d" (v)); return v; }

// The rows of `rows` (bit 0 = the top one).
static inline void tile8_draw(uint8_t* d, const Tile8* t, uint32_t rows)
{
    const long8* p = (const long8*)t->px;
    const long8* m = (const long8*)t->mask;
    const uint8_t* f = t->full;
    if (*f == 3 && rows == 0xff)
    {
        for (int r = 0; r < 4; r++, p += 4, d += 2 * S16_WIDTH)
        {
            long8* l = (long8*)d;
            l[0] = p[0]; l[1] = p[1];
            l[S16_WIDTH / 4] = p[2]; l[S16_WIDTH / 4 + 1] = p[3];
        }
        return;
    }
    for (; rows; rows >>= 1, p += 2, m += 2, f++, d += S16_WIDTH)
    {
        if (!(rows & 1) || !*f) continue;
        long8* l = (long8*)d;
        if (*f >= 2) { l[0] = p[0]; l[1] = p[1]; }
        else { l[0] = (l[0] & m[0]) | p[0]; l[1] = (l[1] & m[1]) | p[1]; }
    }
}

// A tile that may hang over the edge; draw[]: which rows of the picture may be drawn.
static void tile8_clip(uint8_t* buf, const Tile8* t, int32_t x, int32_t y, const unsigned char* draw)
{
    const int i0 = x < 0 ? -x : 0, i1 = x > S16_WIDTH - 8 ? S16_WIDTH - x : 8;
    for (int r = 0; r < 8; r++)
    {
        const int32_t yy = y + r;
        if (yy < 0 || yy >= S16_HEIGHT || !draw[yy] || !t->full[r]) continue;
        uint8_t* d = buf + yy * S16_WIDTH + x;
        for (int i = i0; i < i1; i++) if (!t->mask[r * 8 + i]) d[i] = t->px[r * 8 + i];
    }
}

// One of the two tile layers, ready to be drawn line of tiles by line of tiles.
struct Layer8
{
    struct { uint8_t right, off; int16_t x; } vis[128];     // the visible columns
    int      nvis;
    uint32_t page, scroll;
    int      top;                       // first line of tiles to be seen, -7..0
};

void hwtiles::layer8_start(Layer8& l, int page_index)
{
    uint16_t xScroll = scroll_x[page_index];
    uint16_t yScroll = scroll_y[page_index];
    if ((xScroll & 0x8000) != 0)
        xScroll = (text_ram[0xf80 + (0x40 * page_index) + 0] << 8) | text_ram[0xf80 + (0x40 * page_index) + 1];
    if ((yScroll & 0x8000) != 0)
        yScroll = (text_ram[0xf16 + (0x40 * page_index) + 0] << 8) | text_ram[0xf16 + (0x40 * page_index) + 1];
    l.page = page[page_index];
    l.scroll = yScroll & 0x1ff;
    l.top = -(int)(yScroll & 7);
    l.nvis = 0;
    for (int mx = 0; mx < 128; mx++)
    {
        int16_t xx = 8 * mx;
        xx -= (x_clamp - xScroll) & 0x3ff;
        if (xx < -x_clamp) xx += 1024;
        if (xx > -8 && xx < s16_width_noscale)
        {
            l.vis[l.nvis].right = mx >= 64;
            l.vis[l.nvis].off = (uint8_t)((2 * mx) & 0x7f);
            l.vis[l.nvis++].x = xx;
        }
    }
}

// The low priority tiles of the line at y.
void hwtiles::layer8_line(const Layer8& l, uint8_t* buf, int y)
{
    if (y >= 0 && g_tile_mask8[y] == 0) return;             // nothing to be seen of this line of tiles
    const uint32_t bank12[2] = { (uint32_t)tile_banks[0] << 12, (uint32_t)tile_banks[1] << 12 };
    const int my = ((y + l.scroll) & 0x1ff) >> 3;
    const uint32_t rowofs = (128 * my) & 0xfff;
    const uint8_t* half[2];
    half[0] = tile_ram + 4096 * ((l.page >> (my < 32 ? 0 : 8)) & 0x0f) + rowofs;
    half[1] = tile_ram + 4096 * ((l.page >> (my < 32 ? 4 : 12)) & 0x0f) + rowofs;
    const bool inside = y >= 0 && y <= S16_HEIGHT - 8;
    const uint32_t rows = inside ? g_tile_mask8[y] : 0;
    uint8_t* line = buf + y * S16_WIDTH;
    const uint32_t b0 = bank12[0] & (NUM_TILES - 1), b1 = bank12[1] & (NUM_TILES - 1);
    const uint32_t low = plain(0xfff & (NUM_TILES - 1)), high = plain(0x1000);
    for (int k = 0; k < l.nvis; k++)
    {
        const uint32_t Data = *(const u16_alias*)(half[l.vis[k].right] + l.vis[k].off);
        if ((int16_t)Data < 0) continue;
        const uint32_t Code = (Data & low) | (Data & high ? b1 : b0);
        if (Code == 0) continue;
        const Tile8* t = tile8_get(tiles, Code, (Data >> 6) & 0x7f);
        const int16_t x = l.vis[k].x;
        if (inside && x >= 0 && x <= S16_WIDTH - 8) tile8_draw(line + x, t, rows);
        else tile8_clip(buf, t, x, y, g_tile_draw);
    }
}

// Fill colours (col[y], -1 = none), layer 1, layer 0, for the rows of g_tile_draw. A few rows get
// all three before the next ones, while they are in the data cache.
void hwtiles::background8(uint8_t* buf, const int16_t* col)
{
    if (!tile8_ready()) return;
    Layer8 back, front;
    layer8_start(back, 1);
    layer8_start(front, 0);
    int filled = 0, f = front.top;
    for (int b = back.top; b < S16_HEIGHT; b += 8)
    {
        const int end = b + 8 < S16_HEIGHT ? b + 8 : S16_HEIGHT;
        for (; filled < end; filled++)
            if (g_tile_draw[filled]) fill8(buf + filled * S16_WIDTH, PEN(col[filled] != -1 ? (uint16_t)col[filled] : 0), S16_WIDTH);
        layer8_line(back, buf, b);
        for (; f < S16_HEIGHT && (f + 8 <= end || end == S16_HEIGHT); f += 8) layer8_line(front, buf, f);
    }
}

#ifdef TEXTE_GARDE
// [-DTEXTE_GARDE] g_px8 still holds the text of the picture before. Where it is the same, and no
// sprite came over it, it is neither wiped, nor drawn, nor compared with the screen again.
extern uint32_t g_dirty[232];           // ../video.cpp
struct Text8 { uint32_t text[20]; uint32_t cells, colours; int n; uint8_t at[40]; };
static Text8 text8[28];
static int text8_bank = -1;
static uint32_t text8_ver[8];

static uint32_t text8_moved()           // colours whose pens have changed since the text was drawn
{
    uint32_t m = 0;
    for (int c = 0; c < 8; c++) if (text8_ver[c] != g_pal_ver[c]) m |= 1u << c;
    return m;
}

// Before the background: change[line] = 16-pixel columns to be wiped, their text is not the same.
void hwtiles::text_change8(uint32_t* change)
{
    const uint32_t moved = text8_moved();
    const uint32_t bank = tile_banks[0] * 0x1000;
    const bool all = text8_bank != tile_banks[0];
    text8_bank = tile_banks[0];
    for (int my = 0; my < 28; my++)
    {
        Text8& l = text8[my];
        const u16_alias* p = (const u16_alias*)(text_ram + (uint32_t)my * 128 + 2 * 24);
        const long8* now = (const long8*)p;
        uint32_t diff = 0;
        for (int k = 0; k < 20; k++)
        {
            const uint32_t v = now[k];
            if (v != l.text[k]) { l.text[k] = v; diff |= 1u << k; }
        }
        const uint32_t old = l.cells;
        if (diff || all)
        {
            l.cells = l.colours = 0;
            l.n = 0;
            for (int k = 0; k < 40; k++)
            {
                const uint32_t d = p[k];
                if (!(d >> 15) || (((d & 0x1ff) + bank) & (NUM_TILES - 1)) == 0) continue;
                l.at[l.n++] = (uint8_t)k;
                l.cells |= 1u << (k >> 1);
                l.colours |= 1u << ((d >> 9) & 7);
            }
        }
        change[my] = (old | l.cells) & (all || (l.colours & moved) ? 0xffffffff : diff);
    }
}


// After the sprites: the text of the columns wiped (wiped[line]) or touched by a sprite.
void hwtiles::text_draw8(uint8_t* buf, const uint32_t* wiped)
{
    if (!tile8_ready()) return;
    const uint32_t moved = text8_moved();
    const uint32_t bank = tile_banks[0] * 0x1000;
    for (int c = 0; c < 8; c++) text8_ver[c] = g_pal_ver[c];
    for (int my = 0; my < 28; my++)
    {
        const Text8& l = text8[my];
        if (!l.n) continue;
        const int y = 8 * my;
        uint32_t todo = wiped[my];
        for (int r = 0; r < 8; r++) todo |= g_touch[y + r];
        if (l.colours & moved) { todo = l.cells; for (int r = 0; r < 8; r++) g_dirty[y + r] |= l.cells; }
        if (!(todo & l.cells)) continue;
        const u16_alias* p = (const u16_alias*)l.text;
        for (int k = 0; k < l.n; k++)
        {
            const uint32_t at = l.at[k];
            if (!(todo >> (at >> 1) & 1)) continue;
            const uint32_t d = p[at];
            tile8_draw(buf + y * S16_WIDTH + 8 * at, tile8_get(tiles, ((d & 0x1ff) + bank) & (NUM_TILES - 1), (d >> 9) & 7), 0xff);
        }
    }
}
#endif

void hwtiles::text_layer8(uint8_t* buf, int priority_draw)
{
    if (!tile8_ready()) return;
    if (g_text_scroll_top >= 0)
        for (int y = 0; y < 232; y++)
            g_scroll_rows[y] = (y >= 8 * g_text_scroll_top && y < 8 * g_text_scroll_bot) ? g_row_draw[y] : 0;
    // The text hardly ever changes: which characters of a line are to be drawn is kept with a copy
    // of the line.
    struct Line { uint32_t text[20]; uint32_t cells; int n; uint8_t at[40]; };
    static Line kept[28];
    static int kept_bank = -1, kept_priority = -1;
    if (kept_bank != tile_banks[0] || kept_priority != priority_draw)
    {
        kept_bank = tile_banks[0]; kept_priority = priority_draw;
        for (int my = 0; my < 28; my++) { kept[my].text[0] = ~*(const long8*)(text_ram + (uint32_t)my * 128 + 2 * 24); }
    }
    for (int my = 0; my < 28; my++)
    {
        const int y = 8 * my;
        const u16_alias* p = (const u16_alias*)(text_ram + (uint32_t)my * 128 + 2 * 24);
        Line& l = kept[my];
        const long8* now = (const long8*)p;
        int same = 0;
        while (same < 20 && now[same] == l.text[same]) same++;
        if (same < 20)
        {
            l.cells = 0;                // 16-pixel columns this row of characters touches
            l.n = 0;
            for (int k = 0; k < 20; k++) l.text[k] = now[k];
            for (int k = 0; k < 40; k++)
            {
                const uint32_t d = p[k];
                if ((int)(d >> 15) != priority_draw || (((d & 0x1ff) + tile_banks[0] * 0x1000) & (NUM_TILES - 1)) == 0) continue;
                l.at[l.n++] = (uint8_t)k;
                l.cells |= 1u << (k >> 1);
            }
        }
        const uint32_t cells = l.cells;
        for (int k = 0; k < l.n; k++)
        {
            const int x = 8 * l.at[k];
            const uint32_t d = p[l.at[k]];
            const uint32_t Code = ((d & 0x1ff) + tile_banks[0] * 0x1000) & (NUM_TILES - 1);
            const Tile8* t = tile8_get(tiles, Code, (d >> 9) & 7);
            const bool scrolled = my >= g_text_scroll_top && my <= g_text_scroll_bot && g_text_scroll_top >= 0;
            if (g_text_dx[my] || scrolled)
                tile8_clip(buf, t, x + g_text_dx[my], scrolled ? y - g_text_scroll_y : y, scrolled ? g_scroll_rows : g_row_draw);
            else
                tile8_draw(buf + y * S16_WIDTH + x, t, g_row_mask8[y]);
        }
        if (cells) for (int r = 0; r < 8; r++) g_touch[y + r] |= cells;
    }
}
