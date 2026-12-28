/* masagin.dat to shapes: see data.h, whose steps have numbers here, and docs/plan.md 4.1 and 4.3 */
#include "data.h"
#include "play.h"

enum { GROWN = 1500,                            /* rows of a strip, those where it is cut too; half the points of a ring that is cut */
       MOST = 4096,                             /* points of a ring; tools/bake.py stops at more */
       SHAPE = 3400, LOOK = 2800, POINT = 350, EDGEROW = 45, PIXEL = 1, MIXED = 3, COPY = 8300, COPYROW = 25,
                                                /* clocks, about, for what a picture has, and to look whether a shape moves: docs/bench.md */
       BUDGET = 2200000 };                      /* most pictures with copies then still come 20 times a second on the board, where they take a third longer
                                                   than simulated, and the copy to the card 19 ms: more than this, and there are fewer copies, or none */
#define FINE   (.35f * PIX)                     /* how far off an outline may be */
#define SOFT   .5f                              /* grow[2] less than this: the end of the shape is soft */
#define STEP   (1.5f / 3840)                    /* s: two records closer than this are a jump */

typedef struct { f32 m[9], col[7], grow[4], px, py; int bits; } State;  /* a shape at one moment */
typedef struct {
	f32 m[9];                               /* from a mesh point to the picture, PIX a pixel, before the division */
	f32 x0, y0, x1, y1, near;               /* where the box is on the picture; its least w */
	int cut;                                /* 1 << plane for those that go through it */
} View;
typedef struct { f32 x, y, w; } Corner;         /* before the division */

int play_blur = 4, play_pieces = 2, play_all;
static f32 abs_(f32 x) { return __builtin_fabsf(x); }
/* Leftovers of turns by 180 degrees and the like: 0 in effect, but their products become denormal, which a 68060 does not calculate with */
#define TINY 0x26800000                         /* 2^-50; view_tilted() knows it, too */
#define SIZE(f) (BITS(f) & 0x7fffffff)
static const u8 *file;
#define AT(type, offset) ((const type *)(file + (offset)))
static struct { const DatRec *rec; const DatMesh *mesh; const DatLod *lod; int made, rows, copies; } drawn[MAXSHAPE];       /* the shapes at t; mesh 0: not to be blurred; made: clocks for its points */
static int nth;                                 /* the number in the key of the mesh to be drawn */
static int ndrawn, made;                        /* made: of all, and for the pixels */

int play_init(const void *dat, unsigned long size, void *(*big)(unsigned long), int w, int h)
{
	const DatHead *const head = dat;
	void *mem;
	if (size < sizeof *head || F32(head->magic) != DAT_MAGIC || F32(head->size) != size || !(mem = big(DRAW_MEM))) return 0;
	file = dat;
	draw_init(mem, w, h);
	return 1;
}

/* ------------------------------------------------------ 1 and 2: what is there */
static int key_at(f32 t)
{
	const DatTime *const key = AT(DatTime, F32(AT(DatHead, 0)->keys));
	int a = 0, b = F32(AT(DatHead, 0)->nkey);
	while (b - a > 1) { const int i = a + b >> 1; if (FF(key[i].t) <= t) a = i; else b = i; }
	return a;
}
static const DatKey *key(int i) { return AT(DatKey, F32(AT(DatTime, F32(AT(DatHead, 0)->keys))[i].key)); }

static void unpack(State *s, const DatRec *r)
{
	const f32 *p = r->m;
	int i;
	s->bits = r->bits; s->px = FF(r->px); s->py = FF(r->py);
	for (i = 0; i < 6; i++) s->m[i] = FF(*p++);
	s->m[6] = s->m[7] = 0; s->m[8] = 1;
	if (r->bits & D_TILT) for (i = 6; i < 9; i++) s->m[i] = FF(*p++);
	for (i = 0; i < 7; i++) s->col[i] = r->bits & D_COL ? FF(*p++) : i < 4;
	for (i = 0; i < 4; i++) s->grow[i] = r->bits & D_GROW ? FF(*p++) : 0;       /* state_at() reads it in any case, and a 68060 traps on a denormal number */
}
/* the shape t seconds into the music, from a, a record of it before that */
static void state_at(State *s, const DatRec *a, f32 t)
{
	const DatRec *b;
	static State n;
	f32 f, x, y;
	int i;
	for (;; a = b) {
		b = a->next ? AT(DatRec, F32(a->next)) : 0;
		if (!b || FF(b->t) > t) break;
	}
	unpack(s, a);
	if (!b || FF(b->t) - FF(a->t) < STEP || t <= FF(a->t)) return;
	f = (t - FF(a->t)) / (FF(b->t) - FF(a->t));
	unpack(&n, b);
	x = s->px - n.px; y = s->py - n.py;
	for (i = 0; i < 9; i += 3) n.m[i + 2] += n.m[i] * x + n.m[i + 1] * y;
	for (i = 0; i < 9; i++) s->m[i] += (n.m[i] - s->m[i]) * f;
	x = a->flip ? 256 * f >= a->flip : f;
	for (i = 0; i < 7; i++) s->col[i] += (n.col[i] - s->col[i]) * x;
	for (i = 0; i < 4; i++) s->grow[i] += (n.grow[i] - s->grow[i]) * f;
	s->bits = (s->bits | n.bits) & (D_TILT | D_COL) | s->bits & n.bits & D_GROW;
}

