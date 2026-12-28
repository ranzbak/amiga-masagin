/* The renderer: see draw.h, docs/plan.md 4.2 and docs/bench.md. An outline becomes edges; an edge adds, on S = 1 << ls sample lines a row, its
   weight to two cells; the running sum of a row's cells is how much of each pixel is covered, 256 = all. S * the weight = 256.
   src/lines.S has edges_in() again and src/ammx.S resolve(), to the last bit the same: tools/bench checks and times them. */
#include "draw.h"

enum { TALL = 32,                               /* sample lines from which an edge is worked out more exactly */
       ROWS4 = 23500, ROWS2 = 28000,            /* up to so many rows crossed by edges a picture has 4 sample lines a row, or 2: docs/bench.md */
       PITCH = MAXW * 2 };                      /* bytes from a row of a band to the next */
/* What is left of an edge, where it comes into a band. x: 16.16, and ROW for each row of the band above it: so its upper word finds the cell, and
   a quarter of that the mark. dx: a line on; room: lines from there to the end of the band; left: lines of the edge; next: the place of the next
   edge in this band, * 16, and how this one goes: 1 up, 2 * K: 1 << K crossings a row, or 2 * SIDE. src/lines.S knows this */
typedef struct { int x, dx; s16 room, left; u32 next; } Edge;
enum { ROW = STRIDE << 16, SIDE = 3 };          /* it goes over a side of the picture: x is without the rows then */

int draw_w, draw_h, draw_rows, draw_npoint, draw_lost, draw_fine, draw_most, ammx;

#ifdef HOST
long tally[T_N];
#endif

/* ------------------------------------------------------------------ 1: edges */
/* MAXEDGE of them, on a multiple of 16: a cache line each. The free ones hang on edge[0].next, a place * 16: a shape's edges are made when its
   first band comes, in what was used last, for a write to memory that is not in the cache takes longer than the work for an edge */
static Edge *edge;
static int nedge;                                       /* so many may be in use, or fewer */
static u16 *head;                                       /* this shape's: the edges that begin in a band; 0: none */
/* Where an edge is steep, and most are, the lines of a row lie close to their middle: up to half a pixel in a row they count as one crossing there,
   up to a whole one as two. A pixel is off by a sixteenth at most. Then x is the middle of the first row's lines */
INLINE int kind(int dx, int ls)
{
	const u32 wide = (u32)(dx < 0 ? -dx : dx) << ls;
	return !ls || wide <= 1 << 15 ? 0 : ls > 1 && wide <= 1 << 16 ? 1 : ls;
}
INLINE int middle(int dx, int lines) { return dx * (lines - 1) >> 1; }
/* 1 << band: sample lines a band. hard: 0, or what is added to x before it is cut to whole pixels, 0x10000 less it for an edge that goes up */
INLINE void hang(int x, int dx, int y, int end, int up, int ls, int band, int hard)
{
	const u32 at = edge[0].next;
	Edge *const e = (Edge *)((char *)edge + at);
	u16 *const h = head + (y >> band);
	const int in = y & (1 << band) - 1, left = end - y, last = (x += up && hard ? 0x10000 - hard : hard) + dx * (left - 1), S = 1 << ls, far_ = draw_w << 16;
	int k = SIDE;
	if (x >= far_ && last >= far_) return;
	if (x >= 0 && last >= 0 && x < far_ && last < far_) {
		k = kind(dx, ls);
		if (k < ls) { const int part = -y & S - 1; x += middle(dx, !part ? S : part < left ? part : left); }
		x += (in >> ls) * ROW;
	}
	e->x = x; e->dx = dx; e->room = (1 << band) - in; e->left = left; edge[0].next = e->next; e->next = *h << 4 | k << 1 | up; *h = at >> 4;
}
#ifdef __mc68000__              /* src/lines.S: far, too, is 16.16 */
typedef void Rings(const Pt *p, int n, Edge *edge, u16 *head, int lines, int far_, int band, int hard);
Rings ring_1, ring_2, ring_4, ring_hard;
#else
INLINE void one_edge(int ax, int ay, int ak, int bx, int by, int bk, int ls, int band, int lines, int hard)
{
	const int sh = LPIX - ls;
	int up = 0, t, d, h;
	if (ak > bk) { t = ax; ax = bx; bx = t; t = ay; ay = by; by = t; t = ak; ak = bk; bk = t; up = 1; }
	if (bk <= 0 || ak >= lines) return;
	if (ak < 0) ak = 0;
	if (bk > lines) bk = lines;
	d = (bx - ax) * (65536 / PIX); h = by - ay; t = (ak << sh) + (1 << sh >> 1) - ay;
	COUNT(T_EDGE, 1);
	if (bk - ak < TALL) {
		d /= h;                                         /* 1 / PIX of a row on */
		hang(ax * (65536 / PIX) + d * t, bk - ak > 1 ? d * (1 << sh) : 0, ak, bk, up, ls, band, hard);
	} else {                                                /* the same with what the division leaves: a long thin ray shows it */
		const int q = d / h, r = d - q * h, dx = q * (1 << sh) + r * (1 << sh) / h, n = t >> sh;
		t &= (1 << sh) - 1;
		hang(ax * (65536 / PIX) + dx * n + q * t + r * t / h, dx, ak, bk, up, ls, band, hard);
	}
}
/* The edges of a ring, but for those that lie left of the picture. One between two sample lines ends at the first test: most of the short ones */
INLINE void ring_in(const Pt *p, int n, int ls, int band, int hard)
{
	const int sh = LPIX - ls, r = (1 << sh >> 1) - 1;
	int px = p[n - 1].x, py = p[n - 1].y, pk = (py + r) >> sh;
	COUNT(T_POINT, n); COUNT(T_RING, 1);
	do {
		const int x = p->x, y = p->y, k = (y + r) >> sh;
		p++;
		if (k != pk && (x > 0 || px > 0)) one_edge(px, py, pk, x, y, k, ls, band, draw_h << ls, hard);
		px = x; py = y; pk = k;
	} while (--n);
}
#endif
/* Whatever a ring does left of the picture counts only by the lines where it goes there and comes back: one upright edge at 0 */
static void left_edge(int a, int b, int ls, int hard)
{
	const int lines = draw_h << ls;
	a = a < 0 ? 0 : a > lines ? lines : a; b = b < 0 ? 0 : b > lines ? lines : b;
	if (a == b) return;
	COUNT(T_LEFT, 1);
	if (a < b) hang(0, 0, a, b, 0, ls, LBAND + ls, hard); else hang(0, 0, b, a, 1, ls, LBAND + ls, hard);
}
static void left_of_it(const Pt *p, int n, int ls, int hard)
{
	const int sh = LPIX - ls, r = (1 << sh >> 1) - 1;
	int px = p[n - 1].x, py = p[n - 1].y, from = 0, out = 0;
	do {
		const int x = p->x, y = p->y;
		p++;
		if (x <= 0 && px <= 0) { if (!out) { out = 1; from = (py + r) >> sh; } }
		else if (out) { out = 0; left_edge(from, (py + r) >> sh, ls, hard); }
		px = x; py = y;
	} while (--n);
	if (out) left_edge(from, (py + r) >> sh, ls, hard);
}

