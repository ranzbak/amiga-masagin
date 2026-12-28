/* The bench of docs/plan.md, phase 0. On the simulated core it logs clocks and checksums, on the PC (HOST) names and the same checksums:
   bench.sh puts them side by side. What else the PC does with it: host.c */
#ifdef HOST
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef short s16;
#define INLINE static inline __attribute__((always_inline))
#ifdef HOST
static u32 clock_(void) { return 0; }
#else
#include "bench_start.h"
INLINE u32 clock_(void) { __asm__ volatile("nop"); return *(volatile u32 *)0x0100F2AC; }
#endif
#include "copy.h"
#include "c2p.h"
#include "adpcm.h"
#include "loops.c"

static u32 *band, *frame, *card, *line;
static s16 *cells; static u8 *marks, *was; static u16 *was_any;
static const int *blob;         /* pictures: how many; how many of them are polygons; where each begins, in longs */
static u32 seed;
static u32 rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; return seed ^= seed << 5; }
/* of longs; where they are shorts, -n: the PC has the two in a long the other way round */
static u32 sum_of(const void *p, int n)
{
	const u32 *q = p; u32 s = 0;
	const int shorts = n < 0; if (shorts) n = -n;
	while (n--) { const u32 v = *q++; s = (s << 1 | s >> 31) + v; if (shorts) s -= (v >> 16) * 0xffff; }
	return s;
}

#ifdef HOST
#define FLUSH ((void)0)
#define STAMP ((void)0)
static void report(const char *name, const char *unit, u32 n, u32 cold, u32 warm, u32 sum) { (void)cold; (void)warm; printf("%s|%s|%u|%08x\n", name, unit, n, sum); }
static char namebuf[200];
#define NAME(...) (sprintf(namebuf, __VA_ARGS__), namebuf)
#else
#define FLUSH __asm__ volatile("nop\n cpusha %bc\n nop")
#define STAMP stamp()           /* PROFILE=1: from here, to here */
#define LOG (*(volatile u32 *)0x0100F104)
static void report(const char *name, const char *unit, u32 n, u32 cold, u32 warm, u32 sum) { (void)name; (void)unit; (void)n; LOG = cold; LOG = warm; LOG = sum; }
#define NAME(...) ""
#endif
/* RUN twice, each time after PREP: with empty caches, and with what the first time left in them */
#define BENCH(name, unit, n, PREP, RUN, buffer, longs) do { u32 t_, c_, w_; PREP; FLUSH; t_ = clock_(); RUN; c_ = clock_() - t_; PREP; t_ = clock_(); RUN; w_ = clock_() - t_; \
	report(name, unit, n, c_, w_, sum_of(buffer, longs)); } while (0)

/* 8 rows of spans w wide, one each pitch pixels, half covered at both ends; the first begins at x = at, or a pixel further right in each row */
static void mark(int y, int x, int v) { cells[y * STRIDE + x] += v; marks[y * MARKS + (x >> 2)] = 1; }
static int spans(int w, int pitch, int at)
{
	int y, x, n = 0;
	for (y = 0; y < 8; y++) for (x = at < 0 ? y : at; x + w + 1 < W; x += pitch, n++) { mark(y, x, 128); mark(y, x + 1, 128); mark(y, x + w, -128); mark(y, x + w + 1, -128); }
	return n;
}
static void paint(u32 *p, int longs, int busy) { seed = 1; while (longs--) *p++ = busy ? rnd() & 0xffffff : 0x203040; }
static void full_rows(void) { int y; for (y = 0; y < 8; y++) mark(y, 0, 256); }
/* the way out: from 32 bits to 565 first */
static int out_how;             /* 0 nothing, 1 to_card, 2 to_card_any */
static u32 whole, idle;         /* the checksum of a picture, and the clocks it took */
static int checked;
static __attribute__((noinline)) void to_card_1(u32 *d, const u32 *s, u8 *w) { to_card(d, s, w, W / 8); }
static __attribute__((noinline)) void to_card_2(u32 *d, const u32 *s, u16 *w) { to_card_any(d, s, w, W / 8); }
static void out(int y, const void *row, int deep)
{
	const u32 *s = row;
	if (checked) { const u32 t = clock_(); whole = whole * 5 + sum_of(row, W / (2 - deep)); idle += clock_() - t; }
	if (!out_how) return;
	if (deep) { to_565(line, s, W / 2); s = line; }
	if (out_how == 1) to_card_1(card + y * (W / 2), s, was + y * (W / 8)); else to_card_2(card + y * (W / 2), s, was_any + y * (W / 8));
}
static void lines_out(const u32 *p) { int y; for (y = 0; y < 16; y++) out(y, p + (y & 7) * (W / 2), 0); }