/* --------------------------------------------------------- 3: where its points go */
/* what cuts them: the near plane, a place far outside of the picture on each side */
enum { P_NEAR, P_LEFT, P_RIGHT, P_TOP, P_LOW, PLANES };
static f32 inside(int plane, const Corner *c)
{
	switch (plane) {
	case P_NEAR: return c->w - DAT_NEAR;
	case P_LEFT: return c->x + GUARD * c->w;
	case P_RIGHT: return GUARD * c->w - c->x;
	case P_TOP: return c->y + GUARD * c->w;
	default: return GUARD * c->w - c->y;
	}
}
/* A ring goes point by point through the planes that cut it; what is left comes out as points of the shape */
static struct { Corner first, last; f32 d0, d; int any; } cut[PLANES];
static int cut_n;
static Corner late;                             /* the last point, if late_: the planes do not know of it yet */
static int late_, stop = -1;                    /* the plane that stopped it, PLANES: none did; -1: there was none */
static void feed(int planes, int i, const Corner *c);
static void between(int planes, int i, const Corner *a, f32 da, const Corner *b, f32 db)
{
	Corner c;
	const f32 f = da / (da - db);
	c.x = a->x + (b->x - a->x) * f; c.y = a->y + (b->y - a->y) * f; c.w = i ? a->w + (b->w - a->w) * f : DAT_NEAR;
	feed(planes, i + 1, &c);
}
static void put(const Corner *c)
{
	const f32 w = 1 / c->w;
	Pt *const to = draw_room(++cut_n);
	if (to) { to[cut_n - 1].x = cut_off(c->x * w); to[cut_n - 1].y = cut_off(c->y * w); } else cut_n--;
}
static void feed(int planes, int i, const Corner *c)            /* through planes i and up */
{
	while (i < PLANES && !(planes >> i & 1)) i++;
	if (i < PLANES) {
		const f32 d = inside(i, c);
		if (!cut[i].any) { cut[i].any = 1; cut[i].first = *c; cut[i].d0 = d; }
		else if ((d > 0) != (cut[i].d > 0)) between(planes, i, &cut[i].last, cut[i].d, c, d);
		cut[i].last = *c; cut[i].d = d;
		if (d > 0) feed(planes, i + 1, c);
	} else put(c);
}
static void tell(int planes)
{
	int i;
	if (late_) for (i = 0; i < PLANES && i <= stop; i++) if (planes >> i & 1) { cut[i].last = late; cut[i].d = inside(i, &late); }
	late_ = 0;
}
/* The next point. Most lie inside of all planes or outside of the same one as the one before did: nothing is cut between them. 1: inside */
static int feed_in(int planes, const Corner *c)
{
	const f32 far_ = GUARD * c->w, near = DAT_NEAR;
	const int at = (int)BITS(c->w) <= (int)BITS(near) ? P_NEAR : SIZE(c->x) >= BITS(far_) ? P_LEFT + !(BITS(c->x) >> 31) : SIZE(c->y) >= BITS(far_) ? P_TOP + !(BITS(c->y) >> 31) : PLANES;
	if (at == stop && (at == PLANES || planes >> at & 1)) {
		if (at == PLANES) put(c);
		late = *c; late_ = 1;
	} else { tell(planes); feed(planes, 0, c); stop = at; }
	return at == PLANES;
}
static void feed_end(int planes)
{
	int i;
	tell(planes);
	for (i = 0; i < PLANES; i++) if (cut[i].any) {
		if ((cut[i].d > 0) != (cut[i].d0 > 0)) between(planes, i, &cut[i].last, cut[i].d, &cut[i].first, cut[i].d0);
		cut[i].any = 0;
	}
	if (cut_n > 2) draw_ring(cut_n);
	cut_n = 0; stop = -1;
}

/* the bits of a float as a whole number that is less where the float is less, and back: the Amiga compares floats slowly */
INLINE int order(int bits) { return bits ^ (bits >> 31 & 0x7fffffff); }
enum { X0, Y0, X1, Y1, NEAR_ };
INLINE void reach(int *box, f32 x, f32 y, f32 w)
{
	const f32 a = 1 / w, xa = x * a, ya = y * a;
	const int i = order(BITS(xa)), j = order(BITS(ya)), k = BITS(w);
	if (i < box[X0]) box[X0] = i;
	if (i > box[X1]) box[X1] = i;
	if (j < box[Y0]) box[Y0] = j;
	if (j > box[Y1]) box[Y1] = j;
	if (k < box[NEAR_]) box[NEAR_] = k;
}
INLINE void corner(Corner *c, const f32 *m, f32 x, f32 y) { c->x = m[0] * x + m[1] * y + m[2]; c->y = m[3] * x + m[4] * y + m[5]; c->w = m[6] * x + m[7] * y + m[8]; }
INLINE void span(f32 *from, f32 *to, const f32 *m, f32 x0, f32 y0, f32 x1, f32 y1)
{
	const f32 a = m[0] * x0, b = m[0] * x1, c = m[1] * y0, d = m[1] * y1;
	const int back = BITS(m[0]) >> 31, up = BITS(m[1]) >> 31;
	*from = (back ? b : a) + (up ? d : c) + m[2]; *to = (back ? a : b) + (up ? c : d) + m[2];
}
/* v->m, half: .5 and what is added to y, and where the box is then. Tilted src/lines.S has it, too, for a box in front of the eye: else it gives 0 */
static __attribute__((noinline)) void box_at(View *v, const State *s, const DatMesh *me, f32 k, f32 half)
{
	const f32 g = FF(me->scale), x = FF(me->ox) - s->px, y = FF(me->oy) - s->py;
	const f32 bx0 = F16(me->box[0]), by0 = F16(me->box[1]), bx1 = F16(me->box[2]), by1 = F16(me->box[3]);
	const int flat = !(s->bits & D_TILT);
	f32 *const m = v->m;
	static Corner c[4];
	int box[5], i;
	for (i = 0; i < 6; i++) m[i] = s->m[i] * k;
	for (; i < 9; i++) m[i] = s->m[i];
	for (i = 0; i < (flat ? 6 : 9); i += 3) { m[i + 2] += m[i] * x + m[i + 1] * y; m[i] *= g; m[i + 1] *= g; }
	for (i = 0; i < 9; i++) if (SIZE(m[i]) < TINY) m[i] = 0;
	if (flat) {                                                                     /* nothing to divide by. .5: they are cut off, not rounded */
		m[2] += .5f; m[5] += half;
		span(&v->x0, &v->x1, m, bx0, by0, bx1, by1); span(&v->y0, &v->y1, m + 3, bx0, by0, bx1, by1);
		v->near = 1;
		return;
	}
	box[X0] = box[Y0] = box[NEAR_] = 0x7fffffff; box[X1] = box[Y1] = -box[X0];
	for (i = 0; i < 3; i++) { m[i] += .5f * m[6 + i]; m[3 + i] += half * m[6 + i]; }
	for (i = 0; i < 4; i++) corner(c + i, m, i == 1 || i == 2 ? bx1 : bx0, i > 1 ? by1 : by0);      /* one after the other */
	for (i = 0; i < 4; i++) {
		const Corner *const p = c + i, *const q = c + (i + 1 & 3);
		if (p->w > DAT_NEAR) reach(box, p->x, p->y, p->w); else v->cut = 1 << P_NEAR;
		if ((p->w > DAT_NEAR) != (q->w > DAT_NEAR)) {
			const f32 f = (DAT_NEAR - p->w) / (q->w - p->w);
			reach(box, p->x + (q->x - p->x) * f, p->y + (q->y - p->y) * f, DAT_NEAR);
		}
	}
	for (i = 0; i < 5; i++) ((any32 *)&v->x0)[i] = order(box[i]);
}
#ifdef __mc68000__
int view_tilted(View *v, const State *s, const DatMesh *me, f32 k, f32 half);
#else
#define view_tilted(...) 0
#endif
static f32 to_right, to_low, zoom;              /* the picture's size, PIX a pixel, and what makes that of 640 */
/* 0: not on the picture. half: .5, and what is to be added to y */
static int view(View *v, const State *s, const DatMesh *me, f32 half)
{
	const f32 guard = GUARD, below = -GUARD, endless = 1e9f;
	COUNT(T_VIEW, 1);
	v->cut = 0;
	if (!(s->bits & D_TILT) || !view_tilted(v, s, me, zoom, half)) box_at(v, s, me, zoom, half);
	if ((int)BITS(v->near) > (int)BITS(endless)) return 0;                          /* w goes up to 1e30: a point, and w * w is infinite */
	if (BITS(v->x1) >> 31 || BITS(v->y1) >> 31 || (int)BITS(v->x0) >= (int)BITS(to_right) || (int)BITS(v->y0) >= (int)BITS(to_low)) return 0;
	v->cut |= (BITS(v->x0) > BITS(below)) << P_LEFT | ((int)BITS(v->x1) > (int)BITS(guard)) << P_RIGHT | (BITS(v->y0) > BITS(below)) << P_TOP | ((int)BITS(v->y1) > (int)BITS(guard)) << P_LOW;
	return 1;
}

