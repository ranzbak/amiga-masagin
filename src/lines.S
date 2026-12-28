/* The edges of a shape in one band: edges_in() of src/draw.c in plain 68k, for what GCC makes of it waits half of its time: an address
   can be used five clocks after its number is made. So where it goes two crossings are under way at once.
   void edges_N(Edge *edge, u16 *head, s16 *cells, u8 *marks, int lines, int far, int weight): lines of the band, N a row; a line weighs
   256 / N, in edges_half and edges_quarter 64; edges_hard: weight, all of it in one pixel. far: x where the picture ends.
   a0 cells, a1 marks, a2 the edge, a3 the next one, a4 the next band's list, a5 edge; d0 x, d1 what it moves by, d7 lines; a6 dx */
	.equ	ROW,656<<16                     /* the cells of a row, on x */
	.text
	/* a crossing at d2, d3 lines of the row together; a line weighs 256 >> ws */
	.macro	some	ws,up
	move.w	%d2,%d5
	swap	%d2
	lsr.w	#8,%d5
	mulu.w	%d3,%d5
	move.w	%d2,%d4
	lsl.w	#8-(\ws),%d3
	lsr.w	#2,%d4
	.if	(\ws)
	lsr.w	#\ws,%d5
	.endif
	move.b	#1,(%a1,%d4.w)
	.if	\up
	sub.w	%d5,2(%a0,%d2.w*2)
	sub.w	%d5,%d3
	sub.w	%d3,(%a0,%d2.w*2)
	.else
	add.w	%d5,2(%a0,%d2.w*2)
	sub.w	%d5,%d3
	add.w	%d3,(%a0,%d2.w*2)
	.endif
	.endm
	/* a crossing at d0 that weighs 256 >> k; then d0 moves by \by */
	.macro	one	k,up,by
	move.l	%d0,%d2
	move.w	%d0,%d6
	add.l	\by,%d0
	swap	%d2
	lsr.w	#8,%d6
	.if	(\k)
	lsr.w	#(\k),%d6
	.endif
	move.w	%d2,%d4
	lsr.w	#2,%d4
	fold	2,%a0,%d2,%d6,\up
	.if	\up
	sub.w	#256>>(\k),%d6
	.else
	neg.w	%d6
	add.w	#256>>(\k),%d6
	.endif
	move.b	#1,(%a1,%d4.w)
	add.w	%d6,(%a0,%d2.w*2)
	.endm
	.macro	fold	at,an,ix,dn,up
	.if	\up
	sub.w	\dn,\at(\an,\ix\().w*2)
	.else
	add.w	\dn,\at(\an,\ix\().w*2)
	.endif
	.endm
	/* two of them */
	.macro	pair	k,up,by
	move.l	%d0,%d2
	move.w	%d0,%d3
	add.l	\by,%d0
	swap	%d2
	lsr.w	#8,%d3
	move.l	%d0,%d5
	move.w	%d0,%d6
	add.l	\by,%d0
	.if	(\k)
	lsr.w	#(\k),%d3
	.endif
	swap	%d5
	move.w	%d2,%d4
	lsr.w	#8,%d6
	lsr.w	#2,%d4
	.if	(\k)
	lsr.w	#(\k),%d6
	.endif
	fold	2,%a0,%d2,%d3,\up
	.if	\up
	sub.w	#256>>(\k),%d3
	.else
	neg.w	%d3
	add.w	#256>>(\k),%d3
	.endif
	add.w	%d3,(%a0,%d2.w*2)
	move.w	%d5,%d2
	fold	2,%a0,%d5,%d6,\up
	lsr.w	#2,%d2
	.if	\up
	sub.w	#256>>(\k),%d6
	.else
	neg.w	%d6
	add.w	#256>>(\k),%d6
	.endif
	move.b	#1,(%a1,%d4.w)
	add.w	%d6,(%a0,%d5.w*2)
	move.b	#1,(%a1,%d2.w)
	.endm

	/* hard: d3 for all of the pixel */
	.macro	whole
	move.l	%d0,%d2
	add.l	%d1,%d0
	swap	%d2
	move.w	%d2,%d4
	add.w	%d3,(%a0,%d2.w*2)
	lsr.w	#2,%d4
	move.b	#1,(%a1,%d4.w)
	.endm
	.macro	wholes
	move.l	%d0,%d2
	add.l	%d1,%d0
	swap	%d2
	move.l	%d0,%d5
	add.l	%d1,%d0
	swap	%d5
	move.w	%d2,%d4
	move.w	%d5,%d6
	lsr.w	#2,%d4
	lsr.w	#2,%d6
	add.w	%d3,(%a0,%d2.w*2)
	add.w	%d3,(%a0,%d5.w*2)
	move.b	#1,(%a1,%d4.w)
	move.b	#1,(%a1,%d6.w)
	.endm

	/* d7 lines from x on, 256 >> less << ls together; d3: those of a row that begins above the band or the edge */
	.macro	body	ls,k,up,less
	.if	\ls
	tst.w	%d3
	beq	3f
	cmp.w	%d7,%d3
	ble	1f
	move.w	%d7,%d3
