/* mkmusic RATE < 16-bit little-endian stereo > masagin.snd */
#include <stdio.h>
#include <stdlib.h>
#include "../src/adpcm.h"

static int encode(int *sample, int *step, int want)
{
	int best = 0, least = 1 << 30;
	for (int n = 0; n < 16; n++) {
		int s = *sample, k = *step;
		adpcm_next(&s, &k, n);
		if (abs(s - want) < least) { least = abs(s - want); best = n; }
	}
	adpcm_next(sample, step, best);
	return best;
}

static void put32(unsigned v) { for (int i = 24; i >= 0; i -= 8) putchar(v >> i & 255); }

int main(int argc, char **argv)
{
	static u8 pcm[200 << 20];
	size_t frames = fread(pcm, 1, sizeof pcm, stdin) / 4;
	int st[4] = { 0 };
	if (argc != 2 || !frames || !feof(stdin)) { fprintf(stderr, "mkmusic RATE < pcm > snd; no sound or too much\n"); return 1; }
	put32('M' << 24 | 'S' << 16 | 'N' << 8 | 'D'); put32(atoi(argv[1])); put32(frames);
	for (const u8 *p = pcm; p < pcm + 4 * frames; p += 4) {
		int l = encode(st, st + 1, (s16)(p[0] | p[1] << 8));
		putchar(l | encode(st + 2, st + 3, (s16)(p[2] | p[3] << 8)) << 4);
	}
	return fflush(stdout) || ferror(stdout);
}
