/***************************************************************************
    Atari Falcon 030 video backend: 16-bit true colour (RGB565).

    Unlike the STE backend (video.cpp) there is no palette reduction and no
    bitplane packing: each engine palette index is looked up once in a
    65536-colour table and written straight to screen memory.

    Copyright (c) port authors. See license.txt for more details.
***************************************************************************/

#ifdef PLATFORM_FALCON

#include "atari/stpump.hpp"
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <mint/osbind.h>
#include <mint/falcon.h>
#include <mint/cookie.h>
#include "atari/video.hpp"
#include "atari/screenshot.hpp"
#include "atari/vsync.hpp"
#ifdef ECR256
#include "atari/video256.hpp"
#ifdef OCTETS
#include "atari/octets.hpp"
#endif
#endif

extern "C" void atari_truecolor(const uint16_t* px, const uint16_t* pal, uint16_t* dst, uint32_t blocks4);
#include "atari/options.hpp"
extern "C" uint32_t atari_rowcmp(const uint32_t* a, const uint32_t* b, uint32_t longs);
#ifdef MOVE16_DIFF
#define MOVE16
extern "C" void atari_truecolor_diff16(const uint16_t* px, uint16_t* shadow, const uint16_t* pal, uint16_t* dst, uint32_t blocks, uint16_t* buf16);
#endif
#ifdef MOVE16
extern "C" void atari_copy16(void* dst, const void* src, uint32_t lines);
static bool use_move16 = false;                                   // set in init(): 68060 and aligned screen rows
static uint16_t* linebuf = 0;   // one converted row, 16-byte aligned at run time (a.out data sections are not), in fast RAM
#endif

// Converts `rows` rows of indices (320 wide, contiguous) to RGB565 at dst (dst_stride pixels per row).
// With -DMOVE16 on a 68060 every row is converted into a fast-RAM buffer and pushed to the ST-RAM
// screen with MOVE16 bursts instead of long-word stores.
static void convert_rows(const uint16_t* src, const uint16_t* pal, uint16_t* dst, int rows, int dst_stride)
{
#ifdef MOVE16
    if (use_move16)
    {
        for (int q = 0; q < rows; q++)
        {
            atari_truecolor(src + q * S16_WIDTH, pal, linebuf, S16_WIDTH / 4);
            atari_copy16(dst + q * dst_stride, linebuf, S16_WIDTH * 2 / 16);
        }
        return;
    }
#endif
    if (dst_stride == S16_WIDTH)
        atari_truecolor(src, pal, dst, (uint32_t)rows * S16_WIDTH / 4);
    else
        for (int q = 0; q < rows; q++)
            atari_truecolor(src + q * S16_WIDTH, pal, dst + q * dst_stride, S16_WIDTH / 4);
}

extern "C" void atari_truecolor_x2(const uint16_t* px, const uint16_t* pal, uint16_t* dst, uint32_t rows);
extern "C" void atari_truecolor_diff(const uint16_t* px, uint16_t* shadow, const uint16_t* pal, uint16_t* dst, uint32_t longs);

// What each of the three screen buffers shows, as colour indices (fast RAM). A row that has to
// be converted is then written to the screen (ST-RAM, slow) only where its pixel pairs differ
// from that copy: a car moving across a row no longer means rewriting the whole row. 0xFFFF
// never is an index, so a copy filled with it makes every pixel be written.
static uint16_t* shadow[3] = { 0, 0, 0 };
#ifdef TCMOTS
// [EXPÉRIMENTAL] -DTCMOTS: only the words whose colour changes are written (truecolor_asm.S).
// That needs the real old indices: rows of a copy holding 0xFFFF are listed here and take the
// ordinary path once.
extern "C" void atari_truecolor_diffw(const uint16_t* px, uint16_t* shadow, const uint32_t* pal2, uint16_t* dst, uint32_t quads);
extern "C" void atari_truecolor_diffp(const uint16_t* px, uint16_t* shadow, const uint32_t* pal2, uint16_t* dst, uint32_t longs, const uint32_t* old2);
static uint32_t pal2[S16_PALETTE_ENTRIES * 2];       // rgb565[], each colour in both halves of a long
static uint32_t* pal2_of[3] = { 0, 0, 0 };           // the palette each screen buffer was last written with
static bool pal2_stale[3] = { true, true, true };    // it differs from pal2
static const uint32_t* g_old2 = 0;                   // pal2_of[] of the buffer being written if stale, else 0
#ifdef CIELFIXE
extern uint32_t g_dirty[232];                        // video.cpp: columns that may have changed since the last picture
extern bool g_dirty_on;
static uint32_t buf_dirty[3][S16_HEIGHT];            // the same, since each screen buffer was last written
static uint32_t* g_bd = 0;                           // those of the buffer being written
#endif
static uint8_t sh_spoiled[3][S16_HEIGHT];
static uint8_t* g_spoiled = 0;          // those of the buffer being written, at its first row
static const uint16_t* g_spoiled_sh = 0;
static void sh_spoil(const uint16_t* sh, int r0, int rows)
{
    for (int i = 0; i < 3; i++) if (sh && shadow[i] == sh) std::memset(sh_spoiled[i] + r0, 1, rows);
}
#endif

// ST write pump (atari/stpump.hpp): the list of (screen address, pair) of the picture drawn last,
// written during the next one. g_stpump_on is set by main_loop_vsync().
bool g_stpump_on = false;
static uint32_t* pump_job = 0;          // fast RAM, 2 longs per screen long
static uint8_t* pump_pending = 0;       // screen buffer to show once its list is written, or 0
#ifdef PUMPCHECK
// Test aid (-DPUMPCHECK): the screen of every picture written through the pump is compared,
// once fully written, with a plain conversion of its indices (copied at staging time).
static uint16_t* pc_idx = 0;
static uint16_t* pc_pal = 0;
static uint16_t* pc_dst = 0;
static int pc_stride = 0, pc_frames = 0, pc_bad = 0;
static uint32_t pc_longs = 0;
#endif
#ifdef STWRITE_COUNT
uint32_t g_st_longs = 0, g_st_rows = 0, g_st_words = 0;   // test aid, see convert_rows_diff()
uint32_t g_st_prev = 0, g_st_blk16 = 0, g_st_runs = 0, g_st_uni = 0, g_st_tiles = 0; // test aid (STWRITE_COUNT), see draw_frame()
#endif