/* The points of a ring moved, box made larger, and how much y goes up and down in all. For the Amiga src/lines.S has both */
int move_whole(Pt *out, const s16 *p, int n, const int *m, int shift, int *box), move_tilted(Pt *out, const s16 *p, int n, const f32 *m, int *box);
#ifndef __mc68000__
static int enlarge(int *box, const Pt *p, const Pt *last)
{
	if (p->x < box[0]) box[0] = p->x;
	if (p->x > box[1]) box[1] = p->x;
	if (p->y < box[2]) box[2] = p->y;
	if (p->y > box[3]) box[3] = p->y;
	return p->y > last->y ? p->y - last->y : last->y - p->y;
}
/* flat, in whole numbers; gives that sum */
int move_whole(Pt *out, const s16 *p, int n, const int *m, int shift, int *box)
{
	int rows = 0, i;
	for (i = 0; i < n; i++, p += 2) {
		out[i].x = m[0] * F16(p[0]) + m[1] * F16(p[1]) + m[2] >> shift; out[i].y = m[3] * F16(p[0]) + m[4] * F16(p[1]) + m[5] >> shift;
		rows += enlarge(box, out + i, out + (i ? i - 1 : 0));
	}
	return rows + enlarge(box, out, out + n - 1);
}
/* with a division, as long as they are inside of all planes; gives how many, and the sum in box[4] */
int move_tilted(Pt *out, const s16 *p, int n, const f32 *m, int *box)
{
	int i;
	for (box[4] = i = 0; i < n; i++, p += 2) {
		const f32 x = F16(p[0]), y = F16(p[1]), w = m[6] * x + m[7] * y + m[8];
		f32 by;
		if (!(w > DAT_NEAR)) break;
		by = 1 / w;
		out[i].x = (int)((m[0] * x + m[1] * y + m[2]) * by); out[i].y = (int)((m[3] * x + m[4] * y + m[5]) * by);
		if ((u32)(out[i].x + GUARD - 1) > 2 * GUARD - 2 || (u32)(out[i].y + GUARD - 1) > 2 * GUARD - 2) break;
		box[4] += enlarge(box, out + i, out + (i ? i - 1 : 0));
	}
	if (i) box[4] += enlarge(box, out, out + i - 1);
	return i;
}
#endif
/* In whole numbers if the mesh is flat and near enough: then no sum is above 1 << 30. Pieces of a split shape have the same grid of points
   and must not differ in how they are rounded, so for them it goes by all of the grid. Gives how far these are shifted, or 0 */
static int in_whole(int *whole, const DatMesh *me, const f32 *m)
{
	if (!m[6] && !m[7]) {
		const f32 x0 = F16(me->box[0]), y0 = F16(me->box[1]), x1 = F16(me->box[2]), y1 = F16(me->box[3]);
		const f32 x = me->hard ? 32767 : abs_(x0) > abs_(x1) ? abs_(x0) : abs_(x1), y = me->hard ? 32767 : abs_(y0) > abs_(y1) ? abs_(y0) : abs_(y1);
		const f32 a = abs_(m[0]) * x + abs_(m[1]) * y + abs_(m[2]), b = abs_(m[3]) * x + abs_(m[4]) * y + abs_(m[5]), most = a > b ? a : b;
		int shift = 16, i;
		while (shift > 10 && most * (1 << shift) > 1 << 30) shift--;
		if (shift > 10) {
			for (i = 0; i < 6; i++) { const f32 v = m[i] * (1 << shift); whole[i] = (int)(v < 0 ? v - .5f : v + .5f); }
			return shift;
		}
	}
	return 0;
}
/* closed rings of points of a mesh: goes_by() once, then each */
static int whole[6], box[5], shift;
static void goes_by(const DatMesh *me, const View *v)
{
	shift = v->cut ? 0 : in_whole(whole, me, v->m);
	box[0] = box[2] = 1 << 30; box[1] = box[3] = -(1 << 30);
}
static void ring(const View *v, const s16 *p, int k)
{
	const f32 *const m = v->m;
	Pt *to = draw_room(k);
	static Corner c;
	int some;
	if (!to) return;
	if (shift) { draw_boxed(k, box, move_whole(to, p, k, whole, shift, box)); return; }
	COUNT(T_TILTED, k);
	some = move_tilted(to, p, k, m, box);
	if (some == k) { draw_boxed(k, box, box[4]); return; }
	for (;;) {                                      /* those inside of all planes, one after the other, and then through the planes until there are more */
		if (some) {
			if (!cut_n) { corner(&c, m, F16(p[0]), F16(p[1])); feed_in(v->cut, &c); cut_n = 0; }    /* the ring's first point */
			cut_n += some; k -= some; p += 2 * some;
			corner(&late, m, F16(p[-2]), F16(p[-1])); late_ = 1;
		}
		for (some = 0; k && !some; k--, p += 2) { corner(&c, m, F16(p[0]), F16(p[1])); some = feed_in(v->cut, &c); }
		if (!k || !(to = draw_room(cut_n + k))) break;
		some = move_tilted(to + cut_n, p, k, m, box);
	}
	feed_end(v->cut);
}
static f32 limit(f32 v, f32 a, f32 b) { return v < a ? a : v > b ? b : v; }
static s16 made_of[MOST][2] __attribute__((aligned(4)));                           /* a ring as it is drawn, where that is not as in the file, in mesh points */
static void set(s16 *p, f32 x, f32 y) { p[0] = F16((s16)(cut_off(x + 32768.5f) - 32768)); p[1] = F16((s16)(cut_off(y + 32768.5f) - 32768)); }