1:	sub.w	%d3,%d7
	.if	\k < \ls
	move.l	%d3,%d6
	addq.l	#1<<\ls,%d6
	move.l	%d0,%d2
	muls.l	%d1,%d6
	some	(\ls+\less),\up
	asr.l	#1,%d6
	add.l	%d6,%d0
	.else
1:	one	(\k+\less),\up,%d1
	subq.w	#1,%d3
	bne	1b
	.endif
	add.l	#ROW,%d0
3:
	.endif
	.if	\k == 0                         /* two rows at a time */
	move.l	%d1,%a6
	.if	\ls
	lsl.l	#\ls,%d1
	.endif
	add.l	#ROW,%d1
	subq.w	#2<<\ls,%d7
	bmi	5f
4:	pair	\less,\up,%d1
	subq.w	#2<<\ls,%d7
	bpl	4b
5:	btst	#\ls,%d7
	beq	6f
	one	\less,\up,%d1
6:
	.else
	.if	\k < \ls
	sub.l	%d1,%d0
	move.l	%d1,%a6
	add.l	%d1,%d1
	.endif
	subq.w	#1<<\ls,%d7
	bmi	5f
4:	pair	(\k+\less),\up,%d1
	.if	\k == 2
	pair	(\k+\less),\up,%d1
	.endif
	add.l	#ROW,%d0
	subq.w	#1<<\ls,%d7
	bpl	4b
5:
	.if	\k < \ls
	add.l	%a6,%d0
	.endif
	.endif
	.if	\ls                             /* and the lines of the last row */
	moveq	#(1<<\ls)-1,%d3
	and.w	%d7,%d3
	beq	9f
	.if	\k < \ls
	moveq	#1<<\ls,%d6
	move.l	%a6,%d2
	sub.l	%d3,%d6
	muls.l	%d6,%d2
	asr.l	#1,%d2
	neg.l	%d2
	add.l	%d0,%d2
	some	(\ls+\less),\up
	.else
7:	one	(\k+\less),\up,%d1
	subq.w	#1,%d3
	bne	7b
	.endif
	.endif
	bra	9f
	.endm

	.macro	edges	name,ls,less=0,hard=0
	.globl	\name
	.balignw 16,0x4e71
\name:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	movem.l	48(%sp),%d0/%d1/%d2/%d3
	move.l	%d0,%a5
	move.l	%d1,%a4
	move.l	%d2,%a0
	move.l	%d3,%a1
	move.l	64(%sp),%d6
	move.l	%d6,%d5
	.if	\ls
	lsr.l	#\ls,%d5
	.endif
	mulu.l	#ROW,%d5
	move.l	%d5,-(%sp)                      /* the band's rows, on x */
	move.w	%d6,-(%sp)                      /* and lines */
	subq.l	#6,%sp                          /* 0: room for an x that nobody wants; 80: far, 84: weight */
	moveq	#0,%d4
	move.w	(%a4),%d4
	beq	.Lend\@
	clr.w	(%a4)+
	lsl.l	#4,%d4
	lea	(%a5,%d4.l),%a3
.Lnext\@:
	move.l	%a3,%a2
	moveq	#0,%d3
	move.w	8(%a2),%d3
	move.l	12(%a2),%d4
	move.w	10(%a2),%d7
	moveq	#15,%d6
	and.l	%d4,%d6
	sub.l	%d6,%d4
	lea	(%a5,%d4.l),%a3
	move.w	%d7,%d5
	movem.l	(%a2),%d0-%d1
	sub.w	%d3,%d5
	ble	.Lfree\@
	move.w	%d3,%d7                         /* it goes on: to the next band's list */
	moveq	#0,%d2
	move.w	(%a4),%d2
	move.w	%d5,10(%a2)
	move.l	%a2,%d4
	lsl.l	#4,%d2
	sub.l	%a5,%d4
	or.l	%d6,%d2
	lsr.l	#4,%d4
	move.w	6(%sp),8(%a2)
	move.l	%d2,12(%a2)
	move.w	%d4,(%a4)
.Lgo\@:
	cmp.w	#6,%d6
	bcc	.Lside\@
	.if	\ls
	and.w	#(1<<\ls)-1,%d3
	.endif
.Lkind\@:
	.if	\hard
	move.l	84(%sp),%d3
	add.l	#ROW,%d1
	btst	#0,%d6
	beq	1f
	neg.w	%d3
1:	subq.w	#2,%d7
	bmi	5f
4:	wholes
	subq.w	#2,%d7
	bpl	4b
5:	btst	#0,%d7
	beq	9f
	whole
	.else
	lsr.w	#1,%d6
	bcs	.Lup\@
	.if	\ls
	bne	2f
	.endif
	body	\ls,0,0,\less
	.if	\ls == 2
2:	subq.w	#1,%d6
	bne	2f
	body	2,1,0,\less
	.endif
	.if	\ls
