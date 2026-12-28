/* the start, the vectors and the interrupts of a program for the bench */
void stamp(void);
__asm__(
".section .vectors,\"ax\"\n"
" .long 0x0FF000\n .long start\n .rept 23\n .long unexp\n .endr\n .long irq1,irq2,irq3,irq4,irq5,irq6,irq7\n .rept 224\n .long unexp\n .endr\n"
"start: move.l #0x80008000,%d0\n movec %d0,%cacr\n move.l #0x0000C020,%d0\n movec %d0,%dtt0\n"   /* 0-16 MB copyback */
" move.l #0x0100C040,%d0\n movec %d0,%dtt1\n"           /* $01000000: the same memory, not cached: the card and the bench's registers */
#ifdef IRQ      /* interrupts at random, in user mode, as on an Amiga: IRQ=1 bench.sh */
" move.w #8,0x0100F172\n lea 0x0F8000,%a0\n move.l %a0,%usp\n move.w #0,%sr\n"
#endif
" jsr main\n tst.l %d0\n bne.s fail\n move.w #0x600D,0x0100F102\n1: bra.s 1b\n"
"fail: move.w %d0,0x0100F100\n move.w #0xBAD0,0x0100F102\n2: bra.s 2b\n"
"unexp: moveq #99,%d0\n bra.s fail\n"
".macro int n\nirq\\n: movem.l %d0-%d1/%a0-%a1/%a5-%a6,-(%sp)\n move.w #\\n,0x0100F172\n nop\n movem.l (%sp)+,%d0-%d1/%a0-%a1/%a5-%a6\n rte\n.endm\n"
"int 1\n int 2\n int 3\n int 4\n int 5\n int 6\n int 7\n"
" .globl stamp\nstamp: nop\n move.w #1,0x0100F108\n nop\n rts\n"
".text\n");
void *memset(void *d, int v, unsigned long n) { u8 *p = d; while (n--) { *p++ = v; __asm__ volatile(""); } return d; }
void *memcpy(void *d, const void *s, unsigned long n) { u8 *p = d; const u8 *q = s; while (n--) { *p++ = *q++; __asm__ volatile(""); } return d; }
