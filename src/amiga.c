/* Masagin on the Amiga: a Picasso96 screen of 16 bits with the OS alive, or AGA with the system taken over; the sound through
   AHI or from Paula, the clock that the picture follows, and the way out.
   From amiga-ink 95f95c4, demo-intrinic 4926419 (Picasso96, STATS, the stack) and mesh-amiga-rtg ee52a75 (AHI). */
#pragma pack(push, 2)                           /* -malign-int is for our own: the system's structures have longs at any even address */
#include <exec/exec.h>
#include <exec/execbase.h>
#include <dos/dosextens.h>
#include <workbench/startup.h>
#include <intuition/intuition.h>
#include <graphics/gfxbase.h>
#include <graphics/modeid.h>
#include <devices/timer.h>
#include <hardware/custom.h>
#include <hardware/cia.h>
#include <hardware/dmabits.h>
#include <hardware/intbits.h>
#include <utility/hooks.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/cia.h>
#include <proto/timer.h>
#include <proto/utility.h>
#pragma pack(pop)
#include "data.h"
#include "play.h"
#include "copy.h"
#include "c2p.h"
#include "machine.h"
#include "adpcm.h"
#include "has_ammx.h"

#define custom ((volatile struct Custom *)0xdff000)
#define ciaa   ((volatile struct CIA *)0xbfe001)
#define ciab   ((volatile struct CIA *)0xbfd000)

struct ExecBase *SysBase;
struct DosLibrary *DOSBase;
struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Device *TimerBase;
struct UtilityBase *UtilityBase;                /* for Stricmp() */
static struct Library *P96Base;

__attribute__((used)) static const char ver[] = "$VER: Masagin 0.2 (28.12.2026)";

void *memset(void *d, int v, unsigned long n) { u8 *p = d; while (n--) { *p++ = v; __asm__ volatile(""); } return d; }
void *memcpy(void *d, const void *s, unsigned long n) { u8 *p = d; const u8 *q = s; while (n--) { *p++ = *q++; __asm__ volatile(""); } return d; }

/* ----------------------------------------------- the three Picasso96 calls */
struct RenderInfo { UBYTE *Memory; WORD BytesPerRow, pad; ULONG RGBFormat; };
#define TAG_P96(n) (TAG_USER + 96 + (n))
static ULONG p96BestModeIDTagList(struct TagItem *t)
{
	register ULONG d0 __asm("d0"); register void *a0 __asm("a0") = t; register struct Library *a6 __asm("a6") = P96Base;
	__asm__ volatile("jsr -0x3c(%%a6)" : "=r"(d0), "+r"(a0) : "r"(a6) : "d1", "a1", "cc", "memory");
	return d0;
}
static LONG p96LockBitMap(struct BitMap *b, struct RenderInfo *r)
{
	register LONG d0 __asm("d0") = sizeof *r; register void *a0 __asm("a0") = b; register void *a1 __asm("a1") = r;
	register struct Library *a6 __asm("a6") = P96Base;
	__asm__ volatile("jsr -0x30(%%a6)" : "+r"(d0), "+r"(a0), "+r"(a1) : "r"(a6) : "d1", "cc", "memory");
	return d0;
}
static void p96UnlockBitMap(struct BitMap *b, LONG lock)
{
	register LONG d0 __asm("d0") = lock; register void *a0 __asm("a0") = b; register struct Library *a6 __asm("a6") = P96Base;
	__asm__ volatile("jsr -0x36(%%a6)" : "+r"(d0), "+r"(a0) : "r"(a6) : "d1", "a1", "cc", "memory");
}

static void *mem[16];
static int mems;
static void *big(unsigned long n)               /* on a multiple of 16, not cleared */
{
	void *p = mems < 16 ? AllocVec(n + 15, MEMF_ANY) : 0;
	if (!p) return 0;
	mem[mems++] = p;
	return (void *)(((ULONG)p + 15) & ~15UL);
}

/* ----------------------------------------------------------------- the clock */
static struct timerequest treq;
static ULONG efreq;                             /* E clock ticks a second */
static struct Library *ciares;
static struct Interrupt ciaint;
static int timer = -1;                          /* the CIA-B timer of Paula's ring, 0 A, 1 B */
static int per;                                 /* Paula's period */
static volatile ULONG beats;                    /* that timer's underflows */
static int own;                                 /* 1: the OS is off (AGA), see sys_off() */
static ULONG cia_clock(void)                    /* the E clock from that timer: it runs with the OS off, too */
{
	volatile UBYTE *hi = timer ? &ciab->ciatbhi : &ciab->ciatahi, *lo = timer ? &ciab->ciatblo : &ciab->ciatalo;
	UWORD t1, t2;
	ULONG h;
	UBYTE a, b;
	do {                                    /* t1 just after an underflow: its interrupt may still come */
		do { a = *hi; t1 = a << 8 | *lo; b = *hi; } while (a != b);
		h = beats;
		do { a = *hi; t2 = a << 8 | *lo; b = *hi; } while (a != b);
	} while (t2 > t1 || t1 > LATCH(per) - 16);
	return h * (LATCH(per) + 1) + LATCH(per) - t1;
}
static ULONG os_clock(void) { struct EClockVal v; ReadEClock(&v); return v.ev_lo; }
static ULONG eclock(void) { return own ? cia_clock() : os_clock(); }

/* ----------------------------------------------------------------- the sound */
static long frames;                             /* of the song, 44,100 a second */
static float from;                              /* FROM: the second it starts at */
static volatile int playing;                    /* 1: the next interrupt starts the sound, 2: it plays */

