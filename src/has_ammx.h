/* No flag tells of AMMX for sure, so try PACK3216 E0,E0,E0, the newest that src/ammx.S has. Without it that is a line F word: vector 11,
   which comes to the task's trap code, in supervisor mode, with the vector's number above the exception's frame. */
extern UBYTE ammx_trap[];
static __attribute__((noinline)) int has_ammx(void)
{
	struct Task *me = FindTask(NULL);
	APTR old = me->tc_TrapCode;
	int yes;
	me->tc_TrapCode = (APTR)ammx_trap;
	__asm__ volatile("moveq #1,%0\n .short 0xfe08,0x8807\n1: bra.s 2f\n"
			 ".globl ammx_trap\nammx_trap: addq.l #4,%%sp\n moveq #0,%0\n addq.l #4,2(%%sp)\n rte\n2:" : "=d"(yes) : : "cc", "memory");
	me->tc_TrapCode = old;
	return yes;
}
