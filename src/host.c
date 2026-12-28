/* The demo on the PC. host DAT FROM TO STEP: a picture each STEP seconds as PPM on stdout. host DAT times < TIMES: at these times.
   host DAT start, host DAT end: the cards. host DAT order: the same pictures whatever was drawn before them.
   host DAT pieces: the same with whole outlines and without what is off the picture; with -b 1, for points count for the blur.
   host DAT same < TIMES: whether these are the same to the last bit without the shapes that nobody sees.
   host DAT count: what the demo asks of the renderer every 0.5 s, as CSV.
   Before DAT: -b N most copies of a moving shape (4; 1: no blur), -f 4 sample lines a row always, -w the shapes nobody sees, too, -h 320 x 180, -a the same in the colours of AGA */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "play.h"
#include "machine.h"

static u8 out[MAXH][MAXW][3];
static u16 pixels[MAXH][MAXW];
static char seen[MAXH];
static int rows, aga;
static void *big(unsigned long n) { void *const p = aligned_alloc(16, n + 15 & ~15ul); return p ? memset(p, 0xa5, n) : 0; }
static void row(int y, const u32 *l)
{
	int x;
	if (y < 0 || y >= draw_h || seen[y]++) { fprintf(stderr, "row %d again\n", y); exit(2); }
	rows++;
	for (x = 0; x < draw_w; x++) {
		const int c = pixels[y][x] = l[x >> 1] >> (x & 1 ? 0 : 16);
		out[y][x][0] = (c >> 11) * 255 / 31; out[y][x][1] = (c >> 5 & 63) * 255 / 63; out[y][x][2] = (c & 31) * 255 / 31;
	}
	if (aga) {
		u32 last[2] = { 0, 0 }, d[8];
		for (x = 0; x < draw_w; x++) { if (!(x & 31)) aga_32(l + x / 2, d, y, last); memcpy(out[y][x], aga_pal + 3 * (d[x >> 2 & 7] >> 8 * (~x & 3) & 255), 3); }
	}
}
static void check(const char *what, float t)
{
	if (draw_lost) { fprintf(stderr, "%s%.3f: %d lost\n", what, t, draw_lost); exit(2); }
	if (rows != draw_h) { fprintf(stderr, "%s%.3f: %d rows\n", what, t, rows); exit(2); }
	rows = 0; memset(seen, 0, sizeof seen);
}
static void show(float t) { play_frame(t, row); check("", t); }
static void ppm(void)
{
	int y;
	printf("P6 %d %d 255\n", draw_w, draw_h);
	for (y = 0; y < draw_h; y++) fwrite(out[y], 3, draw_w, stdout);
}
static unsigned long sum(void)
{
	unsigned long s = 0; int x, y;
	for (y = 0; y < draw_h; y++) for (x = 0; x < draw_w; x++) s = s * 31 + pixels[y][x];
	return s;
}
/* forward, backward, in no order, and with the other size in between */
static int order(void)
{
	enum { N = 400 };
	static unsigned long first[N];
	unsigned seed = 1; int i, bad = 0;
	#define AT(i) ((i) * PLAY_LEN / N + .037f)
	for (i = 0; i < N; i++) { show(AT(i)); first[i] = sum(); }
	for (i = N - 1; i >= 0; i--) { show(AT(i)); bad += sum() != first[i]; }
	for (i = 0; i < N; i++) {
		const int w = draw_w, h = draw_h, k = (seed = seed * 1103515245 + 12345) / 65536 % N;
		if (!(i & 3)) { draw_init(0, 960 - w, 540 - h); show(AT(k ^ 1)); draw_init(0, w, h); }
		show(AT(k)); bad += sum() != first[k];
	}
	fprintf(stderr, "%d of %d pictures depend on what was drawn before\n", bad, 2 * N);
	return bad != 0;
}
/* What is left out of an outline because it is off the picture changes nothing; what is coarser because it is further away changes edges, a little */
static int pieces(void)
{
	enum { N = 400, MOST = 700 };
	static u8 whole[sizeof out], *const now = (u8 *)out;
	int i, k, bad = 0;
	draw_fine = 1;
	for (i = 0; i < N; i++) {
		unsigned long all; int off = 0;
		play_pieces = 0; show(AT(i)); all = sum(); memcpy(whole, out, sizeof out);
		play_pieces = 1; show(AT(i)); if (sum() != all) { bad++; fprintf(stderr, "%.3f differs\n", AT(i)); }
		play_pieces = 2; show(AT(i)); for (k = 0; k < (int)sizeof out; k++) off += abs(now[k] - whole[k]) > 48;
		if (off > MOST) { bad++; fprintf(stderr, "%.3f: %d colours of pixels are off\n", AT(i), off); }
	}
	return bad != 0;
}
/* with what nobody sees and without it (tools/hide.c) */
static int same(void)
{
	int n = 0, bad = 0; double t;
	for (; scanf("%lf", &t) == 1; n++) {
		static u16 all[MAXH][MAXW];
		play_all = 1; show(t); memcpy(all, pixels, sizeof all);
		play_all = 0; show(t);
		if (memcmp(all, pixels, sizeof all)) { bad++; fprintf(stderr, "%.9g s: not the same\n", t); }
	}
	fprintf(stderr, "%d of %d pictures are not the same without what nobody sees\n", bad, n);
	return bad || !n;
}
int main(int n, char **argv)
{
	static const char *const names[T_N] = { "shapes", "rings", "points", "edges", "lefts", "shapebands", "pieces", "crossings", "clamped", "rows", "blocks", "quiet", "busy",
		"fullruns", "blendruns", "fullpx", "blendpx", "blendnew", "ramppx", "rampblendpx", "hits", "tilted", "masked", "chunks", "stillpx", "stillblendpx", "views", "looks" };
	int w = 640, i; long size;
	const char *what;
	FILE *f;
	void *dat;
#if defined __SANITIZE_ADDRESS__ && defined __SSE__
	__builtin_ia32_ldmxcsr(0x1800);         /* stop at denormal numbers, infinities and NaNs: a 68060 traps on the first */
#endif
	for (argv++; *argv && **argv == '-'; argv++) switch (argv[0][1]) {
	case 'b': play_blur = atoi(*++argv); break;
	case 'f': draw_fine = 1; break;
	case 'w': play_all = 1; break;
	case 'a': aga = 1; aga_init();          /* and */ __attribute__((fallthrough));
	case 'h': w = 320;
	}
	if (n < 3 || !argv[0] || !argv[1] || !(f = fopen(argv[0], "rb"))) return 1;
	fseek(f, 0, SEEK_END); size = ftell(f); rewind(f);
	dat = aligned_alloc(16, size + 31 & ~15l);
	if (!dat || fread(dat, 1, size, f) != (size_t)size) return 1;
	fclose(f);
	if (!play_init(dat, size, big, w, w * 9 / 16)) { fprintf(stderr, "%s: not a masagin.dat\n", argv[0]); return 1; }
	what = argv[1];
	if (!strcmp(what, "start") || !strcmp(what, "end")) { play_card(*what == 'e', row); check(what, 0); ppm(); }
	else if (!strcmp(what, "order")) return order();
	else if (!strcmp(what, "pieces")) return pieces();
	else if (!strcmp(what, "same")) return same();
	else if (!strcmp(what, "times")) { float t; while (scanf("%f", &t) == 1) { show(t); ppm(); } }
	else if (!strcmp(what, "count")) {
		float t;
		printf("t,edgerows"); for (i = 0; i < T_N; i++) printf(",%s", names[i]);
		printf("\n");
		for (t = .25f; t < 473; t += .5f) {
			memset(tally, 0, sizeof tally); show(t);
			printf("%.2f,%d", t, draw_rows); for (i = 0; i < T_N; i++) printf(",%ld", tally[i]);
			printf("\n");
		}
	} else {
		const double to = atof(argv[2]), step = atof(argv[3]); double t;
		for (t = atof(what); t < to; t += step) { show(t); ppm(); }
	}
	return 0;
}
