// STOVL2.TOS - CT60 micro-benchmark, what STOVL left open. The "work" of STOVL read and wrote fast RAM out
// of the cache: that needs the bus, so it had to wait for the ST writes whatever the processor can do.
//   A  18 000 longs written to ST-RAM alone
//   W  18 000 words written, one per long        W / A = what writing half a long saves (-DC2PMOT)
//   R  work in registers only                    C  the same with one ST long after each block
//   overlap % = (A + R - C) / min(A, R): 100 = the work goes on while the ST-RAM takes the longs, 0 = it waits
// and how the MMU maps the ST-RAM: 0 write-through, 1 copy-back, 2 not cached, precise (each write is
// waited for), 3 not cached, imprecise (write buffer). Only reads the tables, changes nothing.
// Results to JOURNAUX\STOVL2.LOG; argument AUTO = no key at the end.   Build: tools/ct60/build_stovl.sh
#include <cstdio>
#include <cstring>
#include <mint/osbind.h>
#include <mint/cookie.h>
#include <stdint.h>

enum { NL = 18000 };
static volatile uint32_t* st;
static int      g_test;
static uint32_t g_time, g_sink, g_tc, g_srp, g_page;

static inline uint32_t fine_now()               // 26.04 us units
{
    volatile uint32_t* hz200 = (volatile uint32_t*)0x4BA;
    volatile uint8_t* tcdr = (volatile uint8_t*)0xFFFFFA23L;
    uint32_t h1, h2, c;
    do { h1 = *hz200; c = *tcdr; h2 = *hz200; } while (h1 != h2);
    if (c == 0 || c > 192) c = 192;
    return h1 * 192 + (192 - c);
}

static inline uint32_t work(uint32_t a)         // about 60 cycles, no memory
{
    __asm__ volatile (".rept 30\n add.l %0,%0\n addq.l #1,%0\n .endr\n" : "+d" (a) : : "cc");
    return a;
}

static long run()
{
    uint32_t a = g_sink;
    const uint32_t t0 = fine_now();
    if (g_test == 0)      for (int i = 0; i < NL; i++) st[i] = (uint32_t)i;
    else if (g_test == 1) for (int i = 0; i < NL; i++) *(volatile uint16_t*)(st + i) = (uint16_t)i;
    else if (g_test == 2) for (int i = 0; i < NL; i++) a = work(a);
    else                  for (int i = 0; i < NL; i++) { a = work(a); st[i] = a; }
    g_time = fine_now() - t0;
    g_sink = a;
    return 0;
}

// The page descriptor of the ST buffer, 0 = none found.
static long look()
{
    __asm__ volatile ("movec %%tc,%0\n movec %%srp,%1" : "=r" (g_tc), "=r" (g_srp));
    g_page = 0;
    if (!(g_tc & 0x8000)) return 0;
    const bool big = (g_tc & 0x4000) != 0;      // 8 KB pages
    const uint32_t a = (uint32_t)st;
    const uint32_t root = ((uint32_t*)(g_srp & ~0x1ffu))[a >> 25];
    if (!(root & 2)) return 0;
    const uint32_t ptr = ((uint32_t*)(root & ~0x1ffu))[(a >> 18) & 127];
    if (!(ptr & 2)) return 0;
    uint32_t page = big ? ((uint32_t*)(ptr & ~0x7fu))[(a >> 13) & 31] : ((uint32_t*)(ptr & ~0xffu))[(a >> 12) & 63];
    if ((page & 3) == 2) page = *(uint32_t*)(page & ~3u);
    if (page & 1) g_page = page;
    return 0;
}

static uint32_t measure(int test)
{
    uint32_t best = 0xffffffffu;
    g_test = test;
    for (int r = 0; r < 5; r++) { Supexec(run); if (g_time < best) best = g_time; }
    return best * 26;                           // us
}

int main(int argc, char** argv)
{
    long cpu = 0;
    Getcookie(C__CPU, &cpu);
    Dcreate("JOURNAUX");
    FILE* f = std::fopen("JOURNAUX\\STOVL2.LOG", "a");
    st = (volatile uint32_t*)Mxalloc(NL * 4 + 16, 0);
    char l[200];
    if (cpu < 60 || (long)st <= 0)
        std::sprintf(l, "STOVL2 refused: _CPU=%ld", cpu);
    else
    {
        Supexec(look);
        const long A = measure(0), W = measure(1), R = measure(2), C = measure(3), m = A < R ? A : R;
        std::sprintf(l, "STOVL2 longs_us=%ld words_us=%ld work_us=%ld work_and_longs_us=%ld overlap_pct=%ld tc=%04lx page=%08lx mode=%ld",
                     A, W, R, C, (A + R - C) * 100 / (m ? m : 1), (unsigned long)g_tc, (unsigned long)g_page, (long)((g_page >> 5) & 3));
    }
    std::printf("%s\r\n", l);
    if (f) { std::fprintf(f, "%s\r\n", l); std::fclose(f); }
    if (argc < 2 || std::strcmp(argv[1], "AUTO")) { std::printf("Press a key.\r\n"); Cconin(); }
    return 0;
}
