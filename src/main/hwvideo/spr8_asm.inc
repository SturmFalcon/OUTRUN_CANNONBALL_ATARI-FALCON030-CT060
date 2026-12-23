/***************************************************************************
    [-DDIRECT3] sprcache8::direct() for the 68060: a whole sprite, all its state in registers and in
    one block of memory. The pixels are taken two at a time, each address worked out while the
    pixel before is drawn, so that nothing waits for its register.
***************************************************************************/
struct Direct
{
    int32_t         rows;                       //  0 left to do
    const uint8_t*  drawn;                      //  4 g_row_draw, touch, line: of the current row
    uint32_t*       touch;                      //  8
    uint8_t*        line;                       // 12 its pixel xpos
    int32_t         addr, yacc, vzoom, pitch;   // 16 20 24 28
    int32_t         ydelta, ytouch, yline;      // 32 36 40 from a row to the next, in the three above
    const uint32_t* edge;                       // 44
    const uint8_t*  src;                        // 48
    uint32_t        recip;                      // 52
    int32_t         hzoom, lo, hi;              // 56 60 64 pixels lo..hi-1 are inside the window
    uint32_t        color;                      // 68
    int32_t         xpos, sign;                 // 72 76 (sign: -1 when the sprite is read backwards)
    void          (*put)(uint8_t*, int16_t*, int32_t, uint32_t);   // 80
    int32_t         step;                       // 84
    int16_t*        t;                          // 88
    int32_t         bias;                       // 92 512 when read backwards: (position ^ sign) + bias = 511 - position
    const uint8_t*  dark;                       // 96
};

// Pixel d0 or d1, at REG: the pen is not known yet, let put() ask for it.
#define SPR8_ASK(V, AT, BACK) \
        "    move.l  %%a1,-(%%sp)    \n" \
        "    move.l  68(%%a6),-(%%sp) \n" \
        "    move.l  " V ",-(%%sp)   \n" \
        "    move.l  %%a3,-(%%sp)    \n" \
        "    pea     " AT "(%%a1)    \n" \
        "    move.l  80(%%a6),%%a0   \n" \
        "    jsr     (%%a0)          \n" \
        "    lea     16(%%sp),%%sp   \n" \
        "    move.l  (%%sp)+,%%a1    \n" \
        "    moveq   #0,%%d0         \n" \
        "    moveq   #0,%%d1         \n" \
        "    bra     " BACK "        \n"

