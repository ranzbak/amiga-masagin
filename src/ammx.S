/* The renderer's pixel loops in AMMX; in C they are resolve() and to_565() of tools/bench/loops.c, bit for bit the same. The instruction
   macros are from Intrinsic Gravity's ammx.S. No assembler of ours knows the instructions as the core has them, so they are words here:
   am OP,a,b,d is "OP a,b,d". A register is a number: 0-7 D0-D7, 8-31 E0-E23. ('|' starts a comment for this assembler: + stands for or.) */
#define E(n) (8+(n))
#define LOAD   0x01
#define STORE  0x04
#define PACKUSWB 0x06                           /* am PACKUSWB,to,b,d */
#define PACK3216 0x07                           /* am PACK3216,to,b,d */
#define PAND   0x08
#define POR    0x09
#define PADDW  0x11
#define PSUBW  0x13                             /* d = b - a */
#define PMULL  0x1b                             /* a b, the low word */
#define PMUL88 0x18                             /* a b >> 8 */
#define PMULH  0x1a                             /* a b >> 16 */
#define PMINSW 0x31
#define PMAXSW 0x35
/* <ea> fields */
#define AI(n) (0x10+(n))
#define AP(n) (0x18+(n))

	.macro am op,a,b,d                      /* a: a register */
	.short 0xfe00+((\a)&16)*16+((\b)&16)*8+((\d)&16)*4+((\a)&15), ((\b)&15)*4096+((\d)&15)*256+\op
	.endm
	.macro amm op,ea,b,d                    /* a in memory */
	.short 0xfe00+((\b)&16)*8+((\d)&16)*4+\ea, ((\b)&15)*4096+((\d)&15)*256+\op
	.endm
	.macro amw n,d                          /* LOAD #n.W,d: four times n */
	.short 0xff3c+((\d)&16)*4, ((\d)&15)*256+LOAD, \n
	.endm
	.macro ami op,n,b,d                     /* a: #n.W */
	.short 0xff3c+((\b)&16)*8+((\d)&16)*4, ((\b)&15)*4096+((\d)&15)*256+\op, \n
	.endm
	.macro amd op,an,disp,b,d               /* a: disp(An) */
	amm \op,0x28+\an,\b,\d
	.short \disp
	.endm
	.macro vperm hi,lo,a,b,d                /* each digit: a byte of a (0-7) or b (8-f) */
	.short 0xfe3f+((\a)&16)*16+((\b)&16)*8+((\d)&16)*4, ((\b)&15)*4096+((\d)&15)*256+((\a)&15), \hi, \lo
	.endm
	.macro splat a,d                        /* the low word of Da, four times */
	.short 0xfe3f+((\d)&16)*4, (\a)*4096+((\d)&15)*256+\a, 0x6767, 0x6767
	.endm

	.text
	.globl	am_opaque, am_alpha, am_add, am_sub, am_invert, am_multiply, am_opaque32, am_alpha32, am_r_opaque, am_r_alpha, am_r_add, am_r_sub, am_r_invert, am_r_multiply, am_to_565, am_fill
	.equ	M_OPAQUE,0
	.equ	M_ALPHA,1
	.equ	M_ADD,2
	.equ	M_SUB,3
	.equ	M_INVERT,4
	.equ	M_MULTIPLY,5
	.equ	CELLS,648*2                     /* bytes from a row to the next: cells, marks */
	.equ	MARKS,164

/* void am_...(const Rows *): rows of a shape in a band.
   a0 pixels, a1 cells, a2 marks, a5 the mark behind the last, set so that a search ends there; d2: how much a run is covered.
   E0 zero, E2 the shape's alpha, E1, E3 to E9 constants, E11 to E13 the colour by its channels, E14 the colour; E15 the row's sum, E16 how much
   is covered, E23 the pixels made; E17 to E22 are free. With shade the colour changes along the row: E3, E4, E5 are red, green and blue of
   the next four pixels, 8.8, E1, E10, E14 what four pixels add, and four constants lie in the instructions, a clock more each; a4: the same at the left end of the row (24 bytes), what a row adds */

	.macro	with op,n,reg,b,d,shade         /* a constant */
	.if	\shade
	ami	\op,\n,\b,\d
	.else
	am	\op,\reg,\b,\d
	.endif
	.endm
