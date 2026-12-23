; ---------------------------------------------------------------------------
; The whole sound on the Falcon's DSP56001 (-DSNDDSP): FM synthesis as in
; fm_dsp.asm, plus the PCM chip's output (mixed by the 68k) added to it, and the
; result played by the DSP itself: SSI -> DAC. Nothing is sent back to the 68k
; and the 68k never waits for a render: what it sends goes into a queue filled
; by the host receive interrupt.
;
; Events (24-bit words, through the host port):
;   $01000i  operator i parameters, then 8 words (see fm_dsp.asm)
;   $02000c  channel c settings, then 2 words
;   $0300vv  key on/off (register 8 value)
;   $0400nn  render one game step of nn frames. With bit 15 set ($048000 + nn), nn PCM
;            words follow: left in bits 23-12, right in bits 11-0 (top 12 bits of each)
;   $050000  first word sent, set-up: tables as in fm_dsp.asm; answers $FA5E00
;   $060000  answers two words: underruns, idle loops since the last $06 (test aid)
; Host flags (68k: ISR bits 3 and 4): HF2 = less than LOW words of sound are ready or being
; computed: send the next step. HF3 changes each time a step is started: the 68k sends one
; only when the previous one was started, so the queue (2048 words) cannot overflow. The DSP
; thus works ahead by up to LOW words, which absorbs its slowest steps (up to 50 ms).
;
; Interrupts, both "fast" (two instructions, no stack): SSI transmit plays X:(r7)+ and
; puts 0 behind it (late sound = silence, never the same sound again); host receive
; stores into X:(r6)+. r6, r7, n7, m3, m6, m7 are theirs or fixed: not used elsewhere.
; Memory: below $1000 in P, $1000-$3DFF in X and Y. Assembled with a56 (build_dsp.sh).
;
; Copyright (c) port authors. See license.txt for more details.
; ---------------------------------------------------------------------------

HCR	equ	$ffe8
BCR	equ	$fffe
PBC	equ	$ffe0
PCC	equ	$ffe1
CRA	equ	$ffec
CRB	equ	$ffed
SSISR	equ	$ffee
TX	equ	$ffef
IPR	equ	$ffff
RMASK	equ	$fff		; sound ring: 4096 words
QMASK	equ	$7ff		; queue: 2048 words
LOW	equ	2300		; words of sound ahead (94 ms at 12292 Hz, 70 at 16390)
HSR	equ	$ffe9		; host status: bit 0 receive full, bit 1 transmit empty
HRX	equ	$ffeb		; host receive / transmit data
HTX	equ	$ffeb

; --- internal X memory -------------------------------------------------------
S_TAB	equ	$00		; S[sh] = (eg_cnt >> sh) & 7, for sh up to the trailing zeros
EGT	equ	$20		; eg_timer
EGCNT	equ	$21		; eg_cnt
EGADD	equ	$22		; eg_timer_add
EGOVF	equ	$23		; eg_timer_overflow
TZEND	equ	$24		; S_TAB + number of valid S entries
WP	equ	$25		; where the next output frame goes in the sound ring
QR	equ	$27		; where the next word is read in the queue
PCMF	equ	$28		; bit 0: this step has PCM words
UNDR	equ	$29		; underruns
IDLE	equ	$2f		; idle loops
NACT	equ	$2a		; active channels in this step
CHNUM	equ	$2b
TMP	equ	$2c
KEYV	equ	$2d
RATEW	equ	$30		; the four rate words of an operator event
DIRTY	equ	$34		; the rate lists must be rebuilt
K3FF	equ	$2e		; $3ff (index mask)
NEMPTY	equ	$37		; bit sh set: rate list sh is not empty
KHALF	equ	$36		; $400000: pm scale of M2, C1, C2 (index += pm / 2)
B_NONE	equ	$38		; pan buckets: channel outputs summed by pan (B_NONE + pan)
B_L	equ	$39
B_R	equ	$3a
B_LR	equ	$3b
SCST	equ	$50		; set_cur's state, limit, base
SCLIM	equ	$51
SCBASE	equ	$52
LSAVE	equ	$54		; eg_lim: 4 words
HEAD	equ	$0c		; first channel that can sound: Y:HEAD = its H, X:HEAD+1 = its code
K7FFF	equ	$15		; 32767
KM8000	equ	$16		; -32768
KSH7	equ	$17		; x * KSH7 = x << 7 in a0
KSH12	equ	$18		; x * KSH12 = x << 12 in a0
KHI12	equ	$19		; $fff000
PLW	equ	$1a

; --- external memory ----------------------------------------------------------
SINT	equ	$1000		; X: sin_tab, 1024 words
EGINC	equ	$1400		; X: eg_inc, 152 words
EGINC8	equ	$1c00		; X: eg_inc * 8
OPS	equ	$1500		; X: 32 operators x 32 words
CODES	equ	$1980		; X: 8 algorithms: address of their code
FBKT	equ	$19a0		; X: feedback scale for fb_shift 0..15
LISTS	equ	$1a00		; X: 12 rate lists x 33 words
TL	equ	$1000		; Y: tl_tab, 6656 words, then zeros up to TL+TLEXT
TLEXT	equ	11008		; ENV8 (at most 6656) + the largest sin_tab value (4277) fits
RING	equ	$2000		; X: sound to play, L, R (RMASK)
QUEUE	equ	$3000		; X: words from the 68k (QMASK)

; What the sample loop reads and writes, in the DSP's internal X and Y RAM (L: = X and Y
; together, one move): 16 words per channel, in the order the channel code reads them.
HOT	equ	$80
H_FB	equ	0		; X: M1's output two samples ago, Y: the last one
H_FBK	equ	1		; X: feedback scale
H_MEM	equ	1		; Y: MEM, the delayed sample
H_OPS	equ	2		; M1, M2, C1, C2, 3 words each: L: freq (16.16, X = high),
				; L: phase, X: TLB = TL + ENV8 (at most TLLEN)
