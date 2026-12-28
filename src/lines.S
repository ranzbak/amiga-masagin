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
	ble	1f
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
1:	cmp.w	#6,%d6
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