static f32 slack(const View *v)          /* how far off a mesh point may be, squared */
{
	const f32 *const m = v->m, x = to_right * .5f, y = to_low * .5f;
	const f32 a = m[0] - x * m[6], b = m[3] - y * m[6], c = m[1] - x * m[7], d = m[4] - y * m[7], p = a * a + b * b, q = c * c + d * d;
	return FINE * FINE * v->near * v->near / (p > q ? p : q);
}

/* The pieces of a large outline (DatPieces) that are off the picture, or further away than others. A side of the picture is a line over the mesh, and so is any
   one depth: a * x + b * y + c is how far a mesh point is inside of it, ONE a mesh point, up to 4 of them wrong */
typedef struct { int a, b, c; } Line;
enum { ONE = 1 << 14, MOSTLOD = 16 };
static Line side[PLANES], deep;                         /* those that cross the box; the near plane */
static int sides, tilts, far_from[MOSTLOD];             /* and where along it, without its c, each level is fine enough */
static const any32 *level_at[MOSTLOD];
static int steps(f32 v) { return cut_off(limit(v * (1 / 512.f), -2.4e6f, 2.4e6f)) * 512; }
static f32 line_at(Line *l, f32 a, f32 b, f32 c)        /* where that is 0. Gives what makes it a distance */
{
	const f32 g = a * a + b * b, by = g > 0 ? ONE / __builtin_sqrtf(g) : 0;
	l->a = cut_off(a * by); l->b = cut_off(b * by); l->c = steps(c * by);
	return by;
}
/* 0: nothing to gain, all of it is on the picture and about as far away; l: the level for its nearest point */
static int sight(const DatMesh *me, const DatLod *l, const View *v)
{
	const f32 *const m = v->m;
	const int n = me->pieces ? F16(AT(DatPieces, F32(me->pieces))->nlod) : 0, at = l - me->lod;
	int i;
	if (!play_pieces || at >= n || n > MOSTLOD || F16(l->npoint) < 16) return 0;
	sides = tilts = 0;
	if (BITS(v->x0) >> 31) line_at(side + sides++, m[0], m[1], m[2]);
	if ((int)BITS(v->x1) > (int)BITS(to_right)) line_at(side + sides++, to_right * m[6] - m[0], to_right * m[7] - m[1], to_right * m[8] - m[2]);
	if (BITS(v->y0) >> 31) line_at(side + sides++, m[3], m[4], m[5]);
	if ((int)BITS(v->y1) > (int)BITS(to_low)) line_at(side + sides++, to_low * m[6] - m[3], to_low * m[7] - m[4], to_low * m[8] - m[5]);
	if (m[6] || m[7]) {
		const f32 by = line_at(&deep, m[6], m[7], m[8] - DAT_NEAR), k = v->near / __builtin_sqrtf(slack(v));    /* w, for each mesh point it may be off */
		f32 from, to;
		if (v->cut & 1 << P_NEAR) side[sides++] = deep;
		span(&from, &to, m + 6, F16(me->box[0]), F16(me->box[1]), F16(me->box[2]), F16(me->box[3]));
		tilts = play_pieces > 1 && at + 1 < n && FF(me->lod[at + 1].tol) * k < to;
		for (i = at + 1; i < n; i++) far_from[i] = steps((FF(me->lod[i].tol) * k - m[8]) * by);
	}
	if (!sides && !tilts) return 0;
	for (i = at; i < n; i++) level_at[i] = AT(any32, F32(me->lod[i].ring) + 2 * (F16(me->lod[i].nring) + 1 & ~1));
	return n;
}
/* the pieces from q on that are a ring, up to the point end of level at: into made_of. Gives how many points; next: the piece after them */
static int pick(const u16 *q, int n, int at, int end, const u16 **next)
{
	any32 *to = (any32 *)made_of;
	int off = -1, i, k;
	for (; F16(q[3 + at]) < end; q += 3 + n) {
		const int x = (s16)F16(q[0]), y = (s16)F16(q[1]), r = (F16(q[2]) + 4) * ONE;
		COUNT(T_LOOK, 1);
		for (i = 0; i < sides; i++) if (side[i].a * x + side[i].b * y + side[i].c < -r) break;
		if (i < sides) {                        /* off the picture. One after the other on the same side: only the first */
			if (i != off) *to++ = level_at[at][F16(q[3 + at])];
			off = i;
			continue;
		}
		off = -1; k = at;
		if (tilts) {
			const int d = deep.a * x + deep.b * y - r;
			for (k = n - 1; k > at && d <= far_from[k]; k--) ;
		}
		{
			const any32 *p = level_at[k] + F16(q[3 + k]);
			for (i = F16(q[6 + n + k]) - F16(q[3 + k]); i; i--) *to++ = *p++;
		}
	}
	*next = q;
	return to - (any32 *)made_of;
}
/* plane: not 0: only where u, a plane over the mesh, is less than g */
static void outline(const DatMesh *me, const DatLod *l, const View *v, const f32 *plane, f32 g)
{
	const u16 *const count = AT(u16, F32(l->ring));
	const int n = F16(l->nring);
	const s16 *p = (const s16 *)(count + (n + 1 & ~1));
	const int sees = plane ? 0 : sight(me, l, v);
	const u16 *piece = AT(DatPieces, F32(me->pieces))->piece;
	int i, k, j, end = 0;
	goes_by(me, v);
	for (i = 0; i < n; i++, p += 2 * k) {
		k = F16(count[i]); end += k;
		if (plane) {
			const f32 a = g - FF(plane[0]), b = FF(plane[1]), c = FF(plane[2]);
			f32 x0 = F16(p[2 * k - 2]), y0 = F16(p[2 * k - 1]), d0 = a - b * x0 - c * y0;
			int to = 0;
			if (k > GROWN) { draw_lost++; continue; }
			for (j = 0; j < k; j++) {
				const f32 x = F16(p[2 * j]), y = F16(p[2 * j + 1]), d = a - b * x - c * y;
				if ((d > 0) != (d0 > 0)) { const f32 f = d0 / (d0 - d); set(made_of[to++], x0 + (x - x0) * f, y0 + (y - y0) * f); }
				if (d > 0) { made_of[to][0] = p[2 * j]; made_of[to++][1] = p[2 * j + 1]; }
				x0 = x; y0 = y; d0 = d;
			}
			if (to > 2) ring(v, made_of[0], to);
		} else if (sees) {
			const int some = pick(piece, sees, l - me->lod, end, &piece);
			if (some > 2) ring(v, made_of[0], some);
		} else ring(v, p, k);
	}
}
/* what 1 of a pixel, at 2560 pixels a row as in the video, is in the texture of 256 that cuts the original's growing shapes, 1 to 16; so many 256ths
   of a distance wide is a soft end: texels() in tools/rast.c. Between three places on the picture, d: their distances from the two cuts */
