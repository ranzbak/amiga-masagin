/* The candidate inner loops of the renderer (docs/plan.md 4.2), in C. main.c includes this file.
   An outline becomes edges; an edge adds, on S = 1 << ls sample lines a row, its weight to two cells; the running sum of a row's
   cells is how much of each pixel is covered, 256 = all. S * the weight = 256. Points are in 1/16 pixel, up to 1 << 18. */
#ifdef HALF                     /* 320x180, for AGA: only counted */
enum { W = 320, H = 180 };
#else
enum { W = 640, H = 360 };
#endif
enum { STRIDE = W + 8, MARKS = STRIDE / 4 + 2 };      /* cells and marks a row, some to spare at the right; a mark for each 4 pixels */
enum { OPAQUE, ALPHA, ADD, SUB, INVERT, MULTIPLY };
enum { FARX = W << 16, MAXEDGE = 65000 };
typedef struct { int x, y; } Pt;
typedef struct { int x, dx; s16 y, end; u16 next; s16 w; } Edge;        /* x: 16.16 on sample line y; dx: a line; end: the line after its last */

#ifdef HOST                     /* what a picture is made of; names in main.c */
enum { T_SHAPE, T_RING, T_POINT, T_EDGE, T_LEFT, T_SHAPEBAND, T_PIECE, T_CROSS, T_CLAMP, T_LEFTROW, T_ROW, T_BLOCK, T_QUIET, T_CELL,
	T_FULLRUN, T_BLENDRUN, T_FULLPX, T_BLENDPX, T_BLENDNEW, T_RAMPPX, T_RAMPBLENDPX, T_SKIPPED, T_HIT, T_N };
static long tally[T_N];
#define COUNT(i, n) (tally[i] += (n))
#else
#define COUNT(i, n) ((void)0)
#endif

