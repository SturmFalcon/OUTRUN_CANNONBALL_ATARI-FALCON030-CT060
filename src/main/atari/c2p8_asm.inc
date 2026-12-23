/***************************************************************************
    [EXPÉRIMENTAL, -DECR256] 256-colour screen (8 bitplanes), video256.inc.
    Copyright (c) port authors. See license.txt for more details.
***************************************************************************/
#ifdef ECR256
| uint32_t atari_c2p8_row(const uint16_t* px, uint16_t* shadow, const uint8_t* pen, uint8_t* dst, uint32_t groups, long copy)
| One row, 16 pixels (8 colour index longs, 16 screen bytes) at a time. A group equal to `shadow`
| (what dst shows already) is skipped; another one is copied there, its pens looked up, turned
| into 8 plane words = four longs; those that differ from the copy of the screen at dst + copy
| (fast RAM) are written: many index changes do not change the colour.
| A pen's bits are in the order the merges leave the planes in: screen colour = bits of the pen
| reversed (video256.inc loads the palette accordingly), which saves the last exchanges. The
| pixels are also picked in the order that needs only four merge steps instead of five.
| Pen 255 = index without a pen yet: the group is left alone (shadow and screen) and the number of
| groups still to do, this one included, is returned. 0 = the whole row is done.
	.macro	LOAD4 ra,rb,b			| pixels b, b+8, b+2, b+10 in ra; the same + 1 in rb
	move.w	(\b)*2(%a0),%a5
	move.w	(\b+1)*2(%a0),%a6
	moveq	#0,\ra
	moveq	#0,\rb
	move.b	(%a1,%a5.l),\ra
	move.b	(%a1,%a6.l),\rb
	.irp	o,8,2,10
	move.w	(\b+\o)*2(%a0),%a5
	move.w	(\b+\o+1)*2(%a0),%a6
	lsl.l	#8,\ra
	lsl.l	#8,\rb
	move.b	(%a1,%a5.l),\ra
	move.b	(%a1,%a6.l),\rb
	.endr
	.endm
	.macro	MERGE2 a,b,c,d,s,m		| two merges at once: a with b, c with d
	move.l	\b,%d4
	move.l	\d,%d5
	lsr.l	#\s,%d4
	lsr.l	#\s,%d5
	eor.l	\a,%d4
	eor.l	\c,%d5
	and.l	\m,%d4
	and.l	\m,%d5
	eor.l	%d4,\a
	eor.l	%d5,\c
	lsl.l	#\s,%d4
	lsl.l	#\s,%d5
	eor.l	%d4,\b
	eor.l	%d5,\d
	.endm
	.text
	.even
	.globl	_atari_c2p8_row
_atari_c2p8_row:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)		| 11 regs = 44 bytes
	move.l	48(%sp),%a0			| px
	move.l	52(%sp),%a3			| shadow
	move.l	56(%sp),%a1			| pen
	move.l	60(%sp),%a2			| dst
	move.l	64(%sp),%d0			| groups
	lsl.l	#5,%d0
	lea	(%a0,%d0.l),%a4			| end of px
	move.l	#0x55555555,%d6
	move.l	#0x33333333,%d7
	bra.s	c8_loop
	.balign	8
c8_skip:
	lea	32(%a0),%a0
	lea	32(%a3),%a3
	lea	16(%a2),%a2
	cmp.l	%a4,%a0
	bcc.w	c8_done
c8_loop:
	move.l	(%a0),%d0
	move.l	4(%a0),%d1
	cmp.l	(%a3),%d0
	bne.s	c8_conv
	move.l	8(%a0),%d2
	cmp.l	4(%a3),%d1
	bne.s	c8_conv
	move.l	12(%a0),%d3
	cmp.l	8(%a3),%d2
	bne.s	c8_conv
	move.l	16(%a0),%d0
	cmp.l	12(%a3),%d3
	bne.s	c8_conv
	move.l	20(%a0),%d1
	cmp.l	16(%a3),%d0
	bne.s	c8_conv
	move.l	24(%a0),%d2
	cmp.l	20(%a3),%d1
	bne.s	c8_conv
	move.l	28(%a0),%d3
	cmp.l	24(%a3),%d2
	bne.s	c8_conv
	cmp.l	28(%a3),%d3
	beq.s	c8_skip
