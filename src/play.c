/* masagin.dat to shapes: see data.h, whose steps have numbers here, and docs/plan.md 4.1 and 4.3 */
#include "data.h"
#include "play.h"

enum { GROWPOINTS = 5000, CUTS = 1000,          /* of one mesh; points where the ends of growing cut its triangles */
       SHAPE = 3400, LOOK = 2800, POINT = 350, TRIANGLE = 200, CUT = 2050, EDGEROW = 45, PIXEL = 1, MIXED = 3, COPY = 8300, COPYROW = 25,
                                                /* clocks, about, for what a picture has, and to look whether a shape moves: docs/bench.md */
       BUDGET = 4000000 };                      /* so many leave 15 pictures a second on the board, where they take a third longer than simulated, and the copy to
                                                   the card 19 ms: more than this, and there are fewer copies, or none */
#define FINE   (.35f * PIX)                     /* how far off an outline may be */
#define SOFT   .5f                              /* grow[2] less than this: the end of the shape is soft */
#define STEP   (1.5f / 3840)                    /* s: two records closer than this are a jump */

typedef struct { f32 m[9], col[7], grow[4], px, py; int bits; } State;  /* a shape at one moment */
typedef struct {
	f32 m[9];                               /* from a mesh point to the picture, PIX a pixel, before the division */
	f32 x0, y0, x1, y1, near;               /* where the box is on the picture; its least w */
	int cut;                                /* 1 << plane for those that go through it */
} View;
typedef struct { f32 x, y, w, d[2]; } Corner;   /* before the division; d: growing, where both are above 0 */

int play_blur = 4;
static f32 abs_(f32 x) { return __builtin_fabsf(x); }
/* Leftovers of turns by 180 degrees and the like: 0 in effect, but their products become denormal, which a 68060 does not calculate with */
#define TINY 0x26800000                         /* 2^-50; view_tilted() knows it, too */
#define SIZE(f) (BITS(f) & 0x7fffffff)
static const u8 *file;
#define AT(type, offset) ((const type *)(file + (offset)))
static struct { const DatRec *rec; const DatMesh *mesh; const DatLod *lod; int made, rows, copies; } drawn[MAXSHAPE];       /* the shapes at t; mesh 0: not to be blurred; made: clocks for its points */
static int ndrawn, made;                        /* made: of all, and for the pixels */