/* Paula: two rings in chip RAM (machine.h) */
static signed char *bytes, *chip;               /* the whole song, a block left, a block right; the rings, left and right */
static long blocks, block0;                     /* of the song; the first one played */
static ULONG beat0;
static void fill(long n)                        /* block n after the start into the rings; silence after the end */
{
	const long k = block0 + n;
	ULONG *l = (ULONG *)(chip + n % BLOCKS * BLOCK), *r = l + BLOCKS * BLOCK / 4;
	const ULONG *s = (ULONG *)(bytes + k * (2 * BLOCK));
	int i;
	if (k < blocks) for (i = BLOCK / 4; i; i--) { *l++ = *s; *r++ = s[BLOCK / 4]; s++; }
	else for (i = BLOCK / 4; i; i--) *l++ = *r++ = 0;
}
static void irq(void)
{
	beats++;
	if (playing == 2) fill(beats - beat0 + LEAD);
	else if (playing == 1) {                /* the rings hold blocks 0 to LEAD; from here on Paula repeats them by itself */
		custom->dmacon = DMAF_SETCLR | DMAF_AUD0 | DMAF_AUD1;
		beat0 = beats; playing = 2;
	}
}
static int paula_start(void)                    /* the timer; the sound waits for playing */
{
	int t, i;
	ciaint.is_Node.ln_Type = NT_INTERRUPT;
	ciaint.is_Node.ln_Name = "Masagin sound";
	ciaint.is_Code = (void (*)())irq;
	if (!(ciares = OpenResource((STRPTR)"ciab.resource"))) return 0;
	for (i = 0; i <= LEAD; i++) fill(i);
	Disable();
	for (t = 0; t < 2 && timer < 0; t++)
		if (!AddICRVector(ciares, t ? CIAICRB_TB : CIAICRB_TA, &ciaint)) timer = t;
	if (timer >= 0) {
		custom->dmacon = DMAF_AUDIO;
		custom->adkcon = 0xff;                  /* no modulation between channels */
		for (i = 0; i < 2; i++) {               /* channel 0 is left, 1 right */
			custom->aud[i].ac_ptr = (UWORD *)(chip + i * BLOCKS * BLOCK);
			custom->aud[i].ac_len = BLOCKS * BLOCK / 2;
			custom->aud[i].ac_per = per;
			custom->aud[i].ac_vol = 64;
		}
		if (timer) {
			ciab->ciacrb = ciab->ciacrb & 0x80;
			ciab->ciatblo = LATCH(per) & 255; ciab->ciatbhi = LATCH(per) >> 8;
			ciab->ciacrb |= CIACRBF_LOAD | CIACRBF_START;
		} else {
			ciab->ciacra = ciab->ciacra & 0xc0;
			ciab->ciatalo = LATCH(per) & 255; ciab->ciatahi = LATCH(per) >> 8;
			ciab->ciacra |= CIACRAF_LOAD | CIACRAF_START;
		}
	}
	Enable();
	return timer >= 0;
}

/* A sound card through AHI, when the OS stays alive: the mode of AHI's preferences, or when that is Paula
   (which has the ring above) a Toccata's. AHI calls ahi_tick() 50 times a second. */
#define AHI(n) (TAG_USER + (n))
#define AHI_INVALID_ID (~0UL)
static struct { struct IORequest r; ULONG rest[12]; } ahireq;   /* longer than a struct AHIRequest */
static struct Library *AHIBase;
static void *ahi;                               /* the struct AHIAudioCtrl, 0: Paula plays */
static char ahiname[64];
static struct Hook ahihook;

static ULONG ahi_call(int lvo, ULONG n0, ULONG n1, ULONG n2, ULONG n3, ULONG n4, const void *p0, const void *p1)
{       /* every AHI function takes a subset of these, with the audio control in A2 */
	register ULONG d0 __asm("d0") = n0, d1 __asm("d1") = n1, d2 __asm("d2") = n2, d3 __asm("d3") = n3, d4 __asm("d4") = n4;
	register const void *a0 __asm("a0") = p0, *a1 __asm("a1") = p1;
	register void *a2 __asm("a2") = ahi;
	register struct Library *a6 __asm("a6") = AHIBase;
	register char *a3 __asm("a3") = (char *)AHIBase - lvo;
	__asm__ volatile("jsr (%%a3)" : "+r"(d0), "+r"(d1), "+r"(a0), "+r"(a1) : "r"(d2), "r"(d3), "r"(d4), "r"(a2), "r"(a3), "r"(a6) : "cc", "memory");
	return d0;
}
#define ahi_attrs(id, tags)             ahi_call(108, id, 0, 0, 0, 0, 0, tags)
#define ahi_control(tags)               ahi_call(60, 0, 0, 0, 0, 0, 0, tags)
#define ahi_vol(ch, vol, pan)           ahi_call(66, ch, vol, pan, 1, 0, 0, 0)          /* 1: AHISF_IMM */
#define ahi_freq(ch, hz)                ahi_call(72, ch, hz, 1, 0, 0, 0, 0)
#define ahi_sound(ch, snd, off, len, f) ahi_call(78, ch, snd, off, len, f, 0, 0)

static short *samples;                          /* the whole song for AHI, left and right, 16 bits */
static volatile ULONG calls, call_e;            /* AHI's, since the start, and when the last one came */
static float t_ahi;                             /* music_time() at the last look, and when that was */
static ULONG e_ahi;

static void ahi_tick(void)
{
	call_e = os_clock();
	if (playing == 2) calls++;
	else if (playing == 1) {
		const ULONG at = from * 44100;
		ahi_freq(0, 44100);
		ahi_vol(0, 0x10000, 0x8000);
		ahi_sound(0, 0, at, frames - at, 1);
		ahi_sound(0, 0xffff, 0, 0, 0);          /* silence after it */
		calls = 0; playing = 2;
	}
}
static int ahi_load(void)                       /* before the first sound */
{
	ULONG s[3] = { 3, (ULONG)samples, frames };     /* AHIST_S16S */
	return !ahi_call(90, 0, 0, 0, 0, 0, s, 0);
}
static int ahi_alloc(ULONG id)     /* 0: this mode does not open, or it is Paula */
{
	struct TagItem at[] = { { AHI(1), id }, { AHI(2), 44100 }, { AHI(3), 1 }, { AHI(4), 1 }, { AHI(6), (ULONG)&ahihook },
		{ AHI(7), 50UL << 16 }, { AHI(8), 50UL << 16 }, { AHI(9), 50UL << 16 }, { TAG_DONE, 0 } };      /* channels, sounds, player */
	char drv[16] = "";
	struct TagItem qt[] = { { AHI(122), sizeof drv }, { AHI(0x8000 + 101), (ULONG)drv }, { TAG_DONE, 0 } };
	struct TagItem nt[] = { { AHI(122), sizeof ahiname }, { AHI(0x8000 + 109), (ULONG)ahiname }, { TAG_DONE, 0 } };

	ahihook.h_Entry = (ULONG (*)())ahi_tick;
	if (!(ahi = (void *)ahi_call(42, 0, 0, 0, 0, 0, 0, at))) return 0;
	ahi_attrs(AHI_INVALID_ID, qt);          /* of the mode just opened */
	ahi_attrs(AHI_INVALID_ID, nt);
	if (Stricmp((STRPTR)drv, (STRPTR)"paula")) return 1;
	ahi_call(48, 0, 0, 0, 0, 0, 0, 0); ahi = 0; ahiname[0] = 0;
	return 0;
}