/* four sums in E16 to 0-256, times the shape's alpha; for RGB565 to a multiple of 8 */
	.macro	cover mode,deep,shade
	am	PSUBW,E(16),E(0),E(18)
	am	PMAXSW,E(16),E(18),E(16)
	with	PMINSW,256,E(1),E(16),E(16),\shade
	.if	\mode != M_OPAQUE
	am	PMUL88,E(2),E(16),E(16)
	.endif
	.if	\deep == 0
	with	PADDW,4,E(3),E(16),E(16),\shade
	with	PAND,0x1f8,E(4),E(16),E(16),\shade
	.endif
	.endm
/* Four RGB565 pixels with the colour, a channel in each of E18 (red), E19, E20: v + (colour - v) a / 32, rounded down; E16 is a * 8.
   The results of an instruction can be used two clocks later: so the three channels take turns, and what does not need E16 yet goes
   between the instructions that make it */
	.macro	three op,a,ia,b,ib,d
	am	\op,\a,\b,\d
	am	\op,\a+\ia,\b+\ib,\d+1
	am	\op,\a+2*\ia,\b+2*\ib,\d+2
	.endm
	.macro	first mode,n                    /* channel n: colour - v, or colour times v */
	.if	\mode == M_MULTIPLY
	am	PMUL88,E(11+\n),E(18+\n),E(21+\n)
	.elseif	\mode != M_ADD && \mode != M_SUB
	am	PSUBW,E(18+\n),E(11+\n),E(21+\n)
	.endif
	.endm
	.macro	last mode                       /* the rest of it, and the pixels to E23 */
	.if	\mode == M_MULTIPLY
	three	PAND,E(6),1,E(21),1,E(21)
	three	PSUBW,E(18),1,E(21),1,E(21)
	.endif
	.if	\mode == M_INVERT
	three	PMAXSW,E(0),0,E(21),1,E(21)
	three	PSUBW,E(18),1,E(21),1,E(21)
	.endif
	.if	(\mode == M_ADD) + (\mode == M_SUB)
	three	PMUL88,E(16),0,E(11),1,E(21)
	three	PAND,E(6),1,E(21),1,E(21)
	.else
	three	PMUL88,E(16),0,E(21),1,E(21)
	.endif
	.if	\mode == M_SUB
	three	PSUBW,E(21),1,E(18),1,E(18)
	three	PMAXSW,E(0),0,E(18),1,E(18)
	.else
	three	PADDW,E(21),1,E(18),1,E(18)
	.endif
	.if	\mode == M_ADD
	three	PMINSW,E(6),1,E(18),1,E(18)
	.endif
	am	PAND,E(6),E(18),E(18)
	am	PAND,E(7),E(19),E(19)
	am	PMULL,E(9),E(18),E(18)
	am	POR,E(19),E(20),E(20)
	am	POR,E(18),E(20),E(23)
	.endm
/* The colour of the next four pixels by its channels. To multiply: what to multiply with, the channel + 1, so that it comes to its place
   after the 8 bits that PMUL88 drops: times 8, green times 4 */
	.macro	hue mode
	.if	\mode == M_MULTIPLY
	ami	PMUL88,1,E(3),E(11)
	ami	PMUL88,1,E(4),E(12)
	ami	PMUL88,1,E(5),E(13)
	am	PADDW,E(1),E(3),E(3)
	ami	PAND,0xf8,E(11),E(11)
	ami	PAND,0xfc,E(12),E(12)
	ami	PAND,0xf8,E(13),E(13)
	am	PADDW,E(10),E(4),E(4)
	am	PADDW,E(9),E(11),E(11)
	ami	PADDW,4,E(12),E(12)
	am	PADDW,E(9),E(13),E(13)
	am	PADDW,E(14),E(5),E(5)
	.else
	ami	PMUL88,32,E(3),E(11)
	am	PMUL88,E(9),E(4),E(12)
	ami	PMULH,32,E(5),E(13)
	am	PADDW,E(1),E(3),E(3)
	am	PADDW,E(10),E(4),E(4)
	am	PADDW,E(14),E(5),E(5)
	three	PAND,E(6),1,E(11),1,E(11)
	.endif
	.endm
	.macro	hue_from step,i                 /* where it starts, from the Rows at a4; to the table at a3 */
	move.l	44+4*\i(%a4),%d5
	splat	5,E(17)
	lsl.l	#2,%d5
	am	PMULL,E(18),E(17),E(17)
	splat	5,\step
	muls.l	%d3,%d5
	add.l	32+4*\i(%a4),%d5
	splat	5,E(19)
	am	PADDW,E(17),E(19),E(19)
	amd	STORE,3,8*\i,E(19),0
	move.l	56+4*\i(%a4),%d5
	splat	5,E(19)
	amd	STORE,3,24+8*\i,E(19),0
	.endm
	.macro	hue_row at,i
	amd	LOAD,4,8*\i,0,\at
	amd	PADDW,4,24+8*\i,\at,E(17)
	amd	STORE,4,8*\i,E(17),0
	.endm