2:	body	\ls,\ls,0,\less
	.endif
.Lup\@:
	.if	\ls
	tst.w	%d6
	bne	2f
	.endif
	body	\ls,0,1,\less
	.if	\ls == 2
2:	subq.w	#1,%d6
	bne	2f
	body	2,1,1,\less
	.endif
	.if	\ls
2:	body	\ls,\ls,1,\less
	.endif
	.endif
	.balignw 16,0x4e71
9:	sub.l	8(%sp),%d0
	move.l	%d0,(%a2)
.Ldone\@:
	cmp.l	%a3,%a5
	bne	.Lnext\@
.Lend\@:
	lea	12(%sp),%sp
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
.Lfree\@:                               /* edge[0].next: the free ones */
	move.l	%a2,%d4
	move.l	12(%a5),12(%a2)
	sub.l	%a5,%d4
	move.l	%d4,12(%a5)
	bra	.Lgo\@
	/* it may go over a side: d2 the x behind it, d5 the last one, d4 its row */
.Lside\@:
	move.w	6(%sp),%d4
	ext.l	%d7
	sub.w	%d3,%d4
	move.l	%d1,%d2
	.if	\ls
	lsr.w	#\ls,%d4
	.endif
	muls.l	%d7,%d2
	mulu.w	#656,%d4
	add.l	%d0,%d2
	swap	%d4                             /* its row, on x */
	move.l	%d2,%d5
	clr.w	%d4
	move.l	%d2,(%a2)
	sub.l	%d1,%d5
	move.l	%sp,%a2
	.if	\ls
	and.w	#(1<<\ls)-1,%d3
	.endif
	and.w	#1,%d6
	move.l	80(%sp),%d2
	cmp.l	%d2,%d0
	blt	1f
	cmp.l	%d2,%d5
	bge	.Ldone\@                        /* all of it on the right */
	bra	.Lclamp\@
1:	tst.l	%d0
	ble	2f
	tst.l	%d5
	blt	.Lclamp\@
	cmp.l	%d2,%d5
	bge	.Lclamp\@
	bra	3f
2:	tst.l	%d5
	bgt	4f
	moveq	#0,%d0                          /* all of it on the left: only by its rows */
	moveq	#0,%d1
	bra	3f
4:	tst.l	%d0
	bne	.Lclamp\@
	cmp.l	%d2,%d5
	bge	.Lclamp\@
3:	/* on the screen: as if it were of another kind */
	.if	\ls
	move.l	%d1,%d5
	bpl	1f
	neg.l	%d5
1:	lsl.l	#\ls,%d5
	cmp.l	#1<<15,%d5
	bls	1f
	.if	\ls == 2
	cmp.l	#1<<16,%d5
	bls	2f
	.endif
	addq.w	#2*\ls,%d6
	bra	5f
2:	addq.w	#2,%d6
1:	moveq	#1<<\ls,%d5
	tst.w	%d3
	beq	1f
	move.w	%d3,%d5
	cmp.w	%d7,%d5
	ble	1f
	move.w	%d7,%d5
1:	subq.l	#1,%d5
	muls.l	%d1,%d5
	asr.l	#1,%d5
	add.l	%d5,%d0
5:
	.endif
	add.l	%d4,%d0
	bra	.Lkind\@
	/* line by line; d3: how many more in this row, or what a hard one weighs */
.Lclamp\@:
	swap	%d4
	lea	(%a0,%d4.w*2),%a2
	lsr.w	#2,%d4
	lea	(%a1,%d4.w),%a6
	.if	\hard
	move.l	84(%sp),%d3
	tst.w	%d6
	beq	1f
	neg.w	%d3
	.elseif	\ls
	tst.w	%d3
	bne	1f
	moveq	#1<<\ls,%d3
	.endif
1:	move.l	%d0,%d2
	bpl	2f
	moveq	#0,%d2
2:	cmp.l	80(%sp),%d2
	ble	2f
	move.l	80(%sp),%d2
2:	add.l	%d1,%d0
	.if	\hard == 0
	move.w	%d2,%d5
	lsr.w	#8,%d5
	.if	\ls+\less
	lsr.w	#(\ls+\less),%d5
	.endif
	.endif
	swap	%d2
	move.w	%d2,%d4
	lsr.w	#2,%d4
	move.b	#1,(%a6,%d4.w)
	.if	\hard
	add.w	%d3,(%a2,%d2.w*2)
	.else
	tst.w	%d6
	bne	3f
	add.w	%d5,2(%a2,%d2.w*2)
	neg.w	%d5
	add.w	#256>>(\ls+\less),%d5
	bra	4f
3:	sub.w	%d5,2(%a2,%d2.w*2)
	sub.w	#256>>(\ls+\less),%d5
4:	add.w	%d5,(%a2,%d2.w*2)
	.endif
	.if	\ls
	subq.w	#1,%d3
	bne	5f
	moveq	#1<<\ls,%d3
	.endif
	lea	656*2(%a2),%a2
	lea	164(%a6),%a6