#ifdef __mc68000__              /* src/lines.S; weight: of a line in edges_hard */
typedef void Edges(Edge *edge, u16 *head, s16 *cells, u8 *marks, int lines, int far_, int weight);
Edges edges_1, edges_2, edges_4, edges_quarter, edges_half, edges_hard;
static Edges *const edges_by[2][3] = { { edges_1, edges_2, edges_4 }, { edges_quarter, edges_half } };          /* of a copy, by ls */
#else
/* one crossing, w of 256; hard: all of it in one pixel */
INLINE void cross(s16 *c, u8 *m, int x, int w, int up, int hard)
{
	const int i = x >> 16, f = hard ? 0 : (x >> 8 & 255) * w >> 8;
	COUNT(T_HIT, 1);
	if (up) { c[i] -= w - f; c[i + 1] -= f; } else { c[i] += w - f; c[i + 1] += f; }
	m[i >> 2] = 1;                                          /* c[i + 1] may be in the next block: resolve() looks */
}
/* n lines of an edge that is on the screen there, room of them to the end of the band, w each; gives the x after them */
INLINE int lines_in(s16 *c, u8 *m, int x, const int dx, int n, int room, int ls, int k, int w, int up, int hard)
{
	const int S = 1 << ls;
	int part = room & S - 1, rows;
	COUNT(T_CROSS, n);
	if (part) {
		if (part > n) part = n;
		n -= part;
		if (k < ls) { cross(c, m, x, part * w, up, hard); x += (dx * (part + S) >> 1) + ROW; }
		else { do { cross(c, m, x, w, up, hard); x += dx; } while (--part); x += ROW; }
	}
	for (rows = n >> ls; rows; rows--) {
		if (!k) { cross(c, m, x, S * w, up, hard); x += dx * S; }
		else if (k < ls) { cross(c, m, x - dx, S / 2 * w, up, hard); cross(c, m, x + dx, S / 2 * w, up, hard); x += dx * S; }
		else { int i; for (i = 0; i < S; i++) { cross(c, m, x, w, up, hard); x += dx; } }
		x += ROW;
	}
	if ((n &= S - 1)) {
		if (k < ls) cross(c, m, x - (dx * (S - n) >> 1), n * w, up, hard);
		else do { cross(c, m, x, w, up, hard); x += dx; } while (--n);
	}
	return x;
}
/* the same where it goes over a side of the screen */
static __attribute__((noinline)) void lines_over(s16 *c, u8 *m, int x, int dx, int n, int room, int ls, int w, int up, int hard)
{
	const int S = 1 << ls, last = x + dx * (n - 1), row = (BAND << ls) - room >> ls, far_ = draw_w << 16;
	if (x >= far_ && last >= far_) return;
	if (x <= 0 && last <= 0) x = dx = 0;                    /* only by its rows */
	else if (x < 0 || last < 0 || x >= far_ || last >= far_) {
		COUNT(T_CLAMP, n);
		c += row * STRIDE; m += row * MARKS;
		do {
			cross(c, m, x < 0 ? 0 : x > far_ ? far_ : x, w, up, hard);
			x += dx;
			if (!(--room & S - 1)) { c += STRIDE; m += MARKS; }
		} while (--n);
		return;
	}
	{
		const int k = kind(dx, ls), part = room & S - 1;
		if (k < ls) x += middle(dx, !part ? S : part < n ? part : n);
		lines_in(c, m, x + row * ROW, dx, n, room, ls, k, w, up, hard);
	}
}
/* the shape's edges of band b, a line of them weighs w; what goes on hangs in the next band's list then */
static void edges_in(int b, s16 *cells, u8 *marks, int ls, int w, int hard)
{
	int n = head[b];
	head[b] = 0;
	while (n) {
		Edge *const e = edge + n;
		const int next = e->next, room = e->room, left = e->left, lines = left < room ? left : room, dx = e->dx, up = next & 1, k = next >> 1 & 3;
		int x = e->x;
		COUNT(T_PIECE, 1);
		if (k == SIDE) { lines_over(cells, marks, x, dx, lines, room, ls, w, up, hard); x += dx * lines; }
		else x = lines_in(cells, marks, x, dx, lines, room, ls, k, w, up, hard) - ROW * BAND;
		if (left > room) { e->x = x; e->room = BAND << ls; e->left = left - room; e->next = head[b + 1] << 4 | next & 15; head[b + 1] = n; }
		else { e->next = edge[0].next; edge[0].next = n << 4; }
		n = next >> 4;
	}
}
#endif

