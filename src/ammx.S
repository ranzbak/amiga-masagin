/* The renderer's pixel loops in AMMX; in C they are resolve() of tools/bench/loops.c, bit for bit the same. The instruction
   macros are from Intrinsic Gravity's ammx.S. No assembler of ours knows the instructions as the core has them, so they are words here:
   am OP,a,b,d is "OP a,b,d". A register is a number: 0-7 D0-D7, 8-31 E0-E23. ('|' starts a comment for this assembler: + stands for or.) */
#define E(n) (8+(n))
#define LOAD   0x01
#define STORE  0x04
#define PAND   0x08
#define POR    0x09
#define PEOR   0x0a
#define PADDW  0x11
#define PSUBW  0x13                             /* d = b - a */
#define PMULL  0x1b                             /* a b, the low word */
#define PMUL88 0x18                             /* a b >> 8 */
#define PMULH  0x1a                             /* a b >> 16 */
#define PSUBUSB 0x16
#define PMINSW 0x31
#define PMINUB 0x32
#define PMAXSW 0x35
#define LSLQ   0x38
#define LSRQ   0x39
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
	.globl	am_opaque, am_alpha, am_add, am_sub, am_invert, am_multiply, am_r_opaque, am_r_alpha, am_r_add, am_r_sub, am_r_invert, am_r_multiply, am_fill
	.equ	M_OPAQUE,0
	.equ	M_ALPHA,1
	.equ	M_ADD,2
	.equ	M_SUB,3
	.equ	M_INVERT,4
	.equ	M_MULTIPLY,5
	.equ	CELLS,648*2                     /* bytes from a row to the next: cells, marks */
	.equ	MARKS,162

/* void am_...(const Rows *): rows of a shape in a band.
   a0 pixels, a1 cells, a2 marks: one block of 4 pixels further in all three; a5 the mark behind the last, set so that a search ends there;
   a4, a6: from there to the next row's first. d2: the sum where a run begins, d7 rows.
   A pixel's red and blue lie in one word, 5 bits each with 5 bits of room below: r << 10 + b; its green is alone, where it lies.
   E0 zero, E1 to E9 constants, E2 the shape's alpha, E10 and E11 the colour as two such words (to multiply: E10 to E12), E14 as it is;
   E15 the sum of the cells so far, in the first word; E16 how much is covered, E18 and E19 what was there, E23 the pixels made; the others
   are free. With shade the colour changes along the row: E10 to E12 are red, green and blue of the next four pixels, 8.8 (red: half of it),
   E13, E14 and STEP3 what four pixels add; at (sp) the same at the left end of the row, and what a row adds; d6, d7: how far down they go.
   A result can be used two clocks after its instruction, and stored after five: the order below is for that */
#define ONE  E(9)                               /* shifts take their number modulo 64: this one, */
#define BY32 E(7)                               /* 0x7e0, */
#define BY16 0                                  /* and in D0, D4 */
#define BY48 4

	.macro	two op,a,b,d                    /* red and blue: \a etc., green: the next register */
	am	\op,\a,\b,\d
	am	\op,\a+1,\b+1,\d+1
	.endm
	.macro	four mode,shade                 /* + 4: with shade there is no register left for it */
	.if	\shade && \mode != M_OPAQUE
	ami	PADDW,4,E(16),E(16)
	.else
	am	PADDW,E(3),E(16),E(16)
	.endif
	.endm
