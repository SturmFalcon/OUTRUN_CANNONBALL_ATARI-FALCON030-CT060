/***************************************************************************
    [-DMODE_ST, 68060] How the processor writes to the screens (included by video_falcon.cpp).

    The MMU gives every 8 KB page of memory an access mode. In mode 2 (not cached, precise) the
    68060 stops at each ST-RAM write until it is done; in mode 3 (not cached, imprecise) the write
    goes to its four-entry buffer and the computation goes on. Which one the CT60's TOS uses for
    the ST-RAM is not known: st_mode_read() tells (journal, line STMODE), and with st_buffer=1 in
    outrun.ini the pages that hold nothing but our screens go from 2 to 3 until the game ends.
    Any other mode is left alone, as is everything the MMU does not translate as expected.
    Copyright (c) port authors. See license.txt for more details.
***************************************************************************/
#if defined(MODE_ST) && defined(__mc68060__)
enum { ST_PAGES = 256 };
static uint32_t* st_desc[ST_PAGES];             // the page descriptors changed
static int       st_descs = 0;
static uint32_t  st_from, st_to;                // pages wholly inside [st_from, st_to) are changed
int g_st_mode = -1;                             // mode found on the first screen, -1 = not translated

static inline bool st_transparent(uint32_t ttr, uint32_t a)
{
    return (ttr & 0x8000) && !(((ttr ^ a) >> 24) & ~(ttr >> 16) & 0xff);
}

// Supervisor. The descriptor of the page of `a`, 0 = none.
static uint32_t* st_find(uint32_t a)
{
    uint32_t tc, srp, t0, t1;
    __asm__ volatile ("movec %%tc,%0\n movec %%srp,%1\n movec %%dtt0,%2\n movec %%dtt1,%3" : "=r" (tc), "=r" (srp), "=r" (t0), "=r" (t1));
    if (!(tc & 0x8000) || st_transparent(t0, a) || st_transparent(t1, a)) return 0;
    const uint32_t root = ((uint32_t*)(srp & ~0x1ffu))[a >> 25];
    if (!(root & 2)) return 0;
    const uint32_t ptr = ((uint32_t*)(root & ~0x1ffu))[(a >> 18) & 127];
    if (!(ptr & 2)) return 0;
    uint32_t* d = (tc & 0x4000) ? (uint32_t*)(ptr & ~0x7fu) + ((a >> 13) & 31) : (uint32_t*)(ptr & ~0xffu) + ((a >> 12) & 63);
    if ((*d & 3) == 2) d = (uint32_t*)(*d & ~3u);
    return (*d & 1) ? d : 0;
}

static inline void st_flush()                   // tables to memory, translations forgotten
{
    __asm__ volatile ("nop\n .word 0xf478\n .word 0xf518\n nop" : : : "cc", "memory");   // cpusha %dc, pflusha
}

static long st_mode_look()
{
    const uint32_t* d = st_find(st_from);
    g_st_mode = d ? (int)(*d >> 5 & 3) : -1;
    return 0;
}

static long st_mode_set()
{
    uint32_t tc;
    __asm__ volatile ("movec %%tc,%0" : "=r" (tc));
    const uint32_t page = (tc & 0x4000) ? 0x2000 : 0x1000;
    for (uint32_t a = (st_from + page - 1) & ~(page - 1); a + page <= st_to && st_descs < ST_PAGES; a += page)
    {
        uint32_t* d = st_find(a);
        if (!d || (*d & ~(page - 1)) != a || (*d >> 5 & 3) != 2) continue;     // not where it seems, or fine already
        *d |= 3u << 5;
        st_desc[st_descs++] = d;
    }
    st_flush();
    return 0;
}

static long st_mode_unset()
{
    while (st_descs > 0) { uint32_t* d = st_desc[--st_descs]; *d = (*d & ~(3u << 5)) | 2u << 5; }
    st_flush();
    return 0;
}

static void st_mode_screen(const void* from, uint32_t size)
{
    long cpu = 0;
    Getcookie(C__CPU, &cpu);
    if (cpu != 60) return;
    st_from = (uint32_t)from; st_to = st_from + size;
    if (g_st_mode < 0) Supexec(st_mode_look);
    if (atari_opt.st_buffer) Supexec(st_mode_set);
}
static void st_mode_end() { if (st_descs) Supexec(st_mode_unset); }
int st_mode_pages() { return st_descs; }
#endif