static void ahi_open(void)
{
	ULONG id = AHI_INVALID_ID, best = 0, most = 0;
	ahireq.r.io_Message.mn_Length = 80;
	((UWORD *)&ahireq)[24] = 4;             /* ahir_Version */
	if (OpenDevice((STRPTR)"ahi.device", 255, &ahireq.r, 0)) return;        /* 255: AHI_NO_UNIT, the library calls */
	AHIBase = (struct Library *)ahireq.r.io_Device;
	if (ahi_alloc(0)) return;            /* 0: as in the preferences */
	while ((id = ahi_call(102, id, 0, 0, 0, 0, 0, 0)) != AHI_INVALID_ID) {
		char drv[16] = "";
		ULONG bits = 0, stereo = 0, pan = 0, hifi = 0;
		struct TagItem qt[] = { { AHI(122), sizeof drv }, { AHI(0x8000 + 101), (ULONG)drv }, { AHI(110), (ULONG)&bits },
			{ AHI(105), (ULONG)&stereo }, { AHI(104), (ULONG)&pan }, { AHI(106), (ULONG)&hifi }, { TAG_DONE, 0 } };
		ahi_attrs(id, qt);
		if (!Stricmp((STRPTR)drv, (STRPTR)"toccata") && stereo && pan && !hifi && bits > most) { best = id; most = bits; }
	}
	if (best && ahi_alloc(best)) return;
	CloseDevice(&ahireq.r); AHIBase = 0;
}

static void ahi_close(void)
{
	struct TagItem stop[] = { { AHI(80), FALSE }, { TAG_DONE, 0 } };
	if (!AHIBase) return;
	ahi_control(stop);
	ahi_call(48, 0, 0, 0, 0, 0, 0, 0); ahi = 0;     /* its sound goes with it */
	CloseDevice(&ahireq.r); AHIBase = 0;
}

static int music_start(void)                    /* the sound begins with the next interrupt or call */
{
	struct TagItem play[] = { { AHI(80), TRUE }, { TAG_DONE, 0 } };
	if (ahi) {
		if (!ahi_load() || ahi_control(play)) return 0;
		e_ahi = os_clock(); t_ahi = 0;
	}
	playing = 1;
	return 1;
}
static float music_time(void)                   /* the second of the song that sounds now */
{
	ULONG e, n, c;
	float count, dt;
	if (playing != 2) return from;
	if (!ahi) return from + (LONG)(cia_clock() - beat0 * (LATCH(per) + 1)) * (5.f / RATE) / per;
	do { n = calls; c = call_e; e = os_clock(); } while (n != calls);
	count = (LONG)(e - c) / (float)efreq;   /* since that call, but not beyond the next */
	count = n * .02f + (count > .02f ? .02f : count);
	dt = (e - e_ahi) / (float)efreq; e_ahi = e;
	t_ahi = follow(t_ahi, dt, count);
	return from + t_ahi;
}
static void music_stop(void)
{
	playing = 0;
	ahi_close();
	if (timer < 0) return;
	Disable();
	if (timer) ciab->ciacrb &= ~CIACRBF_START; else ciab->ciacra &= ~CIACRAF_START;
	RemICRVector(ciares, timer ? CIAICRB_TB : CIAICRB_TA, &ciaint);
	custom->dmacon = DMAF_AUDIO;
	custom->aud[0].ac_vol = custom->aud[1].ac_vol = 0;
	timer = -1;
	Enable();
}

/* masagin.dat, the shapes and how they move: all of it stays in memory */
static const char *dat_load(int say, int w, int h)
{
	enum { PIECE = 256 << 10 };
	const BPTR f = Open((STRPTR)"PROGDIR:masagin.dat", MODE_OLDFILE);
	ULONG head[2];
	const char *err = 0;
	char *dat = 0;
	long done, n;
	if (!f) return "Cannot open masagin.dat: it belongs beside the program.";
	if (Read(f, head, 8) != 8 || head[0] != DAT_MAGIC || head[1] < PIECE || head[1] > 0x4000000) err = "masagin.dat is damaged.";
	else if (!(dat = big(head[1]))) err = "Not enough memory for the shapes.";
	else { ((ULONG *)dat)[0] = head[0]; ((ULONG *)dat)[1] = head[1]; }
	for (done = 8; !err && done < head[1]; done += n) {
		if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) { err = "Stopped."; break; }
		n = head[1] - done < PIECE ? head[1] - done : PIECE;
		if (Read(f, dat + done, n) != n) { err = "masagin.dat is too short."; break; }
		if (say) { LONG a = (done + n) / (head[1] / 100); VPrintf((STRPTR)"\rThe shapes: %ld %%", &a); Flush(Output()); }
	}
	if (say && dat) PutStr((STRPTR)"\n");
	Close(f);
	return err ? err : play_init(dat, head[1], big, w, h) ? 0 : "Not enough memory for the pictures.";
}

/* masagin.snd, a piece at a time: read, decoded, and for Paula made smaller */
static ULONG reading, decoding;                 /* E clock ticks */
static const char *sound_load(int say)
{
	enum { PIECE = 400 * BLOCK };                    /* frames: 200 of Paula's blocks */
	static short part[2 * (PIECE + 4)];             /* and 4 frames of the piece before, for the filter */
	int state[4] = { 0, 0, 0, 0 };
	ULONG head[3], t0, t1;
	const char *err = 0;
	const BPTR f = Open((STRPTR)"PROGDIR:masagin.snd", MODE_OLDFILE);
	u8 *in;
	long done, n, i, out = 0;
	if (!f) return "Cannot open masagin.snd: it belongs beside the program.";
	if (Read(f, head, 12) != 12 || head[0] != 0x4d534e44 || head[1] != 44100 || head[2] < 44100 || head[2] > 0x3000000) err = "masagin.snd is damaged.";
	frames = head[2];
	if (!err && from >= frames / 44100) err = "The song is shorter than FROM.";
	blocks = (frames / 2 + BLOCK - 1) / BLOCK;
	if (!err && ahi && !(samples = big(frames * 4))) ahi_close();          /* 84 MB; without them Paula, with 21 */
	if (!err && ((!ahi && !(bytes = big(blocks * (2 * BLOCK)))) || !(in = big(PIECE)))) err = "Not enough memory for the sound.";
	for (done = 0; !err && done < frames; done += n) {
		if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) { err = "Stopped."; break; }
		n = frames - done < PIECE ? frames - done : PIECE;
		t0 = os_clock();
		if (Read(f, in, n) != n) { err = "masagin.snd is too short."; break; }
		t1 = os_clock(); reading += t1 - t0;
		if (ahi) adpcm_decode(in, samples + 2 * done, n, state);
		else {
			adpcm_decode(in, part + 8, n, state);
			if (n < PIECE) {                /* the last: silence to the end of its block */
				for (i = n; i < PIECE; i++) part[2 * i + 8] = part[2 * i + 9] = 0;
			}
			/* a value needs the frame after it: so all lies 2 frames back, 45 us */
			for (i = 0; i < PIECE / 2 && out < blocks; i += BLOCK, out++)
				paula_bytes(part + 4 + 4 * i, bytes + out * (2 * BLOCK), bytes + out * (2 * BLOCK) + BLOCK, BLOCK);
			for (i = 0; i < 8; i++) part[i] = part[2 * PIECE + i];
		}
		decoding += os_clock() - t1;
		if (say) { LONG a = (done + n) / (frames / 100); VPrintf((STRPTR)"\rThe sound: %ld %%", &a); Flush(Output()); }
	}
	if (say && done) PutStr((STRPTR)"\n");
	Close(f);
	return err;
}