#if defined(FPS_OSD) || defined(BENCH_N)
// Test aid (every bench build, or -DFPS_OSD): pictures per second actually shown, measured on the
// 200 Hz clock over half-second windows, written in the top-left corner straight into the screen
// (3x5 digits at 2x, white on black). The shadow copy of that corner is spoiled so the next
// conversion repaints it whatever the picture under it.
static const uint8_t DIG[11][5] = {
    {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
    {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7},{0,0,0,0,2} };
static int fps_digits(int d[4])     // counts one picture; digits to show (10 = the point)
{
    static uint32_t t0 = 0, n = 0, fps_x10 = 0;
    const uint32_t now = *(volatile uint32_t*)0x4BAL;
    n++;
    if (t0 == 0) t0 = now;
    else if (now - t0 >= 100) { fps_x10 = n * 2000 / (now - t0); n = 0; t0 = now; }
    int k = 0;
    const uint32_t v = fps_x10 > 999 ? 999 : fps_x10;
    if (v >= 100) d[k++] = v / 100;
    d[k++] = (v / 10) % 10; d[k++] = 10; d[k++] = v % 10;
    return k;
}
static void draw_fps_osd(uint16_t* dst, int stride, uint16_t* sh)
{
    int d[4];
    const int k = fps_digits(d);
    const int X0 = 2, Y0 = 2, W = k * 8 + 2, H = 14;
    for (int y = 0; y < H; y++)
    {
        uint16_t* row = dst + (Y0 + y) * stride + X0;
        for (int x = 0; x < W; x++) row[x] = 0x0000;
        if (sh) for (int x = 0; x < W; x++) sh[(Y0 + y) * S16_WIDTH + X0 + x] = 0xffff;
    }
#ifdef TCMOTS
    sh_spoil(sh, Y0, H);
#endif
    for (int c = 0; c < k; c++)
        for (int r = 0; r < 5; r++)
            for (int b = 0; b < 3; b++)
                if (DIG[d[c]][r] & (4 >> b))
                    for (int yy = 0; yy < 2; yy++)
                        for (int xx = 0; xx < 2; xx++)
                            dst[(Y0 + 2 + r * 2 + yy) * stride + X0 + 2 + c * 8 + b * 2 + xx] = 0xffff;
}
#endif

static void shadow_invalidate(int i)
{
    if (shadow[i]) std::memset(shadow[i], 0xff, S16_WIDTH * S16_HEIGHT * 2);
#ifdef TCMOTS
    std::memset(sh_spoiled[i], 1, S16_HEIGHT);
#endif
}

#ifdef STAGEPROF
uint32_t g_stage[10];
static uint16_t* g_sf_dst;     // the screen rows draw_frame() last wrote (ST-RAM)
static int g_sf_stride;
static const uint16_t* g_sf_pal;
extern "C" unsigned long stage_now();
static void stage_fill(uint16_t* dst, int stride)
{
    for (int r = 0; r < S16_HEIGHT; r++)
    {
        uint32_t* d = (uint32_t*)(dst + r * stride);
        for (int i = 0; i < S16_WIDTH / 2; i += 4) { d[i] = r; d[i + 1] = r; d[i + 2] = r; d[i + 3] = r; }
    }
}
static void convert_rows_diff(const uint16_t* src, const uint16_t* pal, uint16_t* dst, uint16_t* sh, int rows, int dst_stride);
// Fallout-style floors: one full 320x224 picture written plainly, then converted from indices
// without the shadow (every pair written), into ST-RAM (hidden screen) and into fast RAM.
// Results in 26 us units for 10 pictures each.
void stage_floors(const uint16_t* pixels, unsigned long out[4])
{
    uint16_t* st = g_sf_dst;
    const int fal_stride = g_sf_stride;
    uint16_t* fast = (uint16_t*)(((long)Mxalloc((long)S16_WIDTH * S16_HEIGHT * 2 + 32, 3) + 15) & ~15L);
    for (int k = 0; k < 4; k++) out[k] = 0;
    if ((long)fast <= 15 || !st || !g_sf_pal) return;
    for (int k = 0; k < 4; k++)
    {
        uint16_t* d = (k & 1) ? fast : st;
        const int stride = (k & 1) ? S16_WIDTH : fal_stride;
        const unsigned long t = stage_now();
        for (int n = 0; n < 10; n++)
        {
            if (k < 2) stage_fill(d, stride);
            else       convert_rows_diff(pixels, g_sf_pal, d, 0, S16_HEIGHT, stride);
        }
        out[k] = stage_now() - t;
    }
}
#endif

// convert_rows(), writing only what differs from sh (the shadow copy of these destination rows).
static void convert_rows_diff(const uint16_t* src, const uint16_t* pal, uint16_t* dst, uint16_t* sh, int rows, int dst_stride)
{
#ifdef MOVE16_DIFF
    // [EXPÉRIMENTAL] -DMOVE16_DIFF: changed 16-byte blocks only, each pushed with one MOVE16 burst.
    if (use_move16 && sh && !g_stpump_on)
    {
        for (int q = 0; q < rows; q++)
            atari_truecolor_diff16(src + q * S16_WIDTH, sh + q * S16_WIDTH, pal, dst + q * dst_stride, S16_WIDTH / 8, linebuf);
        return;
    }
#elif defined(MOVE16)
    if (use_move16) sh = 0;
#endif
#ifdef STWRITE_COUNT
    // Test aid: count what reaches the screen (ST-RAM), in long words, before it is written.
    {
        extern uint32_t g_st_longs, g_st_rows;
        g_st_rows += rows;
        if (!sh) g_st_longs += (uint32_t)rows * (S16_WIDTH / 2);
        else
        {
            const uint32_t* a = (const uint32_t*)src;
            const uint32_t* b = (const uint32_t*)sh;
            for (int k = 0; k < rows * (S16_WIDTH / 2); k++)
                if (a[k] != b[k])
                {
                    extern uint32_t g_st_words;
                    g_st_longs++;
                    g_st_words += ((a[k] ^ b[k]) & 0xffff0000u) ? 1 : 0;
                    g_st_words += ((a[k] ^ b[k]) & 0x0000ffffu) ? 1 : 0;
                }
        }
    }
#endif
    if (!sh) { convert_rows(src, pal, dst, rows, dst_stride); return; }
    if (g_stpump_on && pump_job)
    {
        for (int q = 0; q < rows; q++)
            g_pump_end = atari_truecolor_stage(src + q * S16_WIDTH, sh + q * S16_WIDTH, pal, dst + q * dst_stride, S16_WIDTH / 2, g_pump_end);
        return;
    }
#ifdef TCMOTS
    if (g_spoiled)
    {
        int row = (int)(sh - g_spoiled_sh) / S16_WIDTH;
        for (int q = 0; q < rows; q++, row++)
        {
#ifdef CIELFIXE
            const uint32_t cols = g_bd[row];
            g_bd[row] = 0;
            if (cols != 0xFFFFF && !g_spoiled[row] && !g_old2)
            {
                // only the runs of 16-pixel columns that were drawn on
                for (int c = 0; c < 20; )
                {
                    if (!((cols >> c) & 1)) { if (!(cols >> c)) break; c++; continue; }
                    int e = c + 1;
                    while ((cols >> e) & 1) e++;
                    const int x = c * 16;
                    atari_truecolor_diffw(src + q * S16_WIDTH + x, sh + q * S16_WIDTH + x, pal2, dst + q * dst_stride + x, (e - c) * 2);
                    c = e;
                }
                continue;
            }
#endif
            if (g_spoiled[row])
            {
                // unknown content (0xFFFF in the copy): the whole row is written
                std::memset(sh + q * S16_WIDTH, 0xff, S16_WIDTH * 2);
                atari_truecolor_diff(src + q * S16_WIDTH, sh + q * S16_WIDTH, pal, dst + q * dst_stride, S16_WIDTH / 2);
                g_spoiled[row] = 0;
            }
            else if (g_old2) atari_truecolor_diffp(src + q * S16_WIDTH, sh + q * S16_WIDTH, pal2, dst + q * dst_stride, S16_WIDTH / 2, g_old2);
            else             atari_truecolor_diffw(src + q * S16_WIDTH, sh + q * S16_WIDTH, pal2, dst + q * dst_stride, S16_WIDTH / 8);
        }
        return;
    }
#endif
    for (int q = 0; q < rows; q++)
        atari_truecolor_diff(src + q * S16_WIDTH, sh + q * S16_WIDTH, pal, dst + q * dst_stride, S16_WIDTH / 2);
}

// Set/cleared by main_atari.cpp's P-key toggle (see main_atari.cpp's STATE_GAME case).
extern bool pause_engine;
// Set by main_atari.cpp's C-key check, cleared here once the capture is done.
extern bool g_take_screenshot;
// Set by main_atari.cpp's Escape/F10 check when Escape/F10 is first seen down; resolved by Y
// (quit) or N (cancel) - see main_atari.cpp's STATE_GAME case and draw_quit_confirm() below.
extern bool g_quit_confirm;

// A tiny hardcoded 5x7 bitmap font, blitted straight into the RGB565 output after the normal
// frame is drawn (see draw_pause_text()/draw_quit_confirm() below). This exists because the
// engine's own HUD text layer (engine/ohud.cpp's blit_text_new(), used by the FPS counter/debug
// overlay) turned out not to render anything visible with this ROM set's tile data - not worth
// reverse-engineering the ROM's own glyph encoding, when drawing on the final pixels sidesteps
// the question entirely and looks identical regardless of game/palette state. Only the letters
// actually used by "PAUSE" and "QUIT Y N" are defined.
namespace pause_font
{
    const uint8_t P[7] = { 0b11110, 0b10001, 0b10001, 0b11110, 0b10000, 0b10000, 0b10000 };
    const uint8_t A[7] = { 0b01110, 0b10001, 0b10001, 0b11111, 0b10001, 0b10001, 0b10001 };
    const uint8_t U[7] = { 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110 };
    const uint8_t S[7] = { 0b01111, 0b10000, 0b10000, 0b01110, 0b00001, 0b00001, 0b11110 };
    const uint8_t E[7] = { 0b11111, 0b10000, 0b10000, 0b11110, 0b10000, 0b10000, 0b11111 };
    const uint8_t Q[7] = { 0b01110, 0b10001, 0b10001, 0b10001, 0b10101, 0b10010, 0b01101 };
    const uint8_t I[7] = { 0b11111, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b11111 };
    const uint8_t T[7] = { 0b11111, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100, 0b00100 };
    const uint8_t Y[7] = { 0b10001, 0b10001, 0b01010, 0b00100, 0b00100, 0b00100, 0b00100 };
    const uint8_t N[7] = { 0b10001, 0b11001, 0b10101, 0b10011, 0b10001, 0b10001, 0b10001 };
    const uint8_t D[7] = { 0b11110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b11110 };
    const uint8_t O[7] = { 0b01110, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b01110 };
    const uint8_t W[7] = { 0b10001, 0b10001, 0b10001, 0b10101, 0b10101, 0b10101, 0b01010 };

    // NULL = space (skip, no glyph drawn, still advances the cursor - see draw_text()).
    const uint8_t* glyph_for(char c)
    {
        switch (c)
        {
            case 'P': return P; case 'A': return A; case 'U': return U;
            case 'S': return S; case 'E': return E; case 'Q': return Q;
            case 'I': return I; case 'T': return T; case 'Y': return Y;
            case 'N': return N; case 'D': return D; case 'O': return O;
            case 'W': return W; default: return 0;
        }
    }
}

// Blits one glyph (5x7, from pause_font above) at 4x scale (20x28 px), solid black on solid
// bright yellow (a filled box, not just outlined strokes - the largest, simplest possible shape
// so there is no risk of a thin 1px line being lost to scaling/rounding).
static void blit_pause_glyph(uint16_t* dst, int stride, int x0, int y0, const uint8_t* glyph)
{
#ifdef ECR256
    const uint16_t ON = g_e256 ? E256_YELLOW : 0xFFE0, OFF = g_e256 ? E256_BLACK : 0x0000;
#else
    const uint16_t ON = 0xFFE0, OFF = 0x0000;
#endif
    const int SCALE = 4;
    // Solid yellow backing box first (2px margin), so the glyph reads as a filled block even if
    // the "on" bit pattern is sparse in places.
    for (int y = -2; y < 7 * SCALE + 2; y++)
        for (int x = -2; x < 5 * SCALE + 2; x++)
            dst[(y0 + y) * stride + (x0 + x)] = ON;
    for (int row = 0; row < 7; row++)
    {
        for (int col = 0; col < 5; col++)
        {
            const bool on = (glyph[row] >> (4 - col)) & 1;
            const uint16_t colour = on ? OFF : ON;
            for (int sy = 0; sy < SCALE; sy++)
            {
                uint16_t* p = dst + (y0 + row * SCALE + sy) * stride + (x0 + col * SCALE);
                for (int sx = 0; sx < SCALE; sx++) p[sx] = colour;
            }
        }
    }
}

// Darkens the whole picture with a checkerboard pattern (every other pixel halved) - a real
// alpha blend would need a divide per pixel, this is the classic cheap equivalent and is
// unmistakable even if the text drawn on top of it has a problem.
static void darken_screen(uint16_t* dst, int stride)
{
#ifdef ECR256
    if (g_e256)
    {
        // indices, not colours: every other pixel black
        for (int y = 0; y < S16_HEIGHT; y++)
            for (int x = (y & 1); x < 320; x += 2) dst[y * stride + x] = E256_BLACK;
        return;
    }
#endif
    for (int y = 0; y < S16_HEIGHT; y++)
    {
        uint16_t* row = dst + y * stride;
        for (int x = (y & 1); x < 320; x += 2)
        {
            const uint16_t c = row[x];
            const uint16_t r = (uint16_t)(((c >> 11) & 0x1F) >> 1) << 11;
            const uint16_t g = (uint16_t)(((c >> 5) & 0x3F) >> 1) << 5;
            const uint16_t b = (uint16_t)(((c) & 0x1F) >> 1);
            row[x] = (uint16_t)(r | g | b);
        }
    }
}

// Draws `text` (letters covered by pause_font::glyph_for(), plus spaces) centred at row y0 of
// the 320-wide game picture (dst points at the picture's own (0,0) - see the fal_xoff/centering
// adjustment in draw_frame() below, applied before this is called). A space still advances the
// cursor (so "QUIT Y N" keeps its letter groups apart) but draws nothing.
static void draw_text_centered(uint16_t* dst, int stride, int y0, const char* text)
{
    const int GLYPH_W = 24; // 20px glyph + 4px gap
    int len = 0;
    for (const char* p = text; *p; p++) len++;
    const int x0 = (320 - len * GLYPH_W) / 2;
    for (int i = 0; text[i]; i++)
    {
        const uint8_t* glyph = pause_font::glyph_for(text[i]);
        if (glyph) blit_pause_glyph(dst, stride, x0 + i * GLYPH_W, y0, glyph);
    }
}

// Darkens the picture and writes PAUSE across it (drawn here, after the palette conversion,
// rather than through the engine's own text layer).
static void draw_pause_text(uint16_t* dst, int stride)
{
    darken_screen(dst, stride);
    draw_text_centered(dst, stride, 40, "PAUSE");
}

// Escape/F10 was pressed once: ask for confirmation before actually quitting, instead of quitting
// immediately - both because a stray/repeated keypress should not silently exit the game, and
// because this doubles as a visible proof that Escape/F10 really was detected at all, independent
// of whatever happens afterwards in quit_func()/exit() (see main_atari.cpp's g_quit_confirm).
static void draw_quit_confirm(uint16_t* dst, int stride)
{
    darken_screen(dst, stride);
    draw_text_centered(dst, stride, 24, "QUIT");
    draw_text_centered(dst, stride, 96, "UP YES");
    draw_text_centered(dst, stride, 140, "DOWN NO");
}

Render render;

// No screen memory yet (see init()); every row marked as never converted.
Render::Render()
{
    screen_buffer[0] = screen_buffer[1] = screen_buffer[2] = 0;
    back_buffer = 0;
    shadow_multi = 255;
    fal_lines = 0;
    fal_stride = 320;
    fal_xoff = 0;
    std::memset(rgb565, 0, sizeof(rgb565));
    prev_frame = 0;
    pal_dirty = true;
    std::memset(buf_ver, 0, sizeof(buf_ver));
    for (int i = 0; i < S16_HEIGHT; i++) row_ver[i] = 1;
}

// Puts the display back as it was found.
Render::~Render()
{
    disable();
}

// Picks a 16-bit video mode at least 224 lines high for the monitor in use, allocates the
// three screen buffers in ST-RAM and switches to that mode. The mode and screen address
// found on entry are saved for disable(). False if no suitable mode exists.
#include "atari/stmode.inc"

bool Render::init(int in_src_width, int in_src_height, int /*scale*/, int /*video_mode*/, int /*scanlines*/)
{
    // Captured before anything below changes the display - see disable() and video.hpp.
    saved_physbase = Physbase();
    saved_mode = VsetMode(-1);

    src_width  = in_src_width;
    src_height = in_src_height;
#ifdef LOWRES
    if (src_width != S16_WIDTH / 2 || src_height != S16_HEIGHT / 2)
        return false;
#else
    if (src_width != S16_WIDTH || src_height != S16_HEIGHT)
        return false;
#endif

    // Pick a 16-bit mode that really holds all 224 game lines: the size of every candidate
    // is asked from the video hardware (VgetSize) instead of assumed, and a mode that is too
    // small is refused rather than cutting the picture.
    short mon = VgetMonitor(); // 0 mono, 1 ST colour (RGB), 2 VGA, 3 TV
    short cur = VsetMode(-1);  // keep the current PAL/NTSC setting
    short candidates[3];
    int   ncand = 0;
    if (mon == 2)
        candidates[ncand++] = BPS16 | COL40 | VGA | VERTFLAG;                       // 320x240 (line doubled)
    else if (mon == 1 || mon == 3)
    {
        short pal = cur & PAL;
        candidates[ncand++] = BPS16 | COL40 | pal | OVERSCAN;                       // 384x240
        candidates[ncand++] = BPS16 | COL40 | pal | VERTFLAG;                       // 320x400 interlaced
    }
    short mode = 0;
    bool found = false;
    for (int i = 0; i < ncand && !found; i++)
    {
        const bool overscan = (candidates[i] & OVERSCAN) && !(candidates[i] & VGA);
        const int  width = overscan ? 384 : 320;
        const long bytes = VgetSize(candidates[i]);
        const int  lines = (int)(bytes / (width * 2));
        if (lines >= S16_HEIGHT)
        {
            mode = candidates[i];
            fal_stride = width;
            fal_lines = lines;
            found = true;
        }
    }
#ifdef LOWRES
    if (found && fal_stride != 320) found = false;
#endif
    if (!found)
    {
        printf("No 16-bit video mode with at least %d lines is available on this monitor.\r\nPress a key.\r\n", S16_HEIGHT);
        Cconin();
        return false;
    }
    fal_xoff = (fal_stride - 320) / 2;
    PERF_PRINTF("VIDEO mon=%d mode=%x %dx%d%c%c", (int)mon, (unsigned)mode, fal_stride, fal_lines, 13, 10);

    long size = (long)fal_stride * fal_lines * 2;
    for (int i = 0; i < 3; i++)
    {
        // Video memory must be ST-RAM (Mxalloc mode 0); pad for 4-byte alignment.
        long raw = Mxalloc(size + 32, 0);
        if (raw <= 0) return false;
        screen_buffer[i] = (uint8_t*)((raw + 15) & ~15L);
        std::memset(screen_buffer[i], 0, size);
        shadow[i] = (uint16_t*)std::malloc(S16_WIDTH * S16_HEIGHT * 2);
        shadow_invalidate(i);
#if defined(MODE_ST) && defined(__mc68060__)
        st_mode_screen(screen_buffer[i], (uint32_t)size);
#endif
    }

#ifdef MOVE16
    {
        long cpu = 0;
        Getcookie(C__CPU, &cpu);
        void* raw = std::malloc(S16_WIDTH * 2 + 32);
        if (raw) linebuf = (uint16_t*)(((unsigned long)raw + 15) & ~15UL);
        use_move16 = (cpu == 60) && linebuf && (fal_stride * 2) % 16 == 0 && (fal_xoff * 2) % 16 == 0;
        PERF_PRINTF("MOVE16 %s%c%c", use_move16 ? "on" : "off (not a 68060)", 13, 10);
    }
#endif
    VsetScreen(-1L, (long)screen_buffer[0], (short)3, mode);
#ifdef ECR256
    if (mon == 2) e256_init(rgb565, fal_stride, fal_lines);   // else, or if refused: the 16-bit screen
#endif
    return true;
}

// Puts back the video mode and screen address saved by init().
void Render::disable()
{
#if defined(MODE_ST) && defined(__mc68060__)
    st_mode_end();
#endif
    // Buffers stay allocated: TOS reclaims them at exit.
    // Puts the display back the way init() found it (see saved_physbase/saved_mode there), so
    // EmuTOS's own desktop is actually visible again after quitting instead of the last game
    // picture staying on screen forever with the display hardware still pointed at our now-freed
    // buffer. An earlier attempt at this (this session, since reverted) caused a black screen from
    // boot rather than at quit - that version restored a *guessed* mode read at the wrong time,
    // not the one actually saved at the top of init() before anything changes the display, which
    // is what this version does; confirm on both CPU targets before assuming this is airtight.
#ifdef ECR256
    e256_quit();
#endif
    if (saved_physbase)
        VsetScreen(-1L, (long)saved_physbase, (short)3, saved_mode);
}

// Interface shared with the other backends; nothing to prepare here.
bool Render::start_frame()
{
    return true;
}

// Same inputs as RenderBase::convert_palette(): 5-bit r1,g1,b1.
void Render::convert_palette(uint32_t adr, uint32_t r1, uint32_t g1, uint32_t b1)
{
    adr >>= 1;

    uint32_t g6 = (g1 << 1) | (g1 >> 4);
    uint16_t n0 = (uint16_t)((r1 << 11) | (g6 << 5) | b1);

    uint32_t rs = r1 * (uint32_t)shadow_multi / 31; // 0-255 scale
    uint32_t gs = g1 * (uint32_t)shadow_multi / 31;
    uint32_t bs = b1 * (uint32_t)shadow_multi / 31;
    if (rs > 255) rs = 255;
    if (gs > 255) gs = 255;
    if (bs > 255) bs = 255;
    uint16_t n1 = (uint16_t)(((rs >> 3) << 11) | ((gs >> 2) << 5) | (bs >> 3));
    if (rgb565[adr] != n0 || rgb565[adr + S16_PALETTE_ENTRIES] != n1)
        pal_dirty = true;
#ifdef TCMOTS
    pal2[adr] = ((uint32_t)n0 << 16) | n0;
    pal2[adr + S16_PALETTE_ENTRIES] = ((uint32_t)n1 << 16) | n1;
#endif
#ifdef OCTETS
    e256_shade_of(n0, n1);
#endif
#ifdef ECR256
    if (rgb565[adr] != n0) e256_colour(adr, n0);
    if (rgb565[adr + S16_PALETTE_ENTRIES] != n1) e256_colour(adr + S16_PALETTE_ENTRIES, n1);
#endif
    rgb565[adr] = n0;
    rgb565[adr + S16_PALETTE_ENTRIES] = n1;
}

// The picture drawn before this one: draw_frame() compares the two row by row and converts
// only the rows that changed.
void Render::set_prev_frame(const uint16_t* prev)
{
    prev_frame = prev;
}

// Brightness of the shadowed copy of the palette (1.0 = same as the normal colours).
void Render::set_shadow_intensity(float f)
{
    shadow_multi = (int)(255.0f * f);
}

// ST write pump: writes what is left of the last picture's list and queues that picture for
// the VBL g_present_vbl. Nothing to do when no picture is waiting.
void stpump_present_pending()
{
    atari_st_flush();
    if (pump_pending)
    {
#ifdef PUMPCHECK
        if (pc_dst)
        {
            bool ok = true;
            for (int q = 0; q < S16_HEIGHT && ok; q++)
                for (int x = 0; x < S16_WIDTH; x++)
                    if (pc_dst[q * pc_stride + x] != pc_pal[pc_idx[q * S16_WIDTH + x]]) { ok = false; break; }
            pc_frames++;
            if (!ok) pc_bad++;
            if (pc_frames % 50 == 0)
            {
                FILE* f = std::fopen("PUMPCHK.TXT", "a");
                if (f) { std::fprintf(f, "PUMPCHECK pictures=%d bad=%d longs_per_pic=%lu\r\n", pc_frames, pc_bad, (unsigned long)(pc_longs / pc_frames)); std::fclose(f); }
            }
        }
#endif
        vsync_queue(pump_pending, g_present_vbl, g_vsync_idle);
        pump_pending = 0;
    }
}

#ifdef FAISCEAU
static bool in_place = false;       // the picture goes into the screen on display (vsync.hpp)
#endif
#ifndef ECRANS6
#define screen_at(i) screen_buffer[i]
#endif

// Shows the buffer just drawn, from the next vertical blank.
void Render::flip_screen_base()
{
#ifdef FAISCEAU
    if (in_place) return;               // it is there already
#endif
    if (g_vsync_on && g_stpump_on && pump_job)
    {
        // Its list is written during the next picture; shown by present_pending().
        pump_pending = screen_at(back_buffer);
        return;
    }
    if (g_vsync_on)
    {
        // Paced on the VBL (atari/vsync.hpp): shown exactly at the VBL the game loop chose.
        vsync_queue(screen_at(back_buffer), g_present_vbl, g_vsync_idle);
        return;
    }
#ifdef ECR256
    if (g_e256) e256_vbl();     // no VBL routine in this mode
#endif
    VsetScreen(-1L, (long)screen_at(back_buffer), (short)-1, (short)-1);
}

#ifdef ECR256
// The same picture on the 256-colour screen (video256.hpp). The counter and the captions are
// put over a copy of the rows, as colour indices.
#ifdef OCTETS
// A caption row: pens, with the captions' own colours as indices.
static void narrow8(uint8_t* d, const uint16_t* s)
{
    for (int x = 0; x < S16_WIDTH; x++) d[x] = s[x] < 256 ? (uint8_t)s[x] : PEN(s[x]);
}
#endif
static void draw_frame256(uint16_t* pixels, int buffer, uint8_t* screen, int stride, int lines, const uint16_t* pal)
{
    uint8_t* dst = screen + ((lines - S16_HEIGHT) / 2) * stride;
#ifdef STAGEPROF
    const uint32_t tcv = PERF_NOW();
#endif
    e256_begin(buffer, dst);
    static uint16_t* over = 0;      // the picture with a caption
    if (pause_engine || g_quit_confirm)
    {
        if (!over) over = (uint16_t*)std::malloc(S16_WIDTH * S16_HEIGHT * 2);
        for (int r = 0; r < S16_HEIGHT; r++) 
#ifdef OCTETS
            for (int x = 0; x < S16_WIDTH; x++) over[r * S16_WIDTH + x] = g_px8[g_row_src[r] * S16_WIDTH + x];
#else
            std::memcpy(over + r * S16_WIDTH, pixels + g_row_src[r] * S16_WIDTH, S16_WIDTH * 2);
#endif
        if (pause_engine) draw_pause_text(over, S16_WIDTH);
        if (g_quit_confirm) draw_quit_confirm(over, S16_WIDTH);
    }
#if defined(FPS_OSD) || defined(BENCH_N)
    int d[4];
    const int k = fps_digits(d);
#endif
    for (int r = 0; r < S16_HEIGHT; r++)
    {
#ifdef FAISCEAU
        if (in_place && !(r & 7)) beam_row(r);
#endif
#ifdef OCTETS
#ifdef C2PBLOC
        if (atari_opt.read_ahead && !(r % atari_opt.read_ahead)) e256_ahead(r, atari_opt.read_ahead);
#endif
        static uint8_t line[S16_WIDTH] __attribute__((aligned(4)));
        const uint8_t* px = g_px8 + g_row_src[r] * S16_WIDTH;
        if (pause_engine || g_quit_confirm) { narrow8(line, over + r * S16_WIDTH); px = line; }
        const uint8_t black = 0;
#else
        const uint16_t* px = (pause_engine || g_quit_confirm) ? over + r * S16_WIDTH : pixels + g_row_src[r] * S16_WIDTH;
        const uint16_t black = E256_BLACK;
#endif
        uint32_t cols = (pause_engine || g_quit_confirm || g_row_reduced) ? 0xFFFFF : 0;
#if defined(FPS_OSD) || defined(BENCH_N)
        if (r >= 2 && r < 16)
        {
#ifdef OCTETS
            const uint8_t white = PEN(E256_WHITE);
            if (px != line) std::memcpy(line, px, sizeof(line));
#else
            static uint16_t line[S16_WIDTH];
            const uint16_t white = E256_WHITE;
            std::memcpy(line, px, sizeof(line));
#endif
            for (int x = 0; x < k * 8 + 2; x++) line[2 + x] = black;
            const int y = r - 4;
            if (y >= 0 && y < 10)
                for (int c = 0; c < k; c++)
                    for (int b = 0; b < 3; b++)
                        if (DIG[d[c]][y >> 1] & (4 >> b)) line[4 + c * 8 + b * 2] = line[5 + c * 8 + b * 2] = white;
            px = line;
            cols |= 7;
        }
#endif
#ifdef OCTETS
        e256_row8(px, r, cols);
#else
        e256_row(px, r, cols);
#endif
    }
    e256_end();
#ifdef FAISCEAU
    if (in_place) beam_end();
#endif
    if (pause_engine || g_quit_confirm) e256_forget(buffer);
#ifdef STAGEPROF
    g_stage[7] += PERF_NOW() - tcv;
    g_stage[8] += PERF_NOW() - tcv;
#endif
    if (g_take_screenshot)
    {
        uint16_t* tc = (uint16_t*)std::malloc(S16_WIDTH * S16_HEIGHT * 2);
        if (tc)
        {
            for (int r = 0; r < S16_HEIGHT; r++)
                for (int x = 0; x < S16_WIDTH; x++)
#ifdef OCTETS
                    tc[r * S16_WIDTH + x] = e256_rgb(g_px8[g_row_src[r] * S16_WIDTH + x]);
#else
                    tc[r * S16_WIDTH + x] = pal[pixels[g_row_src[r] * S16_WIDTH + x]];
#endif
            atari_save_screenshot(tc, S16_WIDTH, S16_HEIGHT, S16_WIDTH);
            std::free(tc);
        }
        g_take_screenshot = false;
    }
#ifdef ROWCHECK
    {
        static int bad = 0, frames = 0;
        bool ok = true;
        if (!pause_engine && !g_quit_confirm)
#ifdef OCTETS
            for (int r = 16; r < S16_HEIGHT; r++) if (!e256_check8(g_px8 + g_row_src[r] * S16_WIDTH, r, dst)) ok = false;
#else
            for (int r = 16; r < S16_HEIGHT; r++) if (!e256_check(pixels + g_row_src[r] * S16_WIDTH, r, dst)) ok = false;
#endif
        frames++;
        if (!ok) bad++;
        if ((frames % 100) == 0)
        {
            Dcreate("JOURNAUX");
            FILE* f = std::fopen("JOURNAUX\\ROWCHECK.TXT", "a");
            if (f) { std::fprintf(f, "ROWCHECK 256 frames=%d bad=%d pen_collections=%lu short=%lu\r\n", frames, bad, (unsigned long)g_e256_gc, (unsigned long)g_e256_short); std::fclose(f); }
        }
    }
#endif
}
#endif

// Converts the engine's picture (one 16-bit colour index per pixel) to RGB565 into a screen
// buffer that is neither shown nor waiting to be shown. Rows unchanged since that buffer last
// received them are skipped. The PAUSE / QUIT captions and the screenshot are handled here,
// on the converted picture.
void Render::draw_frame(uint16_t* pixels)
{
    // Triple buffering: any buffer that is neither on screen nor already queued for the next retrace.
    const uint8_t* shown = (const uint8_t*)Physbase();
    int draw_buffer = 0;
    while (draw_buffer < 2 && (screen_buffer[draw_buffer] == shown || draw_buffer == back_buffer))
        draw_buffer++;

#ifdef ECR256
    if (g_e256)
    {
        pal_dirty = false;
#ifdef ECRANS6
        int on = E256_SCREENS - 1;
        while (on >= 0 && screen_at(on) != shown) on--;
        draw_buffer = e256_nearest(on, back_buffer);
#ifdef FAISCEAU
        in_place = false;
        if (g_vsync_on && on >= 0 && !pause_engine && !g_quit_confirm && !g_take_screenshot)
            in_place = beam_start();
        else
            g_beam_on = g_beam_in_time = false;
        if (in_place)
        {
            shown = (const uint8_t*)Physbase();     // a queued picture may have come meanwhile
            for (int i = 0; i < E256_SCREENS; i++) if (screen_at(i) == shown) draw_buffer = i;
        }
#endif
#endif
        draw_frame256(pixels, draw_buffer, screen_at(draw_buffer), fal_stride, fal_lines, rgb565);
        back_buffer = draw_buffer;
        return;
    }
#endif
    uint32_t t0 = PERF_NOW();
    uint16_t* dst = (uint16_t*)screen_buffer[draw_buffer];
    const uint16_t* src = pixels;
#ifdef LOWRES
    // 160x112 source -> 320x224 centred in the mode (init() guarantees a 320-wide mode): 2x2 doubling.
    dst += ((fal_lines - S16_HEIGHT) / 2) * fal_stride;
    atari_truecolor_x2(src, rgb565, dst, (uint32_t)(S16_HEIGHT / 2));
#else
    const int r0 = 0, lines = S16_HEIGHT;
    // Centre the whole 224-line frame in the mode; the border stays black.
    dst += ((fal_lines - S16_HEIGHT) / 2) * fal_stride + fal_xoff;

    // Row cache: skip rows that are unchanged since this buffer last received them.
    if (pal_dirty)
    {
        for (int r = 0; r < S16_HEIGHT; r++) row_ver[r]++;
#ifdef TCMOTS
        for (int i = 0; i < 3; i++) pal2_stale[i] = true;   // compared by colour next time (atari_truecolor_diffp)
#else
        for (int i = 0; i < 3; i++) shadow_invalidate(i);   // same indices, other colours
#endif
        pal_dirty = false;
    }
    uint16_t* sh = shadow[draw_buffer];
#ifdef TCMOTS
    g_spoiled = sh_spoiled[draw_buffer]; g_spoiled_sh = sh;
    if (!pal2_of[draw_buffer])
    {
        pal2_of[draw_buffer] = (uint32_t*)std::malloc(sizeof(pal2));
        std::memset(sh_spoiled[draw_buffer], 1, S16_HEIGHT);
    }
#ifdef CIELFIXE
    for (int i = 0; i < 3; i++)
        for (int y = 0; y < S16_HEIGHT; y++) buf_dirty[i][y] |= g_dirty_on ? g_dirty[y] : 0xFFFFF;
    g_bd = buf_dirty[draw_buffer];
#endif
    g_old2 = pal2_stale[draw_buffer] ? pal2_of[draw_buffer] : 0;
#endif
    if (g_stpump_on)
    {
        if (!pump_job)
        {
            const long bytes = (long)S16_WIDTH * S16_HEIGHT * 4 + 64;   // 2 longs per screen long
            long m = Mxalloc(bytes, 3);                                 // fast RAM if any
            if (m > 0) pump_job = (uint32_t*)((m + 15) & ~15L);
        }
        atari_st_flush();                       // (already written by present_pending())
        g_pump_rd = g_pump_end = pump_job;
    }
#ifdef PUMPCHECK
    if (g_stpump_on && pump_job && g_row_reduced == 0)
    {
        if (!pc_idx) { pc_idx = (uint16_t*)std::malloc(S16_WIDTH * S16_HEIGHT * 2); pc_pal = (uint16_t*)std::malloc(sizeof(rgb565)); }
        std::memcpy(pc_idx, pixels, S16_WIDTH * S16_HEIGHT * 2);
        std::memcpy(pc_pal, rgb565, sizeof(rgb565));
        pc_dst = dst; pc_stride = fal_stride;
    }
#endif
#ifdef NO_TCDIFF
    sh = 0;   // test option: the previous behaviour, whole rows written
#endif
    // 040/060: the per-buffer shadow copy already skips unchanged pairs at fast-RAM cost, so the
    // whole-row comparison with the previous picture only added work (Hatari 060: 35.3 -> 35.1 ms,
    // ROWCHECK 0 bad). -DROWCACHE_ON keeps it. The 030 keeps the row cache.
#if (defined(__mc68040__) || defined(__mc68060__)) && !defined(ROWCACHE_ON)
#define ROWCACHE_OFF 1
#else
#define ROWCACHE_OFF 0
#endif
    uint32_t* ver = buf_ver[draw_buffer];
    const uint32_t* src32 = (const uint32_t*)pixels;
    const uint32_t* prev32 = (const uint32_t*)prev_frame;
#ifdef STWRITE_COUNT
    // Study (21/11): longs changed against the previous picture (what a 1-picture diff would write),
    // 16-byte blocks changed against this buffer's shadow (MOVE16 hybrid cost), runs of changed
    // longs (bursts), uniform rows (one index), 8x8 tiles changed against the shadow.
    if (sh && prev32)
    {
        for (int k = 0; k < S16_WIDTH * S16_HEIGHT / 2; k++) if (src32[k] != prev32[k]) g_st_prev++;
        const uint32_t* a = src32; const uint32_t* b = (const uint32_t*)sh;
        for (int r = 0; r < S16_HEIGHT; r++)
        {
            bool in = false, uni = true;
            for (int k = 0; k < S16_WIDTH / 2; k++)
            {
                const uint32_t i = r * (S16_WIDTH / 2) + k;
                const bool ch = a[i] != b[i];
                if (ch && !in) g_st_runs++;
                in = ch;
                if (a[i] != a[r * (S16_WIDTH / 2)]) uni = false;
            }
            if (uni) g_st_uni++;
            for (int k = 0; k < S16_WIDTH / 2; k += 4)
            {
                const uint32_t i = r * (S16_WIDTH / 2) + k;
                if (a[i] != b[i] || a[i+1] != b[i+1] || a[i+2] != b[i+2] || a[i+3] != b[i+3]) g_st_blk16++;
            }
        }
        for (int ty = 0; ty < S16_HEIGHT; ty += 8)
            for (int tx = 0; tx < S16_WIDTH / 2; tx += 4)
            {
                bool ch = false;
                for (int y = ty; y < ty + 8 && y < S16_HEIGHT && !ch; y++)
                    for (int x = tx; x < tx + 4; x++) { const uint32_t i = y * (S16_WIDTH / 2) + x; if (a[i] != b[i]) { ch = true; break; } }
                if (ch) g_st_tiles++;
            }
    }
#endif
#ifdef STAGEPROF
    const uint32_t tcv = PERF_NOW();
    g_sf_dst = dst; g_sf_stride = fal_stride; g_sf_pal = rgb565;
#endif
    int run = -1; // first row of the pending run of rows to convert
    const bool reduced = g_row_reduced != 0;
    for (int r = r0; r <= r0 + lines; r++)
    {
        bool need = false;
        if (r < r0 + lines)
        {
            const int sr = g_row_src[r];     // the drawn row this row shows (itself unless vscale < 100)
#if !defined(NO_ROWCACHE) && !ROWCACHE_OFF
            if (g_row_draw[r] && atari_rowcmp(src32 + sr * (S16_WIDTH / 2), prev32 + sr * (S16_WIDTH / 2), S16_WIDTH / 2))
                row_ver[sr]++;
#endif
            need = ver[r] != row_ver[sr];
#if defined(NO_ROWCACHE) || ROWCACHE_OFF
            need = true; // every row goes through the pair diff (test option NO_ROWCACHE; default on 040/060)
#endif
            if (need) ver[r] = row_ver[sr];
            if (need && reduced)
            {
                // Rows repeat drawn rows, so they are converted one by one.
                convert_rows_diff(src + sr * S16_WIDTH, rgb565, dst + (r - r0) * fal_stride, sh ? sh + r * S16_WIDTH : 0, 1, fal_stride);
                need = false;
            }
        }
        if (need)
        {
            if (run < 0) run = r;
        }
        else if (run >= 0)
        {
            convert_rows_diff(src + run * S16_WIDTH, rgb565, dst + (run - r0) * fal_stride, sh ? sh + run * S16_WIDTH : 0, r - run, fal_stride);
            run = -1;
        }
    }
#ifdef TCMOTS
    if (pal2_stale[draw_buffer]) { std::memcpy(pal2_of[draw_buffer], pal2, sizeof(pal2)); pal2_stale[draw_buffer] = false; }
#endif
#ifdef STAGEPROF
    g_stage[7] += PERF_NOW() - tcv;
#endif
#endif
#ifdef PUMPCHECK
    if (g_stpump_on && pump_job) pc_longs += (uint32_t)(g_pump_end - pump_job) / 2;
#endif
#ifdef PUMP_IMMEDIATE
    if (g_stpump_on) atari_st_flush();
#endif
    if (g_stpump_on && (pause_engine || g_quit_confirm || g_take_screenshot))
        atari_st_flush();                       // captions and screenshots work on the screen itself
    if (pause_engine)
        draw_pause_text(dst, fal_stride);
    if (g_quit_confirm)
        draw_quit_confirm(dst, fal_stride);
    if (pause_engine || g_quit_confirm)
        shadow_invalidate(draw_buffer);   // the captions are not in the copy
#if defined(FPS_OSD) || defined(BENCH_N)
    if (g_stpump_on) atari_st_flush();
    draw_fps_osd(dst, fal_stride, sh);
#endif
    if (g_take_screenshot)
    {
        // Captures exactly what draw_frame() just put together, including the PAUSE overlay
        // above if paused - a one-off, CPU-heavy call (no lookup tables, see screenshot.cpp) that
        // is fine to let stall this one picture since it only ever runs on a manual keypress.
#ifndef SHOTHALVES
        atari_save_screenshot(dst, S16_WIDTH, S16_HEIGHT, fal_stride);
#endif
#ifdef DUMP_INDEX
        {
            // Test aid: the picture's palette indices and the palette (RGB565, 0x2000 entries,
            // shadowed half last) next to the screenshot, in IXnnnn.BIN.
            static int n = 0;
            char name[16];
#ifdef SHOTHALVES
            extern uint32_t g_shot_tag;
            std::sprintf(name, "IX%05lu.BIN", (unsigned long)g_shot_tag); ++n;
#else
            std::sprintf(name, "IX%04d.BIN", ++n);
#endif
            FILE* fp = fopen(name, "wb");
            if (fp) { fwrite(pixels, 2, S16_WIDTH * S16_HEIGHT, fp); fwrite(rgb565, 2, 2 * S16_PALETTE_ENTRIES, fp); fclose(fp); }
        }
#endif
        g_take_screenshot = false;
    }
#ifdef ROWCHECK
    {
        // Test aid: the row cache must give exactly what a full conversion gives.
        static uint16_t* ref = (uint16_t*)std::malloc(S16_WIDTH * 2);
        static int bad = 0, frames = 0;
        bool ok = true;
        for (int q = 0; q < lines; q++)
        {
            const uint16_t* sr = src + g_row_src[q + r0] * S16_WIDTH;
            for (int xx = 0; xx < S16_WIDTH; xx++) ref[xx] = rgb565[sr[xx]];      // independent of the assembler conversion
            if (std::memcmp(ref, dst + q * fal_stride, S16_WIDTH * 2) != 0) ok = false;
        }
        frames++;
        if (!ok) bad++;
        if ((frames % 100) == 0)
        {
            // JOURNAUX\ (test bench convention: only that folder comes back from the real Falcon).
            Dcreate("JOURNAUX");
            FILE* f = std::fopen("JOURNAUX\\ROWCHECK.TXT", "a");
            if (f) { std::fprintf(f, "ROWCHECK frames=%d bad=%d\r\n", frames, bad); std::fclose(f); }
        }
    }
#endif
    uint32_t t1 = PERF_NOW();
    PERF_PRINTF("DRAW tc=%lu (5ms)\r\n", (unsigned long)(t1 - t0));
#ifdef STAGEPROF
    g_stage[8] += t1 - t0;
#endif
#ifdef DUMP_FRAME
    // Test aid (-DDUMP_FRAME): write frame 30 and every 300th to FRnnnn.BIN as raw big-endian RGB565.
    static int fc = 0;
    fc++;
    if (fc == 30 || (fc % 300) == 0)
    {
        char name[16];
        std::sprintf(name, "FR%04d.BIN", fc);
        FILE* fp = fopen(name, "wb");
        if (fp) { for (int q = 0; q < S16_HEIGHT; q++) fwrite(dst + q * fal_stride, 2, S16_WIDTH, fp); fclose(fp); }
    }
#endif

    back_buffer = draw_buffer;
}

// Shows the picture just drawn.
bool Render::finalize_frame()
{
    flip_screen_base();
    return true;
}

#ifdef ECR256
#include "video256.inc"        // here and not on its own, so that a build without it stays the same file
#endif

#endif // PLATFORM_FALCON