/* -------------------------------------------------------------- 2: resolve, blend */
/* A pixel d with colour s by a, 0 to 256, which counts in 1/32 */
#define RGB_M 0x07e0f81fu                                       /* g, r and b with room above each */
#define RGB_T 0x08010020u
INLINE u32 wide(u32 v) { return (v | v << 16) & RGB_M; }
INLINE u32 narrow(u32 v) { return (v >> 16 | v) & 0xffff; }
/* two 565 pixels are a long, the left one on top: on a PC that turns their places round */
#ifdef HOST
#define PLACE(x) ((x) ^ 1)
#else
#define PLACE(x) (x)
#endif
INLINE u32 mix(u32 d, u32 s, int a, int mode)
{
	u32 v = wide(d), t, m;
	a = a + 4 >> 3;
	s = wide(s);
	if (mode == ADD || mode == SUB) s = s * a >> 5 & RGB_M;
	if (mode == ADD) { v += s; t = v & RGB_T; m = t - ((t & 0x10020) >> 5) - ((t & 0x8000000) >> 6); return narrow((v | m) & RGB_M); }
	if (mode == SUB || mode == INVERT) {
		t = mode == SUB ? (v | RGB_T) - s : (s | RGB_T) - v;
		m = t & RGB_T; t &= m - ((m & 0x10020) >> 5) - ((m & 0x8000000) >> 6);
		if (mode == SUB || a == 32) return narrow(t & RGB_M);
		s = t & RGB_M;
	}
	if (mode == MULTIPLY) {
		s = (v & 31) * ((s & 31) + 1) >> 5 | ((v >> 11 & 31) * ((s >> 11 & 31) + 1) >> 5) << 11 | ((v >> 21) * ((s >> 21) + 1) >> 6) << 21;
		if (a == 32) return narrow(s);
	}
	return narrow(((s - v) * a >> 5) + v & RGB_M);
}
/* two pixels, one a: as they lie, three of their six fields each time */
INLINE u32 mix_pair(u32 d, u32 s, int a, int mode)
{
	const u32 N = 0xf81f07e0, v = d & RGB_M, w = (d & N) >> 5;
	if (mode > ALPHA) return mix(d >> 16, s, a, mode) << 16 | mix(d & 0xffff, s, a, mode);
	a = a + 4 >> 3; s |= s << 16;
	return ((((s & RGB_M) - v) * a >> 5) + v & RGB_M) | (((((s & N) >> 5) - w) * a >> 5) + w << 5 & N);
}

/* Rows of a shape in a band: where they are, the first block of 4 pixels and the one after the last, how many rows; the colour, or one that
   goes along the row: r, g, b * 256 at x = 0, and what a pixel and a row add. src/ammx.S knows the places of these */
typedef struct { char *at; s16 *cells; u8 *marks; int x, end, rows; u32 colour; int alpha; int tint[3], right[3], down[3]; } Rows;
INLINE u32 ramp(u32 rb, u32 g) { return (rb >> 16 & 0xf800) | (g >> 5 & 0x7e0) | (rb & 0xffff) >> 11; }
#ifdef HOST
#define KEEP(v) ((void)0)
#else
#define KEEP(v) __asm__("" : "+d"(v))   /* in a register from here on: GCC left it on the stack, at an odd word */
#endif