/* ---------------------------------------------------------------- the screen */
static struct Screen *scr;
static struct Window *win;
static struct ScreenBuffer *sb[3];
static UWORD *blank;
static int W, H;
static volatile int quit, keyed, clicked;       /* F10 or Esc; any other key but F1; a mouse button */

/* F1: the pictures a second in the top right corner, over the last second: "12.3" in digits of 3 x 5 on black, a dot of them
   4 pixels wide, or 2 with AGA */
static volatile int fps_on;
static u32 fps_bits[7];                         /* 16 dots a line; the first and the last line stay empty */
static void fps_set(int n)                      /* in tenths */
{
	static const UWORD digit[10] = { 075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717 };
	int k;
	if (n > 999) n = 999;
	for (k = 0; k < 5; k++) {
		u32 b = 0;
		if (n >= 100) b |= (u32)(digit[n / 100] >> (12 - 3 * k) & 7) << 12;
		b |= (u32)(digit[n / 10 % 10] >> (12 - 3 * k) & 7) << 8;
		if (k == 4) b |= 1 << 6;                /* the point */
		b |= (u32)(digit[n % 10] >> (12 - 3 * k) & 7) << 2;
		fps_bits[k + 1] = b;
	}
}

static UBYTE *to; static long tobpr; static int pc;
static unsigned short *was[3], *to_was;         /* copy.h: what each screen shows */
static int timed; static ULONG copying;         /* STATS: E clock ticks spent on the way to the screen */
static void row_rtg(int y, const u32 *s)        /* a line to the card; pc: its 16 bit pixels are little endian */
{
	ULONG *d = (ULONG *)(to + y * tobpr);
	const int line = y / 4 - 1;                     /* the counter's */
	const int timing = timed && !(y + timed & 7);   /* one line of 8, each picture others: reading the clock takes a while itself */
	const ULONG t0 = timing ? eclock() : 0;
	int n, i;
	if (pc) for (n = W / 2; n; n--) { ULONG v = *s++; __asm__("rol%.w #8,%0\n swap %0\n rol%.w #8,%0\n swap %0" : "+d"(v)); *d++ = v; }
	else to_card_any((u32 *)d, s, to_was + y * (W / 8), W / 8);
	if (fps_on && (unsigned)line < 7) {
		d = (ULONG *)(to + y * tobpr) + W / 2 - 34;
		for (n = 15; n >= 0; n--) for (i = 0; i < 2; i++) *d++ = fps_bits[line] >> n & 1 ? ~0UL : 0;
		for (i = W / 8 - 10; i < W / 8; i++) to_was[y * (W / 8) + i] = MIXED;
	}
	if (timing) copying += 8 * (eclock() - t0);
}

static struct BitMap *tobm; static int top;      /* AGA: the buffer, and the picture's first line in it */
static void row_aga(int y, const u32 *s)
{
	const long o = (top + y) * (long)tobm->BytesPerRow;
	const int line = y / 2 - 1, timing = timed && !(y + timed & 7);
	const ULONG t0 = timing ? eclock() : 0;
	u32 last[2] = { 0, 0 };
	int x, i;
	for (x = 0; x < 40; x += 4, s += 16) {
		u32 d[8];
		aga_32(s, d, y, last);
		if (fps_on && x == 36 && (unsigned)line < 7)
			for (i = 0; i < 32; i++) d[i >> 2] = d[i >> 2] << 8 | (fps_bits[line] >> (15 - (i >> 1)) & 1 ? 251 : 0);
		c2p32(d);
		for (i = 0; i < 8; i++) *(u32 *)(tobm->Planes[c2p_plane[i]] + o + x) = d[i];
	}
	if (timing) copying += 8 * (eclock() - t0);
}

/* ------------------------------------------------- AGA: the system taken over
   The usual OS-friendly takeover (amiga-bootcamp 08_graphics/views.md, copper_programming.md): the
   screen opened as before, then LoadView(NULL), OwnBlitter, Forbid, all interrupts off and our own
   level 2 (keyboard) and 6 (CIA-B: music, clock) handlers; a copper list for each buffer, copied from
   the screen's own list (so the same display window, fetch and FMODE, PAL or NTSC) with that buffer's
   planes, and the palette rewritten in it. A frame shows from the next vertical blank by COP1LC.
   sys_on() puts all of it back. */
static UWORD *cl[3];                            /* chip: the copper lists */
static ULONG clsize, *vec, old2, old6;
static UWORD s_intena, s_dmacon, s_adkcon, s_intreq;
static struct View *oldview;
static struct Library *ciaares;
static volatile UBYTE lostA, lostB;             /* CIA flags the OS gets back */

static void key(void)                           /* a key from CIA-A's serial port, then the handshake */
{
	UBYTE k = ~ciaa->ciasdr, l;
	int n;
	ciaa->ciacra |= CIACRAF_SPMODE;
	k = k >> 1 | k << 7;                    /* the code, bit 7: up */
	for (l = custom->vhposr >> 8, n = 0; n < 3; )   /* 3 lines, 190 us: over the 85 the keyboard needs */
		if ((UBYTE)(custom->vhposr >> 8) != l) { l = custom->vhposr >> 8; n++; }
	ciaa->ciacra &= ~CIACRAF_SPMODE;
	if (k == 0x59 || k == 0x45) quit = 1; else if (k == 0x50) fps_on ^= 1; else if (!(k & 0x80)) keyed = 1;
}
static void mouse(void)                         /* a mouse button pressed, not one held from the start */
{
	static int held = -1;
	int m = !(ciaa->ciapra & CIAF_GAMEPORT0) || !(custom->potinp & 0x400);
	if (m && !held) clicked = 1;
	held = m;
}
static __attribute__((used)) int lev2(void)     /* 1: not the CIA, the OS's servers take it (an expansion on INT2) */
{
	UBYTE icr = ciaa->ciaicr;
	if (!(icr & 0x1f)) return 1;
	if (icr & CIAICRF_SP) key();
	lostA |= icr & 0x17;
	custom->intreq = INTF_PORTS; custom->intreq = INTF_PORTS;
	return 0;
}
static __attribute__((used)) int lev6(void)
{
	UBYTE icr = ciab->ciaicr, m = timer >= 0 ? 1 << timer : 0;
	if (!(icr & 0x1f)) return 1;
	if (icr & m) irq();
	mouse();                                /* 50 times a second */
	lostB |= icr & 0x1f & ~m;
	custom->intreq = INTF_EXTER; custom->intreq = INTF_EXTER;
	return 0;
}
/* the handlers' entries: C for the work, the OS's vector when it is not ours; VBR by Supervisor() */
extern UBYTE l2stub[], l6stub[], getvbr[];
static __attribute__((used, noinline)) void stubs(void)
{
	__asm__ volatile(
		"bra.w 9f\n"
		".globl l2stub\nl2stub: movem.l %%d0-%%d1/%%a0-%%a1,-(%%sp)\n jsr %c0\n tst.l %%d0\n movem.l (%%sp)+,%%d0-%%d1/%%a0-%%a1\n"
		" bne.s 1f\n rte\n1: move.l %2,-(%%sp)\n rts\n"
		".globl l6stub\nl6stub: movem.l %%d0-%%d1/%%a0-%%a1,-(%%sp)\n jsr %c1\n tst.l %%d0\n movem.l (%%sp)+,%%d0-%%d1/%%a0-%%a1\n"
		" bne.s 2f\n rte\n2: move.l %3,-(%%sp)\n rts\n"
		".globl getvbr\ngetvbr: movec %%vbr,%%d0\n rte\n"
		"9:\n" : : "i"(lev2), "i"(lev6), "m"(old2), "m"(old6));
}

