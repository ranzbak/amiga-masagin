/* masagin.dat: the shapes of the demo as outlines, and where they are at every moment. Written by tools/bake.py.

   The file is big-endian, as the Amiga is, every float and u32 lies on a multiple of 4, and every offset counts bytes from
   the start of the file: load it on a multiple of 4 and use it, there is nothing to convert. A little-endian host loads the
   same bytes and reads every field through F16, F32 or FF, which do nothing on the Amiga. Bytes need neither.

   Picture at t seconds of the music:
   1. k = the last key at or before t. It lists what is drawn, in drawing order, which is the order of the entity numbers in
      every key. The background goes straight from k.bg to the bg of the key after it.
   2. For each entity k gives a record a at or before k. Every record says when the entity's next one is: b = a.next; while
      b.t <= t, a = b and b = a.next. Keys are at most 0.133 s apart; that is 142 steps at worst, mostly none. If a.next
      is 0, a stays as it is. Otherwise f = (t - a.t) / (b.t - a.t); move b's matrix to a's pivot,
          b.m[2] += b.m[0] * (a.px - b.px) + b.m[1] * (a.py - b.py),   m[5] and w[2] alike,
      and go straight from a to b: result = a + (b - a) * f, each number by itself. Only col changes at once if a.flip is
      not 0: it is a's while 256 * f < a.flip, then b's. A missing w is 0 0 1, a missing col 1 1 1 1 0 0 0. If only one of the
      two has grow, the shape is fully grown. Where a shape jumps, two records are 0.26 ms apart.
      For motion blur do 1 and 2 for each moment of the exposure. A shape that shows at one of them is in the lists of all of
      them, for as long as it exists: the baker leaves a shape out only 1/30 s after it was last seen and before it is seen again.
   3. A mesh point (ix, iy) is the model point X = ox + scale * ix, Y = oy + scale * iy, and on the picture of 640x360
          x = (m[0] * (X - px) + m[1] * (Y - py) + m[2]) / w,   y = (m[3] * .. + m[4] * .. + m[5]) / w,
          w =  w[0] * (X - px) + w[1] * (Y - py) + w[2],        1 without D_TILT; only w > DAT_NEAR is in front of the eye.
      Subtract the pivot from ox, oy first, or floats are not exact enough. m goes up to 1e7: limit coordinates before making
      them integers, and set w to DAT_NEAR in points cut at the near plane, for rounding can make it 0.
   4. Of a mesh take the coarsest level with tol * scale * p below about 0.35, p = pixels for a model unit: the longer of
      (m[0] - 320 * w[0], m[3] - 180 * w[0]) and (m[1] - 320 * w[1], m[4] - 180 * w[1]), divided by the least w in front of
      the eye that a corner of the mesh's box has. The finest level is as fine as the demo ever needs.
   5. Colour, from hsla of the mesh and col of the record: h, s, l = hsla[i] * mul[i] + hsla[3] * add[i], a = hsla[3] * mul[3];
      to RGB with s, l, a limited to 0..1. A ramp's colour is a factor on that. Without V_COLOR no colour is drawn, without
      V_ALPHA the shape is opaque. With V_ALPHA and a = 0 the mesh is not drawn at all, not even one that multiplies or
      inverts, which use a for nothing else. */

typedef unsigned char u8;
typedef signed short s16;
typedef unsigned short u16;
typedef unsigned int u32;
typedef float f32;

#define DAT_MAGIC 0x4d534734                    /* 'MSG4' */
#define DAT_NEAR  0.25f                         /* the near plane, in units of w */
#define DAT_EXPO  (1 / 30.0f)                   /* s, the original's exposure: from t - 1/60 to t + 1/60 */

typedef struct {
	u32 magic, size;
	u32 nkey, keys;                         /* offset of nkey DatTime, in order; the first is at 0 s */
	u32 nent, ents;                         /* offset of nent DatEnt */
	u32 start, end;                         /* offsets of two more DatKey, for t = 0: the cards */
} DatHead;

typedef struct { f32 t; u32 key; } DatTime;     /* seconds of the music, offset of a DatKey */

/* What a shape does, as in the original; tools/rast.c shows how. ADD | SUB inverts. With none of the last three the colour
   replaces what is there, as far as a says. */
enum { V_COLOR = 1, V_ZWRITE = 2, V_ZREAD = 4, V_ZCLEAR = 16, V_ALPHA = 32, V_GROW = 64, V_ADD = 128, V_SUB = 256, V_MUL = 512 };

typedef struct {
	u16 flags, nmesh;
	u32 mesh;                               /* offset of nmesh offsets of DatMesh, in drawing order */
} DatEnt;

typedef struct {
	f32 tol;                                /* about how far a point is from the full outline at most, in mesh points */
	u16 nring, npoint;
	u32 ring;                               /* offset of u16 points[nring], filled up to a multiple of 4, then s16 xy[npoint][2] */
} DatLod;                                       /* closed rings. Inside is where the windings do not add up to 0 */