static Pt points[1024];
static s16 raw[2048];
/* a ring of n edges, h sixteenths high, going dx sixteenths sideways */
static void zigzag(int n, int h, int dx) { int i; for (i = 0; i < n; i++) { points[i].x = 160 + (i * 37 & 4095) + (i & 1 ? dx : 0); points[i].y = 3 + (i * 5 & 15) + (i & 1 ? h : 0); } }
static void clear_cells(void) { int i; for (i = 0; i < 8 * STRIDE; i++) cells[i] = 0; for (i = 0; i < 8 * MARKS; i++) marks[i] = 0; }
static __attribute__((noinline)) void make(int n, int ls) { if (ls == 2) ring_in(points, n, 2, 5); else if (ls) ring_in(points, n, 1, 4); else ring_in(points, n, 0, 3); }
static void again(void) { int i; for (i = 0; i < 100; i++) heads[i] = 0; head = heads; nedge = 1; }
static void draw(int n, int ls) { int b; for (b = 0; b < n; b++) if (ls == 2) edges2(b, cells, marks, 3); else if (ls) edges1(b, cells, marks, 3); else edges0(b, cells, marks, 3); }

static const char *const modes[6] = { "opaque", "alpha", "add", "sub", "invert", "multiply" }, *const by[2] = { "C", "AMMX" };
static Rows r;
static int deep;
static void rows_in(int mode, int end)
{
	r.at = (char *)band; r.cells = cells; r.marks = marks; r.x = 0; r.end = end; r.rows = 8; r.colour = deep ? 0xe08040 : 0xe408;
	r.alpha = mode == OPAQUE || mode >= INVERT ? 256 : 160; r.tint[0] = 0x1000; r.tint[1] = 0x3000; r.tint[2] = 0xf000; r.right[0] = 0x18; r.right[1] = 0x11; r.right[2] = -0x10; r.down[0] = 0x140; r.down[1] = -0x170; r.down[2] = 0x20;
}
#define BYTES (deep ? W * 4 : W * 2)
#define ROWS_BENCH(name, unit, n, mode, shade, busy, PREP) do { rows_in(mode, 160); \
	BENCH(name, unit, n, (paint(band, W * 8 / (2 - deep), busy), PREP), resolve_for(deep, shade, mode)(&r), band, W * 8 / (2 - deep)); } while (0)