static f32 softness(const Corner *p, const Corner *q, const Corner *r, const f32 (*d)[2])
{
	const f32 u = 1 / p->w, v = 1 / q->w, w = 1 / r->w, x = p->x * u, y = p->y * u;
	const f32 ax = q->x * v - x, ay = q->y * v - y, bx = r->x * w - x, by = r->y * w - y, det = ax * by - bx * ay;
	f32 gx = 0, gy = 0, wide;
	int k;
	for (k = 0; k < 2; k++) {
		const f32 a = d[1][k] - d[0][k], b = d[2][k] - d[0][k], x_ = a * by - b * ay, y_ = b * ax - a * bx;
		gx += x_ * x_; gy += y_ * y_;
	}
	wide = __builtin_sqrtf(gx > gy ? gx : gy) * (PIX * 256 * draw_w / 2560.f);
	return abs_(det) * 16 < wide ? 16 : abs_(det) > wide ? 1 : wide / abs_(det);
}
/* A growing strip: of its rows, those that have to stay, up to u = end, and from where it is not whole any more, u = full, narrower and narrower. Its left side
   goes up from the middle of made_of[], its right side down */
static int left_, right_;
static void row_at(const DatRow *a, const DatRow *b, f32 u, f32 full, f32 less)         /* at u between two rows; less: how much of each half a 65535th more takes away */
{
	const f32 ua = F16(a->u), ub = F16(b->u), f = ub > ua ? (u - ua) / (ub - ua) : 0, h = u > full ? limit((u - full) * less, 0, .5f) : 0;
	const f32 x = F16(a->left[0]) + (F16(b->left[0]) - F16(a->left[0])) * f, y = F16(a->left[1]) + (F16(b->left[1]) - F16(a->left[1])) * f;
	const f32 w = F16(a->right[0]) + (F16(b->right[0]) - F16(a->right[0])) * f - x, t = F16(a->right[1]) + (F16(b->right[1]) - F16(a->right[1])) * f - y;
	set(made_of[left_++], x + w * h, y + t * h); set(made_of[--right_], x + w * (1 - h), y + t * (1 - h));
}
static void notches(const DatRow *a, const DatRow *b, f32 u)
{
	const f32 f = (u - F16(a->u)) / (F16(b->u) - F16(a->u)), g = 1 - f;
	const f32 ax = F16(a->right[0]), ay = F16(a->right[1]), bx = F16(b->left[0]), by = F16(b->left[1]), x = (F16(a->left[0]) + ax) * .5f, y = (F16(a->left[1]) + ay) * .5f, p = (F16(b->right[0]) + bx) * .5f, q = (F16(b->right[1]) + by) * .5f;
	set(made_of[left_++], x * g + bx * f, y * g + by * f); set(made_of[left_++], x * g + p * f, y * g + q * f); set(made_of[left_++], ax * g + p * f, ay * g + q * f);
}
/* Two rows far apart, and from one to the other it becomes a good deal narrower: there it shows how the original's two distances go straight along the edges of
   its triangles, the one between a side, where the second is da and db, and the middle, 1 more. As far as u = end */
static void far_apart(const DatRow *a, const DatRow *b, const f32 *grow, f32 end)
{
	const f32 ua = F16(a->u), ub = F16(b->u), g = grow[0] * 65535, gw = grow[3] / 65535, till = (end - ua) / (ub - ua);
	const f32 da = grow[1] * (limit((g - ua) * gw, -.1f, 1.1f) - 1), db = grow[1] * (limit((g - ub) * gw, -.1f, 1.1f) - 1);
	f32 mid[2][2], p[5][2], at[5];
	int side, i, k, n;
	for (i = 0; i < 2; i++) { mid[0][i] = (F16(a->left[i]) + F16(a->right[i])) * .5f; mid[1][i] = (F16(b->left[i]) + F16(b->right[i])) * .5f; }
	for (side = 0; side < 2; side++) {
		#define ON(x, y, f) for (at[n] = i = 0; i < 2; i++) p[n][i] = (x) + ((y) - (x)) * (f)
		const s16 *const s = side ? a->right : a->left, *const r = side ? b->right : b->left;
		n = 0; ON(mid[0][i], F16(s[i]), da < 0 ? 1 + da : 1); n++;
		if (da > 0 && db < 0) { const f32 f = da / (da - db); ON(F16(s[i]), F16(r[i]), f); at[n++] = f; }
		if (!side && db < 0) { const f32 f = (1 + da) / (1 + da - db); ON(mid[0][i], F16(r[i]), f); at[n++] = f; }
		if (side && da < 0 && db > -1) { const f32 f = da / (da - 1 - db); ON(F16(s[i]), mid[1][i], f); at[n++] = f; }
		if (db > -1) { ON(mid[1][i], F16(r[i]), db < 0 ? 1 + db : 1); at[n++] = 1; } else { const f32 f = (1 + da) / (da - db); ON(mid[0][i], mid[1][i], f); at[n++] = f; }
		for (k = 1; k < n; k++) {
			s16 *const to = made_of[side ? --right_ : left_++];
			const f32 f = at[k] > till ? (till - at[k - 1]) / (at[k] - at[k - 1]) : 1;
			set(to, p[k - 1][0] + (p[k][0] - p[k - 1][0]) * f, p[k - 1][1] + (p[k][1] - p[k - 1][1]) * f);
			if (at[k] > till) break;
		}
	}
}
static void strip(const View *v, const DatRow *r, int n, const f32 *grow, f32 part, int off)
{
	const f32 g = grow[0], gz = grow[2] * 64;
	const DatRow *const first = r, *const till = r + n, *a = 0;
	f32 end = g < 1 ? g : 1.1f, full;
	const f32 less = .5f / 65535 * grow[1] * grow[3];
	int e, f, far_;
	if (part && g < 1) {                            /* its end is soft: where part, -.5 to .5, differs between its copies */
		static Corner c[3];
		static f32 d[3][2];
		const DatRow *b = r + 1;
		while (b < till - 1 && F16(b->u) <= g * 65535) b++;
		for (e = 0; e < 3; e++) {               /* the middle and the left side of a row, the middle of the next */
			const DatRow *const q = b - (e < 2);
			const f32 half = e == 1 ? 0 : .5f;
			corner(c + e, v->m, F16(q->left[0]) + (F16(q->right[0]) - F16(q->left[0])) * half, F16(q->left[1]) + (F16(q->right[1]) - F16(q->left[1])) * half);
			d[e][0] = F16(q->u) * (-1 / 65535.f) * gz; d[e][1] = 2 * half;
		}
		end += part * softness(c, c + 1, c + 2, d) * (1 / 256.f) / gz;
	}
	full = grow[1] ? g - 1 / grow[3] : end;
	end *= 65535; full *= 65535; e = cut_off(end); f = cut_off(full); far_ = grow[1] ? cut_off(65535 / 16.f / grow[3]) : 65535;
	for (left_ = right_ = GROWN; r < till; r++) {
		const int u = F16(r->u);
		if (u > f && r > first && u - F16(r[-1].u) > far_) {
			if (a != r - 1) row_at(r - 1, r - 1, F16(r[-1].u), full, less);
			far_apart(r - 1, r, grow, end);
			if (u > e) break;
			a = r;
			continue;
		}
		if (F16(r->tol) <= off) continue;
		if (u > f) {
			if (a && F16(a->u) < f && f < e) row_at(a, r, full, full, less);
			if (u > e) {                    /* cut in the very triangles of the original: where its rows are askew the end has notches */
				if (a) for (a = r; F16(a[-1].u) > e; ) a--;
				if (a) row_at(a - 1, a, end, full, less);
				if (a && !grow[1]) notches(a - 1, a, end);
				break;
			}
			row_at(r, r, u, full, less);
		} else { *(any32 *)made_of[left_++] = *(const any32 *)r->left; *(any32 *)made_of[--right_] = *(const any32 *)r->right; }
		a = r;
	}
	if (left_ - right_ > 2) ring(v, made_of[right_], left_ - right_);
}

