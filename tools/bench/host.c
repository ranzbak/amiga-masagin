/* main.c on the PC.
     host BLOB [SHOTS]      the bench: names, units, checksums; what its pictures are made of
     host blob OUT < shapes     pictures for the bench, from shapes.py, with regular polygons before them
     host count < shapes    what each picture is made of, with 4, 2 and 1 sample lines a row, as CSV
     host shots OUT < shapes    pictures in RGB565, for the copy to the card
     host skips < shapes    pairs of pictures: how many of the 28800 blocks of 8 pixels need no copy over the first, by to_card(), by any colour
     host seams             what soft edges do inside a shape that is drawn triangle by triangle
     host ppm < shapes      the last picture, 32 bits, to stdout */
#define TOL .25f                /* outlines keep within this many pixels: plan 4.1 has levels, each to be used below .35 */
static float dist(const float *p, const float *a, const float *b)
{
	const float dx = b[0] - a[0], dy = b[1] - a[1], l = dx * dx + dy * dy;
	float t = l > 0 ? ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / l : 0;
	t = t < 0 ? 0 : t > 1 ? 1 : t;
	return hypotf(p[0] - a[0] - t * dx, p[1] - a[1] - t * dy);
}
static void keep_between(const float *p, char *keep, int a, int b, int n)      /* Douglas-Peucker; b may be n: the first point again */
{
	float most = TOL; int i, at = -1;
	for (i = a + 1; i < b; i++) { const float d = dist(p + 2 * i, p + 2 * a, p + 2 * (b % n)); if (d > most) { most = d; at = i; } }
	if (at < 0) return;
	keep[at] = 1; keep_between(p, keep, a, at, n); keep_between(p, keep, at, b, n);
}
static int thin(float *p, int n)
{
	char *keep = calloc(n, 1); int i, far_ = 0, m = 0; float most = 0;
	for (i = 1; i < n; i++) { const float d = hypotf(p[2 * i] - p[0], p[2 * i + 1] - p[1]); if (d > most) { most = d; far_ = i; } }
	if (far_) { keep[0] = keep[far_] = 1; keep_between(p, keep, 0, far_, n); keep_between(p, keep, far_, n, n); }
	for (i = 0; i < n; i++) if (keep[i]) { p[2 * m] = p[2 * i]; p[2 * m + 1] = p[2 * i + 1]; m++; }
	free(keep);
	return m;
}
/* off with what is on the wrong side of c[0] x + c[1] y ... + c[size] > 0; size numbers a point */
static int cut(float *p, int n, int size, const float *c)
{
	static float out[400000]; int i, k, m = 0;
	for (i = 0; i < n; i++) {
		const float *a = p + size * ((i + n - 1) % n), *b = p + size * i; float da = c[size], db = c[size];
		for (k = 0; k < size; k++) { da += a[k] * c[k]; db += b[k] * c[k]; }
		if ((da > 0) != (db > 0)) { const float t = da / (da - db); for (k = 0; k < size; k++) out[size * m + k] = a[k] + (b[k] - a[k]) * t; m++; }
		if (db > 0) { memcpy(out + size * m, b, size * 4); m++; }
	}
	memcpy(p, out, m * size * 4);
	return m;
}
static int *pic;                /* a picture under way: background in 32 bits and in 565, shapes, ... see loops.c */
static int at_, head_;
static float lo[2], hi[2];
static int fixed16(float v) { return (int)floorf(v * 16 + .5f); }
static int to565(int c) { return (c >> 8 & 0xf800) | (c >> 5 & 0x7e0) | (c >> 3 & 31); }
static int rgb(const float *c) { int i, v = 0; for (i = 0; i < 3; i++) v = v << 8 | (int)(fminf(fmaxf(c[i], 0), 1) * 255 + .5f); return v; }
static void begin_picture(const float *back) { at_ = 0; pic[at_++] = rgb(back); pic[at_++] = to565(pic[0]); pic[at_++] = 0; }
static void begin_shape(int mode, float alpha, int shade, const float *plane)
{
	int i; head_ = at_; at_ += IN;
	pic[head_] = mode; pic[head_ + 1] = (int)(alpha * 256 + .5f); pic[head_ + 2] = rgb(plane); pic[head_ + 3] = to565(pic[head_ + 2]); pic[head_ + 4] = shade; pic[head_ + 18] = 0;
	for (i = 0; i < 9; i++) pic[head_ + 5 + i] = (int)floorf(plane[i] * 255 * 256 + .5f);
	lo[0] = lo[1] = 1e9; hi[0] = hi[1] = -1e9;
}
static void add_ring(float *p, int n)
{
	static const float side[4][3] = { { 1, 0, 8000 }, { -1, 0, 8000 }, { 0, 1, 8000 }, { 0, -1, 8000 } };
	int i, k;
	for (i = k = 0; i < 2 * n; i++) if (fabsf(p[i]) > 8000) k = 1;
	if (k) for (i = 0; i < 4; i++) n = cut(p, n, 2, side[i]);
	if (n < 3) return;
	pic[at_++] = n; pic[head_ + 18]++;
	for (i = 0; i < n; i++) for (k = 0; k < 2; k++) { const float v = p[2 * i + k]; if (v < lo[k]) lo[k] = v; if (v > hi[k]) hi[k] = v; pic[at_++] = fixed16(v); }
}
static void end_shape(void)
{
	const int x0 = (int)fmaxf(lo[0] - 1, 0) >> 2, x1 = ((int)fminf(hi[0] + 2, W - 1) >> 2) + 1, y0 = (int)fmaxf(lo[1] - 1, 0), y1 = (int)fminf(hi[1] + 2, H);
	if (!pic[head_ + 18] || hi[0] < 0 || lo[0] >= W || hi[1] < 0 || lo[1] >= H || x1 <= x0 || y1 <= y0) { at_ = head_; return; }
	pic[head_ + 14] = x0; pic[head_ + 15] = x1; pic[head_ + 16] = y0; pic[head_ + 17] = y1; pic[2]++;
}
static int read_picture(float *t)       /* from shapes.py */
{
	static float p[1 << 20]; float back[3]; int n, i, j;
	if (fread(t, 4, 1, stdin) != 1 || fread(back, 4, 3, stdin) != 3 || fread(&n, 4, 1, stdin) != 1) return 0;
	begin_picture(back);
	for (; n; n--) {
		int kind, mode, shade, parts; float alpha, plane[9];
		if (fread(&kind, 4, 1, stdin) != 1 || fread(&mode, 4, 1, stdin) != 1 || fread(&alpha, 4, 1, stdin) != 1 || fread(&shade, 4, 1, stdin) != 1 || fread(plane, 4, 9, stdin) != 9 || fread(&parts, 4, 1, stdin) != 1) exit(1);
		for (i = 3; i < 9; i++) plane[i] *= 640 / W;
		begin_shape(mode, alpha, shade, plane);
		for (i = 0; i < parts; i++) {
			int k = 3;
			if (!kind && fread(&k, 4, 1, stdin) != 1) exit(1);
			if (k * 4 > (int)(sizeof p / 4) || fread(p, kind ? 16 : 8, k, stdin) != (size_t)k) exit(1);
			if (kind) {     /* a triangle, where both d > 0 */
				static const float c[2][5] = { { 0, 0, 1, 0, 0 }, { 0, 0, 0, 1, 0 } };
				k = cut(p, k, 4, c[0]); k = cut(p, k, 4, c[1]);
				for (j = 0; j < k; j++) { p[2 * j] = p[4 * j]; p[2 * j + 1] = p[4 * j + 1]; }
			}
			for (j = 0; j < 2 * k; j++) p[j] /= 640 / W;
			if (!kind) k = thin(p, k);
			if (k > 2) add_ring(p, k);
		}
		end_shape();
	}
	return 1;
}
static void polygons(int n, float r, int copies)
{
	static const float back[3] = { .1f, .2f, .3f }, ink[9] = { .9f, .5f, .2f }; float p[1024]; int i, k;
	begin_picture(back);
	for (k = 0; k < copies; k++) {
		begin_shape(OPAQUE, 1, 0, ink);
		for (i = 0; i < n; i++) { const double a = 2 * 3.14159265358979 * i / n + k; p[2 * i] = (copies > 1 ? 60 + k % 5 * 125.3 : 320) + r * cos(a); p[2 * i + 1] = (copies > 1 ? 52 + k / 5 * 62.7 : 180) + r * sin(a); }
		add_ring(p, n); end_shape();
	}
}
/* a white polygon on black, cut from its middle in n triangles: as one shape, and each triangle by itself. Inside, all must be white */
static u8 grey[2][H][W]; static int which;
static void grey_row(int y, const void *row, int deep) { int x; (void)deep; for (x = 0; x < W; x++) grey[which][y][x] = ((const u32 *)row)[x] & 255; }
static void seams(int n, float r)
{
	static const float black[3], white[9] = { 1, 1, 1 }; int i, k, x, y, off = 0, worst = 0, inside = 0;
	for (which = 0; which < 2; which++) {
		begin_picture(black);
		if (!which) begin_shape(OPAQUE, 1, 0, white);
		for (i = 0; i < n; i++) {
			float p[6] = { 320.3f, 180.4f }; for (k = 0; k < 2; k++) { const double a = 2 * 3.14159265358979 * (i + k) / n + .1; p[2 + 2 * k] = p[0] + r * cos(a); p[3 + 2 * k] = p[1] + r * sin(a); }
			if (which) begin_shape(OPAQUE, 1, 0, white);
			add_ring(p, 3);
			if (which) end_shape();
		}
		if (!which) end_shape();
		picture(pic + 2, pic[0], 2, 3, 1, band, cells, marks, grey_row);
	}
	for (y = 0; y < H; y++) for (x = 0; x < W; x++) if (grey[0][y][x] == 255) { const int d = 255 - grey[1][y][x]; inside++; off += d > 8; if (d > worst) worst = d; }
	printf("%d triangles, radius %.0f: of %d pixels inside, %d are off by more than 8 of 255, the worst by %d\n", n, r, inside, off, worst);
}
static void put_longs(FILE *f, const int *p, int n) { for (; n; n--, p++) { const u32 v = __builtin_bswap32(*p); fwrite(&v, 4, 1, f); } }
static void draw_now(int ls) { memset(tally, 0, sizeof tally); picture(pic + 2, pic[1], ls, 3, 0, band, cells, marks, out); }
static FILE *film; static void film_row(int y, const void *row, int deep) { const u32 *s = row; int x; (void)y; (void)deep; for (x = 0; x < W; x++) { fputc(s[x] >> 16, film); fputc(s[x] >> 8, film); fputc(s[x], film); } }
static void shot_row(int y, const void *row, int deep) { (void)y; (void)deep; put_longs(film, row, W / 2); }
static u16 shown[2][H][W];
static void keep_row(int y, const void *row, int deep) { (void)deep; memcpy(shown[which][y], row, W * 2); }
static void skips(float t)
{
	int i, x, bw = 0, any = 0;
	for (i = 0; i < W * H; i += 8) {
		const u16 *const a = shown[0][0] + i, *const b = shown[1][0] + i; int same = 1;
		for (x = 0; x < 8; x++) same &= a[x] == a[0] && b[x] == a[0];
		any += same; bw += same && (!a[0] || (a[0] | 0x20) == 0xffff);
	}
	printf("%.2f,%d,%d\n", t, bw, any);
}
int main(int argc, char **argv)
{
	static const char *const names[T_N] = { "shapes", "rings", "points", "edges", "lefts", "shapebands", "pieces", "crossings", "clamped", "rows", "blocks", "quiet", "busy",
		"fullruns", "blendruns", "fullpx", "blendpx", "blendnew", "ramppx", "rampblendpx", "hits",
		"chunks", "stillpx", "stillblendpx" };
	const char *const what = argc > 1 ? argv[1] : ""; float t; int i;
	#define ROOM(n) aligned_alloc(16, (n) + 15 & ~15)
	band = ROOM(W * 4 * 16); cells = ROOM(STRIDE * 2 * 16); marks = ROOM(MARKS * 16); line = ROOM(W * 4 + 64); heads = ROOM(200000); order = ROOM(200000); edge = ROOM(MAXEDGE * sizeof(Edge));
	was = ROOM(W * H / 8); was_any = ROOM(W * H / 4); frame = ROOM(W * 4 * 368); card = ROOM(W * H * 4); pic = malloc(1 << 26);
	memset(cells, 0, STRIDE * 2 * 16); memset(marks, 0, MARKS * 16); memset(heads, 0, 200000);
	if (!strcmp(what, "count")) {
		int ls; printf("t,lines"); for (i = 0; i < T_N; i++) printf(",%s", names[i]); printf("\n");
		while (read_picture(&t)) for (ls = 2; ls >= 0; ls--) { draw_now(ls); printf("%.2f,%d", t, 1 << ls); for (i = 0; i < T_N; i++) printf(",%ld", tally[i]); printf("\n"); if (nedge > MAXEDGE) fprintf(stderr, "%.2f: %d edges\n", t, nedge); }
	} else if (!strcmp(what, "ppm")) {
		while (read_picture(&t)) ;
		film = stdout; printf("P6\n%d %d\n255\n", W, H); picture(pic + 2, pic[0], 2, 3, 1, band, cells, marks, film_row);
	} else if (!strcmp(what, "skips")) {
		printf("t,skipbw,skipany\n");
		while (read_picture(&t)) { picture(pic + 2, pic[1], 2, 3, 0, band, cells, marks, keep_row); if (which) skips(t); which = !which; }
	} else if (!strcmp(what, "shots")) {
		film = fopen(argv[2], "wb"); while (read_picture(&t)) picture(pic + 2, pic[1], 2, 3, 0, band, cells, marks, shot_row); fclose(film);
	} else if (!strcmp(what, "seams")) { seams(5, 100); seams(12, 100); seams(64, 100);
	} else if (!strcmp(what, "blob")) {
		static const struct { int n; float r; int copies; } poly[] = { { 4, 700, 1 }, { 8, 2, 25 }, { 8, 10, 25 }, { 8, 50, 25 }, { 8, 400, 1 }, { 64, 2, 25 }, { 64, 10, 25 }, { 64, 50, 25 }, { 64, 400, 1 }, { 512, 10, 25 }, { 512, 400, 1 } };
		enum { NPOLY = sizeof poly / sizeof *poly }; int index[64], n = 0, at = 64; FILE *f = fopen(argv[2], "wb");
		if (!f) return 1;
		fseek(f, 256, SEEK_SET);
		for (i = 0; i < NPOLY; i++) { polygons(poly[i].n, poly[i].r, poly[i].copies); index[2 + n++] = at; put_longs(f, pic, at_); at += at_; }
		while (read_picture(&t)) { fprintf(stderr, "picture %d: %.2f s, %d longs\n", n, t, at_); index[2 + n++] = at; put_longs(f, pic, at_); at += at_; }
		index[0] = n; index[1] = NPOLY; fseek(f, 0, SEEK_SET); put_longs(f, index, 2 + n);
		if (at > 0x20000) { fprintf(stderr, "%d longs: too much for the simulator\n", at); return 1; }
	} else {
		FILE *f = fopen(what, "rb"); int *b = malloc(1 << 19), n;
		if (!f) return 1;
		n = fread(b, 4, 1 << 17, f); for (i = 0; i < n; i++) b[i] = __builtin_bswap32(b[i]);
		blob = b;
		if (argc > 2) { FILE *g = fopen(argv[2], "rb"); shots = malloc(6 * W * H * 2); if (!g || fread(shots, W * H * 2, 6, g) != 6) return 1; for (i = 0; i < 3 * W * H; i++) shots[i] = __builtin_bswap32(shots[i]); }
		go(PART);
	}
	return 0;
}
