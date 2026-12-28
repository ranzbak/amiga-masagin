/* The renderer: see draw.h, docs/plan.md 4.2 and docs/bench.md. An outline becomes edges; an edge adds, on S = 1 << ls sample lines a row, its
   weight to two cells; the running sum of a row's cells is how much of each pixel is covered, 256 = all. S * the weight = 256.
   The loops are those of tools/bench/loops.c, which measured them; src/lines.S and src/ammx.S have some again, to the last bit the same. */
#include "draw.h"

enum { TALL = 32,                               /* sample lines from which an edge is worked out more exactly */
       ROWS4 = 23500, ROWS2 = 28000,            /* up to so many rows crossed by edges a picture has 4 sample lines a row, or 2: docs/bench.md */
       PITCH = MAXW * 2 };                      /* bytes from a row of a band to the next */
typedef struct { int x, dx; s16 y, end; u16 next; s16 w; } Edge;        /* x: 16.16 on sample line y; dx: a line; end: the line after its last */
typedef u32 __attribute__((may_alias)) any32;   /* two cells, four marks, two pixels */

int draw_w, draw_h, draw_rows, draw_npoint, draw_lost, draw_fine, ammx;

#ifdef HOST
long tally[T_N];
#endif

/* ------------------------------------------------------------------ 1: edges */
static Edge *edge;                                      /* MAXEDGE of them, on a multiple of 16: a cache line each */
static u16 *head;                                       /* this shape's: the edges that begin in a band; 0: none */
static int nedge;
INLINE void hang(int x, int dx, int y, int end, int w, int band)        /* 1 << band: sample lines a band */
{
	Edge *const e = edge + nedge;
	u16 *const h = head + (y >> band);
	e->x = x; e->dx = dx; e->y = y; e->end = end; e->w = w; e->next = *h; *h = nedge++;
}
INLINE void one_edge(int ax, int ay, int ak, int bx, int by, int bk, int ls, int band, int lines)
{
	const int sh = LPIX - ls;
	int w = 256 >> ls, t, d, h;
	if (ak > bk) { t = ax; ax = bx; bx = t; t = ay; ay = by; by = t; t = ak; ak = bk; bk = t; w = -w; }
	if (bk <= 0 || ak >= lines || (ax >= draw_w * PIX && bx >= draw_w * PIX)) return;
	if (ak < 0) ak = 0;
	if (bk > lines) bk = lines;
	d = (bx - ax) * (65536 / PIX); h = by - ay; t = (ak << sh) + (1 << sh >> 1) - ay;
	COUNT(T_EDGE, 1);
	if (bk - ak < TALL) {
		d /= h;                                         /* 1 / PIX of a row on */
		hang(ax * (65536 / PIX) + d * t, bk - ak > 1 ? d * (1 << sh) : 0, ak, bk, w, band);
	} else {                                                /* the same with what the division leaves: a long thin ray shows it */
		const int q = d / h, r = d - q * h, dx = q * (1 << sh) + r * (1 << sh) / h, n = t >> sh;
		t &= (1 << sh) - 1;
		hang(ax * (65536 / PIX) + dx * n + q * t + r * t / h, dx, ak, bk, w, band);
	}
}
INLINE void left_edge(int a, int b, int ls, int band, int lines)
{
	a = a < 0 ? 0 : a > lines ? lines : a; b = b < 0 ? 0 : b > lines ? lines : b;
	if (a == b) return;
	COUNT(T_LEFT, 1);
	if (a < b) hang(0, 0, a, b, 256 >> ls, band); else hang(0, 0, b, a, -(256 >> ls), band);
}
/* A ring. An edge between two sample lines ends at the first test: most of the short ones. Whatever a ring does left of the screen counts
   only by the lines where it goes there and comes back: one upright edge at 0 */
INLINE void ring_in(const Pt *p, int n, int ls, int band)
{
	const int sh = LPIX - ls, r = (1 << sh >> 1) - 1, lines = draw_h << ls;
	int px = p[n - 1].x, py = p[n - 1].y, pk = (py + r) >> sh, from = 0, out = 0;
	COUNT(T_POINT, n); COUNT(T_RING, 1);
	do {
		const int x = p->x, y = p->y, k = (y + r) >> sh;
		p++;
		if (x <= 0 && px <= 0) { if (!out) { out = 1; from = pk; } }
		else {
			if (out) { out = 0; left_edge(from, pk, ls, band, lines); }
			if (k != pk) one_edge(px, py, pk, x, y, k, ls, band, lines);
		}
		px = x; py = y; pk = k;
	} while (--n);
	if (out) left_edge(from, pk, ls, band, lines);
}