static void cop_palette(UWORD *l, const u8 *p)  /* 256 colours into a list's colour moves, by its BPLCON3 banks */
{
	int bank = 0, lo = 0;
	for (; *l != 0xffff; l += 2) {
		UWORD r = *l;
		if (r == 0x106) { bank = l[1] >> 13; lo = l[1] >> 9 & 1; }
		else if (r >= 0x180 && r < 0x1c0) {
			const u8 *c = p + 3 * (bank * 32 + (r - 0x180) / 2);
			l[1] = lo ? (c[0] & 15) << 8 | (c[1] & 15) << 4 | (c[2] & 15) : (c[0] >> 4) << 8 | (c[1] >> 4) << 4 | c[2] >> 4;
		}
	}
}
static void show(int b)                         /* from the next vertical blank on; one after another, so the buffer before is free */
{
	while (!(custom->intreqr & INTF_VERTB)) ;
	custom->cop1lc = (ULONG)cl[b];
	custom->intreq = INTF_VERTB; custom->intreq = INTF_VERTB;
}

/* 0: not taken over (an interlaced view, other buffer layouts, no chip RAM) */
static int sys_off(void)
{
	struct cprlist *c;
	UWORD *s;
	int i, n, b, k;
	oldview = GfxBase->ActiView;
	if (!oldview || !(c = oldview->LOFCprList) || oldview->SHFCprList) return 0;
	for (b = 0; b < 3; b++) if (sb[b]->sb_BitMap->BytesPerRow != sb[0]->sb_BitMap->BytesPerRow) return 0;
	s = c->start; n = c->MaxCount;
	if (*s & 1 && !(s[1] & 1)) { s += 2; n--; }     /* the wait for the screen's top: ours start at line 0 */
	for (i = 0; i < n && !(s[2 * i] == 0xffff && s[2 * i + 1] == 0xfffe); i++) ;
	if (i == n) return 0;
	clsize = (8 + i + 1) * 4;
	for (b = 0; b < 3; b++) {
		UWORD *d = cl[b] = AllocMem(clsize, MEMF_CHIP);
		if (!d) return 0;
		for (k = 0; k < 8; k++) { *d++ = 0x142 + 8 * k; *d++ = 0; }   /* SPRxCTL: no sprite armed, sprite DMA is off */
		for (k = 0; k < i; k++) {
			UWORD r = s[2 * k], v = s[2 * k + 1];
			if (!(r & 1) && r >= 0xe0 && r < 0x100) {       /* BPLxPTH/L: this buffer's planes */
				ULONG a = (ULONG)sb[b]->sb_BitMap->Planes[(r - 0xe0) >> 2];
				v = r & 2 ? a : a >> 16;
			}
			*d++ = r; *d++ = v;
		}
		*d++ = 0xffff; *d++ = 0xfffe;
		cop_palette(cl[b], aga_pal);
	}
	if (!(ciaares = OpenResource((STRPTR)"ciaa.resource"))) return 0;
	CacheClearU();
	lostA = lostB = 0;
	LoadView(NULL); WaitTOF(); WaitTOF();
	OwnBlitter(); WaitBlit();
	Forbid();
	s_intena = custom->intenar; s_dmacon = custom->dmaconr; s_adkcon = custom->adkconr; s_intreq = custom->intreqr;
	vec = SysBase->AttnFlags & AFF_68010 ? (ULONG *)Supervisor((ULONG (*)())getvbr) : 0;
	custom->intena = 0x7fff;
	custom->intreq = 0x7fff; custom->intreq = 0x7fff;
	custom->dmacon = DMAF_ALL & ~DMAF_AUDIO;        /* the sound keeps its channels */
	old2 = vec[0x68 / 4]; old6 = vec[0x78 / 4];
	vec[0x68 / 4] = (ULONG)l2stub; vec[0x78 / 4] = (ULONG)l6stub;
	custom->cop1lc = (ULONG)cl[0]; custom->copjmp1 = 0;
	custom->dmacon = DMAF_SETCLR | DMAF_MASTER | DMAF_RASTER | DMAF_COPPER | DMAF_BLITTER;
	own = 1;
	custom->intena = INTF_SETCLR | INTF_INTEN | INTF_PORTS | INTF_EXTER;
	return 1;
}

static void sys_on(void)
{
	if (!own) return;
	custom->intena = 0x7fff;
	(void)custom->dmaconr; while (custom->dmaconr & DMAF_BLTDONE) ;
	own = 0;
	vec[0x68 / 4] = old2; vec[0x78 / 4] = old6;
	custom->cop1lc = (ULONG)GfxBase->copinit;
	custom->dmacon = DMAF_ALL & ~DMAF_AUDIO;
	custom->dmacon = DMAF_SETCLR | (s_dmacon & DMAF_ALL & ~DMAF_AUDIO);
	custom->adkcon = 0x7fff; custom->adkcon = INTF_SETCLR | s_adkcon;
	custom->intreq = 0x7fff; custom->intreq = INTF_SETCLR | s_intreq;
	custom->intena = INTF_SETCLR | s_intena;
	Permit();
	if (lostA) SetICR(ciaares, CIAICRF_SETCLR | lostA);     /* timers and the rest the OS's handlers missed */
	if (lostB) SetICR(ciares, CIAICRF_SETCLR | lostB);
	LoadView(oldview); WaitTOF(); WaitTOF();
	RethinkDisplay();
	DisownBlitter();
}


