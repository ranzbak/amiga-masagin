/* The rows of an edge: whole_rows() of tools/bench/loops.c in plain 68k, for what GCC makes of it waits half of its time: an address can be
   used five clocks after its number is made. So two crossings are under way at once.
   int lines_dK(s16 *cells, u8 *marks, int x, int step, int n), lines_uK for an edge that goes up; gives the x after them.
   K 0: a crossing a row, n pairs of rows; K 1, 2: two or four a row, n rows */
	.equ	CELLS,648*2                     /* bytes from a row to the next */
	.equ	MARKS,164
	.text
	/* a0 cells, a1 marks, a2, a3 the same for the second of the two; d0 x, d1 step; d2, d5 the pixel, d3, d6 the part of it, d4 the mark */
	.macro	pair	k,up,c2,m2
	move.l	%d0,%d2
	move.w	%d0,%d3
	add.l	%d1,%d0
	swap	%d2
	lsr.w	#8,%d3
	move.l	%d0,%d5
	move.w	%d0,%d6
	add.l	%d1,%d0
	.if	\k
	lsr.w	#\k,%d3
	.endif
	swap	%d5
	move.w	%d2,%d4
	lsr.w	#8,%d6
	lsr.w	#2,%d4
	.if	\k
	lsr.w	#\k,%d6
	.endif
	.if	\up
	sub.w	%d3,2(%a0,%d2.w*2)
	sub.w	#256>>\k,%d3
	add.w	%d3,(%a0,%d2.w*2)
	move.w	%d5,%d2
	sub.w	%d6,2(\c2,%d5.w*2)
	lsr.w	#2,%d2
	sub.w	#256>>\k,%d6
	.else
	add.w	%d3,2(%a0,%d2.w*2)
	neg.w	%d3
	add.w	#256>>\k,%d3
	add.w	%d3,(%a0,%d2.w*2)
	move.w	%d5,%d2
	add.w	%d6,2(\c2,%d5.w*2)
	neg.w	%d6
	lsr.w	#2,%d2
	add.w	#256>>\k,%d6
	.endif
	move.b	#1,(%a1,%d4.w)
	add.w	%d6,(\c2,%d5.w*2)
	move.b	#1,(\m2,%d2.w)
	.endm
	.macro	lines	name,k,up
	.globl	\name
	.balignw 16,0x4e71
\name:
	movem.l	%d2-%d7/%a2-%a3,-(%sp)
	movem.l	36(%sp),%a0-%a1
	movem.l	44(%sp),%d0-%d1/%d7
	.if	\k == 0
	lea	CELLS(%a0),%a2
	lea	MARKS(%a1),%a3
	.endif
1:
	.if	\k == 0
	pair	0,\up,%a2,%a3
	lea	2*CELLS(%a0),%a0
	lea	2*MARKS(%a1),%a1
	lea	2*CELLS(%a2),%a2
	lea	2*MARKS(%a3),%a3
	.else
	pair	\k,\up,%a0,%a1
	.if	\k == 2
	pair	\k,\up,%a0,%a1
	.endif
	lea	CELLS(%a0),%a0
	lea	MARKS(%a1),%a1
	.endif
	subq.l	#1,%d7
	bne	1b
	movem.l	(%sp)+,%d2-%d7/%a2-%a3
	rts
	.endm
	lines	lines_d0,0,0
	lines	lines_d1,1,0
	lines	lines_d2,2,0
	lines	lines_u0,0,1
	lines	lines_u1,1,1
	lines	lines_u2,2,1