INLINE void cross(s16 *c, u8 *m, int x, int ls, int down)
{
	const int i = x >> 16, w = 256 >> ls, f = x >> 8 + ls & (w - 1);
	s16 *const q = c + i;
	COUNT(T_HIT, 1);
	if (down) { q[0] += w - f; q[1] += f; } else { q[0] -= w - f; q[1] -= f; }
	m[i >> 2] = 1;                                          /* q[1] may be in the next block: resolve() looks */
}
#ifdef __mc68000__              /* src/lines.S */
typedef int Lines(s16 *c, u8 *m, int x, int step, int n);
Lines lines_d0, lines_d1, lines_d2, lines_u0, lines_u1, lines_u2;
#endif
/* whole rows, 1 << k crossings in each */
INLINE int whole_rows(s16 *c, u8 *m, int x, int dx, int rows, int ls, int k, int down)
{
	const int step = dx * (1 << ls - k);
	x += (step - dx) >> 1;
#ifdef __mc68000__
	if (k || rows > 1) {
		static Lines *const by[2][3] = { { lines_u0, lines_u1, lines_u2 }, { lines_d0, lines_d1, lines_d2 } };
		x = by[down][k](c, m, x, step, k ? rows : rows >> 1);
		if (k || !(rows & 1)) return x - ((step - dx) >> 1);
		c += (rows - 1) * STRIDE; m += (rows - 1) * MARKS; rows = 1;
	}
#endif
	do {
		cross(c, m, x, k, down); x += step;
		if (k > 0) { cross(c, m, x, k, down); x += step; }
		if (k > 1) { cross(c, m, x, k, down); x += step; cross(c, m, x, k, down); x += step; }
		c += STRIDE; m += MARKS;
	} while (--rows);
	return x - ((step - dx) >> 1);
}
/* Lines y to end of an edge that is on the screen there; gives the x after them. Where an edge is steep, and most are, the lines of a row
   lie within a quarter of a pixel or so to both sides of their middle: they count as one, there. A pixel is off by a sixteenth at most */
INLINE int lines_in(s16 *c, u8 *m, int x, const int dx, int y, int end, int ls, int down)
{
	const int S = 1 << ls, wide = (int)((u32)(dx < 0 ? -dx : dx) << ls);
	int n = end - y, part = -y & S - 1, rows;
	COUNT(T_CROSS, n);
	if (part) {
		if (part > n) part = n;
		n -= part;
		do { cross(c, m, x, ls, down); x += dx; } while (--part);
		c += STRIDE; m += MARKS;
	}
	if ((rows = n >> ls)) {
		if (ls && wide <= 1 << 15) x = whole_rows(c, m, x, dx, rows, ls, 0, down);
		else if (ls > 1 && wide <= 1 << 16) x = whole_rows(c, m, x, dx, rows, ls, 1, down);
		else x = whole_rows(c, m, x, dx, rows, ls, ls, down);
		c += rows * STRIDE; m += rows * MARKS;
	}
	for (n &= S - 1; n; n--) { cross(c, m, x, ls, down); x += dx; }
	return x;
}
/* the same, slowly: for an edge that goes over a side of the screen, for hard ones, and for the copies of a blurred shape, which take turns
   with the lines: the edge has only its copy's, and w is what one of them weighs. hard: 0, or what is added to x before it is cut to
   whole pixels, 0x10000 less it for an edge that goes up */