static ULONG black(int b, int high)             /* all of a buffer; the ticks it took */
{
	const ULONG t0 = eclock();
	int y, x, p;
	if (P96Base) {
		struct RenderInfo ri;
		const LONG lock = p96LockBitMap(sb[b]->sb_BitMap, &ri);
		if (!lock) return 1;
		for (y = 0; y < high; y++) { volatile ULONG *d = (ULONG *)(ri.Memory + y * (long)ri.BytesPerRow); for (x = W / 8; x; x--) { d[0] = 0; d[1] = 0; d[2] = 0; d[3] = 0; d += 4; } }
		p96UnlockBitMap(sb[b]->sb_BitMap, lock);
	} else for (p = 0; p < 8; p++) for (y = 0; y < high; y++) {
		volatile ULONG *d = (ULONG *)(sb[b]->sb_BitMap->Planes[p] + y * (long)sb[b]->sb_BitMap->BytesPerRow);
		for (x = 0; x < 10; x++) *d++ = 0;
	}
	return eclock() - t0;
}

static int aga;
static ULONG drawing, showing;                  /* E clock ticks */
static int picture(int b, int card, float t)    /* into buffer b and on the screen; card: 1 the first, 2 the last. 0: not now */
{
	const ULONG t0 = eclock();
	const Row row = aga ? row_aga : row_rtg;
	struct RenderInfo ri;
	LONG lock = 0;
	ULONG t1;
	if (aga) tobm = sb[b]->sb_BitMap;
	else {
		if (!(lock = p96LockBitMap(sb[b]->sb_BitMap, &ri))) { WaitTOF(); return 0; }
		to = ri.Memory + top * (long)ri.BytesPerRow; tobpr = ri.BytesPerRow; to_was = was[b];
	}
	if (card) play_card(card == 2, row); else play_frame(t, row);
	t1 = eclock(); drawing += t1 - t0;
	if (aga) show(b);
	else {
		p96UnlockBitMap(sb[b]->sb_BitMap, lock);
		while (!ChangeScreenBuffer(scr, sb[b])) WaitTOF();
	}
	showing += eclock() - t1;
	return 1;
}
static void events(void)                        /* with the OS off key() and mouse() do this */
{
	struct IntuiMessage *m;
	if (own) return;
	if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) quit = 1;
	while ((m = (struct IntuiMessage *)GetMsg(win->UserPort))) {
		if (m->Class == IDCMP_RAWKEY && !(m->Qualifier & IEQUALIFIER_REPEAT)) {
			if (m->Code == 0x59 || m->Code == 0x45) quit = 1;
			else if (m->Code == 0x50) fps_on ^= 1;
			else if (!(m->Code & IECODE_UP_PREFIX)) keyed = 1;
		}
		if (m->Class == IDCMP_MOUSEBUTTONS && !(m->Code & IECODE_UP_PREFIX)) clicked = 1;
		ReplyMsg((struct Message *)m);
	}
}
static void card(int b, int which)              /* stays until a key or a mouse button */
{
	keyed = clicked = 0;
	while (!quit && !picture(b, which, 0)) events();
	while (!quit && !keyed && !clicked) { events(); if (!own) WaitTOF(); }
	keyed = clicked = 0;
}

/* STATS: what the pictures on the board wait for besides their own work */
static ULONG spin(void)                         /* ticks for a loop in registers, a fifth of a second or so: longer by what interrupts take */
{
	ULONG n = 20000000;
	const ULONG t = eclock();
	__asm__ volatile("1: subq.l #1,%0\n bne.s 1b" : "+d"(n) : : "cc");
	return eclock() - t;
}
static ULONG spins(void) { const ULONG a = spin(), b = spin(), c = spin(), d = a < b ? a : b; return c < d ? c : d; }     /* what else runs only adds */
static LONG line_ns(void *at, int write)        /* for the first long of each 64 bytes, of 512 KB: they are not in the cache */
{
	volatile ULONG *p = at;
	int n = 8192;
	const ULONG t = eclock();
	if (write) do { *p = 0; p += 16; } while (--n); else do { (void)*p; p += 16; } while (--n);
	return (eclock() - t) * (1e9f / 8192) / efreq;
}

