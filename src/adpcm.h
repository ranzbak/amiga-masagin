/* The music: 4-bit IMA ADPCM, stereo, left in the low nibble. File: big-endian u32 'MSND', rate, frames; then a byte per frame */
typedef unsigned char u8;
typedef short s16;

static const s16 adpcm_steps[89] = {
	7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
	130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060,
	1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132,
	7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };
static const signed char adpcm_move[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

/* one channel, one sample; the encoder uses it too, so both sides round alike */
static inline void adpcm_next(int *sample, int *step, int nibble)
{
	int d = (2 * (nibble & 7) + 1) * adpcm_steps[*step] >> 3, s = nibble & 8 ? *sample - d : *sample + d;
	int k = *step + adpcm_move[nibble & 7];
	*sample = s > 32767 ? 32767 : s < -32768 ? -32768 : s;
	*step = k < 0 ? 0 : k > 88 ? 88 : k;
}

/* state: sample and step of the left, then of the right; zeros at the start of the file, kept from piece to piece */
void adpcm_decode(const u8 *in, s16 *out, long frames, int state[4])
{
	int l = state[0], lstep = state[1], r = state[2], rstep = state[3];
	while (frames-- > 0) {
		int b = *in++;
		adpcm_next(&l, &lstep, b & 15);
		adpcm_next(&r, &rstep, b >> 4);
		*out++ = l; *out++ = r;
	}
	state[0] = l; state[1] = lstep; state[2] = r; state[3] = rstep;
}
