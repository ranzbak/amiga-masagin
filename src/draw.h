/* The renderer. A picture is shapes, each drawn over the ones before it; a shape is closed rings of points, and inside is where the rings
   do not wind back to 0. How much of each pixel a shape covers is worked out for a band of rows at a time, and blended in RGB565. */
#pragma once                                    /* tools/hide.c takes all sources in one */
#include "row.h"
typedef short s16;
typedef unsigned short u16;
typedef u32 __attribute__((may_alias)) any32;
#define BITS(f) (*(const any32 *)&(f))          /* a float looked at as a whole number: a comparison takes 1 clock then, not 11 */
/* (int)x where x is below 4 million: a number in a register of the FPU takes 28 clocks into one of the CPU, by way of memory 8 */
INLINE int cut_off(float x) {
#ifdef HOST
	return (int)x;
#else
	__asm__("fintrz.x %0,%0" : "+f"(x));    /* GCC calls truncf() */
	const float y = x + 12582912;
	return (int)(BITS(y) - 0x4b400000);
#endif
}
typedef struct { int x, y; } Pt;                /* a pixel is PIX; within +- GUARD */

enum { MAXW = 640, MAXH = 360, LPIX = 5, PIX = 1 << LPIX, GUARD = 128000,
       LBAND = 3, BAND = 1 << LBAND,            /* rows of a band; what depends on it is worked out from it */
       STRIDE = MAXW + 16, MARKS = STRIDE / 4,       /* cells and marks a row, for 320 pixels, too: src/lines.S and ammx.S know them */
       MAXSHAPE = 1000, MAXPOINT = 48000, MAXRING = 10000, MAXEDGE = 32000, MAXHEAD = MAXSHAPE * 4 + 128 * (MAXH / BAND + 2),        /* each shape: its bands and one more */ };
enum { OPAQUE, ALPHA, ADD, SUB, INVERT, MULTIPLY };
enum { D_CLEAR = 1,                             /* not a shape: the mask is empty from here on. It is full where a picture begins */
       D_WRITE = 2, D_READ = 4,                 /* the shape is added to the mask; is drawn only where the mask is */
       D_NOCOLOUR = 8,
       D_HARD = 16 };                           /* no soft edges, so that shapes that share an edge leave no seam */

/* DRAW_MEM bytes on a multiple of 16; 640 x 360 or 320 x 180. Again between two pictures for another size: cheap, and mem may be 0 then */
void draw_init(void *mem, int w, int h);
#define DRAW_BAND (BAND * (MAXW * 2 + STRIDE * 2 + MARKS + MAXW) + 47 & ~15)
#define DRAW_MEM (DRAW_BAND + MAXHEAD * 4 + MAXRING * 2 + MAXPOINT * 8 + MAXEDGE * 16 + 64)
void draw_begin(u32 back);                      /* colours are RGB565 */
int draw_shape(int mode, int flags, u32 colour, int alpha);     /* alpha 0 to 256; gives its number, or -1: no room */
void draw_again(int shape, int copies);         /* the shape's points come once more: 2 or 4 copies, at moments spread over the exposure */
INLINE int draw_down(int copies, int copy) { return copies == 1 ? 0 : ((copies == 2 ? 2 : 6) - 4 * copy) * (PIX / 16); }       /* to be added to the y of a copy */
Pt *draw_room(int n);                           /* for n more points of the shape, or 0 */
void draw_ring(int n);                          /* the next n points there are a ring */
void draw_boxed(int n, const int *box, int rows);       /* the same if it is known where: x0, x1, y0, y1, may be larger; and how much y goes up and down in all */
/* after the points: a colour that goes along the shape. red, green, blue at the picture's corner, what a pixel right and a pixel down add;
   65536 = 1. Colours outside of 0..1 are pressed into it over the whole shape */
void draw_ramp(const float *ramp);
void draw_end(Row row);
extern int draw_w, draw_h;
extern int draw_rows, draw_npoint;              /* so far: rows crossed by edges, points */
extern int draw_lost;                           /* shapes and rings that found no room */
extern int ammx;
extern int draw_most;                           /* not -1: 1 << draw_most sample lines a row, however many edges there are; draw_begin() sets it to -1 */
extern int draw_fine;                           /* 1: 4 sample lines a row whatever is in the picture, for tests */

#ifdef HOST                     /* what a picture is made of, counted for tools/counts.py */
enum { T_SHAPE, T_RING, T_POINT, T_EDGE, T_LEFT, T_SHAPEBAND, T_PIECE, T_CROSS, T_CLAMP, T_ROW, T_BLOCK, T_QUIET, T_CELL,
	T_FULLRUN, T_BLENDRUN, T_FULLPX, T_BLENDPX, T_BLENDNEW, T_RAMPPX, T_RAMPBLENDPX, T_HIT, T_TILTED, T_MASKED,
	T_CHUNK, T_STILLPX, T_STILLBLENDPX, T_VIEW, T_LOOK, T_N };
extern long tally[T_N];
#define COUNT(i, n) (tally[i] += (n))
#else
#define COUNT(i, n) ((void)0)
#endif
