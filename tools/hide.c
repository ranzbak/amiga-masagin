/* What nobody sees: writes into the keys of a masagin.dat which meshes the player may leave out until the next key. src/data.h has the format.
   usage: hide IN OUT           two processes, 3 minutes

   It must hold at any moment, not only at those looked at. So the time of a key is cut at every record of its shapes. Between two cuts every matrix
   goes straight from one to the other, and so a point of a shape goes straight from its first place on the picture to its last. That is cut again into
   steps where it moves far. A mesh is drawn in the middle of each step, and D is how far it is from there to where the step begins or ends. In all of the
   step nothing of the mesh comes to a place that is further from it than D, and a place inside of it that is further than D from its edges stays inside.
   The mesh is hidden if at each place where it may come a later opaque mesh stays, or the mask lets nothing through, or the picture has its very colour
   already, or it is black and the mesh multiplies; and that in all steps of the key.
   The player's sample lines, and whether there is blur, go by all that is drawn: that must be the same in the whole key, too, or nothing is left out. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../src/draw.h"
static int from[MAXSHAPE + 1];                          /* which mesh of the key a shape comes from */
static int note(int shape, int mesh) { return from[shape < 0 ? MAXSHAPE : shape] = mesh, shape; }
#define draw_shape(...) note(draw_shape(__VA_ARGS__), nth)
#include "../src/play.c"
#undef draw_shape
#define ring rings_                                     /* names that play.c has, too */
#define shape shapes_
#define order order_
#include "../src/draw.c"

enum { CELL = 2, CW = MAXW / CELL, CH = MAXH / CELL,    /* pixels of 640x360 */
       MESHES = 1000, STEPS = 16, PARTS = 4 };         /* of a key; most steps between two cuts; keys made of one */
/* Pixels that are added to D: an outline is up to .35 off, and half of that where it got its area back (thick() in tools/bake.py), here at 640x360. In the player
   at 320x180 it is twice that, or 1.4 where all of a mesh is a rectangle; and there a cell is a pixel and a hard edge goes to a whole one, 1.25 more */
#define NEARBY 3.5
#define FAR_ 4.                                         /* pixels a step should not go beyond; with 2 as much is found */

typedef struct { double m[9]; double box[4]; float grow[4], col[7]; int near, grows, clear, dark; } Place;       /* m: from a mesh point to pixels; near: goes through the near plane */
static int nmesh;

static void look(const DatKey *k, float t, Place *to)
{
	int i, j, l;
	nmesh = 0; zoom = PIX;
	for (i = 0; i < F16(k->nrec); i++) {
		const DatRec *const rec = AT(DatRec, F32(k->rec[i]));
		const DatEnt *const e = AT(DatEnt, F32(AT(DatHead, 0)->ents)) + F16(rec->ent);
		static State s;
		state_at(&s, rec, t);
		for (j = 0; j < F16(e->nmesh); j++) {
			const DatMesh *const me = AT(DatMesh, F32(AT(u32, F32(e->mesh))[j]));
			Place *const p = to + nmesh++;
			static View v; static f32 c[4];
			if (nmesh > MESHES) { fprintf(stderr, "more than %d meshes\n", MESHES); exit(2); }
			v.cut = 0; box_at(&v, &s, me, zoom, .5f);
			for (l = 0; l < 9; l++) p->m[l] = v.m[l] / (l < 6 ? PIX : 1);
			p->box[0] = v.x0 / PIX; p->box[1] = v.y0 / PIX; p->box[2] = v.x1 / PIX; p->box[3] = v.y1 / PIX;
			p->near = v.cut || !(v.near < 1e9f);
			p->grows = s.bits & D_GROW && !(s.grow[0] >= 1 && (!s.grow[1] || (s.grow[0] - 1) * s.grow[3] >= 1));
			for (l = 0; l < 4; l++) p->grow[l] = s.grow[l];
			for (l = 0; l < 7; l++) p->col[l] = s.col[l];
			colour(c, me, &s);
			p->dark = fmaxf(c[0], fmaxf(c[1], c[2])) * 2 * 63 + .5f < 1;            /* black, and on the way from one such colour to another, too */
			p->clear = F16(e->flags) & V_ALPHA && c[3] <= 0 || p->grows && s.grow[0] <= 0;
		}
	}
}
/* how far the points of a mesh go from a to b, as far as they are on the picture on the way: its corners go at least as far as those between them,
   or what the picture's corners do that go along with it, forward and back: far less if the mesh is much larger */