/* -------------------------------------------------------- 4 and 5: detail, colour */
static const DatLod *level(const DatMesh *me, const View *v)
{
	const f32 most = slack(v);
	int i = F16(me->nlod) - 1;
	while (i && FF(me->lod[i].tol) * FF(me->lod[i].tol) >= most) i--;
	return me->lod + i;
}
static f32 hue(f32 low, f32 high, f32 h)
{
	h -= (int)h; if (h < 0) h++;
	return h < 1 / 6.f ? low + (high - low) * h * 6 : h < .5f ? high : h < 2 / 3.f ? low + (high - low) * (2 / 3.f - h) * 6 : low;
}
static void colour(f32 *c, const DatMesh *me, const State *s)
{
	static f32 v[4], last[4];
	static u32 of_[11];                             /* what last is made of: two of three have the colour of the one before */
	f32 high, low;
	int i, same = 1;
	for (i = 0; i < 11; i++) { const u32 x = i < 4 ? BITS(me->hsla[i]) : BITS(s->col[i - 4]); if (of_[i] != x) { of_[i] = x; same = 0; } }
	if (same) { for (i = 0; i < 4; i++) c[i] = last[i]; return; }
	for (i = 0; i < 4; i++) v[i] = FF(me->hsla[i]) * s->col[i];
	for (i = 0; i < 3; i++) v[i] += FF(me->hsla[3]) * s->col[4 + i];
	if (!BITS(me->hsla[2]) && v[2] == .05f) v[2] = .152f;           /* not as in the original: only its flags have this black, and on a black ground few screens show it; now as in the flag at 224 s */
	for (i = 1; i < 4; i++) v[i] = limit(v[i], 0, 1);
	high = v[2] <= .5f ? v[2] * (1 + v[1]) : v[2] + v[1] - v[2] * v[1]; low = 2 * v[2] - high;
	c[0] = hue(low, high, v[0] + 1 / 3.f); c[1] = hue(low, high, v[0]); c[2] = hue(low, high, v[0] - 1 / 3.f); c[3] = v[3];
	for (i = 0; i < 4; i++) last[i] = c[i];
}
static u32 to_565(const f32 *c) { return cut_off(c[0] * 31 + .5f) << 11 | cut_off(c[1] * 63 + .5f) << 5 | cut_off(c[2] * 31 + .5f); }

/* a ramp, limited to 0..1, at a mesh point */
static f32 slope(const f32 *p)          /* one of them is denormal in the file: looked at as a whole number */
{
	union { u32 u; f32 f; } v;
	v.u = F32(*(const any32 *)p);
	if ((v.u >> 23 & 255) < 127 - 50) v.u = 0;
	return v.f;
}
INLINE f32 ramp_at(const DatRamp *r, int i, f32 x, f32 y) { return FF(r->c[i]) + slope(&r->dx[i]) * x + slope(&r->dy[i]) * y; }
/* the same along the picture: at its corner, and what a pixel right and a pixel down add. Tilted that is no plane: the one through three corners of what shows */
static void ramp_on(f32 *out, const DatRamp *r, const View *v, int fades)      /* fades: r, g and b times a */
{
	const f32 *const m = v->m, x0 = limit(v->x0, 0, to_right), y0 = limit(v->y0, 0, to_low);
	const f32 x1 = limit(v->x1, x0 + PIX, to_right + PIX), y1 = limit(v->y1, y0 + PIX, to_low + PIX);
	static f32 c[3][4];
	int i, k;
	if (!fades && !m[6] && !m[7]) {                                                 /* flat: the picture's corner, a pixel right and one down, on the mesh */
		const f32 by = 1 / (m[0] * m[4] - m[1] * m[3]), ax = m[4] * by, ay = -m[3] * by, bx = -m[1] * by, by_ = m[0] * by, x = -(m[2] * ax + m[5] * bx), y = -(m[2] * ay + m[5] * by_);
		for (i = 0; i < 3; i++) {
			const f32 dx = slope(&r->dx[i]), dy = slope(&r->dy[i]);
			out[i] = FF(r->c[i]) + dx * x + dy * y; out[4 + i] = (dx * ax + dy * ay) * PIX; out[8 + i] = (dx * bx + dy * by_) * PIX;
		}
		return;
	}
	for (i = 0; i < 3; i++) {                                                       /* back from the picture to the mesh */
		const f32 x = i == 1 ? x1 : x0, y = i == 2 ? y1 : y0, a = m[0] - x * m[6], b = m[1] - x * m[7], e = x * m[8] - m[2], c_ = m[3] - y * m[6], d = m[4] - y * m[7], f = y * m[8] - m[5];
		const f32 by = 1 / (a * d - b * c_);
		for (k = 0; k < 4; k++) c[i][k] = ramp_at(r, k, (e * d - b * f) * by, (a * f - e * c_) * by);
		if (fades) for (k = 0; k < 3; k++) c[i][k] *= c[i][3];
	}
	for (i = 0; i < 4; i++) {
		const f32 right = (c[1][i] - c[0][i]) * PIX / (x1 - x0), down = (c[2][i] - c[0][i]) * PIX / (y1 - y0);
		out[4 + i] = right; out[8 + i] = down; out[i] = c[0][i] - (x0 * right + y0 * down) * (1.f / PIX);
	}
}

