/* Reference rasteriser: draws one frame dump (tools/dump.py, write_dump) the plain way, triangle by triangle.
   usage: rast in.bin out.ppm SS      SS = samples per axis in each pixel */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

/* the verb flags of the original (libs/msglib/constants.hpp) */
enum { COLOR = 1, ZWRITE = 2, ZREAD = 4, ALPHA = 32, GROW = 64, ADD = 128, SUB = 256, MUL = 512 };

static float clamp(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

static void die(const char *what) { fprintf(stderr, "rast: %s\n", what); exit(1); }

/* A growing shape is cut by a 256x256 texture that is opaque in one quarter.  Its bilinear filter ramps the alpha over one
   texel, and a texel is 1/256 to 1/16 wide by mip level, which the steeper of the two distances chooses: a soft end where
   the shape is wide.  Returns texels per unit of distance; `scale` = our pixels per pixel of the original,
   which ran at 2560x1440 for the video (tools/README.md). */
static float texels(const float *d, float scale)
{
    float ax = d[2] - d[0], ay = d[3] - d[1], bx = d[4] - d[0], by = d[5] - d[1], det = ax * by - bx * ay, gx = 0, gy = 0;
    for (int k = 18; k < 20; k++) {
        float a = d[k + 2] - d[k], b = d[k + 4] - d[k], x = (a * by - b * ay) / det, y = (b * ax - a * bx) / det;
        gx += x * x; gy += y * y;
    }
    float per_pixel = sqrtf(fmaxf(gx, gy)) * scale * 256, level = per_pixel > 1 ? fminf(log2f(per_pixel), 4) : 0;
    return 256 / exp2f(level);
}

int main(int argc, char **argv)
{
    if (argc != 4) die("usage: rast in.bin out.ppm SS");
    FILE *f = fopen(argv[1], "rb");
    int ss = atoi(argv[3]), head[3];
    float bg[3];
    if (!f || ss < 1 || fread(head, 4, 3, f) != 3 || fread(bg, 4, 3, f) != 3) die("cannot read the dump");
    int w = head[0], h = head[1], W = w * ss, H = h * ss;
    float *pix = malloc(sizeof *pix * 3 * W * H);
    unsigned char *mask = malloc(W * H);                    /* the original's depth buffer, used as a mask */
    if (!pix || !mask) die("no memory");
    for (int i = 0; i < 3 * W * H; i++) pix[i] = bg[i % 3];
    memset(mask, 1, W * H);

    for (int n = 0; n < head[2]; n++) {
        int fl;
        float d[27];                                        /* 3 x,y; 3 r,g,b,a; 3 grow edge distances; 3 w */
        if (fread(&fl, 4, 1, f) != 1) die("short dump");
        if (fl < 0) { memset(mask, 0, W * H); continue; }   /* ZCLEAR1 */
        if (fread(d, 4, 27, f) != 27) die("short dump");
        float x0 = d[0] * ss, y0 = d[1] * ss, x1 = d[2] * ss, y1 = d[3] * ss, x2 = d[4] * ss, y2 = d[5] * ss;
        float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
        if (area == 0) continue;
        float tex = fl & GROW ? texels(d, w / 2560.0f) : 0;
        int xa = fmaxf(0, floorf(fminf(x0, fminf(x1, x2)))), xb = fminf(W, ceilf(fmaxf(x0, fmaxf(x1, x2))));
        int ya = fmaxf(0, floorf(fminf(y0, fminf(y1, y2)))), yb = fminf(H, ceilf(fmaxf(y0, fmaxf(y1, y2))));
        for (int y = ya; y < yb; y++) for (int x = xa; x < xb; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) / area;
            float w1 = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) / area, w2 = 1 - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            w0 /= d[24]; w1 /= d[25]; w2 /= d[26];          /* perspective, for tilted pictures */
            float sum = w0 + w1 + w2;
            w0 /= sum; w1 /= sum; w2 /= sum;
            int i = y * W + x;
            float grown = 1;
            if (fl & GROW) grown = clamp(0.5f + tex * (w0 * d[18] + w1 * d[20] + w2 * d[22]))
                                 * clamp(0.5f + tex * (w0 * d[19] + w1 * d[21] + w2 * d[23]));
            if (!grown) continue;
            if ((fl & ZREAD) && !mask[i]) continue;
            if ((fl & ZWRITE) && grown >= 80 / 255.0f) mask[i] = 1;     /* the original's alpha test */
            if (!(fl & COLOR)) continue;
            float s[4], *p = pix + 3 * i;
            for (int k = 0; k < 4; k++) s[k] = w0 * d[6 + k] + w1 * d[10 + k] + w2 * d[14 + k];
            float a = fl & ALPHA ? s[3] * grown : 1;
            for (int k = 0; k < 3; k++) {
                if ((fl & ADD) && (fl & SUB)) p[k] = clamp(s[k] - p[k]);    /* alpha plays no part here */
                else if (fl & ADD) p[k] = clamp(p[k] + s[k] * a);
                else if (fl & SUB) p[k] = clamp(p[k] - s[k] * a);
                else if (fl & MUL) p[k] *= s[k];
                else p[k] = s[k] * a + p[k] * (1 - a);
            }
        }
    }

    FILE *o = fopen(argv[2], "wb");
    if (!o) die("cannot write the picture");
    fprintf(o, "P6\n%d %d\n255\n", w, h);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) for (int k = 0; k < 3; k++) {
        float sum = 0;
        for (int j = 0; j < ss; j++) for (int i = 0; i < ss; i++) sum += pix[3 * ((y * ss + j) * W + x * ss + i) + k];
        fputc(clamp(sum / (ss * ss)) * 255 + 0.5f, o);
    }
    if (fclose(o)) die("cannot write the picture");
    return 0;
}