static int inverse(double *o, const double *m)
{
	const double d = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
	int i, j;
	if (!d) return 0;
	for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) {
		const int a = (j + 1) % 3, b = (j + 2) % 3, c = (i + 1) % 3, e = (i + 2) % 3;
		o[3 * i + j] = (m[3 * a + c] * m[3 * b + e] - m[3 * a + e] * m[3 * b + c]) / d;
	}
	return 1;
}
static double with_it(const double *a, const double *b)         /* from b to a */
{
	double o[9], most = 0; int k, i;
	if (!inverse(o, b)) return HUGE_VAL;
	for (k = 0; k < 4; k++) {
		const double x = k & 1 ? MAXW : 0, y = k & 2 ? MAXH : 0; double p[3], q[3], d;
		for (i = 0; i < 3; i++) p[i] = o[3 * i] * x + o[3 * i + 1] * y + o[3 * i + 2];
		for (i = 0; i < 3; i++) q[i] = a[3 * i] * p[0] + a[3 * i + 1] * p[1] + a[3 * i + 2] * p[2];
		d = hypot(q[0] / q[2] - x, q[1] / q[2] - y);
		if (!(p[2] > 0 && p[2] < .99 / DAT_NEAR && q[2] > 0 && d < HUGE_VAL)) return HUGE_VAL;           /* 1 / w: there the picture has an end of what is in front of the eye */
		if (d > most) most = d;
	}
	return most * 1.2;                                      /* tilted, the way is not even, and between these moments there are others */
}
static double way(const Place *a, const Place *b, const s16 *box)
{
	double most = 0, other; int k;
	if (a->near || b->near) most = HUGE_VAL;
	else for (k = 0; k < 4; k++) {
		const double x = F16(box[k & 1 ? 2 : 0]), y = F16(box[k & 2 ? 3 : 1]); double p[2][3]; int i;
		for (i = 0; i < 3; i++) { p[0][i] = a->m[3 * i] * x + a->m[3 * i + 1] * y + a->m[3 * i + 2]; p[1][i] = b->m[3 * i] * x + b->m[3 * i + 1] * y + b->m[3 * i + 2]; }
		most = fmax(most, hypot(p[0][0] / p[0][2] - p[1][0] / p[1][2], p[0][1] / p[0][2] - p[1][1] / p[1][2]));
	}
	if (most > FAR_ / 2 && (other = fmax(with_it(a->m, b->m), with_it(b->m, a->m))) < most) most = other;
	return most;
}