static void points(const DatMesh *me, const DatLod *l, const State *s, const View *v, f32 part)
{
	const f32 *const g = s->grow;                   /* 1 + 1 / g[3], or 1 where the end is blunt: from there on nothing is cut off */
	const DatGrow *const d = AT(DatGrow, F32(me->grow));
	if (!(s->bits & D_GROW) || (g[0] >= 1 && (!g[1] || (g[0] - 1) * g[3] >= 1))) outline(me, l, v, 0, 0);
	else if (g[0] <= 0) return;
	else if (!d->nstrip) outline(me, l, v, d->plane, g[0]);
	else {
		const int n = F16(d->nstrip), off = cut_off(__builtin_sqrtf(limit(slack(v), 0, 65534.f * 65534)));
		const u16 *const nrow = (const u16 *)d + 1;
		const DatRow *r = (const DatRow *)(nrow + (n | 1));
		int i;
		goes_by(me, v);
		for (i = 0; i < n; r += F16(nrow[i++])) if (F16(nrow[i]) > GROWN - 40) draw_lost++; else strip(v, r, F16(nrow[i]), g, part, off);
	}
}
static void shape(int mode, int flags, const f32 *c, const f32 *plane, const DatRec *rec, const DatMesh *me, const DatLod *l, const State *s, const View *v)
{
	const int before = draw_npoint, rows = draw_rows, times = s->bits & D_GROW && s->grow[2] < SOFT ? 4 : 1;
	int k;
	const int alpha = cut_off(c[3] * 256 + .5f), i = draw_shape(mode == ALPHA && alpha > 254 ? OPAQUE : mode, flags, to_565(c), alpha);
	if (i < 0) return;
	drawn[i].rec = rec; drawn[i].mesh = plane ? 0 : me; drawn[i].lod = l;
	ndrawn = i + 1;
	if (times > 1) {
		static View w;
		draw_again(i, 4);
		for (k = 0; k < 4; k++) if (view(&w, s, me, draw_down(4, k) + .5f)) points(me, l, s, &w, k * .25f - .375f);
	} else points(me, l, s, v, 0);
	drawn[i].rows = draw_rows - rows;
	drawn[i].made = (draw_npoint - before) / times * POINT;
	made += drawn[i].made * times + cut_off((limit(v->x1, 0, to_right) - limit(v->x0, 0, to_right)) * (limit(v->y1, 0, to_low) - limit(v->y0, 0, to_low)) * (1.f / PIX / PIX))
		 * (plane || alpha < 255 || mode != ALPHA || flags & (D_READ | D_WRITE) ? MIXED : PIXEL);
	if (plane) draw_ramp(plane);
}
/* 1: all points are between the same two sample lines, so there is nothing to draw. Known only where the number of lines is, and exactly: by the
   whole numbers that its points are made with. Tilted: .25 is far more than floats are off in so small a shape */
static int too_low(const DatMesh *me, const State *s, const View *v, int hard)
{
	const int sh = LPIX - (hard ? 0 : draw_most), r = (1 << sh >> 1) - 1;
	const f32 high = v->y1 - v->y0, most = 1 << sh;
	static int a[6];
	int y0, y1, by;
	if (draw_most < 0 || (int)BITS(high) >= (int)BITS(most) || v->cut || s->bits & D_GROW) return 0;
	if ((by = in_whole(a, me, v->m))) {
		const int left = a[3] * F16(me->box[0]), right = a[3] * F16(me->box[2]), top = a[4] * F16(me->box[1]), low = a[4] * F16(me->box[3]);
		y0 = a[5] + (left < right ? left : right) + (top < low ? top : low) >> by; y1 = a[5] + (left < right ? right : left) + (top < low ? low : top) >> by;
	} else { y0 = cut_off(v->y0 - .25f); y1 = cut_off(v->y1 + .25f); }
	return y0 + r >> sh == y1 + r >> sh;
}
/* split: other shapes of the entity are in pieces. The facets of the gems lie side by side like pieces, and some of them are a shape of their own */
static void mesh(const DatRec *rec, int flags, int split, const DatMesh *me, const State *s)
{
	const int blend = flags & (V_ADD | V_SUB | V_MUL);
	int mode = blend == (V_ADD | V_SUB) ? INVERT : blend == V_ADD ? ADD : blend == V_SUB ? SUB : blend ? MULTIPLY : ALPHA, i, k;
	int how = ((me->hard || (split && me->ramp)) && mode != ADD ? D_HARD : 0) | (flags & V_ZWRITE ? D_WRITE : 0) | (flags & V_ZREAD ? D_READ : 0) | (flags & V_COLOR ? 0 : D_NOCOLOUR);
	const DatLod *l;                                /* what is added needs no hard edges: two halves make a whole */
	static View v;
	static f32 c[4], r[12], plane[9];
	if (!(flags & V_COLOR) && (how & D_READ || !(how & D_WRITE))) return;   /* nothing comes of it */
	if (!view(&v, s, me, .5f) || too_low(me, s, &v, how & D_HARD)) return;
	colour(c, me, s);
	if (flags & V_ALPHA && c[3] <= 0) return;
	if (!(flags & V_ALPHA) || mode >= INVERT) c[3] = 1;
	l = F16(me->nlod) > 1 ? level(me, &v) : me->lod;
	if (me->ramp) {
		const DatRamp *const ramp = AT(DatRamp, F32(me->ramp));
		const f32 w = F16(me->box[2]) - F16(me->box[0]), h = F16(me->box[3]) - F16(me->box[1]), x = F16(me->box[0]) + w * .5f, y = F16(me->box[1]) + h * .5f;      /* its middle */
		if (v.x1 - v.x0 < PIX && v.y1 - v.y0 < PIX) for (i = 0; i < 4; i++) c[i] *= limit(ramp_at(ramp, i, x, y), 0, 1);  /* a dot */
		else {
			const int fades = mode == ALPHA && flags & V_ALPHA && abs_(slope(&ramp->dx[3])) * w + abs_(slope(&ramp->dy[3])) * h > .05f;
			if (!fades) c[3] *= limit(ramp_at(ramp, 3, x, y), 0, 1);
			ramp_on(r, ramp, &v, fades);
			if (fades) {            /* the alpha changes, too: what is there times 1 - a, and then the colour times a */
				static const f32 one[4] = { 0, 0, 0, 1 };
				for (i = 0; i < 9; i++) plane[i] = (i < 3) - r[3 + i / 3 * 4] * c[3];
				shape(MULTIPLY, how, one, plane, rec, me, l, s, &v);
				mode = ADD;
			}
			for (i = 0; i < 3; i++) for (k = 0; k < 3; k++) plane[3 * i + k] = r[4 * i + k] * c[k] * (fades ? c[3] : 1);
			shape(mode, how, c, plane, rec, me, l, s, &v);
			return;
		}
	}
	shape(mode, how, c, 0, rec, me, l, s, &v);
}
static void picture(const DatKey *k, u32 back, f32 t)
{
	const int n = F16(k->nrec), lines = play_all ? 0 : k->lines >> (draw_w < MAXW ? 4 : 0) & 15;
	static const u16 never = 65535;
	const u16 *turn = lines ? (const u16 *)(k->rec + n) : &never;
	int i, j, split, hidden = 0;
	draw_begin(back); draw_most = lines && draw_fine ? 2 : lines - 1; nth = 0; ndrawn = made = 0; to_right = draw_w * PIX; to_low = draw_h * PIX; zoom = draw_w * (PIX / 640.f);
	for (i = 0; i < n; i++) {
		const DatRec *const rec = AT(DatRec, F32(k->rec[i]));
		const DatEnt *const e = AT(DatEnt, F32(AT(DatHead, 0)->ents)) + F16(rec->ent);
		const u32 *const mesh_ = AT(u32, F32(e->mesh));
		const int flags = F16(e->flags), meshes = F16(e->nmesh);
		static State s;
		if (flags & V_ZCLEAR && (j = draw_shape(OPAQUE, D_CLEAR, 0, 0)) >= 0) { drawn[j].mesh = 0; ndrawn = j + 1; }
		#define TURN if (nth == F16(*turn)) { turn++; hidden = !hidden; }
		TURN
		if (hidden && nth + meshes <= F16(*turn)) { nth += meshes; continue; }
		state_at(&s, rec, t);
		for (split = j = 0; j < meshes; j++) split |= AT(DatMesh, F32(mesh_[j]))->hard;
		for (j = 0; j < meshes; j++, nth++) { TURN if (!hidden) mesh(rec, flags, split, AT(DatMesh, F32(mesh_[j])), &s); }
	}
}