H_BUCK	equ	14		; X: pan bucket
H_NEXT	equ	14		; Y: next channel that can sound: its H
H_NCODE	equ	15		; X: that channel's code
H_CODE	equ	15		; Y: this channel's code
HSIZE	equ	16

; operator fields (HOTP .. CBASE8: by the EG list loop, from CBASE8 down)
O_HOTP	equ	4		; address of its TLB in HOT; phase just before, then freq
O_VOL8	equ	5		; volume * 8
O_LIM8	equ	6		; current state's limit * 8: D1L (decay), 1023 (sustain, release), -1 (attack)
O_TL8B	equ	7		; tl * 8 + TL
O_CBASE8	equ	8		; current state's EGINC8 + sel (EGINC + sel in attack)
O_STATE	equ	9
O_KEY	equ	10
O_D1L8	equ	11		; d1l * 8
O_CSHA	equ	12		; current state's rate: S_TAB+sh, or NEVER
O_SHAR	equ	13		; AR shift as is (key on)
O_RATES	equ	14		; 4 x (SHA, sel) for AR, D1R, D2R, RR
OPSIZE	equ	32

NEVER	equ	$7fffff
EG_OFF	equ	0
EG_REL	equ	1
EG_SUS	equ	2
EG_DEC	equ	3
EG_ATT	equ	4
TLLEN	equ	6656

	org	p:$0
	jmp	start

	org	p:$10			; SSI transmit (fast)
	movep	x:(r7),x:TX
	move	n7,x:(r7)+		; n7 = 0
	jsr	tx_err			; the same after an SSI underrun

	org	p:$20			; host receive (fast)
	movep	x:HRX,x:(r6)+
	nop

	org	p:$40
; ---------------------------------------------------------------------------
; What runs for every sample comes first, in the DSP's internal program RAM
; (P:$40-$1FF): no wait state when an instruction also reads external data.
; ---------------------------------------------------------------------------
; render, continued from ev_render
rn_frames
	jsr	build_lists
	move	x:<TMP,x0
	do	x0,rn_frame
	; envelope generator: eg_timer += eg_timer_add, one EG step per overflow
	move	x:<EGT,a
	move	x:<EGADD,x0
	add	x0,a
	move	x:<EGOVF,x0
	cmp	x0,a
	jlt	rn_noeg
rn_eg	sub	x0,a
	move	a1,x:<EGT
	jsr	eg_step
	move	x:<EGT,a
	move	x:<EGOVF,x0
	cmp	x0,a
	jge	rn_eg
rn_noeg	move	a1,x:<EGT
	clr	a
	move	a,x:<B_L
	move	a,x:<B_R
	move	a,x:<B_LR
	move	y:<HEAD,r0		; the channels that can sound, each one's code jumps to the next
	move	x:<HEAD+1,r2
	move	x:<K3FF,y1		; index mask
	jmp	(r2)
rn_chans
	; L = both + left only, R = both + right only; clipped
	move	x:<B_LR,b
	move	x:<B_L,a
	add	b,a	x:<K7FFF,x0
	cmp	x0,a	x:<KM8000,x1
	tgt	x0,a
	cmp	x1,a	x:<B_R,y1
	tlt	x1,a
	add	y1,b	a1,y0
	cmp	x0,b
	tgt	x0,b
	cmp	x1,b
	tlt	x1,b
	; * 128 (FM output >> 1, as a 16-bit sample in the top of the word)
	move	x:<KSH7,x1
	mpy	y0,x1,a	b1,y0
	mpy	y0,x1,b	a0,y1		; y1 = L, b0 = R
	move	b0,b
	jclr	#0,x:<PCMF,rn_nopcm
	move	x:<QR,r3
	move	r3,x0
rn_wq	move	r6,a			; wait for the PCM word
	cmp	x0,a
	jeq	rn_wq
	move	x:(r3)+,x0
	move	x:<KSH12,y0
	move	r3,x:<QR
	mpy	x0,y0,a	x:<KHI12,x1
	move	a0,y0			; PCM right
	tfr	x0,a
	and	x1,a
	add	y0,b	a1,a
	jmp	rn_out
rn_nopcm
	clr	a
rn_out	move	x:<WP,r1
	add	y1,a
	move	a,x:(r1)+		; saturated to 24 bits: the DAC takes the top 16
	move	b,x:(r1)+
	move	r1,x:<WP
rn_frame
	jmp	main

; PCM alone (no FM channel can sound: the FM chip does not move, see ev_render)
rn_pcm	move	x:<TMP,x0
	move	x:<KSH12,y0
	move	x:<KHI12,x1
	do	x0,rn_pend
	move	x:<QR,r3
	move	r3,x0
rn_wp	move	r6,a
	cmp	x0,a
	jeq	rn_wp
	move	x:(r3)+,x0
	move	r3,x:<QR
	mpy	x0,y0,b	x:<WP,r1
	tfr	x0,a
	and	x1,a	b0,b
	move	a1,x:(r1)+
	move	b1,x:(r1)+
	move	r1,x:<WP
rn_pend
	jmp	main

tx_err	movep	x:SSISR,x:PLW		; an SSI underrun is cleared by reading the status
	movep	x:(r7),x:TX
	move	n7,x:(r7)+
	rti

eg_step
	move	x:<DIRTY,a
	tst	a
	jeq	es_clean
	jsr	build_lists
es_clean
	move	x:<EGCNT,a
	move	#>1,x0
	add	x0,a
	move	a1,x:<EGCNT
	; eg_cnt ^ (eg_cnt - 1): bits 0 .. trailing zeros, the shifts that move now
	move	a1,x1
	sub	x0,a
	eor	x1,a
	move	x:<NEMPTY,x0
	and	x0,a
	jne	es_work
	rts				; none of their lists has an operator
es_work	move	x1,a
	; S[sh] = (eg_cnt >> sh) & 7 while the bits below sh are all zero (at most 12)
	move	#S_TAB,r5
	move	#>7,y0
	do	#12,es_tz
	tfr	a,b
	and	y0,b
	move	b1,x:(r5)+
	jclr	#0,a1,es_more
	enddo
	jmp	es_tz