typedef struct {
	u16 hard, nlod;                         /* hard: a piece of a split shape, no soft edges or its seams will show */
	f32 ox, oy, scale;
	s16 box[4];                             /* least x, y, greatest x, y */
	f32 hsla[4];
	u32 ramp;                               /* offset of a DatRamp, or 0 */
	u32 grow;                               /* offset of a DatGrow, or 0; for V_GROW */
	u32 pieces;                             /* offset of a DatPieces, or 0 */
	DatLod lod[1];                          /* nlod of them, the finest first */
} DatMesh;

/* So that a player need not move the points of a long outline that are not on the picture, nor all of them as fine as the nearest: its rings are cut into
   pieces of some 32 points, a short ring is one piece. Of a piece that lies on one side of the picture, or behind the eye, the first point is enough: the
   next one is that of the next piece. Otherwise it can have any of the levels that have pieces, for the first point of a piece is in all of them. */
typedef struct {
	u16 nlod, pad;                          /* the finest levels have pieces; the coarsest may be a rectangle for all of the mesh, and has none */
	u16 piece[1];                           /* 3 + nlod for each: s16 x, y; u16 r, a circle around it; u16 first[nlod], the number of its first point among all of
	                                           a level. Those of a ring come one after the other. After the last piece one more, for its first[] */
} DatPieces;

typedef struct { f32 c[4], dx[4], dy[4]; } DatRamp;     /* r, g, b, a = c + dx * ix + dy * iy, limited to 0..1 */

/* V_GROW and grow in the record. Along the mesh goes u, 0..1, across it v, 0 at its sides and 1 in the middle. The original draws where both of these are
   above 0, worked out at the corners of its triangles:
       d1 = g <= 0 ? -0.1 - u : g >= 1 ? 1.1 - u : (g - u) * gz * 64
       d2 = v - 1 + (1 - gy) + gy * limit((g - u) * gw, -0.1, 1.1)
   So it ends at u = g, and with gy = 1 it becomes a point there, from u = g - 1 / gw on. Where d1 rises slowly (gz = 0.01, the arrows of scene 4) the end is
   soft: the original's alpha is limit(0.5 + tex * d) for each distance, tex 256 down to 16 as the shape gets wide (texels() in tools/rast.c).
   Most meshes are strips: rows from side to side, v = 1 halfway. A row may be left out if its tol is not above what an outline may be off, in mesh points:
   then the places that u has between its neighbours are no further away. In the others u is a plane over the mesh, gy is 0 and the end is not soft:
   their outline is to be cut at u = g. */
typedef struct { s16 left[2], right[2]; u16 u, tol; } DatRow;           /* u = 0..1 as 0..65535, never less than in the row before */
typedef struct {
	u16 nstrip, pad;                        /* not 0: this is u16 nstrip, nrow[nstrip], filled up to a multiple of 4, then the DatRow of all */
	f32 plane[3];                           /* 0: u = plane[0] + plane[1] * ix + plane[2] * iy */
} DatGrow;

/* What nobody sees until the next key, because opaque shapes lie over it or it is off the picture: tools/hide.c finds it. A picture without it has fewer
   edges, by which the player chooses its sample lines and whether there are copies for blur. So that it stays the same to the last bit, lines says how many
   lines it has with everything, and there is never blur then. The meshes of all entities of a key are numbered in drawing order: from turn[0] on they
   are hidden, from turn[1] on seen, from turn[2] on hidden, and so on until 65535 */
typedef struct {
	u8 bg[3], lines;                        /* 0: draw everything; 1, 2, 3: 1, 2, 4 sample lines a row. In the low 4 bits for 640x360, above them for 320x180 */
	u16 nrec, pad;
	u32 rec[1];                             /* nrec offsets of a DatRec, then, if lines is not 0, u16 turn[], filled up to a multiple of 4 */
} DatKey;

enum { D_TILT = 1, D_COL = 2, D_GROW = 4 };
typedef struct {
	f32 t;                                  /* seconds of the music */
	u32 next;                               /* offset of the entity's next record, or 0 */
	u16 ent;
	u8 bits, flip;                          /* flip: 0, or when on the way to the next record col changes, in 256ths */
	f32 px, py;                             /* the pivot, in model units */
	f32 m[6];
	/* D_TILT: f32 w[3];   D_COL: f32 mul[4], add[3];   D_GROW: f32 g, gy, gz, gw;   in this order */
} DatRec;

_Static_assert(sizeof(DatHead) == 32 && sizeof(DatMesh) == 64 && sizeof(DatRec) == 44 && sizeof(DatRow) == 12 && sizeof(DatGrow) == 16, "tools/bake.py writes these sizes");

#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define F16(x) (x)
#define F32(x) (x)
#define FF(x)  (x)
#else
#define F16(x) ((__typeof__(x))__builtin_bswap16(x))
#define F32(x) __builtin_bswap32(x)
static inline f32 FF(f32 x) { union { f32 f; u32 u; } v = { x }; v.u = __builtin_bswap32(v.u); return v.f; }
#endif