enum { NOTHING, EDGE, INSIDE, FULL };
typedef struct { int x0, y0, x1, y1; u8 at[CH][CW]; } Marks;    /* cells of a mesh, x0 <= x < x1, in the order of the enum: FULL hides all below */
static Marks marks_[MESHES];
static u8 over[CH][CW], open_[CH][CW], drawn_on[CH][CW];        /* under an opaque shape; where the mask may let something through; not the ground any more */
static int colours[CH][CW];                             /* the one colour that the picture has there, or -1 */
static double within(double v, double most) { return v < 0 ? 0 : v > most ? most : v; }
/* EDGE: no further than r pixels from an edge; INSIDE: in the shape and not that */
static void mark(Marks *m, const Shape *s, double r)
{
	static int turns[CH][CW + 1], edges[CH][CW + 1];
	const Pt *p = point + s->point;
	const double one = 1. / (PIX * CELL);
	int i, x, y;
	r /= CELL;
	m->x0 = within(floor(s->x0 * one - r), CW); m->y0 = within(floor(s->y0 * one - r), CH); m->x1 = within(floor(s->x1 * one + r) + 1, CW); m->y1 = within(floor(s->y1 * one + r) + 1, CH);
	for (y = m->y0; y < m->y1; y++) for (x = m->x0; x <= m->x1; x++) turns[y][x] = edges[y][x] = 0;
	if (m->x0 == m->x1) return;
	for (i = 0; i < s->nring; i++) {
		const int n = rings_[s->ring + i]; int k;
		double ax = p[n - 1].x * one, ay = p[n - 1].y * one;
		for (k = 0; k < n; k++, p++) {
			const double bx = p->x * one, by = p->y * one, y0 = fmin(ay, by), y1 = fmax(ay, by), slope = y1 > y0 ? (bx - ax) / (by - ay) : 0;
			for (y = within(floor(y0 - r), CH); y < CH && y <= y1 + r; y++) {
				const double mid = y + .5, c = within(y - r - y0, y1 - y0) + y0, d = within(y + 1 + r - y0, y1 - y0) + y0;
				double e = y1 > y0 ? ax + (c - ay) * slope : ax, f = y1 > y0 ? ax + (d - ay) * slope : bx;
				if (mid >= y0 && mid < y1) turns[y][(int)fmax(m->x0, within(ceil(ax + (mid - ay) * slope - .5), m->x1))] += by > ay ? 1 : -1;
				if (e > f) { const double g = e; e = f; f = g; }
				if (f + r < m->x0 || e - r >= m->x1) continue;
				edges[y][(int)fmax(m->x0, floor(e - r))]++; edges[y][(int)fmin(m->x1, floor(f + r) + 1)]--;
			}
			ax = bx; ay = by;
		}
	}
	for (y = m->y0; y < m->y1; y++) { int a = 0, b = 0; for (x = m->x0; x < m->x1; x++) { a += turns[y][x]; b += edges[y][x]; m->at[y][x] = b ? EDGE : a ? INSIDE : NOTHING; } }
}