/* what the pixels are to become, less what they are: E21, E22. sr: the colour's registers */
	.macro	first mode,n,sr
	.if	\mode == M_MULTIPLY
	.if	\n == 0
	am	PMUL88,\sr,E(19),E(21)
	am	PMUL88,\sr+1,E(18),E(22)
	.else
	am	PMUL88,\sr+2,E(19),E(23)
	am	PAND,E(5),E(21),E(21)
	am	PAND,E(7),E(22),E(22)
	am	PAND,E(8),E(23),E(23)
	am	PSUBW,E(19),E(21),E(21)
	am	PSUBW,E(18),E(22),E(22)
	am	PADDW,E(23),E(21),E(21)
	.endif
	.elseif	\mode == M_INVERT
	.if	\n == 0
	am	PSUBUSB,E(19),\sr,E(21)         /* a byte for each: down to 0 */
	am	PSUBW,E(18),\sr+1,E(22)
	.else
	am	PSUBW,E(19),E(21),E(21)
	am	PMAXSW,E(0),E(22),E(22)
	am	PSUBW,E(18),E(22),E(22)
	.endif
	.elseif	\mode != M_ADD && \mode != M_SUB
	.if	\n == 0
	am	PSUBW,E(19),\sr,E(21)
	.else
	am	PSUBW,E(18),\sr+1,E(22)
	.endif
	.endif
	.endm
	.macro	last mode,sr                    /* times E16; the pixels to E23 */
	.if	(\mode == M_ADD) + (\mode == M_SUB)
	am	PMUL88,E(16),\sr,E(21)
	am	PMUL88,E(16),\sr+1,E(22)
	two	PAND,E(6),E(21),E(21)
	.if	\mode == M_ADD
	am	PADDW,E(19),E(21),E(21)
	am	PADDW,E(18),E(22),E(22)
	am	PMINUB,E(6),E(21),E(21)
	am	PMINSW,E(7),E(22),E(22)
	.else
	am	PSUBUSB,E(21),E(19),E(21)
	am	PSUBW,E(22),E(18),E(22)
	am	PAND,E(5),E(21),E(23)
	am	PMAXSW,E(0),E(22),E(22)
	.endif
	.else
	am	PMUL88,E(16),E(21),E(21)
	am	PMUL88,E(16),E(22),E(22)
	am	PADDW,E(19),E(21),E(21)
	am	PADDW,E(18),E(22),E(22)
	two	PAND,E(6),E(21),E(21)
	.endif
	.if	\mode != M_SUB
	am	PAND,E(5),E(21),E(23)
	.endif
	am	PADDW,E(21),E(22),E(22)
	am	PADDW,E(23),E(22),E(23)         /* red once more: r << 11 */
	.endm
	.macro	split                           /* E18 */
	am	LSRQ,ONE,E(18),E(19)
	am	PAND,E(8),E(18),E(20)
	am	PAND,E(5),E(19),E(19)
	am	PAND,E(7),E(18),E(18)
	am	POR,E(20),E(19),E(19)
	.endm
	.macro	paint mode,shade                /* a block of a run */
	amm	LOAD,AI(0),0,E(18)
	split
	first	\mode,0,(E(10)+11*\shade)
	first	\mode,1,(E(10)+11*\shade)
	last	\mode,(E(10)+11*\shade)
	.endm
	.macro	step3 mode
	.if	\mode == M_OPAQUE
	am	PADDW,E(2),E(12),E(12)
	.else
	amd	PADDW,7,48,E(12),E(12)
	.endif
	.endm
/* The colour of the next four pixels, to E21 and E22. To multiply: E21 to E23, what to multiply with, the channel + 1, so that it comes to
   its place after the 8 bits that PMUL88 drops: times 8, green times 4 */
	.macro	hue mode,on=1                   /* on: and a block further */
	.if	\mode == M_MULTIPLY
	am	LSRQ,6,E(10),E(21)
	am	LSRQ,6,E(11),E(22)
	am	LSRQ,6,E(12),E(23)
	ami	PAND,0xf8,E(21),E(21)
	ami	PAND,0xfc,E(22),E(22)
	ami	PAND,0xf8,E(23),E(23)
	ami	PADDW,8,E(21),E(21)
	ami	PADDW,4,E(22),E(22)
	ami	PADDW,8,E(23),E(23)
	.else
	am	PAND,E(5),E(10),E(21)
	am	LSRQ,6,E(11),E(22)
	am	LSRQ,7,E(12),E(23)
	.endif
	.if	\on
	am	PADDW,E(13),E(10),E(10)
	.endif
	.if	\mode != M_MULTIPLY
	am	PAND,E(7),E(22),E(22)
	am	PAND,E(8),E(23),E(23)
	.endif
	.if	\on
	am	PADDW,E(14),E(11),E(11)
	.endif
	.if	\mode != M_MULTIPLY
	am	POR,E(23),E(21),E(21)
	.endif
	.if	\on
	step3	\mode
	.endif
	.endm
/* A run with shade, d1 blocks: d2 of them at a time. Most colours change so slowly that they are the same, as numbers of 5 or 6 bits, for many
   blocks: from the first pixel to the one behind the last, then between them, too. 3: all d2 are, 4: they may not be, 9: more of them */
	.macro	chunks
8:	move.l	%d1,%d2
	move.l	60(%sp),%d3
	beq	4f                              /* it changes too fast: all in one */
	cmp.l	%d3,%d1
	bcc	2f
	btst	#3,%d3                          /* 8, or no limit: no change along the row at all */
	beq	3f
	bra	4f