/* n blocks of one coverage; a: with the shape's alpha */
INLINE void fill(void *at, int n, u32 s)
{
	any32 *d = at;
	COUNT(T_FULLPX, 4 * n); COUNT(T_FULLRUN, 1);
	s |= s << 16;
	KEEP(s);
	do { d[0] = s; d[1] = s; d += 2; } while (--n);
}
/* Below a shape there is mostly one colour, too: what became of the last pixel (565: of the last two) is kept */
INLINE void blend(void *at, int n, u32 s, int a, int mode)
{
	any32 *d = at;
	u32 last = *d, now = mix_pair(last, s, a, mode);
	COUNT(T_BLENDPX, 4 * n); COUNT(T_BLENDRUN, 1);
	n *= 2;
	do {
		const u32 v = *d;
		if (v != last) { last = v; now = mix_pair(v, s, a, mode); COUNT(T_BLENDNEW, 1); }
		*d++ = now;
	} while (--n);
}
#ifdef HOST                     /* what src/ammx.S finds to be of one colour: 8 blocks at a time */
static void chunks(int still, int n, u32 rb, u32 g, u32 drb, u32 dg)
{
	for (; n > 0; n -= 8) {
		const int k = 4 * (n < 8 ? n : 8);
		COUNT(T_CHUNK, 1);
		if (!drb && !dg || k == 32 && ramp(rb, g) == ramp(rb + 32 * drb, g + 32 * dg)) COUNT(still, k);
		rb += k * drb; g += k * dg;
	}
}
#else
#define chunks(still, n, rb, g, drb, dg) ((void)0)
#endif
INLINE void fill_ramp(void *at, int n, u32 rb, u32 g, u32 drb, u32 dg)
{
	any32 *d = at;
	COUNT(T_RAMPPX, 4 * n); COUNT(T_FULLRUN, 1); chunks(T_STILLPX, n, rb, g, drb, dg);
	n *= 2;
	do {
		const u32 v = ramp(rb, g); rb += drb; g += dg;
		*d++ = v << 16 | ramp(rb, g);
		rb += drb; g += dg;
	} while (--n);
}
INLINE void blend_ramp(void *at, int n, u32 rb, u32 g, u32 drb, u32 dg, int a, int mode)
{
	int i;
	COUNT(T_RAMPBLENDPX, 4 * n); COUNT(T_BLENDRUN, 1); chunks(T_STILLBLENDPX, n, rb, g, drb, dg);
	n *= 4;
	for (i = 0; i < n; i++) {
		u16 *const d = (u16 *)at + PLACE(i);
		*d = mix(*d, ramp(rb, g), a, mode);
		rb += drb; g += dg;
	}
}
INLINE void dot(void *at, int x, u32 s, int a, int alpha, int mode)
{
	if (mode != OPAQUE) a = a * alpha >> 8;
	if (!a) return;
	{ u16 *const d = (u16 *)at + PLACE(x); *d = mode == OPAQUE && a == 256 ? s : mix(*d, s, a, mode); }
}
INLINE int covered(int sum) { const int a = sum < 0 ? -sum : sum; return a > 256 ? 256 : a; }
/* Between marked blocks the sum stays: a run */
INLINE void resolve(const Rows *const r, int mode, int shade)
{
	const int alpha = r->alpha, end = r->end;
	const u32 colour = r->colour, drb = ((u32)r->right[0] << 16) + r->right[2], dg = r->right[1], rb_down = ((u32)r->down[0] << 16) + r->down[2], g_down = r->down[1];
	char *at = r->at; s16 *cells = r->cells; u8 *m = r->marks;
	u32 rb = ((u32)r->tint[0] << 16) + r->tint[2], g = r->tint[1];             /* red and blue in one */
	int rows = r->rows;
	COUNT(T_ROW, rows); COUNT(T_SHAPEBAND, 1);
	for (; rows; rows--, at += PITCH, cells += STRIDE, m += MARKS, rb += rb_down, g += g_down) {
		int b = r->x, sum = 0, a = 0;
		#define TINT(x) (shade ? ramp(rb + (x) * drb, g + (x) * dg) : colour)
		if (m[b]) goto marked;
		while (b < end) {
			const int from = b;
			do { b++; if (!(b & 3)) while (b < end && !*(any32 *)(m + b)) b += 4; } while (b < end && !m[b]);
			if (b > end) b = end;
			if (mode != OPAQUE) a = a * alpha >> 8;
			if (a) {
				char *const to = at + from * 8;
				if (mode == OPAQUE && a == 256) { if (shade) fill_ramp(to, b - from, rb + 4 * from * drb, g + 4 * from * dg, drb, dg); else fill(to, b - from, colour); }
				else if (shade) blend_ramp(to, b - from, rb + 4 * from * drb, g + 4 * from * dg, drb, dg, a, mode); else blend(to, b - from, colour, a, mode);
			}
			if (b == end) break;
marked:
			do {
				s16 *c = cells + 4 * b;
				int x = 4 * b, i;
				m[b] = 0; b++;
				COUNT(T_BLOCK, 1);
				a = covered(sum);
				for (i = 2; i; i--, x += 2, c += 2) {
					if (*(any32 *)c) {
						COUNT(T_CELL, 1);
						sum += c[0];
						dot(at, x, TINT(x), covered(sum), alpha, mode);
						sum += c[1]; a = covered(sum);
						*(any32 *)c = 0;
						dot(at, x + 1, TINT(x + 1), a, alpha, mode);
					} else if (a) {
						COUNT(T_QUIET, 1);
						dot(at, x, TINT(x), a, alpha, mode); dot(at, x + 1, TINT(x + 1), a, alpha, mode);
					}
				}
			} while (b < end && (m[b] || cells[4 * b]));
		}
	}
}
typedef void Resolve(const Rows *);
#define ROWS(name, mode, shade) static __attribute__((noinline)) void name(const Rows *r) { resolve(r, mode, shade); }
ROWS(opaque, OPAQUE, 0) ROWS(alpha, ALPHA, 0) ROWS(add, ADD, 0) ROWS(sub, SUB, 0) ROWS(invert, INVERT, 0) ROWS(multiply, MULTIPLY, 0)
ROWS(r_opaque, OPAQUE, 1) ROWS(r_alpha, ALPHA, 1) ROWS(r_add, ADD, 1) ROWS(r_sub, SUB, 1) ROWS(r_invert, INVERT, 1) ROWS(r_multiply, MULTIPLY, 1)
#ifdef __mc68000__              /* the same in AMMX: src/ammx.S */
Resolve am_opaque, am_alpha, am_add, am_sub, am_invert, am_multiply, am_r_opaque, am_r_alpha, am_r_add, am_r_sub, am_r_invert, am_r_multiply;
void am_fill(void *at, u32 pixels, int n);
#endif
static Resolve *resolve_for(int shade, int mode)
{
	static Resolve *const in_c[2][6] = { { opaque, alpha, add, sub, invert, multiply }, { r_opaque, r_alpha, r_add, r_sub, r_invert, r_multiply } };
#ifdef __mc68000__
	static Resolve *const in_ammx[2][6] = { { am_opaque, am_alpha, am_add, am_sub, am_invert, am_multiply }, { am_r_opaque, am_r_alpha, am_r_add, am_r_sub, am_r_invert, am_r_multiply } };
	if (ammx) return in_ammx[shade][mode];
#endif
	return in_c[shade][mode];
}
static void clear(void *at, u32 colour, int n)          /* n * 32 bytes */
{
	any32 *p = at;
	colour |= colour << 16;
#ifdef __mc68000__
	if (ammx) { am_fill(p, colour, n); return; }
#endif
	KEEP(colour);
	do { p[0] = colour; p[1] = colour; p[2] = colour; p[3] = colour; p[4] = colour; p[5] = colour; p[6] = colour; p[7] = colour; p += 8; } while (--n);
}