// SECOND: where the pixel after a1 is. ADD, SUB: along the row, against it. XA, XB: k of the first and
// last column. Returns at the end, or before a row that has no end mark (rows > 0).
#define SPR8_DIRECT(NAME, SECOND, ADD, SUB, TOUCH) \
    static void __attribute__((noinline)) NAME(Direct* q) \
    { \
        __asm__ volatile ( \
        "    movem.l %%d2-%%d7/%%a2-%%a6,-(%%sp) \n" \
        "    move.l  %0,%%a6         \n" \
        "    move.l  84(%%a6),%%d3   \n" \
        "    move.l  88(%%a6),%%a3   \n" \
        "    move.l  96(%%a6),%%a5   \n" \
        "    moveq   #9,%%d7         \n" \
        "10: move.l  4(%%a6),%%a0    \n" \
        "    move.l  16(%%a6),%%d4   \n" \
        "    tst.b   (%%a0)          \n" \
        "    beq     90f             \n" \
        "    move.l  44(%%a6),%%a0   \n" \
        "    move.l  52(%%a6),%%d6   \n" \
        "    move.l  (%%a0,%%d4.l*4),%%d0 \n" \
        "    bmi     90f             \n" \
        "    move.l  %%d0,%%d1       \n" \
        "    cmp.l   #65535,%%d0     \n" \
        "    beq     99f             \n" \
        "    clr.w   %%d1            \n" \
        "    and.l   #65535,%%d0     \n" \
        "    swap    %%d1            \n" \
        "    addq.l  #1,%%d0         \n" \
        "    move.l  %%d1,%%d5       \n" \
        "    move.l  %%d0,%%d4       \n" \
        "    mulu.l  %%d6,%%d5       \n" \
        "    mulu.l  %%d6,%%d4       \n" \
        "    moveq   #14,%%d6        \n" \
        "    lsl.l   %%d7,%%d1       \n" \
        "    lsr.l   %%d6,%%d5       \n" \
        "    lsl.l   %%d7,%%d0       \n" \
        "    lsr.l   %%d6,%%d4       \n" \
        "    move.l  %%d5,%%d2       \n" \
        "    muls.l  56(%%a6),%%d2   \n" \
        "    move.l  %%d4,%%d6       \n" \
        "    muls.l  56(%%a6),%%d6   \n" \
        "    cmp.l   %%d1,%%d2       \n" \
        "    blt     20f             \n" \
        "11: cmp.l   %%d0,%%d6       \n" \
        "    blt     21f             \n" \
        "12: cmp.l   60(%%a6),%%d5   \n" \
        "    blt     22f             \n" \
        "13: cmp.l   64(%%a6),%%d4   \n" \
        "    bgt     23f             \n" \
        "14: cmp.l   %%d5,%%d4       \n" \
        "    ble     90f             \n" \
        TOUCH \
        "    asr.l   #4,%%d0         \n" \
        "    asr.l   #4,%%d1         \n" \
        "    moveq   #-1,%%d6        \n" \
        "    lsl.l   %%d0,%%d6       \n" \
        "    moveq   #-2,%%d0        \n" \
        "    lsl.l   %%d1,%%d0       \n" \
        "    move.l  8(%%a6),%%a0    \n" \
        "    not.l   %%d0            \n" \
        "    move.l  12(%%a6),%%a1   \n" \
        "    and.l   %%d0,%%d6       \n" \
        "    move.l  %%a1,%%a4       \n" \
        "    or.l    %%d6,(%%a0)     \n" \
        "    " ADD "a.l %%d5,%%a1    \n" \
        "    move.l  76(%%a6),%%d0   \n" \
        "    " ADD "a.l %%d4,%%a4    \n" \
        "    eor.l   %%d0,%%d2       \n" \
        "    move.l  16(%%a6),%%d1   \n" \
        "    add.l   92(%%a6),%%d2   \n" \
        "    move.l  48(%%a6),%%a2   \n" \
        "    eor.l   %%d4,%%d5       \n" \
        "    move.l  %%d2,%%d4       \n" \
        "    add.l   %%d3,%%d2       \n" \
        "    asr.l   %%d7,%%d4       \n" \
        "    lsl.l   #3,%%d1         \n" \
        "    moveq   #0,%%d0         \n" \
        "    add.l   %%d1,%%a2       \n" \
        "    moveq   #0,%%d1         \n" \
        "    lsr.l   #1,%%d5         \n" \
        "    bcc.s   1f              \n" \
        /* an odd number: begin with the second of the two */ \
        "    move.b  (%%a2,%%d4.l),%%d1 \n" \
        "    " SUB "q.l #1,%%a1      \n" \
        "    move.l  %%d2,%%d4       \n" \
        "    add.l   %%d3,%%d2       \n" \
        "    asr.l   %%d7,%%d4       \n" \
        "    bra.s   2f              \n" \
        "1:  move.b  (%%a2,%%d4.l),%%d0 \n" \
        "    move.l  %%d2,%%d5       \n" \
        "    add.l   %%d3,%%d2       \n" \
        "    asr.l   %%d7,%%d5       \n" \
        "    move.l  %%d2,%%d4       \n" \
        "    move.w  (%%a3,%%d0.l*2),%%d6 \n" \
        "    bmi.s   4f              \n" \
        "    move.b  %%d6,(%%a1)     \n" \
        "3:  asr.l   %%d7,%%d4       \n" \
        "    move.b  (%%a2,%%d5.l),%%d1 \n" \
        "    add.l   %%d3,%%d2       \n" \
        "2:  move.w  (%%a3,%%d1.l*2),%%d6 \n" \
        "    bmi.s   5f              \n" \
        "    move.b  %%d6," SECOND "(%%a1) \n" \
        "6:  " ADD "q.l #2,%%a1      \n" \
        "    cmpa.l  %%a4,%%a1       \n" \
        "    bne.s   1b              \n" \
        "90: move.l  32(%%a6),%%d0   \n" \
        "    subq.l  #1,(%%a6)       \n" \
        "    beq     99f             \n" \
        "    add.l   %%d0,4(%%a6)    \n" \
        "    move.l  36(%%a6),%%d1   \n" \
        "    move.l  40(%%a6),%%d0   \n" \
        "    add.l   %%d1,8(%%a6)    \n" \
        "    move.l  20(%%a6),%%d1   \n" \
        "    add.l   %%d0,12(%%a6)   \n" \
        "    add.l   24(%%a6),%%d1   \n" \
        "    move.l  %%d1,%%d0       \n" \
        "    and.l   #511,%%d1       \n" \
        "    asr.l   %%d7,%%d0       \n" \
        "    move.l  %%d1,20(%%a6)   \n" \
        "    muls.l  28(%%a6),%%d0   \n" \
        "    add.l   %%d0,16(%%a6)   \n" \
        "    bra     10b             \n" \
        /* nothing, darkened or not known yet */ \
        "4:  addq.w  #1,%%d6         \n" \
        "    beq.s   3b              \n" \
        "    addq.w  #1,%%d6         \n" \
        "    bne.s   7f              \n" \
        "    moveq   #0,%%d6         \n" \
        "    move.b  (%%a1),%%d6     \n" \
        "    move.b  (%%a5,%%d6.l),%%d6 \n" \
        "    cmp.b   #255,%%d6       \n" \
        "    beq.s   7f              \n" \
        "    move.b  %%d6,(%%a1)     \n" \
        "    bra.s   3b              \n" \
        "5:  addq.w  #1,%%d6         \n" \
        "    beq.s   6b              \n" \
        "    addq.w  #1,%%d6         \n" \
        "    bne.s   8f              \n" \
        "    moveq   #0,%%d6         \n" \
        "    move.b  " SECOND "(%%a1),%%d6 \n" \
        "    move.b  (%%a5,%%d6.l),%%d6 \n" \
        "    cmp.b   #255,%%d6       \n" \
        "    beq.s   8f              \n" \
        "    move.b  %%d6," SECOND "(%%a1) \n" \
        "    bra.s   6b              \n" \
        "7:  \n" SPR8_ASK("%%d0", "0", "3b") \
        "8:  \n" SPR8_ASK("%%d1", SECOND, "6b") \
        /* the reciprocal is a little short: one further */ \
        "20: addq.l  #1,%%d5         \n" \
        "    add.l   56(%%a6),%%d2   \n" \
        "    cmp.l   %%d1,%%d2       \n" \
        "    blt.s   20b             \n" \
        "    bra     11b             \n" \
        "21: addq.l  #1,%%d4         \n" \
        "    add.l   56(%%a6),%%d6   \n" \
        "    cmp.l   %%d0,%%d6       \n" \
        "    blt.s   21b             \n" \
        "    bra     12b             \n" \
        "22: move.l  60(%%a6),%%d5   \n" \
        "    move.l  %%d5,%%d2       \n" \
        "    muls.l  56(%%a6),%%d2   \n" \
        "    bra     13b             \n" \
        "23: move.l  64(%%a6),%%d4   \n" \
        "    bra     14b             \n" \
        "99: movem.l (%%sp)+,%%d2-%%d7/%%a2-%%a6 \n" \
        : : "a" (q) : "d0", "d1", "a0", "a1", "cc", "memory"); \
    }

SPR8_DIRECT(direct_right, "1", "add", "sub",
        "    move.l  72(%%a6),%%d0   \n"
        "    move.l  %%d0,%%d1       \n"
        "    add.l   %%d5,%%d0       \n"
        "    add.l   %%d4,%%d1       \n"
        "    subq.l  #1,%%d1         \n")
SPR8_DIRECT(direct_left, "-1", "sub", "add",
        "    move.l  72(%%a6),%%d1   \n"
        "    move.l  %%d1,%%d0       \n"
        "    sub.l   %%d5,%%d1       \n"
        "    sub.l   %%d4,%%d0       \n"
        "    addq.l  #1,%%d0         \n")
#undef SPR8_DIRECT
#undef SPR8_ASK
