// The tests of STOVL and ISOBENCH, whose results on the real CT60 are known, run in the cost model.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdint.h>
#include <sys/mman.h>
extern "C" {
void atari_truecolor_diff(const uint16_t*, uint16_t*, const uint16_t*, uint16_t*, uint32_t);
void c2p_rect(const void* px, long ppx, void* scr, long pscr, long groups, long rows);
void copie_movem(const void*, void*, long); void remplit_movem(void*, long);
void __attribute__((noinline)) m_deb(void) { __asm__ volatile("nop"); } void __attribute__((noinline)) m_compose(void) { __asm__ volatile("nop"); }
void __attribute__((noinline)) m_c2p(void) { __asm__ volatile("nop"); } void __attribute__((noinline)) m_fin(void) { __asm__ volatile("nop"); }
}
static const int NL = 18000; static volatile uint32_t* st; static uint32_t *src, *dst; static uint32_t g_sink;
static void* al(long n) { return (void*)(((uintptr_t)calloc(n + 64, 1) + 15) & ~15ul); }
static inline void work_block(int i)
{
    const uint32_t* s = src + ((i * 16) & 0x3fff); uint32_t* d = dst + ((i * 16) & 0x3fff); uint32_t a = g_sink;
    for (int j = 0; j < 16; j++) { uint32_t v = s[j]; a = (a + v) ^ (v >> 3); d[j] = a; }
    g_sink = a;
}
int main(int c, char** v)
{
    st = (uint32_t*)mmap((void*)0x50000000, 0x400000, 3, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
    src = (uint32_t*)al(65536); dst = (uint32_t*)al(65536); const char t = v[1][0];
    uint16_t *idx = (uint16_t*)al(143360), *ref = (uint16_t*)al(143360), *sh = (uint16_t*)al(143360), *pal = (uint16_t*)al(16384), *fs = (uint16_t*)al(143360);
    char *f1 = (char*)al(307200), *f2 = (char*)al(307200);
    for (int i = 0; i < 0x4000; i++) src[i] = i * 2654435761u;
    for (int i = 0; i < 8192; i++) pal[i] = i * 7;
    for (int i = 0; i < 71680; i++) idx[i] = ((uint32_t)i * 2654435761u >> 19) & 0x1fff;
    for (int i = 0; i < 71680; i++) ref[i] = ((i >> 1) & 1) ? idx[i] ^ 1 : idx[i];
    std::memcpy(sh, ref, 143360);
    m_deb(); m_compose(); m_c2p();
    if (t == 'A') for (int i = 0; i < NL; i++) st[i] = i;
    if (t == 'B') for (int i = 0; i < NL; i++) work_block(i);
    if (t == 'C') for (int i = 0; i < NL; i++) { work_block(i); st[i] = i; }
    if (t == 'G' || t == 'H') { uint16_t* d = t == 'G' ? (uint16_t*)st : fs; for (int r = 0; r < 224; r++) atari_truecolor_diff(idx + r * 320, sh + r * 320, pal, d + r * 320, 160); }
    if (t == 'c') remplit_movem((void*)st, 307200);
    if (t == 'm') copie_movem(f1, (void*)st, 307200);
    if (t == 'f') copie_movem(f1, f2, 307200);
    if (t == 'p') c2p_rect(f1, 640, (void*)st, 640, 40, 480);
    if (t == 'q') c2p_rect(f1, 640, f2, 640, 40, 480);
    m_fin(); return 0;
}