typedef struct { u8 lines, hidden[MESHES]; } Found;     /* of a key, as they are in the file */
static const DatMesh *mesh_[MESHES]; static int flags[MESHES], ent[MESHES], alone[MESHES];   /* alone: one opaque shape, whenever it is looked at */
static f32 when[100000]; static char last[100000]; static int nwhen;    /* the steps of a key go from each of these to the next, but not from one that is the last before a cut */
/* sample lines at 640x360 and 320x180, + 1, or 0: that changes in the key, or is close to it, or there may be blur */
static void count(const DatKey *k, int *lines)
{
	int size, i, j;
	lines[0] = lines[1] = -1; play_pieces = 2;              /* what it costs is for the player's points */
	for (i = 0; i < nmesh; i++) alone[i] = 1;
	for (j = 0; j < nwhen; j++) for (size = 0; size < 2; size++) if (lines[size]) {
		static int n[MESHES]; int most;
		draw_w = MAXW >> size; draw_h = MAXH >> size;
		picture(k, 0, when[j]);
		most = blurred || draw_rows * 1.03 < ROWS4 ? 2 : draw_rows < ROWS4 * 1.03 ? -1 : draw_rows * 1.03 < ROWS2 ? 1 : draw_rows < ROWS2 * 1.03 ? -1 : 0;
		if (made * .95 + ndrawn * (SHAPE + LOOK) + draw_rows * (.95 * EDGEROW) < BUDGET) most = -1;        /* above it, blur() does not look at a single shape */
		lines[size] = lines[size] < 0 || lines[size] == most + 1 ? most + 1 : 0;
		for (i = 0; i < nmesh; i++) n[i] = 0;
		for (i = 0; i < nshape; i++) {
			const Shape *const s = shapes_ + i;
			if (!(s->flags & D_CLEAR)) n[from[i]] += s->mode == OPAQUE && !(s->flags & (D_READ | D_NOCOLOUR)) && s->copies == 1 && s->nring ? 1 : 2;
		}
		for (i = 0; i < nmesh; i++) alone[i] &= n[i] == 1;
	}
}
static int cuts(const void *a, const void *b) { const f32 x = *(const f32 *)a, y = *(const f32 *)b; return (x > y) - (x < y); }
/* from start to before till, in the time of the key */
static void find(int key_, f32 start, f32 till, Found *out)
{
	static Place at[3][MESHES], ends[2][MESHES];
	static f32 cut_at[5000]; static u8 hidden[MESHES];
	const DatKey *const k = key(key_);
	const DatKey *const next = key(key_ + 1 < (int)F32(AT(DatHead, 0)->nkey) ? key_ + 1 : key_);
	const u32 low = ground(k->bg, next->bg, 0), high = ground(k->bg, next->bg, 1);
	const int ground_ = low == high ? (int)low : -1;
	int ncut = 0, i, j, x, y, lines[2];
	if (!(start < till)) return;
	cut_at[ncut++] = start; cut_at[ncut++] = till;
	for (nmesh = i = 0; i < F16(k->nrec); i++) {
		const DatRec *r = AT(DatRec, F32(k->rec[i]));
		const DatEnt *const e = AT(DatEnt, F32(AT(DatHead, 0)->ents)) + F16(r->ent);
		if (nmesh + F16(e->nmesh) > MESHES) { fprintf(stderr, "more than %d meshes\n", MESHES); exit(2); }
		for (j = 0; j < F16(e->nmesh); j++) { flags[nmesh] = F16(e->flags); ent[nmesh] = i; mesh_[nmesh++] = AT(DatMesh, F32(AT(u32, F32(e->mesh))[j])); }
		for (; r->next && FF((r = AT(DatRec, F32(r->next)))->t) < till; ) if (FF(r->t) > start) cut_at[ncut++] = FF(r->t);
		if (ncut > 4000) { fprintf(stderr, "too many records in a key\n"); exit(2); }
	}
	qsort(cut_at, ncut, sizeof *cut_at, cuts);
	for (nwhen = 0, i = 0; i + 1 < ncut; i++) if (cut_at[i] < cut_at[i + 1]) {
		const f32 a = cut_at[i], b = nextafterf(cut_at[i + 1], 0);
		double most = 0; int n;
		look(k, a, ends[0]); look(k, b, ends[1]);
		for (j = 0; j < nmesh; j++) { const double d = way(ends[0] + j, ends[1] + j, mesh_[j]->box); if (d < HUGE_VAL && d > most) most = d; }
		n = most < FAR_ * STEPS ? (int)(most / FAR_) + 1 : STEPS;
		for (j = 0; j < n; j++) { last[nwhen] = 0; when[nwhen++] = a + (b - a) * j / n; }
		last[nwhen] = 1; when[nwhen++] = b;
	}
	count(k, lines);
	out->lines = lines[0] | lines[1] << 4;
	if (!out->lines) return;
	play_pieces = 0;                                        /* what is off the picture may come in within D */
	for (i = 0; i < nmesh; i++) hidden[i] = !(flags[i] & V_ZWRITE) || !(flags[i] & V_COLOR) && flags[i] & V_ZREAD;
	draw_w = MAXW; draw_h = MAXH;
	look(k, when[0], at[0]);
	for (j = 0; j + 1 < nwhen; j++) {
		Place *const a = at[j & 1], *const b = at[~j & 1], *const mid = at[2]; const f32 middle_ = (when[j] + when[j + 1]) * .5f;
		static int of[MESHES], many[MESHES];
		look(k, when[j + 1], b);
		if (last[j]) continue;
		look(k, middle_, mid);
		picture(k, 0, middle_);
		for (i = 0; i < nmesh; i++) many[i] = 0;
		for (i = 0; i < nshape; i++) if (!(shapes_[i].flags & D_CLEAR)) { of[from[i]] = i; many[from[i]]++; }
		for (y = 0; y < CH; y++) for (x = 0; x < CW; x++) { colours[y][x] = ground_; open_[y][x] = 1; over[y][x] = drawn_on[y][x] = 0; }
		/* from the back to the front: where each may change something */
		for (i = 0; i < nmesh; i++) {
			const Shape *const s = many[i] ? shapes_ + of[i] : 0;
			const int changes = (a[i].grows || b[i].grows) && (memcmp(a[i].grow, b[i].grow, sizeof a[i].grow) || a[i].grow[2] < SOFT);
			const int drawn_ = s && s->nring && s->copies == 1 && !changes;         /* else its box counts */
			const int same = many[i] == 1 && !s->ramp && (!memcmp(a[i].col, b[i].col, sizeof a[i].col) || a[i].dark && b[i].dark);
			const double r = NEARBY + fmax(way(mid + i, a + i, mesh_[i]->box), way(mid + i, b + i, mesh_[i]->box));
			Marks *const m = marks_ + i;
			const int none = !(flags[i] & V_COLOR) && (flags[i] & V_ZREAD || !(flags[i] & V_ZWRITE)) || a[i].clear && b[i].clear;
			if (flags[i] & V_ZCLEAR && (!i || ent[i] != ent[i - 1])) memset(open_, 0, sizeof open_);
			if (none) m->x0 = m->x1 = m->y0 = m->y1 = 0;
			else if (drawn_ && r < 1e5) mark(m, s, r);
			else {                                          /* as if it was an edge everywhere */
				const double *const c = mid[i].box; const int all = !(r < 1e5);
				m->x0 = all ? 0 : within(floor((c[0] - r) / CELL), CW); m->y0 = all ? 0 : within(floor((c[1] - r) / CELL), CH);
				m->x1 = all ? CW : within(floor((c[2] + r) / CELL) + 1, CW); m->y1 = all ? CH : within(floor((c[3] + r) / CELL) + 1, CH);
				for (y = m->y0; y < m->y1; y++) memset(m->at[y] + m->x0, EDGE, m->x1 - m->x0);
			}
			for (y = m->y0; y < m->y1; y++) for (x = m->x0; x < m->x1; x++) if (m->at[y][x]) {
				u8 *const to = m->at[y] + x; int *const c = &colours[y][x];
				if (flags[i] & V_ZREAD && !open_[y][x]) { *to = 0; continue; }
				if (flags[i] & V_ZWRITE) open_[y][x] = 1;
				if (!(flags[i] & V_COLOR)) { *to = 0; continue; }
				if (*to == INSIDE && alone[i]) { *to = same && *c == (int)s->colour && !drawn_on[y][x] ? 0 : FULL; *c = same ? (int)s->colour : -1; }
				else if (same && s->mode <= ALPHA && *c == (int)s->colour || many[i] == 1 && (s->mode == MULTIPLY || s->mode == SUB) && !*c) *to = 0;
				else *c = -1;
				drawn_on[y][x] |= *to;
			}
		}
		/* and from the front to the back: is all of that under others? */
		for (i = nmesh; i--; ) {
			const Marks *const m = marks_ + i;
			for (y = m->y0; y < m->y1 && hidden[i]; y++) for (x = m->x0; x < m->x1; x++) if (m->at[y][x] && !over[y][x]) { hidden[i] = 0; break; }
			if (alone[i]) for (y = m->y0; y < m->y1; y++) for (x = m->x0; x < m->x1; x++) if (m->at[y][x] == FULL) over[y][x] = 1;
		}
	}
	for (i = 0; i < nmesh; i++) out->hidden[i] = hidden[i];
}

