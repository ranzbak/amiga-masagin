/* The sums of src/machine.h, copy.h and c2p.h on the PC; run by make test-machine */
#define HOST
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../src/row.h"
#include "../src/copy.h"
#include "../src/c2p.h"
#include "../src/machine.h"

#define CHECK(c) do { if (!(c)) { printf("machine_test.c:%d: %s\n", __LINE__, #c); exit(1); } } while (0)

/* the ring over a whole song: does every block Paula begins hold the right piece, and is it left alone while it plays?
   latch: what the timer gets; late: the longest delay of an interrupt, in timer ticks */
static int ring(int per, int latch, int late, double *drift)
{
	long slot[BLOCKS], n, k, blocks = 475L * RATE / BLOCK;
	double play = 88. * per;                        /* timer ticks Paula needs for a block */
	for (k = 0; k < BLOCKS; k++) slot[k] = k <= LEAD ? k : -1;
	n = 1;
	for (k = 0; k < blocks; k++) {                  /* block k plays from k * play to (k + 1) * play */
		for (; n * (latch + 1.) + (n % 7 ? 0 : late) < (k + 1) * play; n++) {
			double at = n * (latch + 1.) + (n % 7 ? 0 : late);
			if ((n + LEAD) % BLOCKS == k % BLOCKS && at >= k * play) return 0;
			slot[(n + LEAD) % BLOCKS] = n + LEAD;
			if (at < k * play) continue;
		}
		if (slot[k % BLOCKS] != k && k > LEAD) return 0;
	}
	*drift = blocks * (latch + 1. - play);
	return 1;
}

static u32 rnd(void) { static u32 r = 1; return r = r * 69069 + 1; }

