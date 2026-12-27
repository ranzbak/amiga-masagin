/* A picture to try the machine with, until the renderer is there: flat areas that move over black and white, or with full
   a pattern in which no pixel keeps its colour */
#include "row.h"

static u32 line[320] __attribute__((aligned(16)));

static int tri(int x, int n) { x %= 2 * n; return x < n ? x : 2 * n - x; }      /* there and back again, 0 to n */

static void run(int x0, int x1, u32 c, int w)
{
	unsigned short *p = (unsigned short *)line;
	if (x0 < 0) x0 = 0;
	if (x1 > w) x1 = w;
	for (; x0 < x1; x0++)
#ifdef HOST
		p[x0 ^ 1] = c;                          /* the PC has the left pixel of a long second */
#else
		p[x0] = c;
#endif
}

void test_frame(float t, int w, int h, int full, Row row)
{
	static u32 count;
	const int k = w / 160, ms = t * 1000;           /* k: 4 on the card, 2 with AGA, so both show the same */
	int y, i;
	if (full) {
		count += 0x00210021 * 3;                /* odd in red's and blue's place: every pixel gets another value */
		for (y = 0; y < h; y++) {
			u32 v = count + y * 0x08410841u;
			for (i = 0; i < w / 2; i++, v += 0x00430043) line[i] = v;
			row(y, line);
		}
		return;
	}
	for (y = 0; y < h; y++) {
		const int v = y / k;                    /* 0 to 89 */
		for (i = 0; i < w / 2; i++) line[i] = 0;
		if (v >= 60) run(0, w, 0xffff, w);      /* a white floor: like the black, nothing to write once it is there */
		for (i = 0; i < 6; i++) {               /* six slanted bars of one colour each */
			static const unsigned short c[6] = { 0xf800, 0x07e0, 0x001f, 0xffe0, 0xf81f, 0x07ff };
			const int x = k * tri(ms / (12 + 3 * i) + 40 * i, 140), top = 8 + 11 * i;
			if (v >= top && v < top + 16) run(x + y - top * k, x + y - top * k + 20 * k, c[i], w);
		}
		if (v < 4) for (i = 0; i < 32; i++) run(i * w / 32, (i + 1) * w / 32, i << 11 | i << 6 | i, w);         /* greys */
		if (v >= 86) run(0, (int)(t * k) % w, 0xfd20, w);       /* one step of k pixels a second */
		row(y, line);
	}
}