es_more	lsr	a
	nop
es_tz
	; the lists of shifts 0 .. trailing zeros
	move	r5,x0			; number of lists (S_TAB = 0)
	move	#LISTS,r3
	move	#S_TAB,r5
	move	#>TL+TLLEN,x1
	do	x0,es_lists
	move	x:(r3)+,b		; count
	move	r3,r2
	tst	b	x:(r5)+,x0	; x0 = S[sh]
	jeq	es_empty
	move	b1,n1
	nop
	do	n1,es_ops
	; one operator (decay, sustain, release: volume += inc, up to the state's limit;
	; attack and the limits go the slow way, eg_lim)
	move	x:(r3)+,r0		; its CBASE8
	nop
	move	x:(r0)-,a		; CBASE8
	add	x0,a	x:(r0)-,y1	; + S[sh]; y1 = TL8B
	move	a1,r1
	move	x:(r0)-,b		; LIM8
	move	x:(r0),a		; VOL8
	move	x:(r1),y0		; inc * 8 (inc in attack)
	add	y0,a
	cmp	b,a
	jsge	eg_lim
	move	a1,x:(r0)-		; VOL8
	add	y1,a
	cmp	x1,a	x:(r0),r1	; HOTP
	tgt	x1,a
	move	a1,x:(r1)		; TLB
es_ops
es_empty
	; next list: 33 words after this one's first slot - 1
	move	#32,n3
	move	r2,r3
	nop
	move	(r3)+n3
es_lists
	rts

; ---------------------------------------------------------------------------
; One channel, one sample (ym2151.cpp chan_calc), a routine per algorithm: r0 = its H,
; y1 = $3ff, r4 = SINT.
alg4
	; M1 (feedback)
	move	l:(r0),ba		; the two last outputs
	add	a,b	a,x:(r0)+
	move	r0,r1			; -> MEM
	move	x:(r0)+,x0	b,y0	; feedback scale
	mpy	x0,y0,b	l:(r0)+,x	; b1 = pm; x = freq
	move	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	(r1)-
	move	y:(r5+n5),y0
	move	y0,y:(r1)		; M1's output kept
	; M2
	move	l:(r0),a
	add	x,a	a1,b
	and	y1,b	a10,l:(r0)+
	move	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	x:(r1),b		; its input: M1 (last sample)
	move	y:(r5+n5),y0
	; C1
	asr	b	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	y0,b			; its input: M2
	move	y:(r5+n5),y0
	; C2
	asr	b	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	x:(r0)+,r3		; bucket
	move	x:(r4+n4),n5
	move	x:(r0)-,r2		; next channel's code
	move	y:(r5+n5),b
	add	y0,b	x:(r3),a
	add	a,b	y:(r0),r0	; the next channel
	move	b,x:(r3)
	jmp	(r2)
alg0
	; M1 (feedback)
	move	l:(r0),ba		; the two last outputs
	add	a,b	a,x:(r0)+
	move	r0,r1			; -> MEM
	move	x:(r0)+,x0	b,y0	; feedback scale
	mpy	x0,y0,b	l:(r0)+,x	; b1 = pm; x = freq
	move	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	y:(r1)-,b		; its input: MEM
	move	y:(r5+n5),y0
	move	y0,y:(r1)		; M1's output kept
	; M2
	asr	b	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	x:(r1)+,b		; its input: M1 (last sample)
	move	y:(r5+n5),y0
	; C1
	asr	b	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	y0,b			; its input: M2
	move	y:(r5+n5),y0
	move	y0,y:(r1)		; MEM = C1
	; C2
	asr	b	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	x:(r0)+,r3		; bucket
	move	x:(r4+n4),n5
	move	x:(r0)-,r2		; next channel's code
	move	y:(r5+n5),b
	move	x:(r3),a
	add	a,b	y:(r0),r0	; the next channel
	move	b,x:(r3)
	jmp	(r2)
alg3
	; M1 (feedback)
	move	l:(r0),ba		; the two last outputs
	add	a,b	a,x:(r0)+
	move	r0,r1			; -> MEM
	move	x:(r0)+,x0	b,y0	; feedback scale
	mpy	x0,y0,b	l:(r0)+,x	; b1 = pm; x = freq
	move	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	(r1)-
	move	y:(r5+n5),y0
	move	y0,y:(r1)		; M1's output kept
	; M2
	move	l:(r0),a
	add	x,a	a1,b
	and	y1,b	a10,l:(r0)+
	move	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	x:(r1)+,b		; its input: M1 (last sample)
	move	y:(r5+n5),y0
	; C1
	asr	b	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	y:(r1),b		; its input: MEM
	move	y:(r5+n5),a
	add	y0,b	a,y:(r1)	; + M2; MEM = C1
	; C2
	asr	b	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	x:(r0)+,r3		; bucket
	move	x:(r4+n4),n5
	move	x:(r0)-,r2		; next channel's code
	move	y:(r5+n5),b
	move	x:(r3),a
	add	a,b	y:(r0),r0	; the next channel
	move	b,x:(r3)
	jmp	(r2)
alg5
	; M1 (feedback)
	move	l:(r0),ba		; the two last outputs
	add	a,b	a,x:(r0)+
	move	r0,r1			; -> MEM
	move	x:(r0)+,x0	b,y0	; feedback scale
	mpy	x0,y0,b	l:(r0)+,x	; b1 = pm; x = freq
	move	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	y:(r1)-,b		; its input: MEM
	move	y:(r5+n5),y0
	move	y0,y:(r1)		; M1's output kept
	; M2
	asr	b	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	x:(r1)+,b		; its input: M1 (last sample)
	move	y:(r5+n5),y0
	move	b,y:(r1)		; MEM = M1 (last sample)
	; C1
	asr	b	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	y:(r1),b		; its input: the same
	move	y:(r5+n5),a
	add	y0,a
	move	a,y0
	; C2
	asr	b	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	x:(r0)+,r3		; bucket
	move	x:(r4+n4),n5
	move	x:(r0)-,r2		; next channel's code
	move	y:(r5+n5),b
	add	y0,b	x:(r3),a
	add	a,b	y:(r0),r0	; the next channel
	move	b,x:(r3)
	jmp	(r2)