5:	subq.w	#1,%d7
	bne	1b
	bra	.Ldone\@
	.endm

	edges	edges_4,2
	edges	edges_2,1
	edges	edges_1,0
	edges	edges_half,1,1
	edges	edges_quarter,0,2
	edges	edges_hard,0,0,1

	/* ring_in() of src/draw.c. void ring_N(const Pt *p, int n, Edge *edge, u16 *head, int lines, int far, int band, int hard): the edges of a
	   ring, hung in the lists of the bands where they begin; N sample lines a row, 1 << band a band, lines in the picture.
	   a0 the points; a1 x, a2 y, a3 line of the new one; d0 to d2 the same of the edge's upper end; d6 its lines, d3 which way it goes, d7 its x
	   on line d2, d4 what that moves by; a4 head, a5 edge */
	.macro	rings	name,ls,hard=0
	.globl	\name
	.balignw 16,0x4e71
\name:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	moveq	#1,%d1
	move.l	72(%sp),%d0
	lsl.l	%d0,%d1
	subq.l	#1,%d1
	move.l	%d1,-(%sp)                      /* 0: lines of a band - 1; 56: the points' end, 68: lines, 72: far, 76: band, 80: hard */
	move.l	52(%sp),%a0
	move.l	56(%sp),%d0
	move.l	60(%sp),%a5
	move.l	64(%sp),%a4
	lea	(%a0,%d0.l*8),%a6
	move.l	%a6,56(%sp)
	moveq	#(16>>\ls)-1,%d2
	move.l	-8(%a6),%a1
	move.l	-4(%a6),%a2
	add.l	%a2,%d2
	asr.l	#5-\ls,%d2
	move.l	%d2,%a3
.Lpoint\@:
	move.l	(%a0)+,%d0
	move.l	(%a0)+,%d1
	moveq	#(16>>\ls)-1,%d2
	add.l	%d1,%d2
	asr.l	#5-\ls,%d2
	cmp.l	%a3,%d2
	beq	.Lflat\@
	exg	%d0,%a1
	exg	%d1,%a2
	exg	%d2,%a3
	tst.l	%d0
	ble	.Lleft\@
1:	move.l	%d0,%d4
	move.l	%d1,%d5
	sub.l	%a1,%d4
	move.l	%a3,%d6
	sub.l	%a2,%d5                         /* its height */
	moveq	#0,%d3
	lsl.l	#8,%d4
	sub.l	%d2,%d6
	bpl	2f
	neg.l	%d6
	moveq	#1,%d3
	move.l	%a1,%d0
	move.l	%a2,%d1
	move.l	%a3,%d2
2:	lsl.l	#3,%d4                          /* its width, 16.16 */
	move.l	%d6,%d7
	tst.l	%d2
	bmi	.Labove\@
	add.l	%d2,%d7
	cmp.l	68(%sp),%d7
	bgt	.Lbelow\@
3:	move.l	%d2,%d7
	lsl.l	#5-\ls,%d7
	add.l	#16>>\ls,%d7
	sub.l	%d1,%d7                         /* from its end to the middle of the first line */
	cmp.l	#32,%d6
	bge	.Ltall\@
	divs.l	%d5,%d4
	muls.l	%d4,%d7
	lsl.l	#5-\ls,%d4
4:	lsl.l	#8,%d0
	move.l	%d6,%d5
	lsl.l	#3,%d0
	subq.l	#1,%d5
	add.l	%d0,%d7
	.if	\hard
	move.l	80(%sp),%d0
	tst.w	%d3
	beq	5f
	neg.l	%d0
	add.l	#0x10000,%d0
5:	add.l	%d0,%d7
	.endif
	tst.l	%d5
	beq	.Lone\@
	muls.l	%d4,%d5
	add.l	%d7,%d5                         /* x on its last line */
	cmp.l	72(%sp),%d7
	bcc	.Lside\@
	cmp.l	72(%sp),%d5
	bcc	.Lside\@
	.if	\ls                             /* kind() and middle() */
	move.l	%d4,%d5
	bpl	5f
	neg.l	%d5
5:	lsl.l	#\ls,%d5
	cmp.l	#1<<15,%d5
	bhi	.Lwide\@
.Lmiddle\@:
	move.l	%d2,%d5
	neg.l	%d5
	and.l	#(1<<\ls)-1,%d5
	beq	5f
	cmp.l	%d6,%d5
	ble	6f
	move.l	%d6,%d5
	bra	6f
5:	moveq	#1<<\ls,%d5
6:	subq.l	#1,%d5
	muls.l	%d4,%d5
	asr.l	#1,%d5
	add.l	%d5,%d7
	.endif
.Lrow\@:
	move.l	%d2,%d5
	and.l	(%sp),%d5
	.if	\ls
	lsr.l	#\ls,%d5
	.endif
	mulu.l	#ROW,%d5
	add.l	%d5,%d7
