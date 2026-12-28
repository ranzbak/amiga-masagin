/* The demo at any moment: masagin.dat to shapes. A picture depends on its time alone, whatever was drawn before it */
#include "draw.h"
int play_init(const void *dat, unsigned long size, void *(*big)(unsigned long), int w, int h);  /* dat on a multiple of 4; big: memory on a multiple of 16; 0: a bad file, or no memory */
void play_frame(float t, Row row);              /* t: seconds of the music. draw_init(0, w, h) between two pictures changes their size */
void play_card(int end, Row row);
extern int play_blur;                           /* most copies of a moving shape: 4, 2, or 1 for none */
extern int play_pieces;                         /* 2; 1: all pieces of an outline as fine as the nearest, 0: outlines whole, for tests */
extern int play_all;                            /* 1: what nobody sees is drawn, too, for tests */
#define PLAY_LEN 474.5f
#define PLAY_SCENE (64 * 60 / 130.f)            /* s; a scene is t / PLAY_SCENE */
#define PLAY_SCENES "flutepart", "bellydub", "mysticdub", "stallingangle", "sidrevival", "betterland", "sugarfairy", "itsallright", \
	"eternalhappiness", "turbulences", "aurevoir", "readysteadygo", "evolution", "alienvisit", "showdown", "credits"
