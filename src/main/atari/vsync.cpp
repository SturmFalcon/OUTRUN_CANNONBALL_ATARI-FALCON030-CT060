/***************************************************************************
    Picture pacing locked on the vertical blank (see vsync.hpp).
***************************************************************************/
#include <mint/osbind.h>
#include "atari/vsync.hpp"
#ifdef ECR256
#include "atari/video256.hpp"
#endif

volatile uint32_t g_vbl = 0;
bool g_vsync_on = false;
uint32_t g_present_vbl = 0;
void (*g_vsync_idle)() = 0;
static volatile uint32_t pend_base = 0, pend_target = 0;
static volatile bool pend = false;
static void (**g_slot)() = 0;
#ifdef FAISCEAU
static uint32_t fine();
static volatile uint32_t vbl_time = 0;       // when the last VBL came
#endif

// Called by TOS at every VBL (registers saved by TOS). The new base is written to the Videl.
static void vsync_vbl()
{
#ifdef FAISCEAU
    vbl_time = fine();
#endif
    const uint32_t v = ++g_vbl;
#ifdef ECR256
    if (g_e256) e256_vbl();              // colours first, then the picture that needs them
#endif
    if (pend && (int32_t)(v - pend_target) >= 0)
    {
        const uint32_t b = pend_base;
        *(volatile uint8_t*)0xFFFF8201L = (uint8_t)(b >> 16);
        *(volatile uint8_t*)0xFFFF8203L = (uint8_t)(b >> 8);
        *(volatile uint8_t*)0xFFFF820DL = (uint8_t)b;
        // screenpt ($45E) must NOT receive our buffers: TOS then treats the buffer as its own
        // screen (measured [H]: 44 % of the pictures had wrong pixels, ROWCHECK, with every
        // picture right once it was left alone). It is cleared instead, so that no older
        // Setscreen request can bring the previous screen back at a later VBL.
        *(volatile uint32_t*)0x45EL = 0;
        pend = false;
    }
}

static long install_super()
{
    const int n = *(volatile int16_t*)0x454;
    void (**q)() = *(void (***)())0x456;
    for (int i = 1; i < n; i++)          // slot 0 belongs to the VDI cursor
        if (q[i] == 0) { q[i] = vsync_vbl; g_slot = &q[i]; return 1; }
    return 0;
}

static long remove_super()
{
    if (g_slot && *g_slot == vsync_vbl) *g_slot = 0;
    g_slot = 0;
    pend = false;
    return 0;
}

bool vsync_install()
{
    if (g_slot) return true;
    return Supexec(install_super) != 0;
}

void vsync_remove() { if (g_slot) Supexec(remove_super); }
bool vsync_installed() { return g_slot != 0; }

static volatile uint32_t m_vbls, m_ticks;
static long measure_super()
{
    volatile uint32_t* hz = (volatile uint32_t*)0x4BA;
    uint32_t t = *hz;
    while (*hz == t) { }
    const uint32_t t0 = *hz, v0 = g_vbl;
    while (*hz - t0 < 100) { }
    m_vbls = g_vbl - v0;
    m_ticks = *hz - t0;
    return 0;
}

uint32_t vsync_measure_hz_x100()
{
    if (!g_slot) return 0;
    Supexec(measure_super);
    return m_ticks ? m_vbls * 20000 / m_ticks : 0;   // vbls / (ticks / 200) * 100
}

void vsync_queue(const void* base, uint32_t target, void (*idle)())
{
    while (pend) { if (idle) idle(); }
    pend_base = (uint32_t)base;
    pend_target = target;
    pend = true;
}

bool vsync_waiting() { return pend; }

#ifdef FAISCEAU
bool     g_beam_on = false, g_beam_in_time = false;
uint32_t g_beam_vbl = 0, g_beam_waited = 0;
uint32_t g_beam_pics = 0, g_beam_missed = 0, g_beam_torn = 0, g_beam_stalls = 0;

// 26.04 us units (Timer C counts from 192 down to 1 between two 200 Hz ticks).
static uint32_t fine()
{
    volatile uint32_t* hz200 = (volatile uint32_t*)0x4BA;
    volatile uint8_t* tcdr = (volatile uint8_t*)0xFFFFFA23L;
    uint32_t h1, h2, c;
    do { h1 = *hz200; c = *tcdr; h2 = *hz200; } while (h1 != h2);
    if (c == 0 || c > 192) c = 192;
    return h1 * 192 + (192 - c);
}

// 320x240 on VGA: 525 lines of 31.8 us, 480 of them shown, two per row, the picture from row 8 on.
// The VBL comes somewhere between the last line shown and the first one, 45 lines later: the two
// bounds below hold wherever it is.
static inline uint32_t beam_last(int row)  { return 80 + (uint32_t)row * 625 / 256; }   // surely shown (2.08 ms + 63.6 us a row)
static inline uint32_t beam_first(int row) { return (uint32_t)row * 624 / 256; }        // surely not yet shown again

static uint32_t work = 200 * 16;        // what a conversion takes, x 16, smoothed
static uint32_t begun = 0, stalled = 0;

// The number of the last VBL and the time since it, taken together.
static uint32_t since_vbl(uint32_t* number)
{
    uint32_t n, t;
    do { n = g_vbl; t = fine() - vbl_time; } while (n != g_vbl);
    *number = n;
    return t;
}

bool beam_start()
{
    uint32_t n, t = since_vbl(&n);
    g_beam_in_time = (int32_t)(n - g_beam_vbl) < 0;
    if (!g_beam_on) return false;
    // The beam must not be caught up with: the last row right after it.
    const uint32_t w = work / 16, last = beam_last(224), soonest = last > w ? last - w : 0;
    const uint32_t t0 = fine();
    while ((int32_t)(n + 1 - g_beam_vbl) < 0 || (n + 1 == g_beam_vbl && t < soonest))
    {
        // Something useful, unless the moment is near (one idle call can last 1 ms).
        if (g_vsync_idle && (n + 1 != g_beam_vbl || t + 60 < soonest)) g_vsync_idle();
        t = since_vbl(&n);
    }
    g_beam_waited += fine() - t0;
    if ((int32_t)(n - g_beam_vbl) >= 0) { g_beam_on = false; g_beam_missed++; return false; }   // its VBL has passed
    pend = false;                       // first picture made this way: it replaces the one still queued
    begun = fine();
    stalled = 0;
    g_beam_pics++;
    return true;
}

void beam_row(int row)
{
    uint32_t n, t = since_vbl(&n);
    if (n + 1 == g_beam_vbl)
    {
        const uint32_t from = t;
        bool first = true;
        while (n + 1 == g_beam_vbl && t < beam_last(row + 8))
        {
            if (first) { g_beam_stalls++; first = false; }
            t = since_vbl(&n);
        }
        if (!first && n + 1 == g_beam_vbl) stalled += t - from;
    }
    else if (n != g_beam_vbl || t >= beam_first(row)) g_beam_torn++;     // the beam is back already
}

void beam_end()
{
    const uint32_t took = fine() - begun - stalled;
    work += took - work / 16;
    g_beam_waited += stalled;
}
#endif