.Lstore\@:
	move.l	12(%a5),%a6                     /* a free one */
	move.l	(%sp),%d0
	move.l	%d2,%d5
	add.l	%a5,%a6
	and.l	%d0,%d5
	move.l	76(%sp),%d1
	sub.l	%d5,%d0
	move.l	12(%a6),12(%a5)
	addq.l	#1,%d0
	lsr.l	%d1,%d2
	swap	%d0
	moveq	#0,%d5
	move.w	%d6,%d0
	move.w	(%a4,%d2.l*2),%d5
	move.l	%d7,(%a6)
	lsl.l	#4,%d5
	move.l	%d4,4(%a6)
	or.l	%d3,%d5
	move.l	%d0,8(%a6)
	move.l	%d5,12(%a6)
	sub.l	%a5,%a6
	move.l	%a6,%d0
	lsr.l	#4,%d0
	move.w	%d0,(%a4,%d2.l*2)
.Lnext\@:
	cmp.l	56(%sp),%a0
	bne	.Lpoint\@
.Lend\@:
	addq.l	#4,%sp
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
.Lflat\@:                               /* between two lines */
	move.l	%d0,%a1
	move.l	%d1,%a2
	cmp.l	56(%sp),%a0
	bne	.Lpoint\@
	bra	.Lend\@
.Lleft\@:
	tst.l	%a1
	bgt	1b
	bra	.Lnext\@
.Labove\@:                              /* d7: its lines */
	add.l	%d2,%d6
	ble	.Lnext\@
	moveq	#0,%d2
	move.l	%d6,%d7
	cmp.l	68(%sp),%d7
	ble	3b
.Lbelow\@:
	move.l	68(%sp),%d6
	sub.l	%d2,%d6
	bgt	3b
	bra	.Lnext\@
.Lone\@:                                /* a single line */
	moveq	#0,%d4
	move.l	%d7,%d5
	cmp.l	72(%sp),%d7
	bcs	.Lrow\@
.Lside\@:                               /* it goes over a side */
	cmp.l	72(%sp),%d7
	blt	5f
	cmp.l	72(%sp),%d5
	bge	.Lnext\@
5:	addq.l	#6,%d3
	bra	.Lstore\@
	.if	\ls
.Lwide\@:
	.if	\ls == 2
	addq.l	#2,%d3
	cmp.l	#1<<16,%d5
	bls	.Lmiddle\@
	addq.l	#2,%d3
	.else
	addq.l	#2*\ls,%d3
	.endif
	bra	.Lrow\@
	.endif
.Ltall\@:                               /* with what the division leaves */
	move.l	%d3,-(%sp)
	move.l	%d7,%a6
	divsl.l	%d5,%d3:%d4
	and.l	#(32>>\ls)-1,%d7
	move.l	%d3,%d1
	muls.l	%d7,%d3
	lsl.l	#5-\ls,%d1
	muls.l	%d4,%d7
	divs.l	%d5,%d1
	lsl.l	#5-\ls,%d4
	divs.l	%d5,%d3
	add.l	%d1,%d4
	add.l	%d3,%d7
	move.l	%a6,%d5
	asr.l	#5-\ls,%d5
	muls.l	%d4,%d5
	move.l	(%sp)+,%d3
	add.l	%d5,%d7
	bra	4b
	.endm

	rings	ring_1,0
	rings	ring_2,1
	rings	ring_4,2
	rings	ring_hard,0,1

	/* move_whole() and move_tilted() of src/play.c: the points of a ring times m, the box made larger, and how much y goes up and down in all.
	   int move_whole(Pt *out, const s16 *p, int n, const int *m, int shift, int *box): all of them, gives that sum.
	   int move_tilted(Pt *out, const s16 *p, int n, const f32 *m, int *box): only up to the first that is not inside of all planes, gives how many,
	   and the sum in box[4]. a2 to a5 the box, d6 the last y, d7 the sum */
	.equ	GUARD,128000
	.macro	enlarge	x,y,bad
	cmp.l	%a2,\x
	blt	3f
4:	cmp.l	%a3,\x
	bgt	5f
6:	cmp.l	%a4,\y
	blt	7f
8:	cmp.l	%a5,\y
	bgt	9f
1:	sub.l	\y,%d6
	bpl	2f
	neg.l	%d6
2:	add.l	%d6,%d7
	move.l	\y,%d6
	.subsection 1
3:	limit	ble,-GUARD,\x,\bad
	move.l	\x,%a2
	bra	4b
5:	limit	bge,GUARD,\x,\bad
	move.l	\x,%a3
	bra	6b
7:	limit	ble,-GUARD,\y,\bad
	move.l	\y,%a4
	bra	8b
9:	limit	bge,GUARD,\y,\bad
	move.l	\y,%a5
	bra	1b
	.subsection 0
	.endm
	.macro	limit	if,at,v,bad
	.ifnb	\bad
	cmp.l	#\at,\v
	\if	\bad
	.endif
	.endm
	/* the sum began at 0 instead of the last point; a0: the first one */
	.macro	close
	move.l	4(%a0),%d1
	sub.l	%d1,%d6
	bpl	1f
	neg.l	%d6