alg2
	; M1 (feedback)
	move	l:(r0),ba		; the two last outputs
	add	a,b	a,x:(r0)+
	move	r0,r1			; -> MEM
	move	x:(r0)+,x0	b,y0	; feedback scale
	mpy	x0,y0,b	l:(r0)+,x	; b1 = pm; x = freq
	move	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	y:(r1)-,b		; its input: MEM
	move	y:(r5+n5),y0
	move	y0,y:(r1)		; M1's output kept
	; M2
	asr	b	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	nop
	move	y:(r5+n5),y0
	; C1
	move	l:(r0),a
	add	x,a	a1,b
	and	y1,b	a10,l:(r0)+
	move	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	x:(r1)+,b		; its input: M1 (last sample)
	move	y:(r5+n5),a
	add	y0,b	a,y:(r1)	; its input: + M2; MEM = C1
	; C2
	asr	b	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	x:(r0)+,r3		; bucket
	move	x:(r4+n4),n5
	move	x:(r0)-,r2		; next channel's code
	move	y:(r5+n5),b
	move	x:(r3),a
	add	a,b	y:(r0),r0	; the next channel
	move	b,x:(r3)
	jmp	(r2)
alg1
	; M1 (feedback)
	move	l:(r0),ba		; the two last outputs
	add	a,b	a,x:(r0)+
	move	r0,r1			; -> MEM
	move	x:(r0)+,x0	b,y0	; feedback scale
	mpy	x0,y0,b	l:(r0)+,x	; b1 = pm; x = freq
	move	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	y:(r1)-,b		; its input: MEM
	move	y:(r5+n5),y0
	move	y0,y:(r1)		; M1's output kept
	; M2
	asr	b	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	nop
	move	y:(r5+n5),y0
	; C1
	move	l:(r0),a
	add	x,a	a1,b
	and	y1,b	a10,l:(r0)+
	move	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	y0,b			; its input: M2
	move	y:(r5+n5),y0
	move	x:(r1)+,a		; MEM = M1 (last sample) + C1
	add	y0,a
	move	a,y:(r1)
	; C2
	asr	b	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	x:(r0)+,r3		; bucket
	move	x:(r4+n4),n5
	move	x:(r0)-,r2		; next channel's code
	move	y:(r5+n5),b
	move	x:(r3),a
	add	a,b	y:(r0),r0	; the next channel
	move	b,x:(r3)
	jmp	(r2)
alg7
	; M1 (feedback)
	move	l:(r0),ba		; the two last outputs
	add	a,b	a,x:(r0)+
	move	r0,r1			; -> MEM
	move	x:(r0)+,x0	b,y0	; feedback scale
	mpy	x0,y0,b	l:(r0)+,x	; b1 = pm; x = freq
	move	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	(r1)-
	move	y:(r5+n5),y0
	move	y0,y:(r1)		; M1's output kept
	; M2
	move	l:(r0),a
	add	x,a	a1,b
	and	y1,b	a10,l:(r0)+
	move	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	x:(r1),b		; its input: M1 (last sample)
	move	y:(r5+n5),y0
	add	y0,b			; (heard as it is)
	move	b,y0
	; C1
	move	l:(r0),a
	add	x,a	a1,b
	and	y1,b	a10,l:(r0)+
	move	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	nop
	move	y:(r5+n5),a
	add	y0,a
	move	a,y0
	; C2
	move	l:(r0),a
	add	x,a	a1,b
	and	y1,b	a10,l:(r0)+
	move	x:(r0)+,r5
	move	b1,n4
	move	x:(r0)+,r3		; bucket
	move	x:(r4+n4),n5
	move	x:(r0)-,r2		; next channel's code
	move	y:(r5+n5),b
	add	y0,b	x:(r3),a
	add	a,b	y:(r0),r0	; the next channel
	move	b,x:(r3)
	jmp	(r2)
alg6
	; M1 (feedback)
	move	l:(r0),ba		; the two last outputs
	add	a,b	a,x:(r0)+
	move	r0,r1			; -> MEM
	move	x:(r0)+,x0	b,y0	; feedback scale
	mpy	x0,y0,b	l:(r0)+,x	; b1 = pm; x = freq
	move	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	(r1)-
	move	y:(r5+n5),y0
	move	y0,y:(r1)		; M1's output kept
	; M2
	move	l:(r0),a
	add	x,a	a1,b
	and	y1,b	a10,l:(r0)+
	move	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	move	x:(r1),b		; its input: M1 (last sample)
	move	y:(r5+n5),y0
	; C1
	asr	b	l:(r0),a
	add	x,a	a1,x1
	add	x1,b	a10,l:(r0)+
	and	y1,b	x:(r0)+,r5
	move	b1,n4
	move	l:(r0)+,x		; next one's freq
	move	x:(r4+n4),n5
	nop
	move	y:(r5+n5),a
	add	y0,a
	move	a,y0
	; C2
	move	l:(r0),a
	add	x,a	a1,b
	and	y1,b	a10,l:(r0)+
	move	x:(r0)+,r5
	move	b1,n4
	move	x:(r0)+,r3		; bucket
	move	x:(r4+n4),n5
	move	x:(r0)-,r2		; next channel's code
	move	y:(r5+n5),b
	add	y0,b	x:(r3),a
	add	a,b	y:(r0),r0	; the next channel
	move	b,x:(r3)
	jmp	(r2)
; ---------------------------------------------------------------------------
start
	ori	#3,mr			; no interrupt until the set-up is done
	movep	#0,x:BCR		; no wait states for external memory
	movep	#1,x:PBC
	movep	#0,x:HCR
	movep	#0,x:IPR
	movec	#$ffff,m0
	movec	#RMASK,m1		; (r1 never leaves a 4096-word block elsewhere)
	movec	#$ffff,m2
	movec	#QMASK,m3
	movec	#$ffff,m4
	movec	#$ffff,m5
	movec	#QMASK,m6
	movec	#RMASK,m7
	move	#SINT,r4
	move	#QUEUE,r6
	move	#RING,r7
	move	#0,n7
	jsr	getp			; $050000
	jmp	ev_init

