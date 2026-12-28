/* TocTest: how long the CPU takes to write to the Toccata's FIFO, by bytes, words and longs, and whether all of it arrives. No sound:
   the codec is off, and a full FIFO throws away what comes. Registers: rtl/openaars/toccata/toccata.sv in the core's repository */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <devices/timer.h>
#include <libraries/configvars.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/expansion.h>
#include <proto/timer.h>

struct ExecBase *SysBase; struct DosLibrary *DOSBase; struct ExpansionBase *ExpansionBase; struct Device *TimerBase;
__attribute__((used)) static const char ver[] = "$VER: TocTest 1.0 (28.12.2026)";

#define N      2048                             /* writes in a go, interrupts off: 1 to 2 ms */
#define GOES   8
#define FIFO   0x2000
#define STATUS (*(volatile UBYTE *)card)        /* write: 1 on and the FIFO empty, 2 off */
#define INDEX  card[0x6001]
#define REG    card[0x6801]
static volatile UBYTE *card;
static ULONG from[N];                           /* what the loops send */
static ULONG efreq;

static ULONG now(void) { struct EClockVal v; ReadEClock(&v); return v.ev_lo; }
static UBYTE reg(int i) { INDEX = i; return REG; }

/* n / 8 times eight writes of one register, and from memory */
#define TWO(a) a a
#define EIGHT(a) TWO(TWO(TWO(a)))
#define LOOP(name, one) static __attribute__((noinline)) void name(volatile void *to, const void *s, long n) \
	{ __asm__ volatile("1:" EIGHT(one) " subq.l #8,%2\n bgt.s 1b\n nop" : "+a"(to), "+a"(s), "+d"(n) : : "d0", "cc", "memory"); }
LOOP(bytes, " move.b %%d0,(%0)\n")
LOOP(words, " move.w %%d0,(%0)\n")
LOOP(longs, " move.l %%d0,(%0)\n")
LOOP(from_bytes, " move.b (%1)+,(%0)\n")        /* toccata.library 12.0 */
LOOP(from_words, " move.w (%1)+,(%0)\n")
LOOP(from_longs, " move.l (%1)+,(%0)\n")
typedef void Loop(volatile void *, const void *, long);

static ULONG ns(Loop *f, volatile void *to)     /* for one write */
{
	ULONG t = 0; int i;
	for (i = 0; i < GOES; i++) {
		ULONG a;
		Disable(); a = now(); f(to, from, N); t += now() - a; Enable();
	}
	return (ULONG)(t * (1000000000.f / (N * GOES)) / efreq);
}
static int arrive(Loop *f, int n, UBYTE *got)   /* n writes: how many bytes are in the FIFO then, and the first 8 */
{
	int i;
	Disable();
	STATUS = 1;
	f(card + FIFO, from, n);
	for (i = 0; i < 1100 && !(reg(11) & 0x40); i++) { const UBYTE b = card[FIFO + 1]; if (i < 8) got[i] = b; }
	Enable();
	return i;
}
static void line(const char *what, ULONG t, int size)
{
	const ULONG pro = (ULONG)(t * (176400.f / size) * 1e-6f + .5f);         /* of 1000 */
	LONG a[4]; a[0] = (LONG)what; a[1] = t; a[2] = pro / 10; a[3] = pro % 10;
	VPrintf((STRPTR)"%-28s %5ld ns   %3ld.%ld %%\n", a);
}

static int run(void)
{
	static struct timerequest tr;
	static const struct { const char *name; Loop *f, *mem; int size; } how[3] =
		{ { "bytes", bytes, from_bytes, 1 }, { "words", words, from_words, 2 }, { "longs", longs, from_longs, 4 } };
	struct ConfigDev *cd = FindConfigDev(NULL, 18260, 12);
	struct EClockVal v; UBYTE old, on, *chip; int i, k;
	if (!cd) { PutStr((STRPTR)"No Toccata.\n"); return 5; }
	card = cd->cd_BoardAddr;
	Disable(); old = INDEX; on = reg(9) & 3; INDEX = old; Enable();
	if (on) { PutStr((STRPTR)"The Toccata is in use: stop the sound first.\n"); return 5; }
	if (OpenDevice((STRPTR)TIMERNAME, UNIT_ECLOCK, &tr.tr_node, 0)) { PutStr((STRPTR)"No timer.\n"); return 20; }
	TimerBase = tr.tr_node.io_Device; efreq = ReadEClock(&v);
	{ LONG a = (LONG)card; VPrintf((STRPTR)"Toccata at %08lx\nOne write, and what 44.1 kHz 16 bit stereo takes of the processor:\n", &a); }
	for (i = 0; i < N; i++) from[i] = 0x01010101ul * (i * 4 & 255) + 0x00010203;    /* 0, 1, 2, ... as bytes */
	STATUS = 1;
	for (i = 0; i < 3; i++) line(how[i].name, ns(how[i].f, card + FIFO), how[i].size);
	line("bytes from memory (library)", ns(from_bytes, card + FIFO), 1);
	line("words from memory", ns(from_words, card + FIFO), 2);
	line("longs from memory", ns(from_longs, card + FIFO), 4);
	PutStr((STRPTR)"The same to 4 bytes of chip RAM:\n");
	if ((chip = AllocMem(8, MEMF_CHIP))) {
		for (i = 0; i < 3; i++) line(how[i].name, ns(how[i].f, chip), how[i].size);
		FreeMem(chip, 8);
	}
	PutStr((STRPTR)"What arrives of 64 writes, and the first bytes:\n");
	for (i = 0; i < 3; i++) {
		UBYTE got[8] = { 0 }; LONG a[11];
		a[0] = (LONG)how[i].name; a[1] = arrive(how[i].mem, 64, got); a[2] = 64 * how[i].size;
		for (k = 0; k < 8; k++) a[3 + k] = got[k];
		VPrintf((STRPTR)"%s: %ld of %ld   %ld %ld %ld %ld %ld %ld %ld %ld\n", a);
	}
	Disable(); STATUS = 2; INDEX = old; Enable();   /* off, as the library leaves it */
	CloseDevice(&tr.tr_node);
	return 0;
}
__attribute__((used, section(".text.unlikely"))) int _start(void)
{
	int rc = 20;
	SysBase = *(struct ExecBase *volatile *)4;
	DOSBase = (struct DosLibrary *)OpenLibrary((STRPTR)"dos.library", 37);
	ExpansionBase = (struct ExpansionBase *)OpenLibrary((STRPTR)"expansion.library", 37);
	if (DOSBase && ExpansionBase) rc = run();
	if (ExpansionBase) CloseLibrary((struct Library *)ExpansionBase);
	if (DOSBase) CloseLibrary((struct Library *)DOSBase);
	return rc;
}
void *memset(void *d, int v, unsigned long n) { UBYTE *p = d; while (n--) { *p++ = v; __asm__ volatile(""); } return d; }
void *memcpy(void *d, const void *s, unsigned long n) { UBYTE *p = d; const UBYTE *q = s; while (n--) { *p++ = *q++; __asm__ volatile(""); } return d; }