1:	add.l	%d6,%d7
	tst.l	%d1
	bpl	1f
	neg.l	%d1
1:	sub.l	%d1,%d7
	.endm
	.globl	move_whole
	.balignw 16,0x4e71
move_whole:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),%a0
	move.l	52(%sp),%a1
	move.l	56(%sp),%d0
	move.l	60(%sp),%a6
	move.l	64(%sp),%d5
	move.l	68(%sp),%a2
	lea	(%a0,%d0.l*8),%a3
	move.l	%a3,-(%sp)                      /* the end */
	movem.l	(%a2),%a2-%a5
	moveq	#0,%d6
	moveq	#0,%d7
.Lwhole:
	move.w	(%a1)+,%d0
	move.w	(%a1)+,%d1
	ext.l	%d0
	ext.l	%d1
	move.l	%d0,%d2
	move.l	%d1,%d3
	muls.l	(%a6),%d2
	muls.l	4(%a6),%d3
	muls.l	12(%a6),%d0
	muls.l	16(%a6),%d1
	add.l	%d3,%d2
	add.l	8(%a6),%d2
	add.l	%d1,%d0
	add.l	20(%a6),%d0
	asr.l	%d5,%d2
	asr.l	%d5,%d0
	move.l	%d2,(%a0)+
	move.l	%d0,(%a0)+
	enlarge	%d2,%d0
	cmp.l	(%sp),%a0
	bne	.Lwhole
	addq.l	#4,%sp
	move.l	48(%sp),%a0
	close
	move.l	68(%sp),%a0
	move.l	%d7,%d0
	movem.l	%a2-%a5,(%a0)
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts

	/* half of a point: fp4 and fp0 x and y before the division, fp6 1 / w, 12(sp) w; the division is
	   under way while the last one is picked up from memory, or that would wait for the FPU. fmove.l to a data register takes 28 clocks, so whole numbers are added to
	   MAGIC, 3 << 22, and are the low bits of what is in memory then */
	.equ	MAGIC,0x4b400000
	.macro	begin_
	fmove.w	(%a1)+,%fp0
	fmove.w	(%a1)+,%fp1
	fsmove.s 24(%a6),%fp2
	fsmove.s 28(%a6),%fp3
	fsmove.s (%a6),%fp4
	fsmove.s 4(%a6),%fp5
	fsmul.x	%fp0,%fp2
	fsmul.x	%fp1,%fp3
	fsmul.x	%fp0,%fp4
	fsmul.x	%fp1,%fp5
	fsmul.s	12(%a6),%fp0
	fsmul.s	16(%a6),%fp1
	fsadd.x	%fp3,%fp2
	fsadd.x	%fp5,%fp4
	fsadd.x	%fp1,%fp0
	fmove.w	#1,%fp6
	fsadd.s	32(%a6),%fp2
	fsadd.s	8(%a6),%fp4
	fsadd.s	20(%a6),%fp0
	fmove.s	%fp2,12(%sp)
	fsdiv.x	%fp2,%fp6
	.endm
	.macro	pick_up
	move.l	4(%sp),%d2
	move.l	8(%sp),%d0
	sub.l	#MAGIC,%d2
	sub.l	#MAGIC,%d0
	move.l	%d2,(%a0)+
	move.l	%d0,(%a0)+
	enlarge	%d2,%d0,.Lout
	.endm
	.globl	move_tilted
	.balignw 16,0x4e71
move_tilted:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	fmovem.x %fp2-%fp7,-(%sp)               /* 72 */
	lea	-16(%sp),%sp                    /* 0: where the last one goes, 4 and 8: numbers on their way */
	move.l	136(%sp),%a0
	move.l	140(%sp),%a1
	move.l	144(%sp),%d0
	move.l	148(%sp),%a6
	move.l	152(%sp),%a2
	lea	-8(%a0,%d0.l*8),%a3
	move.l	%a3,(%sp)
	move.l	#MAGIC,4(%sp)
	fsmove.s 4(%sp),%fp7
	movem.l	(%a2),%a2-%a5
	moveq	#0,%d6
	moveq	#0,%d7
	begin_
	bra	.Lfirst
.Ltilted:
	begin_
	pick_up
.Lfirst:
	cmp.l	#0x3e800000,12(%sp)             /* DAT_NEAR */
	ble	.Lnear
	fsmul.x	%fp6,%fp4
	fsmul.x	%fp6,%fp0
	fintrz.x %fp4,%fp4
	fintrz.x %fp0,%fp0
	fsadd.x	%fp7,%fp4
	fsadd.x	%fp7,%fp0
	fmove.s	%fp4,4(%sp)
	fmove.s	%fp0,8(%sp)
	cmp.l	(%sp),%a0
	bne	.Ltilted
	pick_up
	bra	.Lnear
