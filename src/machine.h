/* What the Amiga program computes and the PC can check (tools/machine_test.c): the Paula ring, its sound, AHI's clock, AGA's colours */

/* Paula: a ring for each side, which the hardware repeats by itself. A CIA-B timer writes block n + LEAD when block n begins.
   Paula takes a byte every PER colour clocks, the timer counts every fifth of them: a block is exactly 88 * PER timer
   ticks. The CIA counts one more than its latch. */
#define BLOCK   440
#define BLOCKS  20
#define LEAD    10                              /* 0.2 s: how long the interrupt may be kept waiting */
#define RATE    22050                           /* bytes for a second of the song; played at 22030, 0.09 % slow */
#define LATCH(per) (88 * (per) - 1)

/* 16-bit stereo at 44.1 kHz to a byte a side at half of that, 1 2 1 filtered and rounded (docs/sound.md). in[-2], in[-1] and
   two values after the last must be there. n: bytes a side */
static void paula_bytes(const short *in, signed char *l, signed char *r, int n)
{
	for (; n > 0; n--, in += 4) {
		int a = (in[-2] + 2 * in[0] + in[2] + 512) >> 10, b = (in[-1] + 2 * in[1] + in[3] + 512) >> 10;
		*l++ = a > 127 ? 127 : a; *r++ = b > 127 ? 127 : b;
	}
}

/* AHI counts by calls, and a driver may make several in a row. So the time runs by the E clock and is drawn to the count,
   by 5 % of the time that went by at most: it never stands still or jumps, unless it is off by more than 0.2 s */
static float follow(float t, float dt, float count)
{
	const float off = count - (t += dt), most = dt * .05f;
	if (off > .2f || off < -.2f) return count;
	return t + (off > most ? most : off < -most ? -most : off);
}

/* AGA: 6 x 7 x 6 levels of red, green and blue, and a 4 x 4 ordered dither */
static u8 aga_r[16][32], aga_g[16][64], aga_b[16][32], aga_pal[768];
static void aga_init(void)
{
	static const u8 bayer[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
	int i, v;
	for (i = 0; i < 16; i++) {                      /* (level * steps / full + threshold), in 32nds of a level */
		const int th = 2 * bayer[i] + 1;
		for (v = 0; v < 32; v++) { aga_b[i][v] = (v * 5 * 32 / 31 + th) >> 5; aga_r[i][v] = 42 * aga_b[i][v]; }
		for (v = 0; v < 64; v++) aga_g[i][v] = 6 * ((v * 6 * 32 / 63 + th) >> 5);
	}
	for (i = 0; i < 252; i++) { aga_pal[3 * i] = i / 42 * 51; aga_pal[3 * i + 1] = i / 6 % 7 * 255 / 6; aga_pal[3 * i + 2] = i % 6 * 51; }
}
INLINE u32 aga_pixel(u32 p, int d) { return aga_r[d][p >> 11 & 31] + aga_g[d][p >> 5 & 63] + aga_b[d][p & 31]; }
INLINE u32 aga_4(u32 a, u32 b, int i) { return aga_pixel(a >> 16, i) << 24 | aga_pixel(a & 0xffff, i + 1) << 16 | aga_pixel(b >> 16, i + 2) << 8 | aga_pixel(b & 0xffff, i + 3); }
/* 32 pixels to 8 longs of palette numbers. Most of a picture is 8 pixels of one colour, often that of the 8 before: last has the last such pair
   of pixels in this line and its long. A line begins with { 0, 0 }: black is 0 in every place of the dither */
INLINE void aga_32(const u32 *s, u32 *d, int y, u32 *last)
{
	const int i = (y & 3) * 4;
	int n;
	for (n = 4; n; n--, s += 4, d += 2) {
		const u32 a = s[0];
		if (a == s[1] && a == s[2] && a == s[3]) {
			if (a != last[0]) { last[0] = a; last[1] = aga_4(a, a, i); }
			d[0] = d[1] = last[1];
		} else { d[0] = aga_4(s[0], s[1], i); d[1] = aga_4(s[2], s[3], i); }
	}
}