/* Motion blur: what moves by more than 2 pixels while the original's shutter is open is drawn as 2 or 4 copies, each where the shape is at
   its moment; they share the sample lines of a row. A jump shows as copies on both sides of it. Not for shapes with a ramp: soft copies of its
   pieces would show their seams */
static State then[6];                                   /* a record at the moments of 4 copies, of 2 */
enum { ENDS = 1 | 1 << 3, OF4 = 15, OF2 = 3 << 4 };     /* which of them */
static const DatRec *of;                                /* that record, */
static int have;                                        /* and the moments that are there */
static void moments(const DatKey *before, const DatRec *rec, f32 t, int which)
{
	static const f32 at[6] = { -.375f, -.125f, .125f, .375f, -.25f, .25f };
	static const DatRec *a;                         /* the one at the time before */
	int i;
	if (rec != of) {
		of = a = rec; have = 0;
		for (i = F16(before->nrec); i--; ) if (AT(DatRec, F32(before->rec[i]))->ent == rec->ent) a = AT(DatRec, F32(before->rec[i]));
	}
	for (i = 0; i < 6; i++) if ((which & ~have) >> i & 1) state_at(then + i, t + at[i] * DAT_EXPO < FF(rec->t) ? a : rec, t + at[i] * DAT_EXPO);
	have |= which;
}
static int copies(const DatMesh *me)
{
	static View v, w;
	f32 far_ = 0;
	int k;
	view(&v, then, me, .5f); view(&w, then + 3, me, .5f);
	for (k = 0; k < 4; k++) {
		const f32 bx = F16(me->box[k & 1 ? 2 : 0]), by = F16(me->box[k & 2 ? 3 : 1]);
		static Corner c, d;
		f32 a, b, x, y;
		corner(&c, v.m, bx, by); corner(&d, w.m, bx, by);
		a = 1 / (c.w > DAT_NEAR ? c.w : DAT_NEAR); b = 1 / (d.w > DAT_NEAR ? d.w : DAT_NEAR);
		x = abs_(c.x * a - d.x * b); y = abs_(c.y * a - d.y * b);
		if (x > far_) far_ = x;
		if (y > far_) far_ = y;
	}
	if (then[0].bits & then[3].bits & D_GROW) far_ += abs_(then[3].grow[0] - then[0].grow[0]) * (v.x1 - v.x0 + v.y1 - v.y0);
	k = far_ > .75f * 4 * PIX ? 4 : far_ > .75f * 2 * PIX ? 2 : 1;          /* from the first of 4 to the last is 3/4 of the exposure */
	return k == 2 && then[3].bits & D_GROW && then[3].grow[2] < SOFT ? 4 : k;
}
static void blur(const DatKey *before, f32 t)
{
	const int n = ndrawn;
	int cost2 = made + n * (SHAPE + LOOK) + draw_rows * EDGEROW, cost4 = cost2, most = play_blur, i, k;
	for (of = 0, i = 0; i < n; i++) if (cost2 > BUDGET) return; else if (drawn[i].mesh) {
		moments(before, drawn[i].rec, t, ENDS);
		if ((k = drawn[i].copies = copies(drawn[i].mesh)) == 1) continue;
		cost2 += (drawn[i].made + COPY) * 2 + drawn[i].rows * COPYROW; cost4 += (drawn[i].made + COPY) * k + drawn[i].rows * COPYROW;
	}
	if (cost4 > BUDGET && most > 2) most = 2;
	if (cost2 > BUDGET) return;
	for (i = 0; i < n; i++) if (drawn[i].mesh && (k = drawn[i].copies < most ? drawn[i].copies : most) > 1) {
		const int all = k;
		static View v;
		moments(before, drawn[i].rec, t, all == 2 ? OF2 : OF4);
		draw_again(i, all);
		for (k = 0; k < all; k++) {
			const State *const s = then + (all == 2 ? 4 : 0) + k;
			if (view(&v, s, drawn[i].mesh, draw_down(all, k) + .5f)) points(drawn[i].mesh, drawn[i].lod, s, &v, s->grow[2] < SOFT ? (k + .5f) / all - .5f : 0);
		}
	}
}

static u32 ground(const u8 *a, const u8 *b, f32 f)
{
	static f32 c[3];
	int i;
	for (i = 0; i < 3; i++) c[i] = (a[i] + (b[i] - a[i]) * f) * (1 / 255.f);
	return to_565(c);
}
void play_frame(f32 t, Row row)
{
	const DatTime *const times = AT(DatTime, F32(AT(DatHead, 0)->keys));
	const int i = key_at(t), j = i + 1 < (int)F32(AT(DatHead, 0)->nkey) ? i + 1 : i;
	const f32 a = FF(times[i].t);
	picture(key(i), ground(key(i)->bg, key(j)->bg, j > i ? limit((t - a) / (FF(times[j].t) - a), 0, 1) : 0), t);
	if (play_blur > 1 && draw_most < 0) blur(key(key_at(t - .375f * DAT_EXPO)), t);
	draw_end(row);
}
void play_card(int end, Row row)
{
	const DatHead *const head = AT(DatHead, 0);
	const DatKey *const k = AT(DatKey, end ? F32(head->end) : F32(head->start));
	picture(k, ground(k->bg, k->bg, 0), 0);
	draw_end(row);
}