.Lout:	subq.l	#8,%a0
.Lnear:	move.l	%a0,%d0
	move.l	136(%sp),%a0
	sub.l	%a0,%d0
	close
	move.l	152(%sp),%a0
	lea	16(%sp),%sp
	lsr.l	#3,%d0
	move.l	%d7,16(%a0)
	movem.l	%a2-%a5,(%a0)
	fmovem.x (%sp)+,%fp2-%fp7
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
	/* view() of src/play.c for a tilted shape: v->m, and where the corners of its box are; 0 if one is not in front, all of it is C's then.
	   int view_tilted(View *v, const State *s, const DatMesh *me, f32 k, f32 half): half: .5 and what is added to y.
	   The sums are C's in C's order; a number is on its way for five clocks, and to memory for ten */
	.equ	PX,80                           /* in a State */
	.equ	OX,4                            /* in a DatMesh */
	.equ	SCALE,12
	.equ	BOX,16
	.equ	X_,0                            /* on the stack: how far the shape's middle is from what it turns about; w and x, y of the corners */
	.equ	Y_,4
	.equ	W_,8
	.equ	XY,24
	.equ	LONG,56                         /* six numbers as they are in the registers: quick to put there, and the exponent says how small they are */
	.equ	ARGS,LONG+72+72+24+4
	.macro	small	n
	move.w	LONG+12*\n(%sp),%d0
	add.w	%d0,%d0
	cmp.w	%d2,%d0
	bcs	1f
2:	.subsection 1
1:	fmove.w	#0,%fp\n
	bra	2b
	.subsection 0
	.endm
	.macro	small_	at
	move.l	\at(%a0),%d0
	add.l	%d0,%d0
	cmp.l	%d3,%d0
	bcs	1f
2:	.subsection 1
1:	clr.l	\at(%a0)
	bra	2b
	.subsection 0
	.endm
	/* w of two corners, and what is 1 / w */
	.macro	depth	at,x0,y0,x1,y1,a,b
	fmove.w	BOX+\x0(%a2),%fp0
	fmove.w	BOX+\y0(%a2),%fp1
	fmove.w	BOX+\x1(%a2),%fp2
	fmove.w	BOX+\y1(%a2),%fp3
	fsmul.s	24(%a0),%fp0
	fsmul.s	28(%a0),%fp1
	fsmul.s	24(%a0),%fp2
	fsmul.s	28(%a0),%fp3
	fmove.w	#1,\a
	fsadd.x	%fp1,%fp0
	fmove.w	#1,\b
	fsadd.x	%fp3,%fp2
	fsadd.s	32(%a0),%fp0
	fsadd.s	32(%a0),%fp2
	fsdiv.x	%fp0,\a
	fsdiv.x	%fp2,\b
	fmove.s	%fp0,W_+\at(%sp)
	fmove.s	%fp2,W_+4+\at(%sp)
	.endm
	.macro	place	at,x,y,by
	fmove.w	BOX+\x(%a2),%fp0
	fmove.w	BOX+\y(%a2),%fp1
	fmove.x	%fp0,%fp2
	fmove.x	%fp1,%fp3
	fsmul.s	(%a0),%fp0
	fsmul.s	4(%a0),%fp1
	fsmul.s	12(%a0),%fp2
	fsmul.s	16(%a0),%fp3
	fsadd.x	%fp1,%fp0
	fsadd.x	%fp3,%fp2
	fsadd.s	8(%a0),%fp0
	fsadd.s	20(%a0),%fp2
	fsmul.x	\by,%fp0
	fsmul.x	\by,%fp2
	fmove.s	%fp0,XY+\at(%sp)
	fmove.s	%fp2,XY+4+\at(%sp)
	.endm
	/* the bits of a float as a whole number in the same order, and back */
	.macro	order	v,t
	move.l	\v,\t
	add.l	\t,\t
	subx.l	\t,\t
	lsr.l	#1,\t
	eor.l	\t,\v
	.endm
	.macro	widen	at
	movem.l	XY+\at(%sp),%d0-%d1
	order	%d0,%d7
	order	%d1,%d7
	cmp.l	%d0,%d3
	ble	1f
	move.l	%d0,%d3
1:	cmp.l	%d0,%d5
	bge	1f
	move.l	%d0,%d5
1:	cmp.l	%d1,%d4
	ble	1f
	move.l	%d1,%d4
1:	cmp.l	%d1,%d6
	bge	1f
	move.l	%d1,%d6
1:
	.endm
	.globl	view_tilted
	.balignw 16,0x4e71