c8_conv:
	LOAD4	%d0,%d1,0
	LOAD4	%d2,%d3,4
	MERGE2	%d0,%d2,%d1,%d3,4,#0x0f0f0f0f
	MERGE2	%d0,%d1,%d2,%d3,1,%d6
	swap	%d1
	swap	%d3
	move.w	%d0,%d4
	move.w	%d2,%d5
	move.w	%d1,%d0
	move.w	%d3,%d2
	move.w	%d4,%d1
	move.w	%d5,%d3
	swap	%d1
	swap	%d3
	MERGE2	%d0,%d1,%d2,%d3,2,%d7
	move.l	%d0,%d4				| a pixel with its eight bits set = no pen
	move.l	%d2,%d5
	and.l	%d1,%d4
	and.l	%d3,%d5
	and.l	%d5,%d4
	move.l	%d4,%d5
	swap	%d5
	and.w	%d5,%d4
	bne.s	c8_nopen
	move.l	68(%sp),%a5			| the planar copy, relative to dst
	.irp	r,%d0,%d1,%d2,%d3
	move.l	(%a0)+,%d4
	move.l	(%a0)+,%d5
	cmp.l	(%a2,%a5.l),\r			| only the longs that differ go to the screen
	beq.s	1f
	move.l	\r,(%a2,%a5.l)
	move.l	\r,(%a2)
1:	move.l	%d4,(%a3)+
	addq.l	#4,%a2
	move.l	%d5,(%a3)+
	.endr
	cmp.l	%a4,%a0
	bcs.w	c8_loop
c8_done:
	moveq	#0,%d0
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
c8_nopen:
	move.l	%a4,%d0
	sub.l	%a0,%d0
	lsr.l	#5,%d0
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
#ifdef OCTETS
| void atari_c2p8b_row(const uint8_t* px, uint8_t* shadow, uint8_t* dst, uint32_t groups, long copy)
| The same for a row of pens (octets.hpp): 4 longs per group, nothing to look up, never a pen missing.
| It goes twice over the row: first which groups have changed, bringing all it needs into the data
| cache, then the turning, which goes on while the ST-RAM takes the longs. Only with
| -DC2P2: it pays only if the CT60 goes on computing meanwhile (tools/ct60/stovl2.cpp).
| (Without `shadow`, every group turned and only compared at the end: slower, half of them are unchanged.)
	.globl	_atari_c2p8b_row
#ifdef C2PXOR
| [-DC2PXOR] `shadow` is what the screen really shows, so the bits of pen that differ from it, over
| the 16 pixels, are exactly the bitplanes to write: no copy of the screen to read and keep up to
| date. Of a pair of planes where only one changes, only that word is written (the ST-RAM bus has 16 bits).
_atari_c2p8b_row:
	movem.l	%d2-%d7/%a2-%a5,-(%sp)		| 10 regs = 40 bytes
	move.l	44(%sp),%a0			| px
	move.l	48(%sp),%a3			| shadow
	move.l	52(%sp),%a2			| dst
	move.l	56(%sp),%d0			| groups
	lsl.l	#4,%d0
	lea	(%a0,%d0.l),%a4			| end of px
	move.l	#0x55555555,%d6
	move.l	#0x33333333,%d7
	bra.s	b8_loop
	.balign	8
b8_skip:
	lea	16(%a3),%a3
	lea	16(%a2),%a2
	cmp.l	%a4,%a0
	bcc.w	b8_done
b8_loop:
	move.l	(%a0)+,%d0			| p0 p1 p2 p3
	move.l	(%a0)+,%d2			| p4 ...
	move.l	(%a0)+,%d1			| p8 ...
	move.l	(%a0)+,%d3			| p12 ...
	move.l	(%a3),%d4
	eor.l	%d0,%d4
	move.l	4(%a3),%d5
	eor.l	%d2,%d5
	or.l	%d5,%d4
	move.l	8(%a3),%d5
	eor.l	%d1,%d5
	or.l	%d5,%d4
	move.l	12(%a3),%d5
	eor.l	%d3,%d5
	or.l	%d5,%d4
	beq.s	b8_skip
