# M08 The card's blitter fills plain colour

## Goal
Less to copy to the card: 18.8 ms a picture (board). The CPU writes 36.7 MB/s there, the blitter fills 276 MB/s (board, 640x480x8, older image), so all of our picture in less than 2 ms (estimate).
Faster stores do not exist: the core sends each store as separate long words (from the RTL), so MOVE16 and AMMX gain nothing.

Of the blocks of 8 pixels, 48 % are written now (measured on the PC, 235 pictures, one each 2 s, against the picture 0.2 s before):

| | written | mysticdub | showdown |
|---|---|---|---|
| now | 48 % | 99 % | 85 % |
| fill all with the commonest colour, write the rest | 44 % | 51 % | 90 % |
| the better of these two for each picture | 39 % | 51 % | 82 % |
| fills of 8 rows and at least 64 pixels, 24 a picture | 39 % | 63 % (96) | 80 % (18) |
| at least 32 pixels, 60 a picture | 34 % | 49 % (191) | 71 % (94) |

## Acceptance
First a test program on the board: what a fill costs to start, and whether Picasso96's `RectFill` waits for the end (Mesh: it does, `../mesh-amiga-rtg/docs/optimise-rtg.md`).
Then: copying at least 3 ms shorter over the whole demo on the board, else `wont-do/`.

## Notes
- 2026-12-28, from the HDMI session: registers in the header of `rtl/rtg/rtg_blit.v` of the core's repository; it cannot read fast RAM; when programmed directly, Picasso96 must stay off it and cached lines of the area must be invalidated.
- The board takes 18.8 ms where the simulation says about 10.5 (1.19 M clocks, `docs/bench.md`). A part is `STATS` itself: it reads the clock around one row of 8. Find the rest first, it may be worth more than the fills.