/* the triangles of growing shapes all the same way round, and without those that are a line; here, for it takes as long as to draw them */
static void turn(const DatHead *head)
{
	const DatEnt *const ent = AT(DatEnt, F32(head->ents));
	int e, i, n;
	for (e = F32(head->nent); e--; ) for (i = F16(ent[e].nmesh); i--; ) {
		const u32 at = F32(AT(DatMesh, F32(AT(u32, F32(ent[e].mesh))[i]))->tris);
		DatTris *const t = (DatTris *)AT(DatTris, at);
		u16 *p, *to;
		if (!at) continue;
		for (p = to = (u16 *)(t->p + F16(t->npoint)), n = F16(t->ntri); n--; p += 3) {
			const s16 *const a = &t->p[F16(p[0])].x, *const b = &t->p[F16(p[1])].x, *const c = &t->p[F16(p[2])].x;
			const f32 area = (f32)(F16(b[0]) - F16(a[0])) * (F16(c[1]) - F16(a[1])) - (f32)(F16(b[1]) - F16(a[1])) * (F16(c[0]) - F16(a[0]));
			const u16 x = p[0], y = p[1], z = p[2];
			if (area == 0) continue;
			to[0] = area < 0 ? z : x; to[1] = y; to[2] = area < 0 ? x : z; to += 3;
		}
		t->ntri = F16((u16)((to - (u16 *)(t->p + F16(t->npoint))) / 3));
	}
}
int play_init(const void *dat, unsigned long size, void *(*big)(unsigned long), int w, int h)
{
	const DatHead *const head = dat;
	void *mem;
	if (size < sizeof *head || F32(head->magic) != DAT_MAGIC || F32(head->size) != size || !(mem = big(DRAW_MEM))) return 0;
	file = dat;
	turn(head);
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
/* what cuts them: the near plane, a place far outside of the picture on each side, the two ends of growing */
enum { P_NEAR, P_LEFT, P_RIGHT, P_TOP, P_LOW, P_ENDS, PLANES = P_ENDS + 2 };
static f32 inside(int plane, const Corner *c)
{
	switch (plane) {
	case P_NEAR: return c->w - DAT_NEAR;
	case P_LEFT: return c->x + GUARD * c->w;
	case P_RIGHT: return GUARD * c->w - c->x;
	case P_TOP: return c->y + GUARD * c->w;
	case P_LOW: return GUARD * c->w - c->y;
	default: return c->d[plane - P_ENDS];
	}
}
/* A ring goes point by point through the planes that cut it; what is left comes out as points of the shape */
static struct { Corner first, last; f32 d0, d; int any; } cut[PLANES];
static int cut_n;
static Corner late;                             /* the last point, if late_: the planes do not know of it yet */
static int late_, stop = -1;                    /* the plane that stopped it, PLANES: none did; -1: there was none */
static void feed(int planes, int i, const Corner *c);
static void between(int planes, int i, const Corner *a, f32 da, const Corner *b, f32 db)        /* always from the point inside: two triangles with this edge get the same */
{
	Corner c;
	f32 f;
	if (da <= 0) { const Corner *const other = a; a = b; b = other; f = da; da = db; db = f; }
	f = da / (da - db);
	c.x = a->x + (b->x - a->x) * f; c.y = a->y + (b->y - a->y) * f; c.w = i ? a->w + (b->w - a->w) * f : DAT_NEAR;
	c.d[0] = a->d[0] + (b->d[0] - a->d[0]) * f; c.d[1] = a->d[1] + (b->d[1] - a->d[1]) * f;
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
	const int at = (int)BITS(c->w) <= (int)BITS(near) ? P_NEAR : SIZE(c->x) >= BITS(far_) ? P_LEFT + !(BITS(c->x) >> 31) : SIZE(c->y) >= BITS(far_) ? P_TOP + !(BITS(c->y) >> 31) :
		!(planes >> P_ENDS) ? PLANES : (int)BITS(c->d[0]) <= 0 ? P_ENDS : (int)BITS(c->d[1]) <= 0 ? P_ENDS + 1 : PLANES;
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
static void outline(const DatMesh *me, const DatLod *l, const View *v)
{
	const u16 *const ring = AT(u16, F32(l->ring));
	const int n = F16(l->nring);
	const s16 *p = (const s16 *)(ring + (n + 1 & ~1));
	const f32 *const m = v->m;
	static int whole[6], box[5];
	int i;
	const int shift = v->cut ? 0 : in_whole(whole, me, m);
	box[0] = box[2] = 1 << 30; box[1] = box[3] = -(1 << 30);
	if (!shift) COUNT(T_TILTED, F16(l->npoint));
	for (i = 0; i < n; i++) {
		int k = F16(ring[i]), some;
		Pt *to = draw_room(k);
		static Corner c;
		if (!to) return;
		if (shift) { draw_boxed(k, box, move_whole(to, p, k, whole, shift, box)); p += 2 * k; continue; }
		some = move_tilted(to, p, k, m, box);
		if (some == k) { draw_boxed(k, box, box[4]); p += 2 * k; continue; }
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
}
static f32 limit(f32 v, f32 a, f32 b) { return v < a ? a : v > b ? b : v; }
/* what 1 of a pixel, at 2560 pixels a row as in the video, is in the texture of 256 that cuts the original's growing shapes, 1 to 16; so many 256ths
   of a distance wide is a soft end: texels() in tools/rast.c */
static f32 softness(const Corner *p, const Corner *q, const Corner *r)
{
	const f32 u = 1 / p->w, v = 1 / q->w, w = 1 / r->w, x = p->x * u, y = p->y * u;
	const f32 ax = q->x * v - x, ay = q->y * v - y, bx = r->x * w - x, by = r->y * w - y, det = ax * by - bx * ay;
	f32 gx = 0, gy = 0, wide;
	int k;
	for (k = 0; k < 2; k++) {
		const f32 a = q->d[k] - p->d[k], b = r->d[k] - p->d[k], x_ = a * by - b * ay, y_ = b * ax - a * bx;
		gx += x_ * x_; gy += y_ * y_;
	}
	wide = __builtin_sqrtf(gx > gy ? gx : gy) * (PIX * 256 * draw_w / 2560.f);
	return abs_(det) * 16 < wide ? 16 : abs_(det) > wide ? 1 : wide / abs_(det);
}
/* The triangles of a growing shape, or what is left of them, are a strip mostly: one that has an edge in common with the ring so far becomes a
   part of it. The edge of both is gone then, which would cancel, but at the price of two edges and their crossings. The place where the ring grows
   lies between its two halves, strip[0] to [low] and [high] to the end. It is places in moved[]: the points of the mesh, then those of cuts */
static Pt moved[GROWPOINTS + CUTS];
static u16 strip[GROWPOINTS];
static int low, high = GROWPOINTS, ncut, cuts;
static void strip_end(void)
{
	const int n = low + GROWPOINTS - high;
	Pt *const to = draw_room(n);
	int i;
	if (n && to) {
		for (i = 0; i < low; i++) to[i] = moved[strip[i]];
		for (; i < n; i++) to[i] = moved[strip[high + i - low]];
		draw_ring(n);
	}
	low = 0; high = GROWPOINTS;
}
static void strip_add(const int *t, int m)
{
	static const s16 where[5] = { 0, -1, 1, -2, 2 };
	int n = low + GROWPOINTS - high, i, k;
	if (n + m > GROWPOINTS) { strip_end(); n = 0; }
	#define ON_RING(e) strip[(e) < low ? (e) : (e) - low + high]
	for (i = 0; i < 5 && n; i++) {
		int e = low - 1 + where[i], p, q;
		if (e < 0) e += n; else if (e >= n) e -= n;
		p = ON_RING(e); q = e + 1 == n ? ON_RING(0) : ON_RING(e + 1);
		for (k = m; k--; ) {
			if (t[k] != q || t[k == m - 1 ? 0 : k + 1] != p) continue;
			while (low > e + 1) strip[--high] = strip[--low];
			while (low < e + 1) strip[low++] = strip[high++];
			for (i = 2; i < m; i++) strip[low++] = t[k + i < m ? k + i : k + i - m];
			return;
		}
	}
	strip_end();
	for (; low < m; low++) strip[low] = t[low];
}
/* A triangle cut by the two ends of growing: feed() does the same, but for any ring and all planes. j: its places in moved[], at the end those of
   what is left; gives how many. The next triangle has one of the edges, too, and so one of the cuts: the last two are kept */
static struct { const Corner *a, *b; int at; } kept[2];
static int ends(int *j, const Corner *c, f32 more)
{
	static Corner made[2];                                /* by the first end */
	static struct { const Corner *c; int at; f32 d; } p[2][5];
	__typeof__(*p[0]) *from = p[0], *to = p[1], *swap;
	int n = 3, m, i, k, all, two = 0, three = 0;
	for (i = 0; i < 3; i++) { from[i].c = c + j[i]; from[i].at = j[i]; from[i].d = c[j[i]].d[0] + more; }
	for (k = 0; k < 2; k++) {
		for (all = i = 0; i < n; i++) { if (k) from[i].d = from[i].c->d[1]; all += (int)BITS(from[i].d) > 0; }
		if (all == n) continue;
		for (m = i = 0; i < n; i++) {
			const int next = i == n - 1 ? 0 : i + 1, is = (int)BITS(from[i].d) > 0;
			if (is) to[m++] = from[i];
			if (is != ((int)BITS(from[next].d) > 0)) {                      /* always from the point inside: two triangles with this edge get the same */
				const int in = is ? i : next, no = is ? next : i;
				const Corner *const a = from[in].c, *const b = from[no].c;
				int l = 0;
				if (!k || ((kept[0].a != a || kept[0].b != b) && (l = 1, kept[1].a != a || kept[1].b != b))) {
					const f32 f = from[in].d / (from[in].d - from[no].d), x = a->x + (b->x - a->x) * f, y = a->y + (b->y - a->y) * f, w = a->w + (b->w - a->w) * f, by = 1 / w;
					Pt *const now = moved + GROWPOINTS + ncut, *at = now;
					now->x = cut_off(x * by); now->y = cut_off(y * by);
					do at--; while (at > now - 8 && at >= moved + GROWPOINTS && (at->x != now->x || at->y != now->y));
					if (at < moved + GROWPOINTS || at == now - 8) { at = now; ncut++; cuts++; COUNT(T_CUT, 1); }
					if (k) { l = three; kept[l].a = a; kept[l].b = b; kept[l].at = at - moved; }
					else { made[two].x = x; made[two].y = y; made[two].w = w; made[two].d[1] = a->d[1] + (b->d[1] - a->d[1]) * f; to[m].c = made + two++; }
					to[m++].at = at - moved;
				} else to[m++].at = kept[l].at;
				three = !l;
			}
		}
		n = m; swap = from; from = to; to = swap;
	}
	for (i = 0; i < n; i++) j[i] = from[i].at;
	if (two) kept[0].a = kept[1].a = 0;             /* made[] is another one next time */
	return n;
}
/* a point of a growing shape before the division, its distances from the two ends, and on which side of them it is: 1: not inside of both;
   2, 4: not outside of the one, the other */
typedef struct { f32 m[9], grow[4], whole; } Grow;
static int grown(Corner *c, const Grow *s, const s16 *p)
{
	const f32 u = F16(((const u16 *)p)[2]) * (1 / 65535.f), at = F16(((const u16 *)p)[3]) * (1 / 65535.f), g = s->grow[0], wide = (g - u) * s->grow[3], least = -.1f, most = 1.1f, none = -s->whole;
	corner(c, s->m, F16(p[0]), F16(p[1]));
	c->d[0] = g <= 0 ? -.1f - u : g >= 1 ? 1.1f - u : (g - u) * s->grow[2] * 64;
	c->d[1] = at - s->grow[1] + s->grow[1] * (BITS(wide) > BITS(least) ? least : (int)BITS(wide) > (int)BITS(most) ? most : wide);
	return ((int)BITS(c->d[0]) < (int)BITS(s->whole) || BITS(c->d[1]) >> 31) | (s->whole ? !(BITS(c->d[0]) >= BITS(none)) : (int)BITS(c->d[0]) > 0) << 1 | ((int)BITS(c->d[1]) > 0) << 2;
}
/* a shape partly grown: its triangles, which play_init() turned all the same way, as rings of one shape: the edges inside cancel. Its end is soft
   where part, -.5 to .5, differs between its copies */
static void triangles(const DatMesh *me, const View *v, const f32 *grow, f32 part)
{
	static Corner c[GROWPOINTS];
	static u8 side[GROWPOINTS];                     /* 8: c is not there yet */
	static any32 xy[GROWPOINTS];
	static Grow s;
	const DatTris *const t = AT(DatTris, F32(me->tris));
	const f32 g = grow[0], gz = grow[2] * 64, gw = grow[3];
	int n = F16(t->npoint), i, k, near, full = -1, none = 65536;    /* near: only the ends of growing cut it. u up to full: grown; from none on: not at all */
	const u16 *p = (const u16 *)(t->p + n);
	if (n > GROWPOINTS) { draw_lost++; return; }
	COUNT(T_TILTED, n);
	for (i = 0; i < 9; i++) s.m[i] = v->m[i];
	for (i = 0; i < 4; i++) s.grow[i] = grow[i];
	s.whole = part ? 1 / 32.f : 0;
	if (gz > .01f && gw > .01f && grow[1] >= 0) {
		const f32 a = grow[1] == 0 ? 1.f : g - 1.11f / gw, b = g >= 1 ? 1.f : g - (s.whole + .001f) / gz, d = g + (s.whole + .001f) / gz;
		full = (int)((limit(a < b ? a : b, -1, 1) * 65535) - 2);
		if (g < 1) none = (int)(limit(d, 0, 1) * 65535) + 3;
	}
	for (i = 0; i < n; i++) {
		const int u = F16(t->p[i].u);
		xy[i] = *(const any32 *)&t->p[i].x;
		side[i] = u <= full ? 14 : u >= none ? 13 : grown(c + i, &s, &t->p[i].x);
	}
	{ static int box[5]; near = !v->cut && move_tilted(moved, (const s16 *)xy, n, v->m, box) == n; }
	kept[0].a = kept[1].a = 0; ncut = 0;
	for (n = F16(t->ntri); n; n--, p += 3) {
		static int j[5];
		j[0] = F16(p[0]); j[1] = F16(p[1]); j[2] = F16(p[2]); k = side[j[0]] | side[j[1]] | side[j[2]];
		if ((k & 6) != 6) continue;
		if (near && !(k & 1)) { strip_add(j, 3); continue; }
		for (i = 0; i < 3; i++) if (side[j[i]] & 8) side[j[i]] = grown(c + j[i], &s, &t->p[j[i]].x);
		{
			const f32 more = part ? part * softness(c + j[0], c + j[1], c + j[2]) * (1 / 256.f) : 0;
			if (near) {
				if (ncut > CUTS - 4) { strip_end(); ncut = 0; kept[0].a = kept[1].a = 0; }
				if ((k = ends(j, c, more)) > 2) strip_add(j, k);
				continue;
			}
			for (i = 0; i < 3; i++) { static Corner q; q = c[j[i]]; q.d[0] += more; feed_in(v->cut | 3 << P_ENDS, &q); }
			feed_end(v->cut | 3 << P_ENDS);
		}
	}
	strip_end();
}

/* -------------------------------------------------------- 4 and 5: detail, colour */
static const DatLod *level(const DatMesh *me, const View *v)
{
	const f32 *const m = v->m, x = to_right * .5f, y = to_low * .5f;
	const f32 a = m[0] - x * m[6], b = m[3] - y * m[6], c = m[1] - x * m[7], d = m[4] - y * m[7], p = a * a + b * b, q = c * c + d * d;
	const f32 most = FINE * FINE * v->near * v->near / (p > q ? p : q);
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
	if (!(s->bits & D_GROW) || (g[0] >= 1 && (!g[1] || (g[0] - 1) * g[3] >= 1))) outline(me, l, v); else if (g[0] > 0) triangles(me, v, g, part);
}
static void shape(int mode, int flags, const f32 *c, const f32 *plane, const DatRec *rec, const DatMesh *me, const DatLod *l, const State *s, const View *v)
{
	const int before = draw_npoint, rows = draw_rows, times = s->bits & D_GROW && s->grow[2] < SOFT ? 4 : 1;
	int k;
	const int alpha = cut_off(c[3] * 256 + .5f), i = draw_shape(mode == ALPHA && alpha > 254 ? OPAQUE : mode, flags, to_565(c), alpha);
	if (i < 0) return;
	drawn[i].rec = rec; drawn[i].mesh = plane ? 0 : me; drawn[i].lod = l;
	ndrawn = i + 1;
	cuts = 0;
	if (times > 1) {
		static View w;
		draw_again(i, 4);
		for (k = 0; k < 4; k++) if (view(&w, s, me, draw_down(4, k) + .5f)) points(me, l, s, &w, k * .25f - .375f);
	} else points(me, l, s, v, 0);
	drawn[i].rows = draw_rows - rows;
	drawn[i].made = (draw_npoint - before) / times * POINT + (s->bits & D_GROW ? F16(AT(DatTris, F32(me->tris))->ntri) * TRIANGLE + cuts / times * CUT : 0);
	made += drawn[i].made * times + cut_off((limit(v->x1, 0, to_right) - limit(v->x0, 0, to_right)) * (limit(v->y1, 0, to_low) - limit(v->y0, 0, to_low)) * (1.f / PIX / PIX))
		 * (plane || alpha < 255 || mode != ALPHA || flags & (D_READ | D_WRITE) ? MIXED : PIXEL);
	if (plane) draw_ramp(plane);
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
	if (!view(&v, s, me, .5f)) return;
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
	const int n = F16(k->nrec);
	int i, j, split;
	draw_begin(back); ndrawn = made = 0; to_right = draw_w * PIX; to_low = draw_h * PIX; zoom = draw_w * (PIX / 640.f);
	for (i = 0; i < n; i++) {
		const DatRec *const rec = AT(DatRec, F32(k->rec[i]));
		const DatEnt *const e = AT(DatEnt, F32(AT(DatHead, 0)->ents)) + F16(rec->ent);
		const u32 *const mesh_ = AT(u32, F32(e->mesh));
		const int flags = F16(e->flags), meshes = F16(e->nmesh);
		static State s;
		if (flags & V_ZCLEAR && (j = draw_shape(OPAQUE, D_CLEAR, 0, 0)) >= 0) { drawn[j].mesh = 0; ndrawn = j + 1; }
		state_at(&s, rec, t);
		for (split = j = 0; j < meshes; j++) split |= AT(DatMesh, F32(mesh_[j]))->hard;
		for (j = 0; j < meshes; j++) mesh(rec, flags, split, AT(DatMesh, F32(mesh_[j])), &s);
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
	if (play_blur > 1) blur(key(key_at(t - .375f * DAT_EXPO)), t);
	draw_end(row);
}
void play_card(int end, Row row)
{
	const DatHead *const head = AT(DatHead, 0);
	const DatKey *const k = AT(DatKey, end ? F32(head->end) : F32(head->start));
	picture(k, ground(k->bg, k->bg, 0), 0);
	draw_end(row);
}