b8_conv:
	move.l	%d0,(%a3)+
	move.l	%d4,%d5
	move.l	%d2,(%a3)+
	swap	%d5
	move.l	%d1,(%a3)+
	or.l	%d5,%d4
	move.l	%d3,(%a3)+
	move.l	%d4,%d5
	lsr.l	#8,%d5
	or.l	%d5,%d4
	move.l	%d4,%a5				| low byte: the planes that change
	MERGE2	%d0,%d1,%d2,%d3,8,#0x00ff00ff	| p0 p8 p2 p10 | p1 p9 p3 p11 | the same + 4
	MERGE2	%d0,%d2,%d1,%d3,4,#0x0f0f0f0f
	MERGE2	%d0,%d1,%d2,%d3,1,%d6
	swap	%d1
	swap	%d3
	move.w	%d0,%d4
	move.w	%d2,%d5
	move.w	%d1,%d0
	move.w	%d3,%d2
	move.w	%d4,%d1
	move.w	%d5,%d3
	swap	%d1
	swap	%d3
	MERGE2	%d0,%d1,%d2,%d3,2,%d7
#ifdef C2PAHEAD
| [-DC2PAHEAD] A longword that is not in the cache has to wait until the ST-RAM has taken all that is
| written to it. So the next groups are brought in before writing: they are compared and turned meanwhile.
	tst.b	(%a0)
	tst.b	(%a3)
#if C2PAHEAD > 1
	tst.b	16(%a0)
	tst.b	16(%a3)
#endif
#if C2PAHEAD > 2
	tst.b	32(%a0)
	tst.b	32(%a3)
#endif
#endif
	move.l	%a5,%d4
#ifdef C2PLONG						| always whole longs
	.irp	r,%d0,%d1,%d2,%d3
	move.l	#0xc0,%d5
	and.l	%d4,%d5
	beq.s	4f
	move.l	\r,(%a2)
4:	lsl.l	#2,%d4
	addq.l	#4,%a2
	.endr
#else
	.irp	r,%d0,%d1,%d2,%d3
	add.b	%d4,%d4				| the two planes of this long
	bcs.s	2f
	add.b	%d4,%d4
	bcc.s	4f
	move.w	\r,2(%a2)
	bra.s	4f
2:	add.b	%d4,%d4
	bcs.s	3f
	swap	\r
	move.w	\r,(%a2)
	bra.s	4f
3:	move.l	\r,(%a2)
4:	addq.l	#4,%a2
	.endr
#endif
	cmp.l	%a4,%a0
	bcs.w	b8_loop
b8_done:
	movem.l	(%sp)+,%d2-%d7/%a2-%a5
	rts
#ifdef C2PCOLS
| void atari_c2p8b_cols(const uint8_t* px, uint8_t* shadow, uint8_t* dst, uint32_t cols)
| [-DC2PCOLS] The groups of a row whose bit is set in cols (not 0; bit 0 = the first one), in one go.
	.globl	_atari_c2p8b_cols
_atari_c2p8b_cols:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)		| 11 regs = 44 bytes
	movem.l	48(%sp),%a0/%a2-%a3		| px, then shadow and dst the other way round
	exg	%a2,%a3
	move.l	60(%sp),%d4
	move.l	#0x55555555,%d6
	move.l	#0x33333333,%d7
	bra.s	q8_next
	.balign	8
q8_skip:
	lea	16(%a0),%a0
q8_same:
	lea	16(%a3),%a3
	lea	16(%a2),%a2
q8_next:
	lsr.l	#1,%d4
	bcc.s	q8_skip
	move.l	%d4,%a6				| the ones after this one
	move.l	(%a0)+,%d0			| p0 p1 p2 p3
	move.l	(%a0)+,%d2			| p4 ...
	move.l	(%a0)+,%d1			| p8 ...
	move.l	(%a0)+,%d3			| p12 ...
	move.l	(%a3),%d4
	eor.l	%d0,%d4
	move.l	4(%a3),%d5
	eor.l	%d2,%d5
	or.l	%d5,%d4
	move.l	8(%a3),%d5
	eor.l	%d1,%d5
	or.l	%d5,%d4
	move.l	12(%a3),%d5
	eor.l	%d3,%d5
	or.l	%d5,%d4
	bne.s	q8_conv
	move.l	%a6,%d4
	bne.s	q8_same
	bra.w	q8_done