; ---------------------------------------------------------------------------
main
	jsr	get
	move	a1,x:<KEYV
	move	#>$ffff,x0
	and	x0,a		; a1 = payload
	move	x:<KEYV,b
	rep	#16
	lsr	b		; b1 = event type
	move	#>1,x0
	cmp	x0,b
	jeq	ev_op
	move	#>2,x0
	cmp	x0,b
	jeq	ev_ch
	move	#>3,x0
	cmp	x0,b
	jeq	ev_key
	move	#>4,x0
	cmp	x0,b
	jeq	ev_render
	move	#>6,x0
	cmp	x0,b
	jeq	ev_ping
	jmp	main

; $06: test aid
ev_ping	move	x:<UNDR,a
	jsr	put
	move	x:<IDLE,a
	jsr	put
	clr	a
	move	a,x:<UNDR
	move	a,x:<IDLE
	jmp	main

; --- host port -----------------------------------------------------------------
; Next word of the queue in a (changes x0, r3). While it is empty: watches the sound ring.
get	move	x:<QR,x0
	move	r6,a
	cmp	x0,a
	jeq	gt_idle
	move	x0,r3
	nop
	move	x:(r3)+,a
	move	r3,x:<QR
	rts
gt_idle	move	x:<WP,a			; words left to play
	move	r7,x0
	sub	x0,a
	move	#>RMASK,x0
	and	x0,a
	move	#>32,x0
	move	a1,a
	cmp	x0,a
	jlt	gt_undr			; nearly dry: nothing came in time
	move	#>4000,x0
	cmp	x0,a
	jgt	gt_undr			; overtaken
	move	#>LOW,x0
	cmp	x0,a
	jgt	gt_full
	bset	#3,x:HCR		; HF2: send the next step
	jmp	gt_cnt
gt_full	bclr	#3,x:HCR
gt_cnt	move	x:<IDLE,a
	move	#>1,x0
	add	x0,a
	move	a1,x:<IDLE
	jmp	get
gt_undr	move	r7,a			; the ring is all silence: write again a little ahead
	move	#>64,x0			; (even address: left)
	add	x0,a
	move	#>RMASK-1,x0
	and	x0,a
	move	#>RING,x0
	add	x0,a
	move	a1,x:<WP
	move	x:<UNDR,a
	move	#>1,x0
	add	x0,a
	move	a1,x:<UNDR
	bset	#3,x:HCR
	jmp	get

getp	jclr	#0,x:HSR,getp
	movep	x:HRX,a
	rts

put	jclr	#1,x:HSR,put
	movep	a,x:HTX
	rts

; r1 = OPS + a1 * 32
op_addr
	rep	#5
	asl	a
	move	#OPS,x0
	add	x0,a
	move	a1,r1
	rts

; ---------------------------------------------------------------------------
; $05: tables, then reset
ev_init
	move	#SINT,r0
	do	#1024,ini1
	jsr	getp
	move	a1,x:(r0)+
ini1
	move	#TL,r0
	move	#>6656,x0
	do	x0,ini2
	jsr	getp
	move	a1,y:(r0)+
ini2
	clr	a
	move	#>TLEXT-6656,x0
	do	x0,ini2z
	move	a,y:(r0)+
ini2z
	move	#>$3ff,x0
	move	x0,x:<K3FF
	move	#>$7fff,x0
	move	x0,x:<K7FFF
	move	#>$ff8000,x0
	move	x0,x:<KM8000
	move	#>$40,x0
	move	x0,x:<KSH7
	move	#>$800,x0
	move	x0,x:<KSH12
	move	#>$fff000,x0
	move	x0,x:<KHI12
	move	#>$400000,x0
	move	x0,x:<KHALF
	move	#>1,x0
	move	x0,x:<DIRTY
	move	#EGINC,r0
	move	#EGINC8,r1
	do	#152,ini3
	jsr	getp
	move	a1,x:(r0)+
	rep	#3
	asl	a
	move	a1,x:(r1)+
ini3
	jsr	getp
	move	a1,x:<EGADD
	jsr	getp
	move	a1,x:<EGOVF
	; operators
	move	#OPS,r0
	do	#32,ini4
	move	r0,r1
	clr	a
	rep	#OPSIZE
	move	a,x:(r1)+
	move	#O_VOL8,n0
	move	#>8184,x0
	move	x0,x:(r0+n0)
	move	#O_TL8B,n0
	move	#TL,x0
	move	x0,x:(r0+n0)
	move	#O_CSHA,n0
	move	#>NEVER,x0
	move	x0,x:(r0+n0)
	move	#OPSIZE,n0
	nop
	move	(r0)+n0
ini4
	; the sample loop's data
	move	#HOT,r0
	clr	a
	do	#128,ini4b
	move	a,l:(r0)+
ini4b
	move	#OPS+O_HOTP,r0
	move	#OPSIZE,n0
	move	#HOT+H_OPS+2,r1
	move	#>TL+TLLEN,x0
	do	#8,ini4c
	do	#4,ini4d
	move	x0,x:(r1)
	move	r1,x:(r0)+n0
	move	(r1)+
	move	(r1)+
	move	(r1)+
ini4d
	move	(r1)+			; 16 words per channel, 12 of operators
	move	(r1)+
	move	(r1)+
	move	(r1)+
ini4c
	move	#CODES,r0
	move	#ctab,r1
	do	#8,ini5
	movem	p:(r1)+,x0
	move	x0,x:(r0)+
ini5
	; feedback scales: 0 for fb_shift 0, else 2^(fb_shift+7)
	move	#FBKT,r0
	move	#fbktab,r1
	do	#16,ini6
	movem	p:(r1)+,x0
	move	x0,x:(r0)+