static void a_spans(void)       /* what a span costs beside its pixels: some widths, 24 pixels between them */
{
	static const int widths[] = { 4, 16, 64, 128 };
	int mode, i, n;
	for (deep = 0; deep < 2; deep++) for (mode = OPAQUE; mode <= ALPHA; mode++) for (ammx = 0; ammx < 2 - deep; ammx++) for (i = 0; i < 4; i++) {
		const int w = widths[i];
		n = spans(w, w + 24, -1); clear_cells();
		ROWS_BENCH(NAME("spans %d wide, %s, %d bits, %s", w, modes[mode], deep ? 32 : 16, by[ammx]), "span", n, mode, 0, 0, spans(w, w + 24, -1));
	}
	/* the same 32 wide, by where they begin */
	deep = 0; ammx = 1;
	for (i = 0; i < 4; i++) {
		n = spans(32, 56, i); clear_cells();
		ROWS_BENCH(NAME("spans 32 wide from x mod 4 = %d, opaque, 16 bits, AMMX", i), "span", n, OPAQUE, 0, 0, spans(32, 56, i));
	}
	for (ammx = 0; ammx < 2; ammx++) for (i = 0; i < 2; i++) {
		deep = 0; rows_in(OPAQUE, i ? 160 : 16);
		BENCH(NAME("row of nothing, %d wide, %s", i ? 640 : 64, by[ammx]), "row", 8, , resolve_for(0, 0, OPAQUE)(&r), band, 1);
	}
}
/* all kinds of rows with anything in them: only for the checksums, of the pixels and of what is left of the cells and marks */
static int at_random(int more)
{
	int y, x, left = 0;
	for (y = 0; y < 8 && more; y++) for (x = rnd() & 63, r.x = 2, r.end = 157; x < 624; x += rnd() % (rnd() & 1 ? 9 : 90)) if (x >= 8) { const int v = (int)(rnd() % 5 - 2) * 64, f = (int)(rnd() % 65); mark(y, x, v - f); cells[y * STRIDE + x + 1] += f; }
	for (x = 0; x < 8 * STRIDE; x++) left += cells[x] != 0;
	for (x = 0; x < 8 * MARKS; x++) left += marks[x];
	return left;
}
static void a_check(void)
{
	int shade, mode, k, left, i, n;
	for (k = 0; k < 12; k++) {              /* edges of all kinds, over the sides of the screen, too */
		const int ls = k % 3, wide = 100 << k % 5 * 2, high = 20 << k % 4 * 2;
		seed = 99 + k; for (i = 0; i < 256; i++) { points[i].x = (int)(rnd() % (W * 16 + 2 * wide)) - wide; points[i].y = (int)(rnd() % (H * 16 + 800)) - 400; if (i & 1) { points[i].x = points[i - 1].x + (int)(rnd() % (2 * wide)) - wide; points[i].y = points[i - 1].y + (int)(rnd() % high); } }
		again(); for (i = 0; i < 8; i++) if (ls == 2) ring_in(points + 32 * i, 32, 2, 5); else if (ls) ring_in(points + 32 * i, 32, 1, 4); else ring_in(points + 32 * i, 32, 0, 3);
		#ifndef HOST
		in_asm = 1;
		#endif
		for (i = left = 0; i < H / 8; i++) { left = left * 5 + sum_of(cells, -STRIDE * 4); for (n = 0; n < MARKS * 8; n++) left = left * 3 + marks[n]; clear_cells(); if (ls == 2) edges2(i, cells, marks, 3); else if (ls) edges1(i, cells, marks, 3); else edges0(i, cells, marks, 3); }
		clear_cells(); report(NAME("check %d, edges", k), "-", 1, 0, 0, left);
	}
	deep = 0;
	for (shade = 0; shade < 2; shade++) for (mode = OPAQUE; mode <= MULTIPLY; mode++) for (k = 0; k < 4; k++) {
		rows_in(mode, 160); paint(band, W * 4, k & 1); seed = k * 77 + mode + 1; at_random(1); for (i = 0; i < 3 && k; i++) r.right[i] = k == 1 ? 0 : k == 2 ? r.right[i] * 3 : 1 - i; if (k & 2) { r.alpha = 256 - r.alpha + 20; r.colour = rnd() & 0xffff; }
		ammx = 1; resolve_for(0, shade, mode)(&r); left = at_random(0); clear_cells();
		report(NAME("check %d, %s%s", k, modes[mode], shade ? ", ramp" : ""), "-", 1, left, 0, sum_of(band, W * 4) + left);
	}
}
static void a_pixels(void)      /* rows of 640; what is below in one colour, or each pixel another */
{
	int mode, i, n;
	for (deep = 0; deep < 2; deep++) for (n = 0; n < 2; n++) for (mode = n; mode <= MULTIPLY; mode++) for (ammx = 0; ammx < 2 - deep; ammx++) {
		ROWS_BENCH(NAME("%s, %d bits%s, %s", modes[mode], deep ? 32 : 16, mode ? n ? ", over many colours" : ", over one colour" : "", by[ammx]), "pixel", W * 8, mode, 0, n, full_rows());
	}
	for (deep = 0; deep < 2; deep++) for (mode = OPAQUE; mode <= MULTIPLY; mode++) for (ammx = 0; ammx < 2 - deep; ammx++)
		ROWS_BENCH(NAME("ramp, %s, %d bits, %s", modes[mode], deep ? 32 : 16, by[ammx]), "pixel", W * 8, mode, 1, 0, full_rows());
	deep = 0; ammx = 1; clear_cells(); for (mode = OPAQUE; mode <= MULTIPLY; mode++) { spans(16, 40, -1); ROWS_BENCH(NAME("spans 16 wide, ramp, %s, 16 bits, AMMX", modes[mode]), "span", 128, mode, 1, 1, spans(16, 40, -1)); }
	/* a whole-frame buffer: 32 rows of it are more than the cache, too, in 32 bits; cells and marks as in a band */
	for (deep = 0; deep < 2; deep++) for (mode = OPAQUE; mode <= ALPHA; mode++) for (ammx = 0; ammx < 2 - deep; ammx++) {
		rows_in(mode, 160);
		BENCH(NAME("%s, %d bits, no bands, %s", modes[mode], deep ? 32 : 16, by[ammx]), "pixel", W * 64, paint(frame, W * 32 * (1 + deep), 0),
			{ for (i = 0; i < 8; i++) { full_rows(); r.at = (char *)frame + i * 8 * BYTES; resolve_for(deep, 0, mode)(&r); } }, frame, W * 32);
	}
}
static void a_edges(void)       /* made, then drawn */
{
	static const char *const names[5] = { "edges that cross no line", "edges 1 row high", "edges 4 rows high", "edges 30 rows high", "edges 30 rows high, 60 wide" };
	static const int tall[5] = { 1, 16, 64, 480, 480 }, side[5] = { 3, 5, 20, 150, 960 };
	int i, n, ls, k, how;
	(void)names;
	for (i = 0; i < 5; i++) {
		zigzag(256, tall[i], side[i]); if (!i) for (n = 0; n < 256; n++) points[n].y = 40;
		BENCH(NAME("%s: made", names[i]), "edge", 256, again(), make(256, 2), heads, -1);
		if (i) for (ls = 2; ls >= 0; ls--) for (how = 0; how < 2; how++) {
			#ifndef HOST
			in_asm = how;
			#endif
			again(); make(256, ls);
			for (n = 0, k = 1; k < nedge; k++) n += edge[k].left;
			BENCH(NAME("%s: %d lines a row, %s", names[i], 1 << ls, how ? "asm" : "C"), "crossing", n, (again(), make(256, ls), clear_cells()), draw(5, ls), cells, -STRIDE * 4);
		}
	}
	clear_cells();
}
static void a_rest(void)        /* the way out: 16 rows; points */
{
	static const float m[9] = { 3.1f, -1.7f, 3000, 1.6f, 2.9f, 1500, .00001f, .00002f, 1 }; static const int whole[6] = { 3174, -1740, 3072000, 1638, 2969, 1536000 };
	int i, n;
	for (n = 0; n < 2; n++) BENCH(NAME("32 bits to 565, %s", n ? "each pixel another" : "one colour"), "pixel", W * 16, paint(band, W * 8, n), { for (i = 0; i < 16; i++) to_565(line, band + (i & 7) * W, W / 2); }, line, W / 2);
	for (out_how = 1; out_how < 3; out_how++) for (n = 0; n < 2; n++) BENCH(NAME("to_card%s, %s", out_how == 1 ? "" : "_any", n ? "each pixel another" : "one colour, there already"), "pixel", W * 16,
		{ paint(band, W * 4, 1); if (!n) { for (i = 0; i < W * 4; i++) band[i] = 0x30403040; lines_out(band); } }, lines_out(band), card, 1);
	out_how = 1; BENCH("to_card, black, there already", "pixel", W * 16, { for (i = 0; i < W * 4; i++) band[i] = 0; lines_out(band); }, lines_out(band), card, 1);
	seed = 5; for (i = 0; i < 2048; i++) raw[i] = (int)rnd() >> 21;
	BENCH("points, floats", "point", 1024, , move_flat(points, raw, 1024, m), &r, 1);
	BENCH("points, floats, tilted", "point", 1024, , move_tilted(points, raw, 1024, m), &r, 1);
	BENCH("points, whole numbers", "point", 1024, , move_whole(points, raw, 1024, whole, 10), points, 2048);
}
static void a_sound(void)       /* and AGA */
{
	int i, state[4];
	s16 *const pcm = (s16 *)frame;
	u8 *const in = (u8 *)band;
	u32 s = 0;
	seed = 9; for (i = 0; i < 4096; i++) in[i] = rnd() >> 9;
	BENCH("adpcm_decode, noise", "stereo sample", 4096, for (i = 0; i < 4; i++) state[i] = 0, adpcm_decode(in, pcm, 4096, state), state, 4);
	for (i = 0; i < 8192; i++) s = (s << 1 | s >> 31) + pcm[i];
	BENCH("(the samples of that)", "-", 1, , , &s, 1);
	for (i = 0; i < 16 * 128; i++) {
		const int p = i >> 7, c = i & 127, d = (p * 7 & 15) * 2 + 1;
		levels[p][c] = c < 32 ? 42 * (c * 5 * 32 / 31 + d >> 5) : c < 96 ? 6 * ((c - 32) * 6 * 32 / 63 + d >> 5) : (c - 96) * 5 * 32 / 31 + d >> 5;
	}
	paint(band, 160 * 8, 1);
	BENCH("AGA: 565 to 252 colours", "pixel", 320 * 8, , { for (i = 0; i < 8; i++) to_index(line + 80 * i, (u16 *)(band + 160 * i), 80, i); }, line, 640);
	BENCH("AGA: c2p32, stored to uncached memory", "pixel", 320 * 8, for (i = 0; i < 640; i++) line[i] = i * 0x01030507, { for (i = 0; i < 8; i++) to_planes(card + i * 10, line + 80 * i, 10, 1600); }, line, 640);
}
#ifndef PICS
#define PICS -1                 /* which pictures: a bit each */
#endif
#ifndef BANDS
#define BANDS 3                 /* in bands of 1 << BANDS rows */
#endif
/* whole pictures, once each, with empty caches: they are larger than the caches */
static void pictures(int others)
{
	static const struct { int ls, bs, deep, ammx; } how[] = { { 2, BANDS, 0, 1 }, { 1, 3, 0, 1 }, { 2, 3, 0, 0 }, { 2, 4, 0, 1 }, { 2, 3, 1, 1 } };
	static const char hows[] = { 5, 1, 3, 3, 1, 3 };        /* others: how many of these for the demo's; polygons */
	static const char *const part[5] = { "  made", "  cleared", "  edges", "  resolved", "  out" };
	int p, k, i;
	for (p = others ? 0 : blob[1]; p < (others ? blob[1] + 6 : blob[0]); p++) for (k = others && p >= blob[1]; k < (others && p >= blob[1] ? hows[p - blob[1]] : 1); k++) {
		const int *const in = blob + blob[2 + p];
		u32 t;
		if (!(PICS >> p & 1)) continue;
		out_how = p >= blob[1] && !k ? 2 : 0; ammx = how[k].ammx;
		for (i = 0; i < 5; i++) spent[i] = 0;
		for (i = 0; i < W * H / 8; i++) was_any[i] = 1;
		#ifdef HOST
		memset(tally, 0, sizeof tally);
		#endif
		#ifndef HOST
		in_asm = ammx;
		#endif
		whole = idle = 0; checked = 1;
		STAMP; FLUSH; t = clock_(); picture(in + 2, in[!how[k].deep], how[k].ls, how[k].bs, how[k].deep, band, cells, marks, out); t = clock_() - t - idle; STAMP; checked = 0; spent[4] -= idle;
		report(NAME("picture %d, %d lines a row, bands of %d, %d bits, %s", p, 1 << how[k].ls, 1 << how[k].bs, how[k].deep ? 32 : 16, by[how[k].ammx]), "picture", 1, t, t, whole);
		for (i = 0; i < 5 - !out_how; i++) report(part[i], "part", 1, spent[i], spent[i], 0);
		#ifdef HOST
		printf("#"); for (i = 0; i < T_N; i++) printf(" %ld", tally[i]); printf("\n");
		#endif
	}
}
/* The copy to the card of pictures from the demo, each over the one that was on that screen before it, three pictures earlier. The rows
   come from the band, so they are in the cache; the table of what is on the card is not */