/* not inlined: it saves FPU registers before its first line, so go() looks for the FPU */
static __attribute__((noinline)) const char *run(int stats, long start, long secs, int noammx, int useaga, int usepaula, int say)
{
	struct TagItem mt[] = {
		{ TAG_P96(3), 640 }, { TAG_P96(4), 480 }, { TAG_P96(5), 16 },   /* width, height, depth */
		{ TAG_P96(1), 1UL << 10 | 1UL << 4 }, { TAG_DONE, 0 } };        /* RGBFB_R5G6B5, or its PC order */
	static ULONG grey[2 + 3 * 256];
	ULONG id = INVALID_ID, t0, ft, begin, wiping = 0, drift[2] = { 0, 0 }, busy = 0, idle = 0;
	static struct { ULONG n, all, draw, copy; } scene[16];          /* STATS: pictures, and ticks */
	const int cards = !stats && !secs;
	long drawn = 0, fn = 0, i;
	int b, high, viaahi;
	const char *err;
	float t = 0;

	if (OpenDevice((STRPTR)TIMERNAME, UNIT_ECLOCK, &treq.tr_node, 0)) return "No timer.";
	TimerBase = treq.tr_node.io_Device;
	{ struct EClockVal v; efreq = ReadEClock(&v); }
	per = efreq > 712000 ? 162 : 161;               /* NTSC, PAL */
	ammx = !noammx && has_ammx();
	from = start;
	if (!useaga && (P96Base = OpenLibrary((STRPTR)"Picasso96API.library", 2))) id = p96BestModeIDTagList(mt);
	aga = id == (ULONG)INVALID_ID;
	if (aga) {
		if (P96Base) { CloseLibrary(P96Base); P96Base = 0; }
		if (!(GfxBase->ChipRevBits0 & GFXF_AA_ALICE)) SetChipRev(SETCHIPREV_BEST);     /* booted without SetPatch */
		if (!(GfxBase->ChipRevBits0 & GFXF_AA_ALICE)) return "Masagin needs Picasso96 with a 640x480 mode of 16 bits, or AGA.";
		id = LORES_KEY; W = 320; H = 180; high = GfxBase->DisplayFlags & PAL ? 256 : 200;
		aga_init();
	} else { W = 640; H = 360; high = 480; }
	top = (high - H) / 2;

	if (!aga && !usepaula) ahi_open();
	if ((err = dat_load(say, W, H)) || (err = sound_load(say))) return err;
	if (!ahi) {
		block0 = start * RATE / BLOCK;  /* a whole block: up to 20 ms earlier */
		from = block0 * (float)BLOCK / RATE;
		if (!(chip = AllocMem(2 * BLOCKS * BLOCK, MEMF_CHIP))) return "Not enough chip RAM for the sound.";
	}
	for (b = 0; b < 3 && !aga; b++) {
		if (!(was[b] = big(W * H / 8 * sizeof **was))) return "Not enough memory.";
		for (i = 0; i < W * H / 8; i++) was[b][i] = MIXED;
	}
	blank = AllocVec(12, MEMF_CHIP | MEMF_CLEAR);

	grey[0] = 256UL << 16;                  /* black: the copper lists bring the colours */
	scr = OpenScreenTags(NULL, SA_DisplayID, id, SA_Width, W, SA_Height, high, SA_Depth, aga ? 8 : 16, SA_Type, CUSTOMSCREEN,
			     SA_Quiet, TRUE, SA_ShowTitle, FALSE, SA_Draggable, FALSE, aga ? SA_Colors32 : TAG_IGNORE, (ULONG)grey,
			     SA_Title, (ULONG)"Masagin", TAG_DONE);
	if (!scr) return "Cannot open the screen.";
	win = OpenWindowTags(NULL, WA_CustomScreen, (ULONG)scr, WA_Left, 0, WA_Top, 0, WA_Width, W, WA_Height, high,
			     WA_Borderless, TRUE, WA_Backdrop, TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE, WA_NoCareRefresh, TRUE,
			     WA_SimpleRefresh, TRUE, WA_IDCMP, IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS, TAG_DONE);
	if (!win) return "Cannot open the window.";
	if (blank) SetPointer(win, blank, 1, 16, 0, 0);
	sb[0] = AllocScreenBuffer(scr, NULL, SB_SCREEN_BITMAP);
	sb[1] = AllocScreenBuffer(scr, NULL, 0);
	sb[2] = AllocScreenBuffer(scr, NULL, 0);
	if (!sb[0] || !sb[1] || !sb[2]) return "Not enough memory for three screens.";
	if (!aga) {
		struct RenderInfo ri;
		LONG lock = p96LockBitMap(sb[0]->sb_BitMap, &ri);
		if (lock) p96UnlockBitMap(sb[0]->sb_BitMap, lock);
		if (!lock || (ri.RGBFormat != 10 && ri.RGBFormat != 4)) return "The screen is not RGB565.";
		pc = ri.RGBFormat == 4;
	}
	SetTaskPri(FindTask(NULL), 5);
	if (!ahi && !paula_start()) return "Both CIA-B timers are in use.";
	if (aga && !sys_off()) return "Cannot take over the display.";
	for (b = 0; b < 3; b++) wiping += black(b, high);       /* the borders stay so; and how fast plain writes are */
	b = 0;
	if (cards) card(++b, 1);
	if (!quit && !music_start()) return "AHI does not play.";
	if (stats) { spin(); busy = spins(); }  /* the sound plays by the second one */
	timed = stats;
	drawing = showing = 0;
	ft = begin = eclock();

	while (events(), !quit && !clicked) {
		const ULONG d0 = drawing, c0 = copying;
		int k;
		if (!drift[0] && !ahi && !own) drift[0] = os_clock() - cia_clock();
		t = music_time();
		if (t >= frames / 44100.f || (secs && t >= start + secs)) break;
		t0 = eclock();
		if (t0 - ft >= efreq) { fps_set((drawn - fn) * 10. * efreq / (t0 - ft) + .5); ft = t0; fn = drawn; }
		b = b == 2 ? 0 : b + 1;
		if (timed) timed = 1 + (drawn & 7);
		if (!picture(b, 0, t)) continue;
		drawn++;
		k = t / PLAY_SCENE; if (k > 15) k = 15;
		scene[k].n++; scene[k].all += eclock() - t0; scene[k].copy += copying - c0; scene[k].draw += drawing - d0 - (copying - c0);
	}
	begin = eclock() - begin;
	if (cards && !quit && !clicked) card(b == 2 ? 0 : b + 1, 2);
	if (!ahi && !own) drift[1] = os_clock() - cia_clock();
	sys_on();
	viaahi = ahi != 0;
	music_stop();
	if (stats) idle = spins();              /* before the Shell has anything to print */
	if (stats && drawn) {
		LONG a[7];
		#define TENTHS(at, n) (a[at] = (n), a[at + 1] = a[at] % 10, a[at] /= 10)
		#define MS(e, n) (LONG)(1e4 * (e) / efreq / (n) + .5)
		for (i = 0; i < 16; i++) if (scene[i].n) {
			static const char *const names[16] = { PLAY_SCENES };
			a[0] = (LONG)names[i];
			TENTHS(1, (LONG)(10. * efreq * scene[i].n / scene[i].all + .5));
			TENTHS(3, MS(scene[i].draw, scene[i].n)); TENTHS(5, MS(scene[i].copy, scene[i].n));
			VPrintf((STRPTR)"%-16s %3ld.%ld a second, drawing %3ld.%ld ms, copying %3ld.%ld ms\n", a);
		}
		a[0] = (LONG)(aga ? "AGA" : "Picasso96"); a[1] = W; a[2] = H; a[3] = (LONG)(ammx ? "AMMX" : "C"); a[4] = (LONG)(play_blur > 1 ? "blur" : "no blur");
		TENTHS(5, (LONG)(10. * efreq * drawn / begin + .5));
		VPrintf((STRPTR)"%s %ldx%ld, %s, %s: %ld.%ld pictures a second\n", a);
		TENTHS(0, MS(drawing - copying, drawn));
		VPrintf((STRPTR)"  drawing        %4ld.%ld ms a picture\n", a);
		TENTHS(0, MS(copying, drawn));
		VPrintf((STRPTR)(aga ? "  to chip RAM    %4ld.%ld ms, with colours and planes\n" : "  to the card    %4ld.%ld ms\n"), a);
		TENTHS(0, MS(showing, drawn));
		VPrintf((STRPTR)"  page flip      %4ld.%ld ms\n", a);
		a[2] = 3L * W * high * (aga ? 1 : 2);
		TENTHS(0, (LONG)(a[2] * 1e-5 * efreq / wiping + .5));
		VPrintf((STRPTR)"  plain writes there %ld.%ld MB a second\n", a);
		TENTHS(0, MS(reading, 1000)); TENTHS(2, MS(decoding, 1000));
		VPrintf((STRPTR)"  the sound: read in %ld.%ld s, decoded in %ld.%ld s\n", a);
		a[0] = (LONG)(viaahi ? ahiname : "Paula"); TENTHS(1, (LONG)(10 * t));
		VPrintf((STRPTR)"  played by %s, up to second %ld.%ld\n", a);
		if (drift[1]) { a[0] = drift[1] - drift[0]; a[1] = begin; VPrintf((STRPTR)"  its timer against the E clock: %ld ticks off in %ld\n", a); }
		a[0] = draw_lost;
		VPrintf((STRPTR)"  shapes left out for want of room: %ld\n", a);
		TENTHS(0, busy > idle ? (LONG)(1e3f * (busy - idle) / busy) : 0); a[2] = busy; a[3] = idle;
		VPrintf((STRPTR)"  the sound takes %ld.%ld %% of the processor (%ld ticks with it, %ld without)\n", a);
		a[0] = (LONG)mem[0]; a[1] = (LONG)mem[1]; a[2] = (LONG)scene; a[3] = (LONG)a;     /* below 01000000 the board does not cache */
		VPrintf((STRPTR)"  shapes at %08lx, drawing at %08lx, data at %08lx, stack at %08lx\n", a);
		a[0] = line_ns(mem[0], 0); a[1] = line_ns(mem[1], 0); a[2] = line_ns(mem[1], 1);        /* nothing is drawn any more */
		VPrintf((STRPTR)"  64 bytes not in the cache: %ld and %ld ns to read, %ld to write\n", a);
	}
	return 0;
}