2:	move.l	%d3,%d2
	amd	PADDW,7,64,E(10),E(17)
	amd	PADDW,7,72,E(11),E(18)
	amd	PADDW,7,80,E(12),E(19)
	am	PEOR,E(17),E(10),E(17)
	am	PEOR,E(18),E(11),E(18)
	am	PEOR,E(19),E(12),E(19)
	am	POR,E(17),E(18),E(17)
	ami	PAND,0xfc00,E(19),E(19)
	ami	PAND,0xfc00,E(17),E(17)
	am	POR,E(17),E(19),E(17)
	vperm	0x0101,0x0101,E(17),E(17),3
	tst.w	%d3
	bne	4f
3:
	.endm
	.macro	jump                            /* the colour d2 blocks on, behind 3 */
	amd	PADDW,7,64,E(10),E(10)
	amd	PADDW,7,72,E(11),E(11)
	amd	PADDW,7,80,E(12),E(12)
	.endm
	.macro	hue_from step,i                 /* where it starts, from the Rows at a3; to the table at sp */
	move.l	44+4*\i(%a3),%d5
	splat	5,E(17)
	lsl.l	#2,%d5
	am	PMULL,E(18),E(17),E(17)
	splat	5,\step
	muls.l	%d3,%d5
	add.l	32+4*\i(%a3),%d5
	splat	5,E(19)
	am	PADDW,E(17),E(19),E(19)
	amd	STORE,7,8*\i,E(19),0
	move.l	56+4*\i(%a3),%d5
	splat	5,E(19)
	amd	STORE,7,24+8*\i,E(19),0
	.endm
	.macro	hue_row i
	amd	LOAD,7,8*\i,0,E(10+\i)
	amd	PADDW,7,24+8*\i,E(10+\i),E(17)
	amd	STORE,7,8*\i,E(17),0
	.endm
/* d1: blocks from a2 on up to the next mark. A long at any address costs as much as one at a multiple of 4 */
	.macro	search
	move.l	%a2,%a3
1:	move.l	(%a3)+,%d5
	beq	1b
	bfffo	%d5{#0:#32},%d5
	move.l	%a3,%d1
	lsr.l	#3,%d5
	sub.l	%a2,%d1
	subq.l	#4,%d1
	add.l	%d5,%d1
	.endm

/* d3: not 0 if the block at a2 is marked, or the one behind it: a run of one block takes longer than a mark. Where the row ends counts only at a2 */
	.macro	nextmark
	move.w	(%a2),%d3
	and.w	#0x301,%d3
	.endm
/* four pixels of a run with shade. store: the four before, while these are made */
	.macro	ramp4 store
	am	PAND,E(5),E(10),E(17)
	am	LSRQ,6,E(11),E(18)
	am	LSRQ,7,E(12),E(19)
	am	PADDW,E(13),E(10),E(10)
	.if	\store
	amm	STORE,AP(0),E(23),0
	.endif
	am	PAND,E(7),E(18),E(18)
	am	PAND,E(8),E(19),E(19)
	am	PADDW,E(17),E(17),E(17)
	am	PADDW,E(14),E(11),E(11)
	am	POR,E(18),E(19),E(18)
	am	PADDW,E(2),E(12),E(12)
	am	POR,E(17),E(18),E(23)
	.endm

	.macro	rows name,mode,shade=0
	.balignw 16,0x4e71
\name:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),%a3
	movem.l	(%a3),%a0-%a2                   /* the first row, from its left end */
	movem.l	12(%a3),%d3/%d4/%d7
	move.l	24(%a3),%d0
	move.l	28(%a3),%d1
	lea	(%a2,%d4.l),%a5
	lea	(%a0,%d3.l*8),%a0
	lea	(%a1,%d3.l*8),%a1
	add.l	%d3,%a2
	sub.l	%d3,%d4
	move.w	#MARKS,%a4
	sub.l	%d4,%a4
	lsl.l	#3,%d4
	move.w	#CELLS,%a6
	sub.l	%d4,%a6
	amw	0,E(0)
	amw	256,E(1)
	amw	4,E(3)
	amw	0x1f8,E(4)
	amw	0x7c00,E(5)
	amw	0x7c1f,E(6)
	amw	0x7e0,E(7)
	amw	31,E(8)
	amw	1,ONE
	.if	\shade
	lea	-88(%sp),%sp                    /* 0: red, green, blue; 24: a row adds; 48: STEP3; 56: rows; 60: see chunks; 64: 8 steps */
	move.l	%d7,56(%sp)
	.short	0xfe3c+(E(18)&16)*4, (E(18)&15)*256+LOAD, 0, 1, 2, 3
	hue_from	E(13),0
	hue_from	E(14),1
	hue_from	E(2),2
	amd	STORE,7,48,E(2),0
	.if	\mode == M_MULTIPLY
	moveq	#8,%d6
	.else
	am	LSRQ,ONE,E(13),E(13)            /* four times something: half of it is no less exact */
	moveq	#5,%d6
	moveq	#11,%d7
	.endif
	ami	PMULL,8,E(13),E(17)
	ami	PMULL,8,E(14),E(18)
	ami	PMULL,8,E(2),E(19)
	amd	STORE,7,64,E(17),0
	amd	STORE,7,72,E(18),0
	amd	STORE,7,80,E(19),0
	moveq	#0,%d5                          /* the fastest change */
	.irp	at,44,48,52
	move.l	\at(%a3),%d3
	bpl	1f
	neg.l	%d3