/* two pixels of 32 bits in \in, with the colour, into \out; how: the words of E16 that count */
	.macro	mix32 in,out,how0,how1
	vperm	0x8081,0x8283,\in,E(0),E(18)
	vperm	0x8485,0x8687,\in,E(0),E(19)
	vperm	\how0,\how0,E(16),E(16),E(20)
	vperm	\how1,\how1,E(16),E(16),E(21)
	am	PSUBW,E(18),E(11),E(22)
	am	PMUL88,E(20),E(22),E(22)
	am	PADDW,E(22),E(18),E(18)
	am	PSUBW,E(19),E(11),E(22)
	am	PMUL88,E(21),E(22),E(22)
	am	PADDW,E(22),E(19),E(19)
	am	PACKUSWB,\out,E(18),E(19)
	.endm

	.macro	rows name,mode,deep,shade=0
	.balignw 16,0x4e71
\name:
	movem.l	%d2-%d7/%a2-%a5,-(%sp)
	move.l	44(%sp),%a4
	movem.l	(%a4),%a0-%a2                   /* the first row, from its left end */
	movem.l	12(%a4),%d3/%d4/%d7
	move.l	24(%a4),%d0
	move.l	28(%a4),%d1
	amw	0,E(0)
	amw	256,E(1)
	amw	4,E(3)
	amw	0x1f8,E(4)
	amw	32,E(5)
	splat	1,E(2)
	.if	\deep
	vperm	0x4567,0x4567,0,0,E(14)
	vperm	0x8485,0x8687,E(14),E(0),E(11)
	.else
	splat	0,E(14)
	amw	0x1f00,E(6)
	amw	0x7e0,E(7)
	amw	31,E(8)
	amw	8,E(9)
	ami	PMUL88,32,E(14),E(11)
	am	PAND,E(7),E(14),E(12)
	am	PAND,E(8),E(14),E(13)
	am	PAND,E(6),E(11),E(11)
	.if	\mode == M_MULTIPLY            /* see hue */
	ami	PADDW,0x100,E(11),E(11)
	ami	PADDW,0x20,E(12),E(12)
	ami	PADDW,1,E(13),E(13)
	am	PMUL88,E(9),E(11),E(11)
	ami	PMUL88,32,E(12),E(12)
	am	PMULL,E(9),E(13),E(13)
	.endif
	.endif
	.if	\shade
	lea	-48(%sp),%sp
	move.l	%sp,%a3
	.short	0xfe3c+(E(18)&16)*4, (E(18)&15)*256+LOAD, 0, 1, 2, 3
	hue_from	E(1),0
	hue_from	E(10),1
	hue_from	E(14),2
	move.l	%a3,%a4
	.endif
	lea	(%a2,%d4.l),%a5
	lea	(%a0,%d3.l*8),%a0
	.if	\deep
	lea	(%a0,%d3.l*8),%a0
	.endif
	lea	(%a1,%d3.l*8),%a1
	add.l	%d3,%a2
.Lrow\@:
	movem.l	%a0-%a2,-(%sp)
	st	(%a5)
	.if	\shade
	hue_row	E(3),0
	hue_row	E(4),1
	hue_row	E(5),2
	.endif
	amw	0,E(15)
	moveq	#0,%d2
	tst.b	(%a2)
	bne	.Lmarked\@
	/* a run, up to the next mark: a3 */
.Lrun\@:
	move.l	%a2,%d3
	moveq	#3,%d4
	and.l	%d3,%d4
	move.l	%a2,%a3
	sub.l	%d4,%a3
	lsl.l	#3,%d4
	move.l	(%a3)+,%d5
	lsl.l	%d4,%d5
	lsr.l	%d4,%d5
	bne	2f
1:	move.l	(%a3)+,%d5
	beq	1b