int main(void)
{
	double drift;
	int i, j, k;

	CHECK(LATCH(161) + 1 == 14168 && 14168 * 5 == 161 * BLOCK);
	CHECK(ring(161, LATCH(161), 0, &drift) && drift == 0);
	CHECK(ring(162, LATCH(162), 0, &drift) && drift == 0);                          /* NTSC */
	CHECK(ring(161, LATCH(161), 8 * 14168, &drift));                                /* kept waiting for 0.16 s */
	CHECK(!ring(161, LATCH(161), 12 * 14168, &drift));                              /* the test does find a late one */
	CHECK(ring(161, LATCH(161) + 1, 0, &drift));                                    /* one tick too many: no harm to the sound */
	printf("the latch one too high: the clock is off by %.0f ms at the end\n", drift / 709.379);

	{       /* sound: a sine keeps its height, limits hold, the sides stay apart */
		short in[2 * 2002]; signed char l[1000], r[1000];
		for (i = 0; i < 2002; i++) { in[2 * i] = 32767; in[2 * i + 1] = -32768; }
		paula_bytes(in + 2, l, r, 1000);
		for (i = 0; i < 1000; i++) CHECK(l[i] == 127 && r[i] == -128);
		for (i = 0; i < 2002; i++) { in[2 * i] = lrint(20000 * sin(i * .01)); in[2 * i + 1] = i & 1 ? 1 : -1; }
		paula_bytes(in + 2, l, r, 1000);
		for (i = 0; i < 1000; i++) CHECK(fabs(l[i] * 256. - 20000 * sin((2 * i + 1) * .01)) < 131 && r[i] == 0);
	}
	{       /* AHI's clock: calls of 50 a second in bunches of 5, a card 1.3 % slow, pictures of 15 to 65 ms */
		double now = 0, t0 = 0; float t = 0, worst = 0;
		while (now < 470) {
			double dt = .015 + rnd() % 50 * .001, real; float was = t;
			now += dt;
			real = now * .987;
			t = follow(t, dt, floor(real * 10) * .1 );
			CHECK(t > was && t - was < dt * 1.051 + 1e-4);
			if (now > 5) worst = fmaxf(worst, fabs(t - (real - .05)));
			t0 = real;
		}
		(void)t0;
		printf("AHI's clock with calls in bunches of 0.1 s: within %.0f ms\n", worst * 1000);
		CHECK(worst < .05);
		CHECK(follow(1, .02, 5) == 5);
	}
	aga_init();
	for (i = 0; i < 65536; i++) {   /* every colour: the mean of its 16 dithered pixels against itself */
		int c[3] = { (i >> 11) * 255 / 31, (i >> 5 & 63) * 255 / 63, (i & 31) * 255 / 31 };
		for (k = 0; k < 3; k++) {
			int sum = 0;
			for (j = 0; j < 16; j++) { u32 p = aga_pixel(i, j); CHECK(p < 252); sum += aga_pal[3 * p + k]; }
			CHECK(abs(sum / 16 - c[k]) <= 4);
		}
	}
	for (i = 0; i < 16; i++) CHECK(aga_pixel(0, i) == 0);      /* what a line begins with, for aga_32() */
	CHECK(aga_pixel(0xffff, 0) == 251 && aga_pixel(0xffff, 15) == 251 && aga_pixel(0, 0) == 0 && aga_pixel(0, 15) == 0);
	for (k = 0; k < 20000; k++) {   /* chunky to planar and back, through aga_32(): noise, 8 pixels of one colour, such with one pixel off; 3 calls a line */
		static u32 last[2]; u32 s[16], d[8]; u8 want[32];
		if (k % 3 == 0) last[0] = last[1] = 0;
		for (i = 0; i < 16; i++) s[i] = rnd() ^ rnd() >> 13;
		for (i = 0; i < 4 && k & 1; i++) {
			static const unsigned short some[4] = { 0, 0xffff, 0x8410, 1 };
			const u32 c = rnd() >> 16 & 7;
			for (j = 0; c && j < 4; j++) s[4 * i + j] = some[c & 3] * 0x10001u;
			if (c == 7) s[4 * i + (rnd() >> 30)] ^= 1u << (rnd() >> 27);
		}
		for (i = 0; i < 32; i++) want[i] = aga_pixel(s[i >> 1] >> (i & 1 ? 0 : 16) & 0xffff, (k / 3 & 3) * 4 + (i & 3));
		aga_32(s, d, k / 3, last);
		c2p32(d);
		for (i = 0; i < 32; i++) {
			int p = 0;
			for (j = 0; j < 8; j++) p |= (d[j] >> (31 - i) & 1) << c2p_plane[j];
			CHECK(p == want[i]);
		}
	}
	{       /* to_card(): after any row of pictures the card shows the last one */
		static u32 card[320], s[320]; static u8 was[80];
		for (k = 0; k < 20000; k++) {
			for (i = 0; i < 80; i++) { u32 c = rnd() >> 16 & 3; for (j = 0; j < 4; j++) s[4 * i + j] = c == 0 ? 0 : c == 1 ? ~0u : c == 2 ? rnd() : 0x12341234; }
			if (k & 1) s[rnd() >> 16 & 255] ^= 1u << (rnd() >> 27);
			if (k % 3 == 0) memset(s, k & 2 ? 0xff : 0, sizeof s);
			to_card(card, s, was, 80);
			for (i = 0; i < 320; i++) CHECK(card[i] == s[i] || ((card[i] ^ s[i]) & ~0x00200020) == 0);
		}
	}
	{       /* to_card_any(): the same, with the frame counter drawn over the last 10 blocks as row_rtg() does it, on and off */
		static u32 card[320], s[320]; static unsigned short was[80];
		static const unsigned short some[5] = { 0, 0xffff, 0x1234, MIXED, 1 };
		for (i = 0; i < 80; i++) { was[i] = MIXED; for (j = 0; j < 4; j++) card[4 * i + j] = rnd(); }
		for (k = 0; k < 20000; k++) {
			for (i = 0; i < 80; i++) { u32 c = rnd() >> 16 & 7; for (j = 0; j < 4; j++) s[4 * i + j] = c > 4 ? rnd() : some[c] * 0x10001u; }
			if (k & 1) s[rnd() >> 16 & 255] ^= 1u << (rnd() >> 27);
			if (k % 3 == 0) memset(s, 0, sizeof s);
			to_card_any(card, s, was, 80);
			CHECK(!memcmp(card, s, sizeof s));
			if (rnd() >> 31) { for (i = 286; i < 318; i++) card[i] = rnd() >> 31 ? ~0u : 0; for (i = 70; i < 80; i++) was[i] = MIXED; }
		}
	}
	puts("machine: ok");
	return 0;
}
