/* The renderer's bench: the loops of src/draw.c, src/lines.S and src/ammx.S by themselves, and pictures of the demo through play_frame(). On the
   simulated core it logs clocks and checksums, on the PC (HOST) names and the same checksums: bench.sh puts them side by side */
#include "../../src/draw.c"
int play_init(const void *dat, unsigned long size, void *(*big)(unsigned long), int w, int h);
extern int play_blur;
int move_whole(Pt *out, const s16 *p, int n, const int *m, int shift, int *box), move_tilted(Pt *out, const s16 *p, int n, const float *m, int *box);
void play_frame(float t, Row row);              /* play.h would bring draw.h a second time */
#ifdef HOST
#include <stdio.h>
#include <stdlib.h>
static u32 clock_(void) { return 0; }
#define FLUSH ((void)0)
#define STAMP ((void)0)
static void report(const char *name, const char *unit, u32 n, u32 cold, u32 warm, u32 sum) { (void)cold; (void)warm; printf("%s|%s|%u|%08x\n", name, unit, n, sum); }
static char namebuf[200];
#define NAME(...) (sprintf(namebuf, __VA_ARGS__), namebuf)
#else
#include "bench_start.h"
INLINE u32 clock_(void) { __asm__ volatile("nop"); return *(volatile u32 *)0x0100F2AC; }
#define FLUSH __asm__ volatile("nop\n cpusha %bc\n nop")
#define STAMP stamp()           /* PROFILE=1: from here, to here */
#define LOG (*(volatile u32 *)0x0100F104)
static void report(const char *name, const char *unit, u32 n, u32 cold, u32 warm, u32 sum) { (void)name; (void)unit; (void)n; LOG = cold; LOG = warm; LOG = sum; }
#define NAME(...) ""
#endif
/* RUN twice, each time after PREP: with empty caches, and with what the first time left in them */
#define BENCH(name, unit, n, PREP, RUN, buffer, longs) do { u32 t_, c_, w_; PREP; FLUSH; t_ = clock_(); RUN; c_ = clock_() - t_; PREP; t_ = clock_(); RUN; w_ = clock_() - t_; \
	report(name, unit, n, c_, w_, sum_of(buffer, longs)); } while (0)
static u32 seed;
static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; return seed ^= seed << 5; }
/* of longs; where they are shorts, -n: the PC has the two in a long the other way round */
static u32 sum_of(const void *p, int n)
{
	const any32 *q = p; u32 s = 0;
	const int shorts = n < 0; if (shorts) n = -n;
	while (n--) { const u32 v = *q++; s = (s << 1 | s >> 31) + v; if (shorts) s -= (v >> 16) * 0xffff; }
	return s;
}
static u32 sum_of_marks(u32 s) { int i; for (i = 0; i < BAND * MARKS; i++) s = s * 3 + marks[i]; return s; }