q8_conv:
	move.l	%d0,(%a3)+
	move.l	%d4,%d5
	move.l	%d2,(%a3)+
	swap	%d5
	move.l	%d1,(%a3)+
	or.l	%d5,%d4
	move.l	%d3,(%a3)+
	move.l	%d4,%d5
	lsr.l	#8,%d5
	or.l	%d5,%d4
	move.l	%d4,%a5				| low byte: the planes that change
	MERGE2	%d0,%d1,%d2,%d3,8,#0x00ff00ff	| p0 p8 p2 p10 | p1 p9 p3 p11 | the same + 4
	MERGE2	%d0,%d2,%d1,%d3,4,#0x0f0f0f0f
	MERGE2	%d0,%d1,%d2,%d3,1,%d6
	swap	%d1
	swap	%d3
	move.w	%d0,%d4
	move.w	%d2,%d5
	move.w	%d1,%d0
	move.w	%d3,%d2
	move.w	%d4,%d1
	move.w	%d5,%d3
	swap	%d1
	swap	%d3
	MERGE2	%d0,%d1,%d2,%d3,2,%d7
	move.l	%a6,%d4				| see C2PAHEAD below: the next two, if they are to be done
	lsr.l	#1,%d4
	bcc.s	1f
	tst.b	(%a0)
	tst.b	(%a3)
1:	lsr.l	#1,%d4
	bcc.s	1f
	tst.b	16(%a0)
	tst.b	16(%a3)
1:
	move.l	%a5,%d4
#ifdef C2PLONG						| always whole longs
	.irp	r,%d0,%d1,%d2,%d3
	move.l	#0xc0,%d5
	and.l	%d4,%d5
	beq.s	4f
	move.l	\r,(%a2)
4:	lsl.l	#2,%d4
	addq.l	#4,%a2
	.endr
#else
	.irp	r,%d0,%d1,%d2,%d3
	add.b	%d4,%d4				| the two planes of this long
	bcs.s	2f
	add.b	%d4,%d4
	bcc.s	4f
	move.w	\r,2(%a2)
	bra.s	4f
2:	add.b	%d4,%d4
	bcs.s	3f
	swap	\r
	move.w	\r,(%a2)
	bra.s	4f
3:	move.l	\r,(%a2)
4:	addq.l	#4,%a2
	.endr
#endif
	move.l	%a6,%d4
	bne.w	q8_next
q8_done:
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
#endif
#elif !defined(C2P2)
_atari_c2p8b_row:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)		| 11 regs = 44 bytes
	move.l	48(%sp),%a0			| px
	move.l	52(%sp),%a3			| shadow
	move.l	56(%sp),%a2			| dst
	move.l	60(%sp),%d0			| groups
	move.l	64(%sp),%a5			| the planar copy, relative to dst
	lsl.l	#4,%d0
	lea	(%a0,%d0.l),%a4			| end of px
	move.l	#0x55555555,%d6
	move.l	#0x33333333,%d7
	bra.s	b8_loop
	.balign	8
b8_skip:
	lea	16(%a3),%a3
	lea	16(%a2),%a2
	cmp.l	%a4,%a0
	bcc.w	b8_done
b8_loop:
	move.l	(%a0)+,%d0			| p0 p1 p2 p3
	move.l	(%a0)+,%d2			| p4 ...
	move.l	(%a0)+,%d1			| p8 ...
	move.l	(%a0)+,%d3			| p12 ...
	cmp.l	(%a3),%d0
	bne.s	b8_conv
	cmp.l	4(%a3),%d2
	bne.s	b8_conv
	cmp.l	8(%a3),%d1
	bne.s	b8_conv
	cmp.l	12(%a3),%d3
	beq.s	b8_skip
b8_conv:
	move.l	%d0,(%a3)+
	move.l	%d2,(%a3)+
	move.l	%d1,(%a3)+
	move.l	%d3,(%a3)+
	MERGE2	%d0,%d1,%d2,%d3,8,#0x00ff00ff	| p0 p8 p2 p10 | p1 p9 p3 p11 | the same + 4
	MERGE2	%d0,%d2,%d1,%d3,4,#0x0f0f0f0f
	MERGE2	%d0,%d1,%d2,%d3,1,%d6
	swap	%d1
	swap	%d3
	move.w	%d0,%d4
	move.w	%d2,%d5
	move.w	%d1,%d0
	move.w	%d3,%d2
	move.w	%d4,%d1
	move.w	%d5,%d3
	swap	%d1
	swap	%d3
	MERGE2	%d0,%d1,%d2,%d3,2,%d7
	.irp	r,%d0,%d1,%d2,%d3
	cmp.l	(%a2,%a5.l),\r			| only the longs that differ go to the screen
	beq.s	1f
	move.l	\r,(%a2,%a5.l)
	move.l	\r,(%a2)