1:	or.l	%d3,%d5
	.endr
	moveq	#8,%d3
	cmp.l	#63,%d5
	bls	1f
	moveq	#0,%d3
1:	tst.l	%d5
	bne	1f
	move.l	#0x7ffffff0,%d3
1:	move.l	%d3,60(%sp)
	.else
	splat	0,E(14)
	am	LSRQ,ONE,E(14),E(10)
	am	PAND,E(8),E(14),E(12)
	am	PAND,E(7),E(14),E(11)
	am	PAND,E(5),E(10),E(10)
	.if	\mode == M_MULTIPLY            /* see hue */
	moveq	#7,%d5
	am	LSRQ,5,E(10),E(10)
	moveq	#3,%d5
	am	LSRQ,5,E(11),E(11)
	am	LSLQ,5,E(12),E(12)
	ami	PADDW,8,E(10),E(10)
	ami	PADDW,4,E(11),E(11)
	ami	PADDW,8,E(12),E(12)
	.else
	am	POR,E(12),E(10),E(10)
	.endif
	.endif
	.if	\mode != M_OPAQUE
	splat	1,E(2)
	.endif
	moveq	#16,%d0
	moveq	#48,%d4
.Lrow\@:
	move.b	#2,(%a5)
	.if	\shade
	hue_row	0
	hue_row	1
	hue_row	2
	.if	\mode != M_MULTIPLY
	am	LSRQ,ONE,E(10),E(10)
	.endif
	.endif
	am	POR,E(0),E(0),E(15)
	nextmark
	moveq	#0,%d2
	or.w	%d2,%d3
	bne	.Lcheck\@
	search
.Lgap\@:                                        /* nothing there */
	lea	(%a0,%d1.l*8),%a0
	lea	(%a1,%d1.l*8),%a1
	add.l	%d1,%a2
	.if	\shade
	cmp.l	%a2,%a5
	beq	.Lrowend\@
	splat	1,E(17)
	am	PMULL,E(17),E(13),E(18)
	am	PMULL,E(17),E(14),E(19)
	am	PADDW,E(18),E(10),E(10)
	.if	\mode == M_OPAQUE
	am	PMULL,E(17),E(2),E(20)
	.else
	amd	PMULL,7,48,E(17),E(20)
	.endif
	am	PADDW,E(19),E(11),E(11)
	am	PADDW,E(20),E(12),E(12)
	bra	.Lmarked\@
	.endif
.Lcheck\@:
	cmp.l	%a2,%a5
	beq	.Lrowend\@
.Lmarked\@:                                     /* a block with a mark: each cell and all before it */
	amm	PADDW,AI(1),E(15),E(16)
	clr.b	(%a2)+
	.if	\shade
	hue	\mode
	.endif
	am	LSRQ,BY16,E(16),E(17)
	amm	LOAD,AI(0),0,E(18)
	am	PADDW,E(17),E(16),E(16)
	am	LSRQ,ONE,E(18),E(19)
	am	LSRQ,BY32,E(16),E(17)
	am	PAND,E(8),E(18),E(20)
	am	PADDW,E(17),E(16),E(16)
	am	PAND,E(5),E(19),E(19)
	am	PAND,E(7),E(18),E(18)
	am	LSLQ,BY48,E(16),E(15)
	am	PSUBW,E(16),E(0),E(17)
	am	POR,E(20),E(19),E(19)
	am	PMAXSW,E(16),E(17),E(16)
	first	\mode,0,(E(10)+11*\shade)
	am	PMINSW,E(1),E(16),E(16)
	first	\mode,1,(E(10)+11*\shade)
	.if	\mode != M_OPAQUE
	am	PMUL88,E(2),E(16),E(16)
	.endif
	four	\mode,\shade
	amm	STORE,AP(1),E(0),0
	am	PAND,E(4),E(16),E(16)
	last	\mode,(E(10)+11*\shade)
	nextmark
	or.w	(%a1),%d3                       /* the edge went on into the next one */
	amm	STORE,AP(0),E(23),0
	bne	.Lcheck\@
	vperm	0x0101,0x0101,E(15),E(15),2     /* a run begins */
	search
	addq.w	#3,%d2                          /* covered less than 4 / 256 is nothing */
	cmp.w	#6,%d2
	bls	.Lgap\@
	.if	\mode == M_OPAQUE
	add.w	#248,%d2
	cmp.w	#502,%d2
	bls	5f
	lea	(%a1,%d1.l*8),%a1
	add.l	%d1,%a2
                                                /* all of it */
	.if	\shade
	chunks
	sub.l	%d2,%d1
	hue	\mode,0
	am	PAND,E(5),E(21),E(23)
	am	PADDW,E(21),E(22),E(22)
	am	PADDW,E(23),E(22),E(23)