/* what a marked block adds; its last pixel can lie half in the next one, and that has no mark for it */
INLINE int marked_sum(const s16 *c, u8 *m) { if (c[4]) m[1] = 1; return c[0] + c[1] + c[2] + c[3]; }
/* The mask, 0 to 255 for each pixel, before resolve(). D_READ takes from the cells what it does not let through. Most blocks are full or empty:
   where it is full the cells stay as they are, but only if they add up to the same as before, or what was taken out would come back */
static __attribute__((noinline)) void read_mask(const Rows *r, const u8 *mask)
{
	s16 *cells = r->cells; u8 *marks_ = r->marks;
	int rows = r->rows;
	COUNT(T_MASKED, rows * (r->end - r->x));
	for (; rows; rows--, cells += STRIDE, marks_ += MARKS, mask += MAXW) {
		const any32 *p = (const any32 *)mask + r->x;
		s16 *c = cells + 4 * r->x; u8 *m = marks_ + r->x;
		int n = r->end - r->x, i, sum = 0, was = 0;             /* the cells before this block, as they were and as they are now */
		while (n) {
			if (*p == ~0u && was == sum) {
				do { if (*m) sum += marked_sum(c, m); c += 4; m++; p++; } while (--n && *p == ~0u);
				was = sum;
			} else if (!*p) {
				if (was) *m = 1;
				do {
					if (*m) { sum += marked_sum(c, m); *m = was != 0; ((any32 *)c)[0] = ((any32 *)c)[1] = 0; c[0] = -was; was = 0; }
					c += 4; m++; p++;
				} while (--n && !*p);
			} else {
				if (*m && c[4]) m[1] = 1;
				if (*m || was != covered(sum) || *p != ~0u) for (*m = i = 0; i < 4; i++) {
					const int in = ((const u8 *)p)[i], a = covered(sum += c[i]) * (in + (in >> 7)) >> 8;
					if ((c[i] = a - was)) *m = 1;
					was = a;
				}
				c += 4; m++; p++; n--;
			}
		}
	}
}
/* D_WRITE adds to it what the shape covers, and D_NOCOLOUR leaves no cells to draw */
static __attribute__((noinline)) void write_mask(const Rows *r, u8 *mask, int nocolour)
{
	s16 *cells = r->cells; u8 *m = r->marks;
	int rows = r->rows;
	COUNT(T_MASKED, rows * (r->end - r->x));
	for (; rows; rows--, cells += STRIDE, m += MARKS, mask += MAXW) {
		int b, i, sum = 0;
		for (b = r->x; b < r->end; b++) {
			s16 *const c = cells + 4 * b; u8 *const p = mask + 4 * b;
			if (!m[b]) {
				const int a = covered(sum);
				if (a == 256) *(any32 *)p = ~0u; else if (a) for (i = 0; i < 4; i++) if (a > p[i]) p[i] = a;
				continue;
			}
			if (c[4]) m[b + 1] = 1;
			for (i = 0; i < 4; i++) { const int a = covered(sum += c[i]); if (a > p[i]) p[i] = a > 255 ? 255 : a; }
			if (nocolour) { m[b] = 0; ((any32 *)c)[0] = ((any32 *)c)[1] = 0; }
		}
	}
}