1:	addq.l	#4,%a2
	.endr
	cmp.l	%a4,%a0
	bcs.w	b8_loop
b8_done:
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
#else
_atari_c2p8b_row:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)		| 11 regs = 44 bytes
	move.l	48(%sp),%a0			| px
	move.l	52(%sp),%a3			| shadow
	move.l	56(%sp),%a2			| dst
	move.l	60(%sp),%d6			| groups
	move.l	64(%sp),%a5			| the planar copy, relative to dst
	lea	-84(%sp),%sp			| up to 20 groups and the end
	move.l	%sp,%a6
	lea	(%a2,%a5.l),%a1			| the planar copy
	lsl.l	#4,%d6
	lea	(%a0,%d6.l),%a4			| end of px
	bra.s	b8_loop
	.balign	8
b8_skip:
	lea	16(%a3),%a3
	lea	16(%a1),%a1
	cmp.l	%a4,%a0
	bcc.s	b8_seen
b8_loop:
	move.l	(%a0)+,%d0			| p0 p1 p2 p3
	move.l	(%a0)+,%d2			| p4 ...
	move.l	(%a0)+,%d1			| p8 ...
	move.l	(%a0)+,%d3			| p12 ...
	cmp.l	(%a3),%d0
	bne.s	b8_new
	cmp.l	4(%a3),%d2
	bne.s	b8_new
	cmp.l	8(%a3),%d1
	bne.s	b8_new
	cmp.l	12(%a3),%d3
	beq.s	b8_skip
b8_new:
	move.l	%d0,(%a3)+
	move.l	%d2,(%a3)+
	move.l	%d1,(%a3)+
	move.l	%d3,(%a3)+
	tst.l	(%a1)				| fetches its line now
	move.l	%a1,(%a6)+
	lea	16(%a1),%a1
	cmp.l	%a4,%a0
	bcs.s	b8_loop
b8_seen:
	clr.l	(%a6)
	move.l	%sp,%a6
	move.l	48+84(%sp),%a0
	lea	(%a2,%a5.l),%a1
	sub.l	%a1,%a0				| px, relative to the planar copy
	move.l	%a5,%d0
	neg.l	%d0
	move.l	%d0,%a4				| the screen, relative to it
	move.l	#0x55555555,%d6
	move.l	#0x33333333,%d7
	bra.w	b8_next
	.balign	8
b8_conv:
	lea	(%a1,%a0.l),%a3
	lea	(%a1,%a4.l),%a2
	move.l	(%a3)+,%d0
	move.l	(%a3)+,%d2
	move.l	(%a3)+,%d1
	move.l	(%a3)+,%d3
	MERGE2	%d0,%d1,%d2,%d3,8,#0x00ff00ff	| p0 p8 p2 p10 | p1 p9 p3 p11 | the same + 4
	MERGE2	%d0,%d2,%d1,%d3,4,#0x0f0f0f0f
	MERGE2	%d0,%d1,%d2,%d3,1,%d6
	swap	%d1
	swap	%d3
	move.w	%d0,%d4
	move.w	%d2,%d5
	move.w	%d1,%d0
	move.w	%d3,%d2
	move.w	%d4,%d1
	move.w	%d5,%d3
	swap	%d1
	swap	%d3
	MERGE2	%d0,%d1,%d2,%d3,2,%d7
	.irp	r,%d0,%d1,%d2,%d3
#ifdef C2PMOT
	move.l	(%a1)+,%d4			| only what differs goes to the screen: a long is two
	eor.l	\r,%d4				| bitplanes, and two accesses on the 16-bit bus of the ST-RAM
	beq.s	1f
	move.l	\r,-4(%a1)
	tst.w	%d4
	beq.s	2f
	swap	%d4
	tst.w	%d4
	beq.s	3f
	move.l	\r,(%a2)
	bra.s	1f
2:	swap	\r
	move.w	\r,(%a2)
	bra.s	1f
3:	move.w	\r,2(%a2)
1:	addq.l	#4,%a2
#else
	cmp.l	(%a1)+,\r			| only the longs that differ go to the screen
	beq.s	1f
	move.l	\r,-4(%a1)
	move.l	\r,(%a2)
1:	addq.l	#4,%a2
#endif
	.endr
b8_next:
	move.l	(%a6)+,%d0
	move.l	%d0,%a1
	bne.w	b8_conv
	lea	84(%sp),%sp
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
#endif
#endif
#endif