2:	bfffo	%d5{#0:#32},%d5
	lsr.l	#3,%d5
	move.l	%a3,%d1
	sub.l	%a2,%d1
	subq.l	#4,%d1
	add.l	%d5,%d1                         /* its blocks */
	move.l	%d1,%d5
	add.l	%d1,%a2
	lsl.l	#3,%d5
	add.l	%d5,%a1
	tst.w	%d2
	bne	3f
	add.l	%d5,%a0                         /* nothing there */
	.if	\deep
	add.l	%d5,%a0
	.endif
	.if	\shade
	splat	1,E(17)
	am	PMULL,E(17),E(1),E(18)
	am	PMULL,E(17),E(10),E(19)
	am	PMULL,E(17),E(14),E(20)
	three	PADDW,E(18),1,E(3),1,E(3)
	.endif
	cmp.l	%a2,%a5
	bne	.Lmarked\@
	bra	.Lrowend\@
3:
	.if	\mode == M_OPAQUE
	cmp.w	#256,%d2
	bne	5f
	.if	\shade
	amw	32,E(21)
	amw	0xf800,E(22)
	.endif
4:                                              /* all of it */
	.if	\shade
	am	PMUL88,E(9),E(4),E(18)          /* what is made goes in where it is ready: see three */
	am	PMULH,E(21),E(5),E(19)
	am	PAND,E(22),E(3),E(20)
	am	PADDW,E(1),E(3),E(3)
	am	PAND,E(7),E(18),E(18)
	am	PAND,E(8),E(19),E(19)
	am	PADDW,E(10),E(4),E(4)
	am	POR,E(20),E(18),E(18)
	am	PADDW,E(14),E(5),E(5)
	am	POR,E(19),E(18),E(23)
	amm	STORE,AP(0),E(23),0
	.else
	amm	STORE,AP(0),E(14),0
	.endif
	subq.l	#1,%d1
	.if	\deep
	amm	STORE,AP(0),E(14),0
	.endif
	bne	4b
	cmp.l	%a2,%a5
	bne	.Lmarked\@
	bra	.Lrowend\@
5:
	.endif
	.if	\shade && \mode == M_MULTIPLY
	cmp.w	#256,%d2
	bne	6f
9:	hue	\mode                          /* all of it */
	amm	LOAD,AI(0),0,E(17)
	ami	PMUL88,32,E(17),E(18)
	am	PAND,E(17),E(7),E(19)
	am	PAND,E(17),E(8),E(20)
	am	PAND,E(18),E(6),E(18)
	am	PMUL88,E(12),E(19),E(19)
	am	PMUL88,E(13),E(20),E(20)
	am	PMUL88,E(11),E(18),E(18)
	am	PAND,E(7),E(19),E(19)
	am	PAND,E(8),E(20),E(20)
	am	PAND,E(6),E(18),E(18)
	am	POR,E(19),E(20),E(20)
	am	PMULL,E(9),E(18),E(18)
	am	POR,E(18),E(20),E(23)
	amm	STORE,AP(0),E(23),0
	subq.l	#1,%d1
	bne	9b
	bra	8f
	.endif
	.if	\deep                           /* a part of it: what became of the last pixels is kept */
	add.l	%d1,%d1
	.endif
6:	movem.l	(%a0),%d3-%d4
	.if	\shade
	hue	\mode
	.endif
	amm	LOAD,AI(0),0,E(17)
	.if	\deep
	mix32	E(17),E(23),0x0101,0x0101
	.else
	with	PMUL88,32,E(5),E(17),E(18),\shade           /* red goes down 3, to have room */
	am	PAND,E(17),E(7),E(19)
	am	PAND,E(17),E(8),E(20)
	am	PAND,E(18),E(6),E(18)
	first	\mode,1
	first	\mode,2
	first	\mode,0
	last	\mode
	.endif
7:	amm	STORE,AP(0),E(23),0
	subq.l	#1,%d1
	beq	8f
	.if	\shade
	bra	6b
	.endif
	cmp.l	(%a0),%d3
	bne	6b
	cmp.l	4(%a0),%d4
	beq	7b
	bra	6b
8:	cmp.l	%a2,%a5
	beq	.Lrowend\@
	/* a marked block */
.Lmarked\@:
	clr.b	(%a2)+
	amm	LOAD,AI(1),0,E(16)              /* each cell and all before it */
	.if	\deep
	vperm	0x8901,0x2345,E(16),E(0),E(17)
	am	PADDW,E(17),E(16),E(16)
	vperm	0x89ab,0x0123,E(16),E(0),E(17)
	am	PADDW,E(15),E(16),E(16)
	amm	STORE,AP(1),E(0),0
	am	PADDW,E(17),E(16),E(16)
	amm	LOAD,AP(0),0,E(23)
	vperm	0x6767,0x6767,E(16),E(16),E(15)
	cover	\mode,1,0
	mix32	E(23),E(23),0x0101,0x2323
	amm	LOAD,AI(0),0,E(17)
	amm	STORE,0x20,E(23),0              /* -(a0) */
	mix32	E(17),E(23),0x4545,0x6767
	addq.l	#8,%a0
	.else
	.if	\shade
	hue	\mode
	.endif
	amm	LOAD,AI(0),0,E(17)
	vperm	0x8901,0x2345,E(16),E(0),E(22)
	with	PMUL88,32,E(5),E(17),E(18),\shade
	am	PADDW,E(22),E(16),E(16)
	am	PAND,E(17),E(7),E(19)
	am	PAND,E(17),E(8),E(20)
	vperm	0x89ab,0x0123,E(16),E(0),E(22)
	am	PAND,E(18),E(6),E(18)
	am	PADDW,E(15),E(16),E(16)
	amm	STORE,AP(1),E(0),0
	am	PADDW,E(22),E(16),E(16)
	first	\mode,1
	am	PSUBW,E(16),E(0),E(17)
	vperm	0x6767,0x6767,E(16),E(16),E(15)
	am	PMAXSW,E(16),E(17),E(16)
	first	\mode,2
	with	PMINSW,256,E(1),E(16),E(16),\shade
	first	\mode,0
	.if	\mode != M_OPAQUE
	am	PMUL88,E(2),E(16),E(16)
	.endif
	with	PADDW,4,E(3),E(16),E(16),\shade
	with	PAND,0x1f8,E(4),E(16),E(16),\shade
	last	\mode
	.endif
	amm	STORE,AP(0),E(23),0
	cmp.l	%a2,%a5
	beq	.Lrowend\@
	tst.b	(%a2)
	bne	.Lmarked\@
	tst.w	(%a1)                           /* the edge went on into the next one */
	bne	.Lmarked\@
	am	POR,E(15),E(15),E(16)           /* how much the run that begins here is covered */
	cover	\mode,\deep,\shade
	am	POR,E(16),E(16),2
	bra	.Lrun\@
.Lrowend\@:
	clr.b	(%a5)
	movem.l	(%sp)+,%a0-%a2
	.if	\deep
	lea	2560(%a0),%a0
	.else
	lea	1280(%a0),%a0
	.endif
	lea	CELLS(%a1),%a1
	lea	MARKS(%a2),%a2
	lea	MARKS(%a5),%a5
	subq.l	#1,%d7
	bne	.Lrow\@
	.if	\shade
	lea	48(%sp),%sp
	.endif
	movem.l	(%sp)+,%d2-%d7/%a2-%a5
	rts
	.endm

	rows	am_opaque,M_OPAQUE,0
	rows	am_alpha,M_ALPHA,0
	rows	am_add,M_ADD,0
	rows	am_sub,M_SUB,0
	rows	am_invert,M_INVERT,0
	rows	am_multiply,M_MULTIPLY,0
	rows	am_opaque32,M_OPAQUE,1
	rows	am_alpha32,M_ALPHA,1
	rows	am_r_opaque,M_OPAQUE,0,1
	rows	am_r_alpha,M_ALPHA,0,1
	rows	am_r_add,M_ADD,0,1
	rows	am_r_sub,M_SUB,0,1
	rows	am_r_invert,M_INVERT,0,1
	rows	am_r_multiply,M_MULTIPLY,0,1

	/* (u32 *out, const u32 *in, int n): n pairs of 32-bit pixels to RGB565, 4 pairs at a time */
	.balignw 16,0x4e71
am_to_565:
	movem.l	4(%sp),%a0-%a1
	move.l	12(%sp),%d0
	lsr.l	#2,%d0
1:	amm	LOAD,AP(1),0,E(0)
	amm	LOAD,AP(1),0,E(1)
	amm	LOAD,AP(1),0,E(2)
	amm	LOAD,AP(1),0,E(3)
	am	PACK3216,E(0),E(0),E(1)
	am	PACK3216,E(2),E(2),E(3)
	amm	STORE,AP(0),E(0),0
	amm	STORE,AP(0),E(2),0
	subq.l	#1,%d0
	bne	1b
	rts

	/* (void *at, u32 pixels, int n): n * 32 bytes */
	.balignw 16,0x4e71
am_fill:
	move.l	4(%sp),%a0
	move.l	8(%sp),%d0
	move.l	12(%sp),%d1
	vperm	0x4567,0x4567,0,0,E(0)
1:	amm	STORE,AP(0),E(0),0
	amm	STORE,AP(0),E(0),0
	amm	STORE,AP(0),E(0),0
	amm	STORE,AP(0),E(0),0
	subq.l	#1,%d1
	bne	1b
	rts