1:	amm	STORE,AP(0),E(23),0
	subq.l	#1,%d2
	bne	1b
	jump
	tst.l	%d1
	bne	8b
	bra	.Lcheck\@
4:	sub.l	%d2,%d1
	ramp4	0
	subq.l	#1,%d2
	beq	2f
1:	ramp4	1
	subq.l	#1,%d2
	bne	1b
2:	amm	STORE,AP(0),E(23),0
	tst.l	%d1
	bne	8b
	bra	.Lcheck\@
	.else
4:	amm	STORE,AP(0),E(14),0
	subq.l	#1,%d1
	bne	4b
	bra	.Lcheck\@
	.endif
5:
	.endif
	lea	(%a1,%d1.l*8),%a1
	add.l	%d1,%a2
	vperm	0x0101,0x0101,E(15),E(15),E(16)
	am	PSUBW,E(16),E(0),E(17)
	am	PMAXSW,E(16),E(17),E(16)
	am	PMINSW,E(1),E(16),E(16)
	.if	\mode != M_OPAQUE
	am	PMUL88,E(2),E(16),E(16)
	.endif
	four	\mode,\shade
	am	PAND,E(4),E(16),E(16)
	.if	\shade
	.if	\mode == M_OPAQUE
	move.l	%d1,%d2                         /* seldom */
	moveq	#0,%d1
	.else
	chunks
	sub.l	%d2,%d1
6:	movem.l	(%a0),%d3/%d5                   /* what became of the last pixels is kept */
	hue	\mode,0
	paint	\mode,\shade
7:	amm	STORE,AP(0),E(23),0
	subq.l	#1,%d2
	beq	5f
	cmp.l	(%a0),%d3
	bne	6b
	cmp.l	4(%a0),%d5
	beq	7b
	bra	6b
5:	jump
	tst.l	%d1
	bne	8b
	bra	.Lcheck\@
4:	sub.l	%d2,%d1
	.endif
5:	hue	\mode
	paint	\mode,\shade
	amm	STORE,AP(0),E(23),0
	subq.l	#1,%d2
	bne	5b
	.if	\mode != M_OPAQUE
	tst.l	%d1
	bne	8b
	.endif
	bra	.Lcheck\@
	.else
6:	movem.l	(%a0),%d3/%d5                   /* what became of the last pixels is kept */
	paint	\mode,\shade
7:	amm	STORE,AP(0),E(23),0
	subq.l	#1,%d1
	beq	.Lcheck\@
	cmp.l	(%a0),%d3
	bne	6b
	cmp.l	4(%a0),%d5
	beq	7b
	bra	6b
	.endif
.Lrowend\@:
	clr.b	(%a5)
	add.l	%a4,%a2
	lea	MARKS(%a5),%a5
	lea	-16(%a0,%a6.l),%a0              /* 1280 bytes a row, not CELLS */
	add.l	%a6,%a1
	.if	\shade
	subq.l	#1,56(%sp)
	bne	.Lrow\@
	lea	88(%sp),%sp
	.else
	subq.l	#1,%d7
	bne	.Lrow\@
	.endif
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
	.endm

	rows	am_opaque,M_OPAQUE
	rows	am_alpha,M_ALPHA
	rows	am_add,M_ADD
	rows	am_sub,M_SUB
	rows	am_invert,M_INVERT
	rows	am_multiply,M_MULTIPLY
	rows	am_r_opaque,M_OPAQUE,1
	rows	am_r_alpha,M_ALPHA,1
	rows	am_r_add,M_ADD,1
	rows	am_r_sub,M_SUB,1
	rows	am_r_invert,M_INVERT,1
	rows	am_r_multiply,M_MULTIPLY,1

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