static void cleanup(void)
{
	int i;
	sys_on();                                       /* a no-op unless the OS is off */
	music_stop();                                   /* a no-op unless it runs */
	if (scr && sb[0]) while (!ChangeScreenBuffer(scr, sb[0])) WaitTOF();
	WaitTOF(); WaitTOF();                           /* the other buffers are off the screen */
	for (i = 2; i >= 0; i--) if (sb[i]) FreeScreenBuffer(scr, sb[i]);
	if (win) CloseWindow(win);
	if (scr) CloseScreen(scr);
	if (chip) FreeMem(chip, 2 * BLOCKS * BLOCK);
	if (blank) FreeVec(blank);
	for (i = 0; i < 3; i++) if (cl[i]) FreeMem(cl[i], clsize);
	while (mems) FreeVec(mem[--mems]);
	if (P96Base) CloseLibrary(P96Base);
	if (TimerBase) CloseDevice(&treq.tr_node);
}

int go(void)
{
	struct Process *pr;
	struct Message *wb = 0;
	struct RDArgs *ra = 0;
	LONG arg[7] = { 0 };
	const char *err = 0;
	int rc = 20;

	pr = (struct Process *)FindTask(NULL);
	if (!pr->pr_CLI) { WaitPort(&pr->pr_MsgPort); wb = GetMsg(&pr->pr_MsgPort); }
	DOSBase = (struct DosLibrary *)OpenLibrary((STRPTR)"dos.library", 39);
	IntuitionBase = (struct IntuitionBase *)OpenLibrary((STRPTR)"intuition.library", 39);
	GfxBase = (struct GfxBase *)OpenLibrary((STRPTR)"graphics.library", 39);
	if (DOSBase && IntuitionBase && GfxBase) {
		UtilityBase = (struct UtilityBase *)DOSBase->dl_UtilityBase;
		if (!wb && !(ra = ReadArgs((STRPTR)"STATS/S,FROM/N,TIME/N,NOAMMX/S,NOBLUR/S,AGA/S,PAULA/S", arg, NULL))) PrintFault(IoErr(), (STRPTR)"Masagin");
		else {
			const BYTE pri = pr->pr_Task.tc_Node.ln_Pri;
			const long start = arg[1] ? *(LONG *)arg[1] : 0, secs = arg[2] ? *(LONG *)arg[2] : 0;
			const BPTR con = wb ? Open((STRPTR)"CON:0/20/400/60/Masagin", MODE_NEWFILE) : 0, old = con ? SelectOutput(con) : 0;     /* loading takes a minute */
			if (arg[4]) play_blur = 1;
			err = start < 0 || start >= PLAY_LEN || secs < 0 ? "FROM and TIME are seconds, and the song has 474." :
			      /* bit 7: AFF_68060. FPU40: on a 68060 its library sets it, and switches the FPU on */
			      !(SysBase->AttnFlags & (AFF_68040 | 1 << 7)) || !(SysBase->AttnFlags & AFF_FPU40) ?
			      "Masagin needs a 68080, or a 68040 or 68060 with an FPU and its library." : run(arg[0] && !wb, start, secs, arg[3], arg[5], arg[6], !wb || con);
			cleanup();
			if (con) { SelectOutput(old); Close(con); }
			SetTaskPri((struct Task *)pr, pri);
			rc = err ? 10 : 0;
			if (err && !wb) { PutStr((STRPTR)err); PutStr((STRPTR)"\n"); }
			if (err && wb) {
				struct EasyStruct es = { sizeof es, 0, (STRPTR)"Masagin", (STRPTR)err, (STRPTR)"OK" };
				EasyRequestArgs(NULL, &es, NULL, NULL);
			}
		}
		if (ra) FreeArgs(ra);
	}
	if (GfxBase) CloseLibrary((struct Library *)GfxBase);
	if (IntuitionBase) CloseLibrary((struct Library *)IntuitionBase);
	if (DOSBase) CloseLibrary((struct Library *)DOSBase);
	if (wb) { Forbid(); ReplyMsg(wb); }
	return rc;
}

/* a shell gives 4 KB of stack: too little for the scenes, and for Picasso96 under them */
#define STACK 32768
int on_stack(struct StackSwapStruct *s, int (*f)(void));
__asm__(".text\n.balign 4\non_stack: move.l 4(%sp),%d0\n move.l 8(%sp),%d1\n movem.l %a2-%a3/%a6,-(%sp)\n move.l %d0,%a2\n move.l %d1,%a3\n"
	" move.l 4.w,%a6\n move.l %a2,%a0\n jsr -732(%a6)\n jsr (%a3)\n move.l %d0,%a3\n move.l 4.w,%a6\n move.l %a2,%a0\n jsr -732(%a6)\n" /* StackSwap */
	" move.l %a3,%d0\n movem.l (%sp)+,%a2-%a3/%a6\n rts\n");
__attribute__((used, section(".text.unlikely"))) int _start(void)
{
	struct StackSwapStruct s;
	int rc = 20;
	SysBase = *(struct ExecBase *volatile *)4;
	if ((s.stk_Lower = AllocMem(STACK, MEMF_ANY))) {
		s.stk_Upper = (ULONG)s.stk_Lower + STACK; s.stk_Pointer = (APTR)s.stk_Upper;
		rc = on_stack(&s, go);
		FreeMem(s.stk_Lower, STACK);            /* after the second swap this is ours again */
	}
	return rc;
}