ini6
	; both rings (contiguous), and nothing above: X:$3EA9 up is P:$7EA9, the system's own
	; program loader, needed by the next Dsp_ExecProg (ours or another program's)
	clr	a	#RING,r0
	move	#>RMASK+1+QMASK+1,x0
	do	x0,ini7
	move	a,x:(r0)+
ini7
	move	a,x:<EGT
	move	a,x:<EGCNT
	move	a,x:<UNDR
	move	a,x:<IDLE
	move	#QUEUE,x0
	move	x0,x:<QR
	move	#RING+64,x0
	move	x0,x:<WP
	; SSI: 16-bit words, 2 per frame, clocks from the Falcon's sound matrix. The interrupt
	; is allowed right after a word was written in the first slot of a frame (that word
	; goes in the second one), so that the ring starts on a left sample.
	movep	#$4100,x:CRA
	movep	#$1800,x:CRB
	movep	#$1f8,x:PCC
	movep	#$3800,x:IPR		; SSI above host
	move	#>$fa5e00,a
	jsr	put
	bset	#0,x:HCR		; host receive interrupt
	andi	#$fc,mr
	do	#8,ini7b		; the transmitter only starts at a frame: past that first
	movep	#0,x:TX
	move	#>20000,b		; (no clock: do not wait for ever)
	move	#>1,x0
ini7c	sub	x0,b
	jeq	ini7d
	jclr	#6,x:SSISR,ini7c
ini7d	nop
ini7b
	move	#>200000,b
ini8	sub	x0,b
	jeq	ini9
	jclr	#6,x:SSISR,ini8		; room for a word
	jset	#2,x:SSISR,ini9		; first slot
	movep	#0,x:TX
	jmp	ini8
ini9	movep	#0,x:TX
	bset	#14,x:CRB		; SSI transmit interrupt
	jmp	main

ctab	dc	alg0,alg1,alg2,alg3,alg4,alg5,alg6,alg7

fbktab	dc	0,0,0,0,0,0,0,$4000,$8000,$10000,$20000,$40000,$80000,$100000,0,0

; ---------------------------------------------------------------------------
; $01: operator parameters
ev_op
	jsr	op_addr			; r1 = operator
	move	r1,r0
	move	#O_HOTP,n0
	nop
	move	x:(r0+n0),r1
	nop
	move	(r1)-
	move	(r1)-
	jsr	get			; freq >> 16
	move	a1,x:(r1)
	jsr	get			; freq & $ffff
	rep	#8
	asl	a
	move	a1,y:(r1)
	move	#O_TL8B,n0
	jsr	get
	rep	#3
	asl	a
	move	#TL,x0
	add	x0,a
	move	a1,x:(r0+n0)		; TL8B
	move	#O_D1L8,n0
	jsr	get
	rep	#3
	asl	a
	move	a1,x:(r0+n0)		; D1L8
	; the four rates: read them all first
	move	#RATEW,r2
	do	#4,op_rd
	jsr	get
	move	a1,x:(r2)+
op_rd
	move	#O_RATES,n0
	move	#RATEW,r2
	lua	(r0)+n0,r1
	do	#4,op_rt
	move	x:(r2)+,a
	move	a1,b
	move	#>$ff,x0
	and	x0,a			; a1 = sel
	rep	#8
	lsr	b			; b1 = sh
	move	#S_TAB,x0
	add	x0,b
	move	b1,x:(r1)+		; SHA
	move	a1,x:(r1)+		; sel
op_rt
	; AR shift as is, for key on
	move	x:<RATEW,a
	rep	#8
	lsr	a
	move	#O_SHAR,n0
	nop
	move	a1,x:(r0+n0)
	jsr	set_cur
	jsr	set_env
	jmp	main

; ---------------------------------------------------------------------------
; $02: channel settings
ev_ch
	move	a1,x:<CHNUM
	rep	#4
	asl	a			; * 16
	move	#>HOT,x0
	add	x0,a
	move	a1,r0
	jsr	get			; con << 8 | fb_shift
	move	a1,x:<TMP
	move	#>$f,x0
	and	x0,a
	move	a1,n1
	move	#FBKT,r1
	nop
	move	x:(r1+n1),x0
	move	#H_FBK,n0
	nop
	move	x0,x:(r0+n0)
	move	x:<TMP,a
	rep	#8
	lsr	a			; con
	move	#>7,x0
	and	x0,a
	move	#CODES,r1
	move	a1,n1
	move	#H_CODE,n0
	move	x:(r1+n1),x0
	move	x0,y:(r0+n0)
	jsr	get			; pan: bucket B_NONE + (bit 0 L, bit 1 R)
	move	#>3,x0
	and	x0,a
	move	#B_NONE,x0
	add	x0,a
	move	#H_BUCK,n0
	nop
	move	a1,x:(r0+n0)
	jmp	main

; ---------------------------------------------------------------------------
; $03: key on/off (register 8): channel v & 7, bits 3 M1, 5 M2, 4 C1, 6 C2
ev_key
	move	a1,x:<KEYV
	move	#>7,x0
	and	x0,a
	rep	#2
	asl	a			; channel * 4 = first operator
	jsr	op_addr
	move	r1,r0
	move	#OPSIZE,n0
	move	x:<KEYV,a
	jsr	key1			; M1: bit 3
	move	x:<KEYV,a
	lsr	a
	lsr	a			; M2: bit 5 -> bit 3
	jsr	key1
	move	x:<KEYV,a
	lsr	a			; C1: bit 4 -> bit 3
	jsr	key1
	move	x:<KEYV,a
	rep	#3
	lsr	a			; C2: bit 6 -> bit 3
	jsr	key1
	jmp	main

; r0 = operator, a1 bit 3 = key; leaves r0 on the next operator
key1
	move	#O_KEY,n1
	move	r0,r1
	jclr	#3,a1,kyoff
	move	x:(r1+n1),b
	tst	b
	jne	kyset
	; KEY_ON: phase 0, attack, volume += (~volume * inc) >> 4
	clr	b
	move	#O_HOTP,n1
	nop
	move	x:(r1+n1),r2
	nop
	move	(r2)-
	move	b,l:(r2)		; phase
	move	#O_SHAR,n1
	nop
	move	x:(r1+n1),x0		; sh_ar
	move	x:<EGCNT,a
	move	x0,b
	tst	b
	jeq	kysh0
	rep	x0
	lsr	a
kysh0	move	#>7,x0
	and	x0,a
	move	#O_RATES+1,n1		; sel_ar
	nop
	move	x:(r1+n1),x0
	add	x0,a
	move	#EGINC,x0
	add	x0,a
	move	a1,r2
	move	#O_VOL8,n1
	move	x:(r2),y0		; inc
	move	x:(r1+n1),a
	jsr	att_step
	move	#>EG_ATT,x0
	jgt	kyatt
	clr	b
	move	#>EG_DEC,x0
kyatt	rep	#3
	asl	b
	move	b1,x:(r1+n1)		; VOL8
	move	#O_STATE,n1
	nop
	move	x0,x:(r1+n1)
	jsr	set_cur
	jsr	set_env
kyset	move	#O_KEY,n1
	move	#>1,x0
	move	r0,r1
	nop
	move	x0,x:(r1+n1)
	jmp	kynext
kyoff	move	x:(r1+n1),b		; KEY_OFF: only if the key was on
	tst	b
	jeq	kynext
	clr	b
	move	b,x:(r1+n1)
	move	#O_STATE,n1
	nop
	move	x:(r1+n1),b
	move	#>EG_REL,x0
	cmp	x0,b
	jle	kynext
	move	x0,x:(r1+n1)
	jsr	set_cur
kynext	move	#OPSIZE,n0
	nop
	move	(r0)+n0
	rts

; ---------------------------------------------------------------------------
; $04: render nn frames
ev_render
	move	a1,x:<TMP
	bchg	#4,x:HCR		; HF3: this step is started
	move	x:<WP,a			; with it, will there be enough sound?
	move	r7,x0
	sub	x0,a
	move	#>RMASK,x0
	and	x0,a
	move	a1,a
	move	x:<TMP,x0		; + this step's words
	jclr	#15,x0,er_npc
	move	#>$8000,y0
	sub	y0,a
	sub	y0,a
er_npc	add	x0,a
	add	x0,a
	move	#>LOW,x0
	cmp	x0,a
	jlt	er_low
	bclr	#3,x:HCR
	jmp	er_go
er_low	bset	#3,x:HCR		; HF2: send the next one now
er_go	move	x:<TMP,a
	move	#>1,x0
	clr	b
	jclr	#15,a1,er_np
	move	x0,b
er_np	move	b,x:<PCMF
	move	#>$7fff,x0
	and	x0,a
	move	a1,x:<TMP		; frames of this step
	; channels that can sound in this step (ym2151.cpp stream_update's rule)
	clr	a
	move	a,x:<NACT
	move	#OPS,r0
	move	#HOT,r2
	move	#HEAD,r3		; where the next active channel's addresses go
	move	#OPSIZE,n0
	do	#8,rn_chon
	clr	b			; on?
	do	#4,rn_opon
	move	#O_STATE,n1
	move	r0,r1
	nop
	move	x:(r1+n1),a
	tst	a
	jeq	rn_skip			; off
	move	#>EG_REL,x0
	cmp	x0,a
	jne	rn_on
	move	#O_HOTP,n1
	nop
	move	x:(r1+n1),r1
	move	#>TL+TLLEN,x0
	move	x:(r1),a
	cmp	x0,a
	jge	rn_skip			; released and below the threshold
rn_on	move	#>1,b
rn_skip	move	(r0)+n0
rn_opon
	tst	b
	jne	rn_act
	; silent: what two more samples would leave behind
	move	#H_MEM,n2
	move	b,l:(r2)		; H_FB
	move	b,y:(r2+n2)
	jmp	rn_nx
rn_act	move	x:<NACT,a
	move	#>1,x0
	add	x0,a
	move	#H_CODE,n2
	move	a1,x:<NACT
	move	r2,y:(r3)+		; its H, its code
	move	y:(r2+n2),x0
	move	x0,x:(r3)
	move	#H_NEXT,n2
	nop
	lua	(r2)+n2,r3
rn_nx	move	#HSIZE,n2
	nop
	move	(r2)+n2
rn_chon
	move	(r3)+			; after the last one: rn_chans
	move	#>rn_chans,x0
	move	x0,x:(r3)
	move	x:<NACT,a
	tst	a
	jne	rn_frames
	; no FM: nothing moves in the FM chip (ym2151.cpp skip_frame)
	jset	#0,x:<PCMF,rn_pcm
	move	x:<WP,r1			; silence: the ring already holds zeros
	move	x:<TMP,n1
	nop
	move	(r1)+n1
	move	(r1)+n1
	move	r1,x:<WP
	jmp	main

; ---------------------------------------------------------------------------
; EG slow path, from the list loop: an operator in attack, or reaching its state's
; limit. r0 -> its VOL8, a = VOL8 + inc, y0 = inc. Returns a1 = its new VOL8, with
; its state and rate updated. Keeps x0, x1, y1, r2, r3, r6 (the list loop's).
eg_lim
	move	x0,x:LSAVE
	move	r3,x:LSAVE+1
	move	r0,x:LSAVE+2
	move	#O_STATE-O_VOL8,n0
	nop
	move	x:(r0+n0),b
	move	#>EG_ATT,x0
	cmp	x0,b
	jne	el_lin
	move	x:(r0),a		; attack: volume += (~volume * inc) >> 4
	jsr	att_step
	tfr	b,a
	jgt	el_ret8
	clr	a			; at 0: decay
	move	#>EG_DEC,x0
	jmp	el_chg
el_lin	move	#>EG_DEC,x0
	cmp	x0,b
	move	#>EG_SUS,x0
	jeq	el_chg			; decay at D1L: sustain
	move	#>8184,a		; sustain, release at 1023: off
	move	#>EG_OFF,x0
el_chg	move	a1,x:(r0)		; VOL8 (set_cur looks at it)
	move	x0,x:(r0+n0)		; state
	move	#-O_VOL8,n0
	nop
	lua	(r0)+n0,r0		; the operator
	move	a1,x:LSAVE+3
	jsr	set_cur
	move	x:LSAVE+3,a
	jmp	el_rest
el_ret8	rep	#3
	asl	a
el_rest	move	x:LSAVE,x0
	move	x:LSAVE+1,r3
	move	x:LSAVE+2,r0
	move	#>TL+TLLEN,x1
	rts

; a = VOL8 in attack, y0 = inc: b = volume + ((~volume * inc) >> 4), flags set on b
att_step
	rep	#3
	asr	a			; a1 = volume
	move	a1,b
	not	a			; ~volume
	move	a1,x0
	mpy	x0,y0,a			; a1:a0 = 2 * ~volume * inc
	rep	#5
	asr	a			; a0 = (~volume * inc) >> 4
	move	a0,x0
	add	x0,b
	rts

; r0 = operator: TLB = min(VOL8 + TL8B, TL + TLLEN) (tl_tab is zero past TLLEN)
set_env
	move	#O_VOL8,n0
	nop
	move	x:(r0+n0),a
	move	#O_TL8B,n0
	nop
	move	x:(r0+n0),x0
	add	x0,a
	move	#>TL+TLLEN,x0
	cmp	x0,a
	tgt	x0,a
	move	#O_HOTP,n0
	nop
	move	x:(r0+n0),r1
	nop
	move	a1,x:(r1)
	rts

; r0 = operator: from the rate of its current state, CSHA (the rate list it goes
; in), CBASE8 and LIM8; the lists are rebuilt at the next EG step. A zero rate
; (eg_inc row 18) never moves the volume, so such an operator is left out of the
; lists (NEVER) unless its state changes at the next step anyway (attack at
; volume 0, decay at D1L, sustain or release at 1023) - as ym2151.cpp, which
; looks at every operator at every step.
set_cur
	move	#O_STATE,n0
	move	#>1,x0
	move	x0,x:<DIRTY
	move	x:(r0+n0),b
	tst	b
	jeq	sc_off
	move	b1,x:SCST
	; state 4 ATT -> rate 0, 3 DEC -> 1, 2 SUS -> 2, 1 REL -> 3: offset = O_RATES + 2*(4-state)
	move	#>4,a
	sub	b,a
	asl	a
	move	#O_RATES,x0
	add	x0,a
	move	a1,n0
	nop
	lua	(r0)+n0,r3
	nop
	move	x:(r3)+,x0		; SHA
	move	x:(r3),x1		; sel
	move	#>EG_ATT,a
	cmp	a,b
	jne	sc_lin
	move	#>-1,a			; attack: every step goes the slow way
	move	a1,x:SCLIM
	move	#EGINC,a
	jmp	sc_base
sc_lin	move	#>EG_DEC,a
	cmp	a,b
	move	#>8184,a		; sustain, release: 1023 * 8
	jne	sc_lim
	move	#O_D1L8,n0
	nop
	move	x:(r0+n0),a		; decay: D1L * 8
sc_lim	move	a1,x:SCLIM
	move	#EGINC8,a
sc_base	add	x1,a
	move	a1,x:SCBASE
	move	#>$90,a			; zero rate?
	cmp	x1,a
	jne	sc_set
	move	#O_VOL8,n0
	nop
	move	x:(r0+n0),a
	move	x:SCST,b
	move	#>EG_ATT,x1
	cmp	x1,b
	jne	sc_zl
	tst	a
	jle	sc_set
	jmp	sc_nev
sc_zl	move	x:SCLIM,b
	cmp	b,a
	jge	sc_set
sc_nev	move	#>NEVER,x0
sc_set	move	#O_CSHA,n0
	nop
	move	x0,x:(r0+n0)
	move	#O_CBASE8,n0
	move	x:SCBASE,x0
	move	x0,x:(r0+n0)
	move	#O_LIM8,n0
	move	x:SCLIM,x0
	move	x0,x:(r0+n0)
	rts
sc_off	move	#O_CSHA,n0
	move	#>NEVER,x0
	move	x0,x:(r0+n0)
	rts

; The operators are kept in 12 lists by the shift of their current rate (LISTS:
; for each shift a count, then up to 32 operator addresses), rebuilt whenever a
; current rate changed (DIRTY). At an EG step, eg_cnt's trailing zeros say which
; shifts move: the operators of those lists, and only those, are looked at.
build_lists
	move	#LISTS,r3
	move	#33,n3
	clr	a
	do	#12,bl_clr
	move	a,x:(r3)+n3
bl_clr
	move	#OPS+O_CSHA,r1
	move	#OPSIZE,n1
	move	#OPS,x1
	do	#32,bl_ops
	move	x:(r1),a		; S_TAB + sh, or NEVER
	move	#>NEVER,x0
	cmp	x0,a
	jeq	bl_next
	; list = LISTS + sh * 33
	move	#S_TAB,x0
	sub	x0,a
	move	a1,y0
	move	#>33,x0
	mpy	x0,y0,a
	asr	a
	move	a0,a
	move	#LISTS,x0
	add	x0,a
	move	a1,r3
	nop
	move	x:(r3),b		; count
	move	b1,n3
	move	#>1,x0
	add	x0,b
	move	b1,x:(r3)+		; count + 1, r3 -> first slot
	nop
	lua	(r3)+n3,r3
	move	r1,a			; the operator's CBASE8 = r1 - O_CSHA + O_CBASE8
	move	#>O_CSHA-O_CBASE8,x0
	sub	x0,a
	move	a1,x:(r3)
bl_next	move	(r1)+n1
bl_ops
	; NEMPTY
	clr	a	#LISTS,r3
	move	#>1,x1
	move	#33,n3
	do	#12,bl_ne
	move	x:(r3)+n3,b
	tst	b
	jeq	bl_e
	or	x1,a
bl_e	move	x1,b
	asl	b
	move	b1,x1
bl_ne
	move	a1,x:<NEMPTY
	clr	a
	move	a,x:<DIRTY
	rts

	end