view_tilted:
	movem.l	%d2-%d7,-(%sp)
	fmovem.x %fp2-%fp7,-(%sp)
	move.l	%a2,-(%sp)
	lea	-LONG-72(%sp),%sp
	movem.l	ARGS+4(%sp),%a0-%a2
	fsmove.s OX(%a2),%fp6
	fsmove.s OX+4(%a2),%fp7
	fsmove.s SCALE(%a2),%fp5
	fssub.s	PX(%a1),%fp6
	fssub.s	PX+4(%a1),%fp7
	fsmove.s 24(%a1),%fp0
	fsmove.s 28(%a1),%fp1
	fsmove.s 32(%a1),%fp2
	fmove.x	%fp0,%fp3
	fmove.x	%fp1,%fp4
	fsmul.x	%fp6,%fp3
	fsmul.x	%fp7,%fp4
	fsmul.x	%fp5,%fp0
	fsmul.x	%fp5,%fp1
	fmove.s	%fp6,X_(%sp)
	fsadd.x	%fp4,%fp3
	fmove.s	%fp7,Y_(%sp)
	fsadd.x	%fp3,%fp2
	fmove.s	%fp0,24(%a0)
	fmove.s	%fp1,28(%a0)
	fmove.s	%fp2,32(%a0)
	fsmove.s ARGS+16(%sp),%fp7              /* rows 0 and 1, times k */
	fsmove.s (%a1),%fp0
	fsmove.s 4(%a1),%fp1
	fsmove.s 8(%a1),%fp2
	fsmove.s 12(%a1),%fp3
	fsmove.s 16(%a1),%fp4
	fsmove.s 20(%a1),%fp5
	fsmul.x	%fp7,%fp0
	fsmul.x	%fp7,%fp1
	fsmul.x	%fp7,%fp2
	fsmul.x	%fp7,%fp3
	fsmul.x	%fp7,%fp4
	fsmul.x	%fp7,%fp5
	fmove.x	%fp0,%fp6
	fmove.x	%fp1,%fp7
	fsmul.s	X_(%sp),%fp6
	fsmul.s	Y_(%sp),%fp7
	fsmul.s	SCALE(%a2),%fp0
	fsmul.s	SCALE(%a2),%fp1
	move.l	#0x26800000*2,%d3
	small_	24
	small_	28
	fsadd.x	%fp7,%fp6
	fmove.x	%fp3,%fp7
	fsmul.s	X_(%sp),%fp7
	fsmul.s	SCALE(%a2),%fp3
	small_	32
	fsadd.x	%fp6,%fp2
	fmove.x	%fp4,%fp6
	fsmul.s	Y_(%sp),%fp6
	fsmul.s	SCALE(%a2),%fp4
	move.w	#(16383-50)*2,%d2               /* TINY, too */
	fsadd.x	%fp6,%fp7
	fsadd.x	%fp7,%fp5
	fmovem.x %fp0-%fp5,LONG(%sp)
	small	0
	small	1
	small	2
	small	3
	small	4
	small	5
	fsmove.s 24(%a0),%fp6                   /* the middle of a pixel */
	fsmove.s 28(%a0),%fp7
	fsmul.s	#0x3f000000,%fp6
	fsmul.s	#0x3f000000,%fp7
	fsadd.x	%fp6,%fp0
	fsadd.x	%fp7,%fp1
	fsmove.s 32(%a0),%fp6
	fsmove.s 24(%a0),%fp7
	fsmul.s	#0x3f000000,%fp6
	fsmul.s	ARGS+20(%sp),%fp7
	fsadd.x	%fp6,%fp2
	fsadd.x	%fp7,%fp3
	fsmove.s 28(%a0),%fp6
	fsmove.s 32(%a0),%fp7
	fsmul.s	ARGS+20(%sp),%fp6
	fsmul.s	ARGS+20(%sp),%fp7
	fmove.s	%fp0,(%a0)
	fsadd.x	%fp6,%fp4
	fsadd.x	%fp7,%fp5
	fmove.s	%fp1,4(%a0)
	fmove.s	%fp2,8(%a0)
	fmove.s	%fp3,12(%a0)
	fmove.s	%fp4,16(%a0)
	fmove.s	%fp5,20(%a0)
	depth	0,0,2,4,2,%fp4,%fp5
	depth	8,4,6,0,6,%fp6,%fp7
	movem.l	W_(%sp),%d0-%d3
	cmp.l	%d1,%d0
	ble	1f
	move.l	%d1,%d0
1:	cmp.l	%d2,%d0
	ble	1f
	move.l	%d2,%d0
1:	cmp.l	%d3,%d0
	ble	1f
	move.l	%d3,%d0
1:	cmp.l	#0x3e800000,%d0                 /* DAT_NEAR */
	ble	.Lbehind
	move.l	%d0,52(%a0)
	place	0,0,2,%fp4
	place	8,4,2,%fp5
	place	16,4,6,%fp6
	place	24,0,6,%fp7
	move.l	#0x7fffffff,%d3
	move.l	%d3,%d4
	move.l	#0x80000001,%d5
	move.l	%d5,%d6
	widen	0
	widen	8
	widen	16
	widen	24
	order	%d3,%d7
	order	%d4,%d7
	order	%d5,%d7
	order	%d6,%d7
	movem.l	%d3-%d6,36(%a0)
	moveq	#1,%d0
.Ltold:	lea	LONG+72(%sp),%sp
	move.l	(%sp)+,%a2
	fmovem.x (%sp)+,%fp2-%fp7
	movem.l	(%sp)+,%d2-%d7
	rts
.Lbehind:
	moveq	#0,%d0
	bra	.Ltold