/* ------------------------------------------------------------------ 1: edges */
static Edge *edge;                                      /* MAXEDGE of them, on a multiple of 16: a cache line each */
static u16 *head;                                       /* this shape's: the edges that begin in a band; 0: none */
static int nedge = 1;
INLINE void hang(int x, int dx, int y, int end, int w, int band)        /* 1 << band: sample lines a band */
{
	Edge *const e = edge + nedge;
	u16 *const h = head + (y >> band);
	e->x = x; e->dx = dx; e->y = y; e->end = end; e->w = w; e->next = *h; *h = nedge++;
}
INLINE void one_edge(int ax, int ay, int ak, int bx, int by, int bk, int ls, int band, int lines)
{
	const int sh = 4 - ls;
	int w = 256 >> ls, t, d;
	if (ak > bk) { t = ax; ax = bx; bx = t; t = ay; ay = by; by = t; t = ak; ak = bk; bk = t; w = -w; }
	if (bk <= 0 || ak >= lines || (ax >= W * 16 && bx >= W * 16)) return;
	if (ak < 0) ak = 0;
	if (bk > lines) bk = lines;
	d = (bx - ax) * 4096 / (by - ay);                       /* 1/16 row on */
	COUNT(T_EDGE, 1);
	hang(ax * 4096 + d * ((ak << sh) + (1 << sh >> 1) - ay), d * (1 << sh), ak, bk, w, band);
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
	const int sh = 4 - ls, r = (1 << sh >> 1) - 1, lines = H << ls;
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
/* the same edge from floats, as Gravity's edge() does it: only to compare */
INLINE void edge_float(float ax, float ay, float bx, float by, int band)
{
	int w = 64, k0, k1;
	float s;
	if (ay > by) { float t = ax; ax = bx; bx = t; t = ay; ay = by; by = t; w = -w; }
	if (by <= 0 || ay >= H) return;
	k0 = ay <= 0 ? 0 : (int)(ay * 4 + .5f); k1 = by >= H ? H * 4 : (int)(by * 4 + .5f);
	if (k0 >= k1 || (ax >= W && bx >= W)) return;
	s = (bx - ax) / (by - ay);
	hang((int)((ax + s * ((k0 + .5f) * .25f - ay)) * 65536), (int)(s * 16384), k0, k1, w, band);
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
static int in_asm;              /* use them */
#endif
/* whole rows, 1 << k crossings in each */
INLINE int whole_rows(s16 *c, u8 *m, int x, int dx, int rows, int ls, int k, int down)
{
	const int step = dx << ls - k;
	x += (step - dx) >> 1;
#ifdef __mc68000__
	if (in_asm && (k || rows > 1)) {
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
	const int S = 1 << ls, wide = (dx < 0 ? -dx : dx) << ls;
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
#define LINES(name, ls, down) static __attribute__((noinline)) int name(s16 *c, u8 *m, int x, int dx, int y, int end) { return lines_in(c, m, x, dx, y, end, ls, down); }
LINES(down4, 2, 1) LINES(up4, 2, 0) LINES(down2, 1, 1) LINES(up2, 1, 0) LINES(down1, 0, 1) LINES(up1, 0, 0)
/* the same where it goes over a side of the screen */
static __attribute__((noinline)) int lines_over(s16 *c, u8 *m, int x, int dx, int y, int end, int ls, int w)
{
	COUNT(T_CLAMP, end - y);
	while (y < end) {
		const int v = x < 0 ? 0 : x > FARX ? FARX : x, i = v >> 16, f = (v >> 8 & 255) * w >> 8;
		c[i] += w - f; c[i + 1] += f; m[i >> 2] = 1;
		x += dx;
		if (!(++y & (1 << ls) - 1)) { c += STRIDE; m += MARKS; }
	}
	return x;
}
/* the shape's edges of band b; what goes on hangs in the next band's list then */
INLINE void edges_in(int b, s16 *cells, u8 *marks, int ls, int band)
{
	const int first = b << band, stop = first + (1 << band);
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
			const int w = e->w;
			int k = y, i;
			for (i = 0; k < end; i++) { const int to = (k | (1 << ls) - 1) + 1, till = to < end ? to : end; c[i * STRIDE] += w * (till - k); m[i * MARKS] = 1; k = till; COUNT(T_LEFTROW, 1); }
		} else {
			const int last = x + dx * (end - y - 1);
			if (x >= 0 && last >= 0 && x < FARX && last < FARX) {
				if (ls == 2) x = e->w > 0 ? down4(c, m, x, dx, y, end) : up4(c, m, x, dx, y, end);
				else if (ls == 1) x = e->w > 0 ? down2(c, m, x, dx, y, end) : up2(c, m, x, dx, y, end);
				else x = e->w > 0 ? down1(c, m, x, dx, y, end) : up1(c, m, x, dx, y, end);
			} else x = lines_over(c, m, x, dx, y, end, ls, e->w);
		}
		if (e->end > stop) { e->x = x; e->y = stop; e->next = head[b + 1]; head[b + 1] = n; }
		n = next;
	}
}

/* -------------------------------------------------------------- 2: resolve, blend */
/* A pixel d with colour s by a, 0 to 256. deep: x, r, g, b bytes; else RGB565, where a counts in 1/32 */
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
INLINE u32 mix_deep(u32 d, u32 s, int a, int mode)
{
	const u32 RB = 0xff00ff, G = 0xff00;
	u32 rb = d & RB, g = d & G, srb = s & RB, sg = s & G, t;
	if (mode == ADD || mode == SUB) { srb = srb * a >> 8 & RB; sg = sg * a >> 8 & G; }
	if (mode == ADD) {
		rb += srb; g += sg;
		t = rb & 0x1000100; rb = (rb | (t - (t >> 8))) & RB; t = g & 0x10000; g = (g | (t - (t >> 8))) & G;
		return rb | g;
	}
	if (mode == SUB) {
		rb = (rb | 0x1000100) - srb; g = (g | 0x10000) - sg;
		t = rb & 0x1000100; rb &= t - (t >> 8); t = g & 0x10000; g &= t - (t >> 8);
		return rb | g;
	}
	if (mode == INVERT) {
		srb = (srb | 0x1000100) - rb; sg = (sg | 0x10000) - g;
		t = srb & 0x1000100; srb &= t - (t >> 8); t = sg & 0x10000; sg &= t - (t >> 8);
	}
	if (mode == MULTIPLY) {                         /* 255 * 255 >> 8 would be 254: s one more */
		srb = ((d >> 16 & 255) * ((s >> 16 & 255) + 1) >> 8) << 16 | (d & 255) * ((s & 255) + 1) >> 8;
		sg = (d >> 8 & 255) * ((s >> 8 & 255) + 1) & G;
	}
	if ((mode == INVERT || mode == MULTIPLY) && a == 256) return srb | sg;
	return (((srb - rb) * a >> 8) + rb & RB) | (((sg - g) * a >> 8) + g & G);
}
INLINE u32 mix_565(u32 d, u32 s, int a, int mode)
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
	if (mode > ALPHA) return mix_565(d >> 16, s, a, mode) << 16 | mix_565(d & 0xffff, s, a, mode);
	a = a + 4 >> 3; s |= s << 16;
	return ((((s & RGB_M) - v) * a >> 5) + v & RGB_M) | (((((s & N) >> 5) - w) * a >> 5) + w << 5 & N);
}
INLINE u32 mix(u32 d, u32 s, int a, int mode, int deep) { if (mode == OPAQUE) mode = ALPHA; return deep ? mix_deep(d, s, a, mode) : mix_565(d, s, a, mode); }

/* Rows of a shape in a band: where they are, the first block of 4 pixels and the one after the last, how many rows; the colour, or one that
   goes along the row: r, g, b * 256 at x = 0, and what a pixel and a row add. src/ammx.S knows the places of these */
typedef struct { char *at; s16 *cells; u8 *marks; int x, end, rows; u32 colour; int alpha; int tint[3], right[3], down[3]; } Rows;
INLINE u32 ramp(u32 rb, u32 g, int deep) { return deep ? (rb >> 8 & 0xff00ff) | (g & 0xff00) : (rb >> 16 & 0xf800) | (g >> 5 & 0x7e0) | (rb & 0xffff) >> 11; }
#ifdef HOST
#define KEEP(v) ((void)0)
#else
#define KEEP(v) __asm__("" : "+d"(v))   /* in a register from here on: GCC left it on the stack, at an odd word */
#endif

/* n blocks of one coverage; a: with the shape's alpha */
INLINE void fill(void *at, int n, u32 s, int deep)
{
	u32 *d = at;
	COUNT(T_FULLPX, 4 * n); COUNT(T_FULLRUN, 1);
	if (!deep) s |= s << 16;
	KEEP(s);
	do { d[0] = s; d[1] = s; d += 2; if (deep) { d[0] = s; d[1] = s; d += 2; } } while (--n);
}
/* Below a shape there is mostly one colour, too: what became of the last pixel (565: of the last two) is kept */
INLINE void blend(void *at, int n, u32 s, int a, int mode, int deep)
{
	u32 *d = at, last = *d, now = deep ? mix(last, s, a, mode, 1) : mix_pair(last, s, a, mode);
	COUNT(T_BLENDPX, 4 * n); COUNT(T_BLENDRUN, 1);
	n *= deep ? 4 : 2;
	do {
		const u32 v = *d;
		if (v != last) { last = v; now = deep ? mix(v, s, a, mode, 1) : mix_pair(v, s, a, mode); COUNT(T_BLENDNEW, 1); }
		*d++ = now;
	} while (--n);
}
INLINE void fill_ramp(void *at, int n, u32 rb, u32 g, u32 drb, u32 dg, int deep)
{
	u32 *d = at;
	COUNT(T_RAMPPX, 4 * n); COUNT(T_FULLRUN, 1);
	n *= 2;
	do {
		const u32 v = ramp(rb, g, deep); rb += drb; g += dg;
		if (deep) { d[0] = v; d[1] = ramp(rb, g, 1); d += 2; } else *d++ = v << 16 | ramp(rb, g, 0);
		rb += drb; g += dg;
	} while (--n);
}
INLINE void blend_ramp(void *at, int n, u32 rb, u32 g, u32 drb, u32 dg, int a, int mode, int deep)
{
	int i;
	COUNT(T_RAMPBLENDPX, 4 * n); COUNT(T_BLENDRUN, 1);
	n *= 4;
	for (i = 0; i < n; i++) {
		if (deep) { u32 *const d = (u32 *)at + i; *d = mix(*d, ramp(rb, g, 1), a, mode, 1); } else { u16 *const d = (u16 *)at + PLACE(i); *d = mix(*d, ramp(rb, g, 0), a, mode, 0); }
		rb += drb; g += dg;
	}
}
INLINE void dot(void *at, int x, u32 s, int a, int alpha, int mode, int deep)
{
	if (mode != OPAQUE) a = a * alpha >> 8;
	if (!a) return;
	if (deep) { u32 *const d = (u32 *)at + x; *d = mode == OPAQUE && a == 256 ? s : mix(*d, s, a, mode, 1); }
	else { u16 *const d = (u16 *)at + PLACE(x); *d = mode == OPAQUE && a == 256 ? s : mix(*d, s, a, mode, 0); }
}
INLINE int covered(int sum) { const int a = sum < 0 ? -sum : sum; return a > 256 ? 256 : a; }
/* Between marked blocks the sum stays: a run */
INLINE void resolve(const Rows *const r, int mode, int shade, int deep)
{
	const int alpha = r->alpha, end = r->end;
	const u32 colour = r->colour, drb = ((u32)r->right[0] << 16) + r->right[2], dg = r->right[1], rb_down = ((u32)r->down[0] << 16) + r->down[2], g_down = r->down[1];
	char *at = r->at; s16 *cells = r->cells; u8 *m = r->marks;
	u32 rb = ((u32)r->tint[0] << 16) + r->tint[2], g = r->tint[1];             /* red and blue in one */
	int rows = r->rows;
	COUNT(T_ROW, rows); COUNT(T_SHAPEBAND, 1);
	for (; rows; rows--, at += deep ? W * 4 : W * 2, cells += STRIDE, m += MARKS, rb += rb_down, g += g_down) {
		int b = r->x, sum = 0, a = 0;
		#define TINT(x) (shade ? ramp(rb + (x) * drb, g + (x) * dg, deep) : colour)
		if (m[b]) goto marked;
		while (b < end) {
			const int from = b;
			do { b++; if (!(b & 3)) while (b < end && !*(u32 *)(m + b)) b += 4; } while (b < end && !m[b]);
			if (b > end) b = end;
			if (mode != OPAQUE) a = a * alpha >> 8;
			if (a) {
				char *const to = at + from * (deep ? 16 : 8);
				if (mode == OPAQUE && a == 256) { if (shade) fill_ramp(to, b - from, rb + 4 * from * drb, g + 4 * from * dg, drb, dg, deep); else fill(to, b - from, colour, deep); }
				else if (shade) blend_ramp(to, b - from, rb + 4 * from * drb, g + 4 * from * dg, drb, dg, a, mode, deep); else blend(to, b - from, colour, a, mode, deep);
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
					if (*(u32 *)c) {
						COUNT(T_CELL, 1);
						sum += c[0];
						dot(at, x, TINT(x), covered(sum), alpha, mode, deep);
						sum += c[1]; a = covered(sum);
						*(u32 *)c = 0;
						dot(at, x + 1, TINT(x + 1), a, alpha, mode, deep);
					} else if (a) {
						COUNT(T_QUIET, 1);
						dot(at, x, TINT(x), a, alpha, mode, deep); dot(at, x + 1, TINT(x + 1), a, alpha, mode, deep);
					}
				}
			} while (b < end && (m[b] || cells[4 * b]));
		}
	}
}
typedef void Resolve(const Rows *);
#define ROW(name, mode, shade, deep) static __attribute__((noinline)) void name(const Rows *r) { resolve(r, mode, shade, deep); }
#define ROWS(deep) ROW(opaque##deep, OPAQUE, 0, deep) ROW(alpha##deep, ALPHA, 0, deep) ROW(add##deep, ADD, 0, deep) ROW(sub##deep, SUB, 0, deep) \
	ROW(invert##deep, INVERT, 0, deep) ROW(multiply##deep, MULTIPLY, 0, deep) ROW(r_opaque##deep, OPAQUE, 1, deep) ROW(r_alpha##deep, ALPHA, 1, deep) \
	ROW(r_add##deep, ADD, 1, deep) ROW(r_sub##deep, SUB, 1, deep) ROW(r_invert##deep, INVERT, 1, deep) ROW(r_multiply##deep, MULTIPLY, 1, deep)
ROWS(0) ROWS(1)
static Resolve *const resolves[2][2][6] = {             /* deep, shade, mode */
	{ { opaque0, alpha0, add0, sub0, invert0, multiply0 }, { r_opaque0, r_alpha0, r_add0, r_sub0, r_invert0, r_multiply0 } },
	{ { opaque1, alpha1, add1, sub1, invert1, multiply1 }, { r_opaque1, r_alpha1, r_add1, r_sub1, r_invert1, r_multiply1 } } };
/* the same in AMMX: src/ammx.S. 0: there is none */
static int ammx;
#ifdef __mc68000__
void am_opaque(const Rows *), am_alpha(const Rows *), am_add(const Rows *), am_sub(const Rows *), am_invert(const Rows *), am_opaque32(const Rows *), am_alpha32(const Rows *), am_r_opaque(const Rows *), am_r_alpha(const Rows *), am_r_add(const Rows *);
void am_to_565(u32 *out, const u32 *in, int n), am_fill(void *at, u32 pixels, int n);
static Resolve *const in_ammx[3][6] = { { am_opaque, am_alpha, am_add, am_sub, am_invert, 0 }, { am_opaque32, am_alpha32, 0, 0, 0, 0 }, { am_r_opaque, am_r_alpha, am_r_add, 0, 0, 0 } };     /* the last: with shade, 565 */
#endif
static void clear(void *at, u32 colour, int n, int deep)        /* n * 32 bytes */
{
	u32 *p = at;
	if (!deep) colour |= colour << 16;
#ifdef __mc68000__
	if (ammx) { am_fill(p, colour, n); return; }
#endif
	KEEP(colour);
	do { p[0] = colour; p[1] = colour; p[2] = colour; p[3] = colour; p[4] = colour; p[5] = colour; p[6] = colour; p[7] = colour; p += 8; } while (--n);
}
static Resolve *resolve_for(int deep, int shade, int mode)
{
#ifdef __mc68000__
	if (ammx && !(shade && deep) && in_ammx[deep + 2 * shade][mode]) return in_ammx[deep + 2 * shade][mode];
#endif
	return resolves[deep][shade][mode];
}

/* ------------------------------------------------------ 3: from 32 bits to RGB565 */
static __attribute__((noinline)) void c_to_565(u32 *out, const u32 *in, int n)    /* n pairs; one that is as the last is known */
{
	u32 last = ~*in, now = 0;
	do {
		const u32 a = in[0], b = in[1];
		in += 2;
		if (a != last || b != last) {
			now = ((a >> 8 & 0xf800) | (a >> 5 & 0x7e0) | (a >> 3 & 31)) << 16 | (b >> 8 & 0xf800) | (b >> 5 & 0x7e0) | (b >> 3 & 31);
			last = a == b ? a : ~a;
		}
		*out++ = now;
	} while (--n);
}
static void to_565(u32 *out, const u32 *in, int n)
{
#ifdef __mc68000__
	if (ammx) { am_to_565(out, in, n); return; }
#endif
	c_to_565(out, in, n);
}
/* to_card() of src/copy.h leaves out only what stays black or white. This one, whatever stays in one colour: was[] has the colour of each
   block of 8 pixels, or MIXED, a green that then always counts as mixed */
#define MIXED 0x07c1
INLINE void to_card_any(u32 *d, const u32 *s, u16 *was, int n)
{
	do {
		const u32 a = s[0];
		const u16 c = a;
		if (a == s[1] && a == s[2] && a == s[3] && a >> 16 == c && c != MIXED) {
			if (*was == c) { COUNT(T_SKIPPED, 1); d += 4; s += 4; was++; continue; }
			*was = c;
		} else *was = MIXED;
		was++;
		d[0] = a; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; d += 4; s += 4;
	} while (--n);
}

/* --------------------------------------------------------------------- 4: points */
static __attribute__((noinline)) void move_flat(Pt *out, const s16 *p, int n, const float *m)
{
	do { const float x = p[0], y = p[1]; p += 2; out->x = (int)(m[0] * x + m[1] * y + m[2]); out->y = (int)(m[3] * x + m[4] * y + m[5]); out++; } while (--n);
}
static __attribute__((noinline)) void move_tilted(Pt *out, const s16 *p, int n, const float *m)
{
	do {
		const float x = p[0], y = p[1], w = 1 / (m[6] * x + m[7] * y + m[8]);
		p += 2; out->x = (int)((m[0] * x + m[1] * y + m[2]) * w); out->y = (int)((m[3] * x + m[4] * y + m[5]) * w); out++;
	} while (--n);
}
/* in whole numbers: m[0], m[1], m[3], m[4] < 1 << 15 in size, all << shift */
static __attribute__((noinline)) void move_whole(Pt *out, const s16 *p, int n, const int *m, int shift)
{
	const int a = m[0], b = m[1], c = m[2], d = m[3], e = m[4], f = m[5];
	do { const int x = p[0], y = p[1]; p += 2; out->x = a * x + b * y + c >> shift; out->y = d * x + e * y + f >> shift; out++; } while (--n);
}

/* ------------------------------------------------------------------------ 6: AGA */
/* a pixel to one of 6 x 7 x 6 colours, by tables that hold the dither: for each of 4 x 4 places r, g (at 32) and b (at 96) */
static u8 levels[16][128] __attribute__((aligned(4)));
static __attribute__((noinline)) void to_index(u32 *out, const u16 *in, int n, int y)   /* n groups of four */
{
	const u8 *const t = levels[4 * (y & 3)];
	#define INDEX(i) (t[128 * i + (in[PLACE(i)] >> 11)] + t[128 * i + 32 + (in[PLACE(i)] >> 5 & 63)] + t[128 * i + 96 + (in[PLACE(i)] & 31)])
	do { *out++ = (u32)INDEX(0) << 24 | INDEX(1) << 16 | INDEX(2) << 8 | INDEX(3); in += 4; } while (--n);
}
static __attribute__((noinline)) void to_planes(u32 *o, u32 *in, int n, int s)  /* n * 32 pixels; s: longs from a plane to the next */
{
	do {
		c2p32(in);
		o[7 * s] = in[0]; o[3 * s] = in[1]; o[6 * s] = in[2]; o[2 * s] = in[3]; o[5 * s] = in[4]; o[s] = in[5]; o[4 * s] = in[6]; o[0] = in[7];
		in += 8; o++;
	} while (--n);
}

/* ------------------------------------------------------------------ whole pictures */
/* A picture in longs: how many shapes; for each: mode, alpha, colour, the same in 565, shade; r, g, b << 8 at the screen's corner, and what
   a pixel right and a pixel down add; the first and the last block of 4 + 1, the first and the last row + 1; rings; for each: points, x, y ... */
typedef struct { const int *in; int row, end; u16 *head; Rows r; Resolve *how; } Shape;
enum { MAXSHAPE = 700, IN = 19 };
static Shape shape[MAXSHAPE];
static int nshape;
static u16 *heads;                                      /* of all shapes; zero between pictures */
static u32 spent[5];                                    /* clocks: set-up, clear, edges, resolve, out */
INLINE void shapes_in(const int *in, int ls, int bs, int deep)
{
	int n = *in++;
	u16 *h = heads;
	nshape = 0; nedge = 1;
	for (; n; n--) {
		Shape *const s = shape + nshape++;
		int rings = in[IN - 1], i;
		s->in = in; s->r.x = in[14]; s->r.end = in[15]; s->row = in[16]; s->end = in[17];
		s->how = resolve_for(deep, in[4], in[0]);
		s->r.alpha = in[1]; s->r.colour = in[deep ? 2 : 3]; for (i = 0; i < 3; i++) { s->r.right[i] = in[8 + i]; s->r.down[i] = in[11 + i]; }
		s->head = head = h - (s->row >> bs); h += (s->end - 1 >> bs) - (s->row >> bs) + 2;
		in += IN; COUNT(T_SHAPE, 1);
		for (i = 0; i < rings; i++) { const int k = *in++; ring_in((const Pt *)in, k, ls, bs + ls); in += 2 * k; }
	}
}
#define PER_S(ls) static __attribute__((noinline)) void setup##ls(const int *in, int bs, int deep) { if (bs == 3) shapes_in(in, ls, 3, deep); else shapes_in(in, ls, 4, deep); } \
	static __attribute__((noinline)) void edges##ls(int b, s16 *c, u8 *m, int bs) { if (bs == 3) edges_in(b, c, m, ls, ls + 3); else edges_in(b, c, m, ls, ls + 4); }
PER_S(0) PER_S(1) PER_S(2)
typedef void Out(int y, const void *row, int deep);
static void picture(const int *in, u32 back, int ls, int bs, int deep, void *band, s16 *cells, u8 *marks, Out *out)
{
	static void (*const set[3])(const int *, int, int) = { setup0, setup1, setup2 }, (*const add[3])(int, s16 *, u8 *, int) = { edges0, edges1, edges2 };
	const int rows = 1 << bs, bytes = deep ? W * 4 : W * 2;
	u32 t = clock_(), u;
	int b, y, i, k;
	set[ls](in, bs, deep);
	spent[0] += clock_() - t;
	for (b = 0; b << bs < H; b++) {
		char *const at = band;
		const int top = b << bs;
		Shape *s = shape;
		t = clock_();
		clear(at, back, rows * bytes / 32, deep);
		spent[1] += clock_() - t;
		for (i = nshape; i; i--, s++) {
			int from = s->row - top, to = s->end - top;
			if (from >= rows || to <= 0) continue;
			if (from < 0) from = 0;
			if (to > rows) to = rows;
			head = s->head;
			t = clock_();
			add[ls](b, cells, marks, bs);
			spent[2] += (u = clock_()) - t;
			s->r.at = at + from * bytes; s->r.cells = cells + from * STRIDE; s->r.marks = marks + from * MARKS; s->r.rows = to - from;
			if (s->in[4]) for (k = 0; k < 3; k++) s->r.tint[k] = s->in[5 + k] + (top + from) * s->r.down[k];
			s->how(&s->r);
			spent[3] += clock_() - u;
		}
		t = clock_();
		for (y = 0; y < rows && top + y < H; y++) out(top + y, at + y * bytes, deep);
		spent[4] += clock_() - t;
	}
}