/* ------------------------------------------------------------------ the picture */
typedef struct {                                /* in the order in which it is needed: a cache line is 16 bytes, and few shapes are in the cache still when the next band comes */
	u16 *head; Resolve *how; u32 colour;
	s16 row, end, x, last, alpha;                   /* its rows on the picture; its blocks */
	u16 hard, edges; u8 flags, ls, less, ramp;      /* ls: of each copy */
	int tint[3], right[3], down[3];
	int x0, x1, y0, y1;
	int point, ring, nring, mode, copies;
} __attribute__((aligned(16))) Shape;
static Shape shape[MAXSHAPE], *now;
static int nshape, nring, blurred, masked;
static u16 *heads, *ring;                               /* heads of all shapes, zero between pictures; points of each ring */
static u16 *order, first[MAXH / BAND + 3];              /* the shapes of the first band, those of the second ... ; where each band's begin */
static Pt *point;
static char *band; static s16 *cells; static u8 *marks, *mask;
static u32 back;

void draw_init(void *mem, int w, int h)
{
	any32 *p;
	int n;
	nedge = 0;
	if (mem) {
		band = mem; cells = (s16 *)(band + BAND * PITCH); mask = (u8 *)(cells + BAND * STRIDE); marks = mask + BAND * MAXW;
		edge = (Edge *)(band + DRAW_BAND); point = (Pt *)(edge + MAXEDGE); heads = (u16 *)(point + MAXPOINT); ring = heads + MAXHEAD; order = ring + MAXRING;
		for (n = 0; n < MAXHEAD; n++) heads[n] = 0;
		for (n = 0; n < MAXEDGE; n++) edge[n].next = n + 1 << 4;
	}
	/* right of the picture some of the last one may be left */
	for (p = (any32 *)cells; p < (any32 *)(cells + BAND * STRIDE); ) *p++ = 0;
	for (n = 0; n < BAND * MARKS; n++) marks[n] = 0;
	draw_w = w; draw_h = h;
}
void draw_begin(u32 colour) { back = colour; nshape = nring = blurred = masked = draw_rows = draw_npoint = 0; draw_most = -1; }
int draw_shape(int mode, int flags, u32 colour, int alpha)
{
	Shape *const s = shape + nshape;
	if (nshape == MAXSHAPE) { draw_lost++; return -1; }
	s->mode = mode; s->flags = flags; s->colour = colour; s->alpha = alpha; s->copies = 1; s->ramp = 0;
	s->point = draw_npoint; s->ring = nring; s->nring = 0; s->x0 = s->y0 = 1 << 30; s->x1 = s->y1 = -(1 << 30);
	if (flags & (D_CLEAR | D_WRITE | D_READ)) masked = 1;
	now = s;
	return nshape++;
}
void draw_again(int i, int copies)
{
	now = shape + i;
	now->copies = copies; now->point = draw_npoint; now->ring = nring; now->nring = 0; blurred = 1;
}
Pt *draw_room(int n) { if (draw_npoint + n > MAXPOINT) { draw_lost++; return 0; } return point + draw_npoint; }
void draw_boxed(int n, const int *box, int rows)
{
	const int right = draw_w * PIX, low = draw_h * PIX;
	if (nring == MAXRING) { draw_lost++; return; }
	if (box[0] < now->x0) now->x0 = box[0];
	if (box[1] > now->x1) now->x1 = box[1];
	if (box[2] < now->y0) now->y0 = box[2];
	if (box[3] > now->y1) now->y1 = box[3];
	if (now->copies > 1) rows = 0;
	else if (box[0] <= 0 || box[1] >= right || box[2] < 0 || box[3] > low) {        /* only those on the picture */
		const Pt *p = point + draw_npoint;
		int px = p[n - 1].x, py = p[n - 1].y, i;
		py = py < 0 ? 0 : py > low ? low : py;
		for (rows = 0, i = n; i; i--, p++) {
			const int x = p->x; int y = p->y;
			y = y < 0 ? 0 : y > low ? low : y;
			if ((x > 0 || px > 0) && (x < right || px < right)) rows += y > py ? y - py : py - y;
			px = x; py = y;
		}
	}
	now->nring++; ring[nring++] = n; draw_npoint += n; draw_rows += rows >> LPIX;
}
void draw_ring(int n)
{
	const Pt *p = point + draw_npoint;
	int x0 = p->x, x1 = x0, y0 = p->y, y1 = y0, rows = 0, py = p[n - 1].y, i;
	for (i = n; i; i--, p++) {
		const int x = p->x, y = p->y;
		if (x < x0) x0 = x; else if (x > x1) x1 = x;
		if (y < y0) y0 = y; else if (y > y1) y1 = y;
		rows += y > py ? y - py : py - y; py = y;
	}
	{ static int box[4]; box[0] = x0; box[1] = x1; box[2] = y0; box[3] = y1; draw_boxed(n, box, rows); }
}
INLINE int near_(float x) { return (int)(BITS(x) >> 31 ? x - .5f : x + .5f); }
void draw_ramp(const float *v)
{
	enum { ROOM = 500 };                            /* so much the whole steps may be off at the other end of the picture */
	const float x0 = now->x0, x1 = now->x1, y0 = now->y0, y1 = now->y1, least = ROOM, most = 65535 - ROOM, soft = now->flags & D_HARD ? .2f : .5f;
	int k, i;
	for (k = 0; k < 3; k++) {
		/* half a step more, for ramp() cuts the rest off; and in the middle of a pixel */
		const float full = k == 1 ? 63 * 1024 : 31 * 2048, r = v[3 + k] * full, d = v[6 + k] * full;
		const float more = soft * (__builtin_fabsf(r) + __builtin_fabsf(d));    /* pixels that the shape only touches */
		const float a = x0 * r, b = x1 * r, c = y0 * d, e = y1 * d;
		const int left = BITS(r) >> 31, up = BITS(d) >> 31;
		float at = v[k] * full + (k == 1 ? 512 : 1024), by = 1, lo = at + ((left ? b : a) + (up ? e : c)) * (1.f / PIX) - more, hi = at + ((left ? a : b) + (up ? c : e)) * (1.f / PIX) + more;
		if ((int)BITS(lo) < (int)BITS(least) || (int)BITS(hi) > (int)BITS(most)) {      /* mostly the corners of its box are all right already; then its points are, too */
			const Pt *const p = point + now->point;
			for (lo = 1e30f, hi = -1e30f, i = draw_npoint - now->point; i--; ) { const float c = p[i].x * r + p[i].y * d; if (c < lo) lo = c; if (c > hi) hi = c; }
			lo = at + lo * (1.f / PIX) - more; hi = at + hi * (1.f / PIX) + more;
			if (lo < least || hi > most) {
				const float to = lo < least ? least : lo > most ? most : lo, till = hi > most ? most : hi < least ? least : hi;
				by = hi > lo ? (till - to) / (hi - lo) : 0; at = to + (at - lo) * by;
			}
		}
		now->tint[k] = (int)(at + .5f * by * (r + d)); now->right[k] = near_(r * by); now->down[k] = near_(d * by);
	}
	now->ramp = 1;
}