/* ------------------------------------------------------------------ rows */
static const char *const by[2] = { "C", "AMMX" }, *const modes[6] = { "opaque", "alpha", "add", "sub", "invert", "multiply" };
static Rows r;
static void mark(int y, int x, int v) { cells[y * STRIDE + x] += v; marks[y * MARKS + (x >> 2)] = 1; }
static void clear_cells(void) { int i; for (i = 0; i < BAND * STRIDE; i++) cells[i] = 0; for (i = 0; i < BAND * MARKS; i++) marks[i] = 0; }
/* spans w wide, one each pitch pixels, half covered at both ends; the first begins at x = at, or a pixel further right in each row */
static int spans(int w, int pitch, int at)
{
	int y, x, n = 0;
	for (y = 0; y < BAND; y++) for (x = at < 0 ? y : at; x + w + 1 < MAXW; x += pitch, n++) { mark(y, x, 128); mark(y, x + 1, 128); mark(y, x + w, -128); mark(y, x + w + 1, -128); }
	return n;
}
static void full_rows(void) { int y; for (y = 0; y < BAND; y++) mark(y, 0, 256); }
static void below(int busy) { any32 *p = (any32 *)band; int i; seed = 1; for (i = 0; i < BAND * PITCH / 4; i++) p[i] = busy ? rnd() : 0x30403040; }
static void rows_in(int mode, int end)
{
	static const int tint[3] = { 0x1000, 0x3000, 0xf000 }, right[3] = { 0x18, 0x11, -0x10 }, down[3] = { 0x140, -0x170, 0x20 };
	int i;
	r.at = band; r.cells = cells; r.marks = marks; r.x = 0; r.end = end; r.rows = BAND; r.colour = 0x5b57; r.alpha = mode == OPAQUE || mode >= INVERT ? 256 : 160;
	for (i = 0; i < 3; i++) { r.tint[i] = tint[i]; r.right[i] = right[i]; r.down[i] = down[i]; }
}
#define ROWS_BENCH(name, unit, n, mode, shade, busy, CELLS) BENCH(name, unit, n, { clear_cells(); rows_in(mode, 160); below(busy); CELLS; }, resolve_for(shade, mode)(&r), band, BAND * PITCH / 4)
static void a_rows(void)
{
	static const int wide[4] = { 4, 16, 64, 128 };
	int mode, i, n;
	for (mode = OPAQUE; mode <= ALPHA; mode++) for (i = 0; i < 4; i++) for (ammx = 0; ammx < 2; ammx++) {
		clear_cells(); n = spans(wide[i], wide[i] + 24, -1);
		ROWS_BENCH(NAME("spans %d wide, %s, %s", wide[i], modes[mode], by[ammx]), "span", n, mode, 0, 0, spans(wide[i], wide[i] + 24, -1));
	}
	for (i = 160; i >= 16; i -= 144) for (ammx = 0; ammx < 2; ammx++) BENCH(NAME("rows %d wide with nothing in them, %s", 4 * i, by[ammx]), "row", BAND, { clear_cells(); rows_in(OPAQUE, i); }, resolve_for(0, OPAQUE)(&r), band, 8);
	for (n = 0; n < 2; n++) for (mode = n; mode <= MULTIPLY; mode++) for (ammx = 0; ammx < 2; ammx++)
		ROWS_BENCH(NAME("%s%s, %s", modes[mode], mode ? n ? ", over many colours" : ", over one colour" : "", by[ammx]), "pixel", MAXW * BAND, mode, 0, n, full_rows());
	for (n = 0; n < 2; n++) for (mode = OPAQUE; mode <= MULTIPLY; mode++) for (ammx = 0; ammx < 2; ammx++)
		ROWS_BENCH(NAME("ramp%s, %s, %s", n ? " that changes slowly" : "", modes[mode], by[ammx]), "pixel", MAXW * BAND, mode, 1, 0, { full_rows(); for (i = 0; i < 3 && n; i++) r.right[i] = 1 - i; });
	for (n = 2; n < 7; n += 2) BENCH(NAME("through the mask, %s", n == 2 ? "written" : n == 4 ? "read" : "both"), "block of 4 pixels", MAXW / 4 * BAND, { clear_cells(); rows_in(OPAQUE, 160); spans(64, 88, -1); for (i = 0; i < BAND * MAXW; i++) mask[i] = i & 256 ? 255 : 0; },
		through_mask(&r, mask, n), cells, -BAND * STRIDE / 2);
	clear_cells();
}
/* ------------------------------------------------------------------ edges */
static Pt some[256];
static void again(void) { int b; for (b = 0; b < 600; b++) edge[b].next = b + 1 << 4; for (b = 0; b < draw_h / BAND + 2; b++) heads[b] = 0; head = heads; }
static void zigzag(int tall, int side) { int i; seed = 7; for (i = 0; i < 256; i++) { some[i].x = PIX * 40 + i * 70 + (i & 1 ? side : 0); some[i].y = PIX * 40 + (i & 1 ? tall : 0) + (int)(rnd() % 13); } }
/* how: 0 to 2: 1 << how lines a row; 3, 4: a copy of 4, of 2; 5: hard */
static void make(int n, int how) { static const u8 lines[6] = { 0, 1, 2, 0, 1, 0 }; ring_edges(some, n, lines[how], how == 5 ? 0x6000 : 0); left_of_it(some, n, lines[how], how == 5 ? 0x6000 : 0); }
static void add_edges(int b, int how)
{
	static const u8 lines[6] = { 0, 1, 2, 0, 1, 0 };
	const int ls = lines[how], w = how == 5 ? 96 : how > 2 ? 64 : 256 >> ls;
#ifdef __mc68000__
	(how == 5 ? edges_hard : edges_by[how > 2][ls])(edge, heads + b, cells, marks, BAND << ls, draw_w << 16, w);
#else
	edges_in(b, cells, marks, ls, w, how == 5 ? 0x6000 : 0);
#endif
}
static const char *const hows[6] = { "1 line a row", "2 lines", "4 lines", "a copy of 4", "a copy of 2", "hard" };
static void a_edges(void)
{
	static const int tall[4] = { PIX, 4 * PIX, 30 * PIX, 30 * PIX }, side[4] = { 10, 40, 300, 60 * PIX }, rows[4] = { 1, 4, 30, 30 };
	int i, b, how;
	for (i = 0; i < 4; i++) {
		zigzag(tall[i], side[i]);
		BENCH(NAME("edges %d rows high, %d pixels wide: made", rows[i], side[i] / PIX), "edge", 256, again(), make(256, 2), heads, -20);
		for (how = 0; how < 6; how++)
			BENCH(NAME("... drawn, %s", hows[how]), "row of an edge", 256 * rows[i], { again(); make(256, how); clear_cells(); }, for (b = 0; b < 45; b++) if (heads[b]) add_edges(b, how), cells, -BAND * STRIDE / 2);
	}
	clear_cells();
}
/* ------------------------------------------------ only checksums: edges and rows of all kinds */
static void a_check(void)
{
	int k, i, b, mode, shade, x, y;
	for (k = 0; k < 36; k++) {              /* also over the sides of the picture, and on one of 320 pixels */
		const int how = k % 6, wide = 200 << k % 5 * 2, high = 40 << k % 4 * 2;
		u32 s = 0;
		if (k == 30) draw_init(0, 320, 180);
		seed = 99 + k; for (i = 0; i < 256; i++) { some[i].x = (int)(rnd() % (draw_w * PIX + 2 * wide)) - wide; some[i].y = (int)(rnd() % (draw_h * PIX + 800)) - 400; if (i & 1) { some[i].x = some[i - 1].x + (int)(rnd() % (2 * wide)) - wide; some[i].y = some[i - 1].y + (int)(rnd() % high); } }
		again(); make(256, how); clear_cells();
		for (b = 0; b < draw_h / BAND; b++) { add_edges(b, how); if (b % 3 == 2) { s = sum_of_marks(s) * 5 + sum_of(cells, -BAND * STRIDE / 2); clear_cells(); } }
		report(NAME("check %d, edges, %s", k, hows[how]), "-", 1, 0, 0, s);
	}
	draw_init(0, 640, 360);
	for (k = 0; k < 12; k++) {              /* points: whole and tilted, the last ones far outside or behind the picture */
		static s16 in[2 * 64];
		static const int whole_[6] = { 3 * 4096, -4096, 5 << 16, 70000, 9 * 4096, -(7 << 20) };
		const float tilted[9] = { .5f, -.125f, 3000, .25f, .75f, 1000, 1e-5f * (k & 3), -2e-5f * (k / 4), k > 6 ? .75f : 1 };
		int box[5] = { 1 << 30, -(1 << 30), 1 << 30, -(1 << 30), 0 }, n;
		seed = k + 5; for (i = 0; i < 128; i++) { const s16 v = (int)(rnd() % 65536 >> k % 3) - (32768 >> k % 3); ((u8 *)(in + i))[0] = v >> 8; ((u8 *)(in + i))[1] = v; }
		for (i = 0; i < 64; i++) point[i].x = point[i].y = 0;
		n = k % 4 == 3 ? move_whole(point, in, 64, whole_, 12 + k % 5, box) : move_tilted(point, in, 64, tilted, box);
		if (k % 4 != 3) for (i = n; i < 64; i++) point[i].x = point[i].y = 0;           /* what lies behind the first bad one does not matter */
		if (k % 4 != 3 && n < 64) box[0] = box[1] = box[2] = box[3] = box[4] = 0;
		report(NAME("check %d, points, %d", k, k % 4 == 3 ? 64 : n), "-", 1, 0, 0, sum_of(point, 128) * 7 + sum_of(box, 5) * 3 + n);
	}
	ammx = 1;
	for (shade = 0; shade < 2; shade++) for (mode = OPAQUE; mode <= MULTIPLY; mode++) for (k = 0; k < 4; k++) {
		clear_cells(); rows_in(mode, 157); r.x = 2; below(k & 1); seed = k * 77 + mode + 1;
		for (y = 0; y < BAND; y++) for (x = rnd() & 63; x < 624; x += rnd() % (rnd() & 1 ? 9 : 90)) if (x >= 8) { const int v = (int)(rnd() % 5 - 2) * 64, f = (int)(rnd() % 65); mark(y, x, v - f); cells[y * STRIDE + x + 1] += f; }
		for (i = 0; i < 3 && k; i++) r.right[i] = k == 1 ? 0 : k == 2 ? r.right[i] * 3 : 1 - i;
		if (k & 2) { r.alpha = 276 - r.alpha; r.colour = rnd() & 0xffff; }
		resolve_for(shade, mode)(&r);
		report(NAME("check %d, %s%s", k, modes[mode], shade ? ", ramp" : ""), "-", 1, 0, 0, sum_of_marks(sum_of(cells, -BAND * STRIDE / 2)) + sum_of(band, BAND * PITCH / 4));       /* the marks are gone, too */
	}
	clear_cells();
}
/* ------------------------------------------------ pictures: how long play_frame() takes, from empty caches, without the way to the card */
#ifndef TIMES
#define TIMES 192.75, 62.25, 340.25
#endif
#ifndef BLUR
#define BLUR 4                  /* most copies */
#endif
#ifndef HOWS
#define HOWS 1                  /* 1: with AMMX, 2: without, 3: both */
#endif
static u32 whole, idle;
static void a_row(int y, const u32 *l) { const u32 t = clock_(); whole = whole * 5 + sum_of(l, MAXW / 2) + y; idle += clock_() - t; }
static void a_pictures(void)
{
	static const float at[] = { TIMES };
	unsigned i;
	play_blur = BLUR;
	for (i = 0; i < sizeof at / sizeof *at; i++) for (ammx = 1; ammx >= 0; ammx--) if (HOWS >> !ammx & 1) {
		u32 t;
		whole = idle = 0; STAMP; FLUSH; t = clock_(); play_frame(at[i], a_row); t = clock_() - t - idle; STAMP;
		report(NAME("picture at %.2f s, %s", at[i], by[ammx]), "picture", 1, t, t, whole + draw_lost);
	}
}
static void go(void)
{
	BENCH("nothing", "-", 1, , , &r, 1);
	if (PART & 1) a_rows();
	if (PART & 2) a_edges();
	if (PART & 4) a_check();
	if (PART & 8) a_pictures();
}
#ifdef HOST
static void *big(unsigned long n) { return aligned_alloc(16, n + 15 & ~15ul); }
int main(int argc, char **argv)
{
	FILE *const f = fopen(argv[argc - 1], "rb"); long n; void *dat;
	if (!f) return 1;
	fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); dat = big(n);
	if (fread(dat, 1, n, f) != (size_t)n || !play_init(dat, n, big, 640, 360)) return 1;
	go();
	return 0;
}
#else
static void *big(unsigned long n) { return n > 0x100000 ? 0 : (void *)0x100000; }
__attribute__((used, externally_visible)) int main(void)
{
	if (!play_init((void *)0x200000, DATSIZE, big, 640, 360)) return 1;
	go();
	return 0;
}
#endif
