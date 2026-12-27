/* Between the picture and the machine: the picture gives its lines, two RGB565 pixels a long, the left one in the upper half */
typedef unsigned char u8;
typedef unsigned int u32;
typedef void (*Row)(int y, const u32 *rgb565);
#define INLINE static inline __attribute__((always_inline))

void test_frame(float t, int w, int h, int full, Row row);      /* testpic.c; full: every pixel changes in every picture */