static __attribute__((noinline)) int lines_over(s16 *c, u8 *m, int x, int dx, int y, int end, int ls, int w, int hard)
{
	const int far_ = draw_w << 16;
	while (y < end) {
		int v = hard ? x + (w > 0 ? hard : 0x10000 - hard) & ~0xffff : x, i, f;
		v = v < 0 ? 0 : v > far_ ? far_ : v; i = v >> 16; f = (v >> 8 & 255) * w >> 8;
		c[i] += w - f; c[i + 1] += f; m[i >> 2] = 1;
		x += dx;
		if (!(++y & (1 << ls) - 1)) { c += STRIDE; m += MARKS; }
	}
	return x;
}
/* the shape's edges of band b; what goes on hangs in the next band's list then. slow: all of them by lines_over(), hard as there; 1 << less: copies */
INLINE void edges_in(int b, s16 *cells, u8 *marks, int ls, int band, int slow, int hard, int less)
{
	const int far_ = draw_w << 16, first = b << band, stop = first + (1 << band);
	int n = head[b];
	head[b] = 0;
	while (n) {
		Edge *const e = edge + n;
		const int next = e->next, y = e->y, dx = e->dx, end = e->end < stop ? e->end : stop, row = y - first >> ls;
		int x = e->x;
		s16 *const c = cells + row * STRIDE;
		u8 *const m = marks + row * MARKS;
		COUNT(T_PIECE, 1);
		if (!(x | dx)) {                                /* left of the screen */
			const int w = e->w >> less;
			int k = y, i;
			for (i = 0; k < end; i++) { const int to = (k | (1 << ls) - 1) + 1, till = to < end ? to : end; c[i * STRIDE] += w * (till - k); m[i * MARKS] = 1; k = till; COUNT(T_LEFTROW, 1); }
		} else {
			const int last = x + dx * (end - y - 1);
			if (!slow && x >= 0 && last >= 0 && x < far_ && last < far_) {
				x = e->w > 0 ? lines_in(c, m, x, dx, y, end, ls, 1) : lines_in(c, m, x, dx, y, end, ls, 0);
			} else { COUNT(slow ? T_HIT : T_CLAMP, end - y); x = lines_over(c, m, x, dx, y, end, ls, e->w >> less, hard); }
		}
		if (e->end > stop) { e->x = x; e->y = stop; e->next = head[b + 1]; head[b + 1] = n; }
		n = next;
	}
}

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
INLINE void fill_ramp(void *at, int n, u32 rb, u32 g, u32 drb, u32 dg)
{
	any32 *d = at;
	COUNT(T_RAMPPX, 4 * n); COUNT(T_FULLRUN, 1);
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
	COUNT(T_RAMPBLENDPX, 4 * n); COUNT(T_BLENDRUN, 1);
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
#define ROW(name, mode, shade) static __attribute__((noinline)) void name(const Rows *r) { resolve(r, mode, shade); }
ROW(opaque, OPAQUE, 0) ROW(alpha, ALPHA, 0) ROW(add, ADD, 0) ROW(sub, SUB, 0) ROW(invert, INVERT, 0) ROW(multiply, MULTIPLY, 0)
ROW(r_opaque, OPAQUE, 1) ROW(r_alpha, ALPHA, 1) ROW(r_add, ADD, 1) ROW(r_sub, SUB, 1) ROW(r_invert, INVERT, 1) ROW(r_multiply, MULTIPLY, 1)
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

/* The mask, 0 to 255 for each pixel, before resolve(): D_READ takes from the cells what it does not let through, D_WRITE adds to it what
   the shape covers, D_NOCOLOUR leaves no cells to draw */
static __attribute__((noinline)) void through_mask(const Rows *r, u8 *mask, int flags)
{
	s16 *cells = r->cells; u8 *m = r->marks;
	int rows = r->rows;
	COUNT(T_MASKED, rows * (r->end - r->x));
	for (; rows; rows--, cells += STRIDE, m += MARKS, mask += MAXW) {
		int b, i, sum = 0, was = 0;
		for (b = r->x; b < r->end; b++) {
			s16 *const c = cells + 4 * b; u8 *const p = mask + 4 * b;
			const u32 there = *(any32 *)p;
			if (!(*(any32 *)c | *(any32 *)(c + 2))) {       /* one coverage */
				const int a = flags & D_READ && !there ? 0 : covered(sum);
				if ((!(flags & D_READ) || there == ~0u || !a) && (!(flags & D_WRITE) || !a || a == 256)) {
					if (a && flags & D_WRITE) *(any32 *)p = ~0u;
					if (flags & D_NOCOLOUR) continue;
					c[0] = a - was; m[b] = a != was; was = a;
					continue;
				}
			}
			m[b] = 0;
			for (i = 0; i < 4; i++) {
				int a = covered(sum += c[i]);
				if (flags & D_READ) a = a * (p[i] + (p[i] >> 7)) >> 8;
				if (flags & D_WRITE && a > p[i]) p[i] = a > 255 ? 255 : a;
				c[i] = 0;
				if (flags & D_NOCOLOUR || a == was) continue;
				c[i] = a - was; was = a; m[b] = 1;
			}
		}
	}
}

/* ------------------------------------------------------------------ the picture */
typedef struct {
	Rows r; Resolve *how; u16 *head;
	int flags, mode, copies, ls, less, hard;        /* ls: of each copy */
	int row, end;                                   /* its rows on the picture */
	int point, ring, nring, x0, x1, y0, y1;
	int tint[3];
} Shape;
static Shape shape[MAXSHAPE], *now;
static int nshape, nring, blurred, masked;
static u16 *heads, *ring;                               /* heads of all shapes, zero between pictures; points of each ring */
static Pt *point;
static char *band; static s16 *cells; static u8 *marks, *mask;
static u32 back;

void draw_init(void *mem, int w, int h)
{
	any32 *p;
	int n;
	if (mem) {
		band = mem; cells = (s16 *)(band + BAND * PITCH); mask = (u8 *)(cells + BAND * STRIDE); marks = mask + BAND * MAXW;
		edge = (Edge *)(band + DRAW_BAND); point = (Pt *)(edge + MAXEDGE); heads = (u16 *)(point + MAXPOINT); ring = heads + MAXHEAD;
		for (n = 0; n < MAXHEAD; n++) heads[n] = 0;
	}
	/* right of the picture some of the last one may be left */
	for (p = (any32 *)cells; p < (any32 *)(cells + BAND * STRIDE); ) *p++ = 0;
	for (n = 0; n < BAND * MARKS; n++) marks[n] = 0;
	draw_w = w; draw_h = h;
}
void draw_begin(u32 colour) { back = colour; nshape = nring = blurred = masked = draw_rows = draw_npoint = 0; }
int draw_shape(int mode, int flags, u32 colour, int alpha)
{
	Shape *const s = shape + nshape;
	if (nshape == MAXSHAPE) { draw_lost++; return -1; }
	s->mode = mode; s->flags = flags; s->r.colour = colour; s->r.alpha = alpha; s->copies = 1; s->how = 0;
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
void draw_ring(int n)
{
	const Pt *p = point + draw_npoint;
	const int right = draw_w * PIX, low = draw_h * PIX;
	int x0 = now->x0, x1 = now->x1, y0 = now->y0, y1 = now->y1, sum = 0, px = p[n - 1].x, py = p[n - 1].y, i;
	if (nring == MAXRING) { draw_lost++; return; }
	py = py < 0 ? 0 : py > low ? low : py;
	for (i = n; i; i--, p++) {
		const int x = p->x; int y = p->y;
		if (x < x0) x0 = x;
		if (x > x1) x1 = x;
		if (y < y0) y0 = y;
		if (y > y1) y1 = y;
		y = y < 0 ? 0 : y > low ? low : y;
		if ((x > 0 || px > 0) && (x < right || px < right)) sum += y > py ? y - py : py - y;
		px = x; py = y;
	}
	now->x0 = x0; now->x1 = x1; now->y0 = y0; now->y1 = y1; now->nring++;
	ring[nring++] = n; draw_npoint += n; if (now->copies == 1) draw_rows += sum >> LPIX;
}
static int near_(float x) { return (int)(x < 0 ? x - .5f : x + .5f); }
void draw_ramp(const float *v)
{
	enum { ROOM = 500 };                            /* so much the whole steps may be off at the other end of the picture */
	const Pt *const p = point + now->point;
	const int n = draw_npoint - now->point;
	int k, i;
	for (k = 0; k < 3; k++) {
		/* half a step more, for ramp() cuts the rest off; and in the middle of a pixel */
		const float full = k == 1 ? 63 * 1024 : 31 * 2048, r = v[3 + k] * full, d = v[6 + k] * full;
		const float more = (now->flags & D_HARD ? .2f : .5f) * (__builtin_fabsf(r) + __builtin_fabsf(d));    /* pixels that the shape only touches */
		float at = v[k] * full + (k == 1 ? 512 : 1024), by = 1, lo = 1e30f, hi = -1e30f;
		for (i = 0; i < n; i++) { const float c = p[i].x * r + p[i].y * d; if (c < lo) lo = c; if (c > hi) hi = c; }
		lo = at + lo * (1.f / PIX) - more; hi = at + hi * (1.f / PIX) + more;
		if (lo < ROOM || hi > 65535 - ROOM) {
			const float to = lo < ROOM ? ROOM : lo > 65535 - ROOM ? 65535 - ROOM : lo, till = hi > 65535 - ROOM ? 65535 - ROOM : hi < ROOM ? ROOM : hi;
			by = hi > lo ? (till - to) / (hi - lo) : 0; at = to + (at - lo) * by;
		}
		now->tint[k] = (int)(at + .5f * by * (r + d)); now->r.right[k] = near_(r * by); now->r.down[k] = near_(d * by);
	}
	now->how = resolve_for(1, now->mode);
}

#define PER_S(ls) static __attribute__((noinline)) void ring##ls(const Pt *p, int n) { ring_in(p, n, ls, LBAND + ls); } \
	static __attribute__((noinline)) void edges##ls(int b, s16 *c, u8 *m) { edges_in(b, c, m, ls, LBAND + ls, 0, 0, 0); }
PER_S(0) PER_S(1) PER_S(2)
static __attribute__((noinline)) void edges_slow(int b, s16 *c, u8 *m, int ls, int hard, int less) { edges_in(b, c, m, ls, LBAND + ls, 1, hard, less); }

/* Pieces of a split shape have gaps of up to a tenth of a pixel between them, in the model already. So an opaque one is an eighth of a pixel
   wider on both sides. Which side an edge is on: by the way the shape turns */
static int hard_edges(const Shape *s)
{
	const Pt *const p = point + s->point;
	const int n = ring[s->ring];
	float area = 0;
	int i, k;
	if (s->mode != OPAQUE) return 0x8000;
	for (i = 0, k = n - 1; i < n; k = i++) area += (float)p[k].x * p[i].y - (float)p[i].x * p[k].y;
	return area > 0 ? 0xa000 : 0x6000;
}
static void set_up(int most)            /* the shapes' edges; most: 1 << most sample lines a row */
{
	static void (*const in[3])(const Pt *, int) = { ring0, ring1, ring2 };
	u16 *h = heads;
	int i, k;
	nedge = 1;
	for (i = 0; i < nshape; i++) {
		Shape *const s = shape + i;
		const Pt *p = point + s->point;
		int x0 = (s->x0 >> LPIX) - 1, x1 = (s->x1 >> LPIX) + 2, y0 = s->y0 >> LPIX, y1 = (s->y1 >> LPIX) + 1;
		if (x0 < 0) x0 = 0;
		if (x1 > draw_w - 1) x1 = draw_w - 1;
		if (y0 < 0) y0 = 0;
		if (y1 > draw_h) y1 = draw_h;
		s->row = s->end = 0;
		if (s->flags & D_CLEAR) { s->end = draw_h; continue; }
		if (!s->nring || x1 < x0 || y1 <= y0) continue;
		k = (y1 - 1 >> LBAND) - (y0 >> LBAND) + 2;
		if (h + k > heads + MAXHEAD) { draw_lost++; continue; }
		s->head = head = h - (y0 >> LBAND); h += k;
		s->row = y0; s->end = y1; s->r.x = x0 >> 2; s->r.end = (x1 >> 2) + 1;
		s->less = s->copies >> 1; s->hard = s->flags & D_HARD ? hard_edges(s) : 0; s->ls = s->hard ? 0 : most - s->less;
		if (!s->how) s->how = resolve_for(0, s->mode);
		COUNT(T_SHAPE, 1);
		for (k = 0; k < s->nring; k++) {
			const int n = ring[s->ring + k];
			if (nedge + n + 1 > MAXEDGE) draw_lost++; else in[s->ls](p, n);
			p += n;
		}
	}
}
void draw_end(Row out)
{
	static void (*const add[3])(int, s16 *, u8 *) = { edges0, edges1, edges2 };
	int b, y, i, k;
	set_up(blurred || draw_fine || draw_rows <= ROWS4 ? 2 : draw_rows <= ROWS2 ? 1 : 0);
	for (b = 0; b < (draw_h + BAND - 1) / BAND; b++) {
		const int top = b * BAND;
		Shape *s = shape;
		clear(band, back, BAND * PITCH / 32);
		if (masked) for (i = 0; i < BAND * MAXW / 4; i++) ((any32 *)mask)[i] = ~0u;
		for (i = nshape; i; i--, s++) {
			int from = s->row - top, to = s->end - top;
			if (from >= BAND || to <= 0) continue;
			if (from < 0) from = 0;
			if (to > BAND) to = BAND;
			if (s->flags & D_CLEAR) { for (k = 0; k < BAND * MAXW / 4; k++) ((any32 *)mask)[k] = 0; continue; }
			head = s->head;
			if (s->hard || s->less) edges_slow(b, cells, marks, s->ls, s->hard, s->less); else add[s->ls](b, cells, marks);
			s->r.at = band + from * PITCH; s->r.cells = cells + from * STRIDE; s->r.marks = marks + from * MARKS; s->r.rows = to - from;
			if (s->flags & (D_READ | D_WRITE)) through_mask(&s->r, mask + from * MAXW, s->flags);
			if (s->flags & D_NOCOLOUR) continue;
			for (k = 0; k < 3; k++) s->r.tint[k] = (int)((u32)s->tint[k] + (u32)(top + from) * s->r.down[k]);
			s->how(&s->r);
		}
		for (y = 0; y < BAND && top + y < draw_h; y++) out(top + y, (u32 *)(band + y * PITCH));
	}
}