static u32 *shots;              /* pairs of pictures in RGB565: before, after */
static void copies(void)
{
	static const char *const how[3] = { "", "to_card (black and white)", "to_card_any (any colour)" };
	int p, y, i;
	for (p = 0; p < 3; p++) for (out_how = 1; out_how < 3; out_how++) {
		const u32 *const before = shots + 2 * p * (W / 2 * H), *const after = before + W / 2 * H;
		u32 t, all = 0;
		(void)how;
		for (i = 0; i < W * H / 8; i++) {
			const u32 *const s = before + 4 * i, a = s[0]; const int flat = a == s[1] && a == s[2] && a == s[3];
			was[i] = !flat ? 0 : !a ? 1 : (a | 0x200020) == ~0u ? 2 : 0; was_any[i] = flat && a >> 16 == (a & 0xffff) && (u16)a != MIXED ? a : MIXED;
		}
		FLUSH;
		for (y = 0; y < H; y += 8) {
			for (i = 0; i < W / 2 * 8; i++) band[i] = after[y * (W / 2) + i];
			t = clock_(); for (i = 0; i < 8; i++) out(y + i, band + i * (W / 2), 0); all += clock_() - t;
		}
		report(NAME("picture %d, %s", p, how[out_how]), "picture", 1, all, all, out_how == 1 ? 0 : sum_of(was_any, -W * H / 16));
	}
}
#ifndef PART                    /* what to run: see bench.sh */
#define PART 511
#endif
static void go(int part)
{
	BENCH("nothing", "-", 1, , , &r, 1);
	if (part & 1) a_spans();
	if (part & 2) a_pixels();
	if (part & 4) a_edges();
	if (part & 8) a_rest();
	if (part & 16) a_sound();
	if (part & 32) pictures(0);
	if (part & 64) copies();
	if (part & 128) pictures(1);
	if (part & 256) a_check();
}
#ifdef HOST
#include "host.c"
#else
__attribute__((used, externally_visible)) int main(void)
{
	/* what a band needs lies side by side; the pictures come at $80000; the card is not cached */
	band = (u32 *)0x100000; cells = (s16 *)0x10b000; marks = (u8 *)0x110400; line = (u32 *)0x111c00; heads = (u16 *)0x113000; order = (u16 *)0x11c000;
	was = (u8 *)0x124000; edge = (Edge *)0x140000; was_any = (u16 *)0x240000; frame = (u32 *)0x300000; card = (u32 *)0x01700000; blob = (const int *)0x80000; shots = (u32 *)0x400000;
	go(PART);
	return 0;
}
#endif