#ifndef __mc68000__
#define RING(name, ls) static __attribute__((noinline)) void name(const Pt *p, int n, int hard) { ring_in(p, n, ls, LBAND + ls, hard); }
RING(ring_1, 0) RING(ring_2, 1) RING(ring_4, 2) RING(ring_hard, 0)
#endif
/* the edges of a ring; ls: 1 << ls sample lines a row */
static void ring_edges(const Pt *p, int n, int ls, int hard)
{
#ifdef __mc68000__
	static Rings *const in[3] = { ring_1, ring_2, ring_4 };
	(hard ? ring_hard : in[ls])(p, n, edge, head, draw_h << ls, draw_w << 16, LBAND + ls, hard);
#else
	static void (*const in[3])(const Pt *, int, int) = { ring_1, ring_2, ring_4 };
	(hard ? ring_hard : in[ls])(p, n, hard);
#endif
}

/* Pieces of a split shape have gaps of up to a tenth of a pixel between them, in the model already. So an opaque one is an eighth of a pixel
   wider on both sides. Which side an edge is on: by the way the shape turns */
static int hard_edges(const Shape *s, const Pt *p, int n)
{
	const int x0 = 2 * s->x0;
	int px = p[n - 1].x, py = p[n - 1].y;
	float area = 0;
	if (s->mode != OPAQUE) return 0x8000;
	for (; n; n--, p++) { const int x = p->x, y = p->y; area += (float)(px + x - x0) * (y - py); px = x; py = y; }
	return area > 0 ? 0xa000 : 0x6000;
}
static void set_up(int most)            /* where the shapes are; most: 1 << most sample lines a row */
{
	u16 *h = heads;
	int i, k;
	for (i = 0; i < nshape; i++) {
		Shape *const s = shape + i;
		int x0 = (s->x0 >> LPIX) - 1, x1 = (s->x1 >> LPIX) + 2, y0 = s->y0 >> LPIX, y1 = (s->y1 >> LPIX) + 1;
		if (x0 < 0) x0 = 0;
		if (x1 > draw_w - 1) x1 = draw_w - 1;
		if (y0 < 0) y0 = 0;
		if (y1 > draw_h) y1 = draw_h;
		s->row = s->end = 0;
		if (s->flags & D_CLEAR) { y0 = 0; y1 = draw_h; } else if (!s->nring || x1 < x0 || y1 <= y0) continue;
		k = (y1 - 1 >> LBAND) - (y0 >> LBAND) + 2;
		if (h + k > heads + MAXHEAD) { draw_lost++; continue; }
		s->head = h - (y0 >> LBAND); h += k;
		s->row = y0; s->end = y1;
		if (s->flags & D_CLEAR) continue;
		s->x = x0 >> 2; s->last = (x1 >> 2) + 1;
		s->less = s->copies >> 1; s->hard = s->flags & D_HARD; s->ls = s->hard ? 0 : most - s->less;
		s->how = resolve_for(s->ramp, s->mode);
		COUNT(T_SHAPE, 1);
	}
}
/* the edges of a shape, when its first band comes */
static void make_edges(Shape *s)
{
	const Pt *p = point + s->point;
	int i, n = 0;
	for (i = 0; i < s->nring; i++) n += ring[s->ring + i];
	s->edges = 0;
	if (nedge + n >= MAXEDGE) { draw_lost++; return; }
	nedge += s->edges = n;
	if (s->hard) s->hard = hard_edges(s, p, ring[s->ring]);
	for (i = 0; i < s->nring; i++) {
		const int n = ring[s->ring + i];
		ring_edges(p, n, s->ls, s->hard);
		if (s->x0 <= 0) left_of_it(p, n, s->ls, s->hard);
		p += n;
	}
}
/* each band has only a few of the shapes: up to a thousand looked at 45 times took longer than some pictures */
static void sort_shapes(void)
{
	int i, b, n;
	for (b = 0; b < MAXH / BAND + 3; b++) first[b] = 0;
	for (i = 0; i < nshape; i++) if (shape[i].end) for (b = shape[i].row >> LBAND; b <= shape[i].end - 1 >> LBAND; b++) first[b + 2]++;
	for (n = 0, b = 2; b < MAXH / BAND + 3; b++) first[b] = n += first[b];
	for (i = 0; i < nshape; i++) if (shape[i].end) for (b = shape[i].row >> LBAND; b <= shape[i].end - 1 >> LBAND; b++) order[first[b + 1]++] = i;
}
void draw_end(Row out)
{
	static Rows r;
	int b, y, i, k;
	set_up(draw_most >= 0 ? draw_most : blurred || draw_fine || draw_rows <= ROWS4 ? 2 : draw_rows <= ROWS2 ? 1 : 0);
	sort_shapes();
	for (b = 0; b < (draw_h + BAND - 1) / BAND; b++) {
		const int top = b * BAND;
		clear(band, back, BAND * PITCH / 32);
		if (masked) clear(mask, 0xffff, BAND * MAXW / 32);
		for (i = first[b]; i < first[b + 1]; i++) {
			Shape *const s = shape + order[i];
			int from = s->row - top, to = s->end - top;
			if (from < 0) from = 0;
			if (to > BAND) to = BAND;
			if (s->flags & D_CLEAR) { clear(mask, 0, BAND * MAXW / 32); continue; }
			head = s->head;
			if (b == s->row >> LBAND) make_edges(s);
			k = 256 >> s->ls + s->less;
#ifdef __mc68000__
			(s->hard ? edges_hard : edges_by[s->less != 0][s->ls])(edge, head + b, cells, marks, BAND << s->ls, draw_w << 16, k);
#else
			edges_in(b, cells, marks, s->ls, k, s->hard);
#endif
			if (top + to == s->end) nedge -= s->edges;
			r.at = band + from * PITCH; r.cells = cells + from * STRIDE; r.marks = marks + from * MARKS; r.rows = to - from; r.x = s->x; r.end = s->last;
			if (s->flags & D_READ) read_mask(&r, mask + from * MAXW); else if (s->flags & D_WRITE) write_mask(&r, mask + from * MAXW, s->flags & D_NOCOLOUR);
			if (s->flags & D_NOCOLOUR) continue;
			r.colour = s->colour; r.alpha = s->alpha;
			if (s->ramp) for (k = 0; k < 3; k++) { r.tint[k] = (int)((u32)s->tint[k] + (u32)(top + from) * s->down[k]); r.right[k] = s->right[k]; r.down[k] = s->down[k]; }
			s->how(&r);
		}
		for (y = 0; y < BAND && top + y < draw_h; y++) out(top + y, (u32 *)(band + y * PITCH));
	}
}
