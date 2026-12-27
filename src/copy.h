/* A line to the card, whose memory is slow: 8 pixels at a time. was: for each 8 pixels of this screen whether they are all black
   there now (1), all white (2), or something else (0). When they are so already, there is nothing to write. A byte each, and
   written only when it changes: the table for all of a screen stays in the data cache */
INLINE void to_card(u32 *d, const u32 *s, u8 *was, int n)
{
	do {
		const u32 a = s[0];
		const int now = !a ? 1 : (a | 0x200020) == ~0u ? 2 : 0; /* the torus has a white without that bit */
		if (now && a == s[1] && a == s[2] && a == s[3]) {
			if (*was == now) { d += 4; s += 4; was++; continue; }
			*was = now;
		} else if (*was) *was = 0;
		was++;
		d[0] = a; d[1] = s[1]; d[2] = s[2]; d[3] = s[3]; d += 4; s += 4;
	} while (--n);
}