static FILE *file_out; static u32 put_at;
static void put_bytes(const void *p, size_t n) { if (fwrite(p, 1, n, file_out) != n) { perror("hide"); exit(1); } put_at += n; }
static u32 put_key(const DatKey *k, const Found *f)
{
	static u16 turn[MESHES + 3]; const u32 at = put_at;
	DatKey head = *k; int n = 0, i;
	head.lines = f ? f->lines : 0;
	if (head.lines) {
		for (i = 0; i < MESHES; i++) if (f->hidden[i] != (n & 1)) turn[n++] = F16((u16)i);
		turn[n++] = 65535; turn[n] = 0;
	}
	put_bytes(&head, 8); put_bytes(k->rec, 4 * F16(k->nrec)); put_bytes(turn, 2 * (n + 1 & ~1));
	return at;
}
static void *big(unsigned long n) { return aligned_alloc(16, n + 15 & ~15ul); }
int main(int n, char **argv)
{
	FILE *f; long size; void *dat; Found *found; DatHead head; DatTime *times; const DatTime *now; int nkey, i, part, ok, state, one;
	static char tmp[1000];
	if (n != 3 || !(f = fopen(argv[1], "rb"))) return 1;
	fseek(f, 0, SEEK_END); size = ftell(f); rewind(f);
	dat = big(size);
	if (!dat || fread(dat, 1, size, f) != (size_t)size || !play_init(dat, size, big, MAXW, MAXH)) { fprintf(stderr, "%s: not a masagin.dat\n", argv[1]); return 1; }
	head = *AT(DatHead, 0); nkey = F32(head.nkey); play_all = 1; now = AT(DatTime, F32(head.keys));
	found = mmap(0, nkey * PARTS * sizeof *found, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	if (found == MAP_FAILED) return 1;
	/* a key in parts, for what is hidden only in one of them. Not where the background changes: a key has it in whole numbers only */
	#define SPLIT(i) ((i) + 1 < nkey && !memcmp(key(i)->bg, key((i) + 1)->bg, 3) ? PARTS : 1)
	#define FROM(i, part) (FF(now[i].t) + (FF(now[(i) + 1].t) - FF(now[i].t)) * (part) / PARTS)
	one = fork();
	for (i = one > 0; i < nkey; i += 2) for (part = 0; part < SPLIT(i); part++)
		find(i, part ? FROM(i, part) : FF(now[i].t), part + 1 < SPLIT(i) ? FROM(i, part + 1) : i + 1 < nkey ? FF(now[i + 1].t) : PLAY_LEN + 1, found + i * PARTS + part);
	if (draw_lost) return 2;
	if (!one) return 0;
	ok = one > 0 && wait(&state) == one && !state;
	if (!ok) { fprintf(stderr, "a process failed\n"); return 1; }
	/* bake.py writes the keys last, so everything before them stays where it is */
	snprintf(tmp, sizeof tmp, "%s.tmp", argv[2]);
	if (!(file_out = fopen(tmp, "wb"))) { perror(tmp); return 1; }
	put_bytes(dat, F32(now[0].key));
	times = malloc(nkey * PARTS * sizeof *times);
	for (n = i = 0; i < nkey; i++) for (part = 0; part < SPLIT(i); part++) {
		const Found *const f = found + i * PARTS + part;
		if (part && !memcmp(f, f - 1, sizeof *f)) continue;
		times[n].t = part ? FF(FROM(i, part)) : now[i].t; times[n].key = F32(put_key(key(i), f)); n++;
	}
	i = put_at; put_bytes(times, n * sizeof *times); head.keys = F32(i); head.nkey = F32(n);
	i = put_key(AT(DatKey, F32(head.start)), 0); head.start = F32(i); i = put_key(AT(DatKey, F32(head.end)), 0); head.end = F32(i);
	head.size = F32(put_at); rewind(file_out); put_bytes(&head, sizeof head);
	if (fclose(file_out) || rename(tmp, argv[2])) { perror(argv[2]); return 1; }
	printf("%s: %d keys of %d, %u bytes\n", argv[2], n, nkey, F32(head.size));
	return 0;
}
