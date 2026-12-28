# What a picture costs on the AP68080

Measured in the RTL simulation of the core (AP68080 `0547e19`, two pipes; memory answers after 10 clocks, then a beat a clock), at 113.44 MHz.
**Nothing here was measured on the board**, whose memory may answer later. "Cold" is a first run after the caches were emptied, "warm" the
same work once more.

`tools/bench/main.c` has the loops of `src/play.c` and `src/draw.c` themselves and `play_frame()`, and runs on the PC, too: every checksum of the
simulated runs, in C and in AMMX, equals the PC's.

- `make -f tools/bench/bench.mk build/sim.path` once, 15 minutes: the simulator from a copy of the core
- `tools/bench/bench.sh 1`: spans and rows; `2`: edges; `4`: only checksums, of all of them
- `tools/bench/bench.sh 8 -DTIMES=62.25,192.75 -DBLUR=1`: pictures, 1 to 3 minutes each; with `PROFILE=1` where the clocks go
- `tools/bench/budget.py DAT`: the table below again; `tools/counts.py DAT`: pictures a second for each scene

## Decisions that hang on it
1. **Bands, not a whole-frame buffer.** An opaque pixel cost 1.9 clocks in a band and 16 to 23 in a frame buffer.
2. **RGB565 in the band, not 32 bits**: 41 % less for a whole picture, before the conversion to 565 that 32 bits need.
3. **Bands of 8 rows.** 4 rows: 1.7 to 4.0 % slower in five pictures, 16 rows: 2.2 to 4.5 % in three.
4. **Edges and points in whole numbers.** What the core is slow at: a float to a data register (about 26 clocks), a comparison of floats (11), a
   store to memory that is not in the cache (34 for 64 bytes), a long on the stack across two cache lines (17). So numbers go by memory, with
   1.5 * 2^23 added to them, floats are compared by their bits, and big local arrays are static.
5. **Growing shapes by their two sides**, not by triangles: up to where the shape ends, and only the rows that the size on the picture asks for (`tol` in
   `src/data.h`), as levels of detail do for outlines. Before that a vine at rest took 3 to 4 M clocks a picture: of its 1,680 triangles 470 were cut each time,
   at 2,050 clocks a cut, and there were no levels.
6. **Only the points a picture needs** (`DatPieces` in `src/data.h`, `look()` and `pick()` in `src/play.c`). A point costs 200 clocks, 285 tilted, and an edge 150
   more, to look at a piece of some 32 points 50 to 80 and what the cache misses: so of the pieces of a large outline that are off the picture only the first
   point is moved, and where a shape is tilted each piece has its own level. A shape wholly on the picture and about as far away everywhere is drawn as before.
   And the levels are coarser: a ring gets its area back after points were left out, so that fewer have to stay, a thin or a small one is a rectangle in the
   end, and so is a whole mesh that is about a pixel. @RESULT@

## The loops
A span is a row of a shape with both its soft ends and the gap to the next.

| clocks | AMMX, warm (cold) | C, warm |
|---|---|---|
| span 4 / 16 / 64 / 128 wide, opaque | 139 / 184 / 264 / 354 (235 / 336 / 594 / 872) | 271 / 405 / 502 / 612 |
| ... alpha | 158 / 240 / 341 / 461 | 361 / 561 / 779 / 1021 |
| pixel in a long opaque run | 1.2 | 1.4 |
| ... blended over one colour | 1.7 to 1.8 | 3.0 to 3.4 |
| ... blended over ever new ones: alpha, add, subtract / invert / multiply | 8.8, 8.5, 8.5 / 9.7 / 11.5 | 25, 36, 37 / 32 / 52 |
| pixel of a ramp, opaque / blended / multiply | 5.0 / 10.8 to 12.1 / 14.9 | 22 / 47 to 59 / 98 |
| ... that changes slowly | 3.6 / 5.3 to 6.4 / 7.4 | the same |
| row with nothing in it, 640 / 64 wide | 137 / 60 | 384 / 181 |
| 4 pixels of a mask written / read | 21 / 10 | - |

| clocks, warm, `src/lines.S` | 1 row high | 4 rows | 30 rows, 9 pixels wide | 30 rows, 60 wide |
|---|---|---|---|---|
| an edge made | 114 | 132 | 204 | 178 |
| a row of it, 4 sample lines | 132 | 41 | 21 | 55 |
| ... 2 / 1 | 85 / 56 | 38 / 21 | 21 / 18 | 32 / 18 |
| ... one copy of 4 / of 2 | 57 / 90 | 22 / 37 | 19 / 21 | 19 / 32 |
| ... hard | 123 | 21 | 13 | 13 |

## Whole pictures
`play_frame()` with AMMX, caches empty before each; two pictures a scene, an ordinary one and a heavy one. M clocks, without the copy to the card;
the pictures a second are with 1.8 M clocks for that. They are as the player draws them; the last
column is for those that have copies for blur. The costs of `budget.py` are fitted to these pictures and others: 7 % off on average, at most 18 % where a picture takes more than 3 M clocks.
Those with growing shapes were measured again after decision 5 (scenes 1, 2, 4, 9 and 13, 121.75 s and 336.75 s), and 174.25 s, which has no copies any more.

| # | scene | s | M clocks | costs say | pictures a second | without blur |
|---|---|---|---|---|---|---|
| 1 | flutepart | 23.25 | 3.13 | 3.60 | 23.0 | 2.48: 26.5 |
| 1 | flutepart | 28.25 | 4.10 | 4.42 | 19.2 | 3.52: 21.3 |
| 2 | bellydub | 41.75 | 3.05 | 2.93 | 23.4 |  |
| 2 | bellydub | 37.75 | 6.09 | 5.55 | 14.4 |  |
| 3 | mysticdub | 73.75 | 9.40 | 9.12 | 10.1 |  |
| 3 | mysticdub | 60.25 | 21.51 | 21.20 | 4.9 |  |
| 4 | stallingangle | 90.75 | 2.85 | 2.90 | 24.4 | 1.65: 32.9 |
| 4 | stallingangle | 89.25 | 5.86 | 5.79 | 14.8 |  |
| 5 | sidrevival | 121.75 | 4.86 | 4.74 | 17.0 |  |
| 5 | sidrevival | 139.25 | 15.15 | 14.97 | 6.7 |  |
| 6 | betterland | 158.25 | 4.94 | 4.79 | 16.8 | 2.67: 25.4 |
| 6 | betterland | 174.25 | 3.77 | 3.96 | 20.4 |  |
| 7 | sugarfairy | 183.75 | 4.82 | 4.65 | 17.1 |  |
| 7 | sugarfairy | 198.25 | 7.56 | 7.97 | 12.1 |  |
| 8 | itsallright | 223.25 | 1.16 | 1.30 | 38.3 | 0.96: 41.1 |
| 8 | itsallright | 225.75 | 3.34 | 3.90 | 22.1 |  |
| 9 | eternalhappiness | 264.25 | 7.05 | 7.31 | 12.8 |  |
| 9 | eternalhappiness | 252.75 | 11.32 | 11.77 | 8.6 |  |
| 10 | turbulences | 275.25 | 7.84 | 8.24 | 11.8 |  |
| 10 | turbulences | 291.25 | 10.08 | 10.78 | 9.5 |  |
| 11 | aurevoir | 309.75 | 5.40 | 5.26 | 15.8 |  |
| 11 | aurevoir | 309.25 | 4.91 | 5.58 | 16.9 |  |
| 12 | readysteadygo | 336.75 | 3.59 | 4.22 | 21.0 |  |
| 12 | readysteadygo | 349.25 | 18.31 | 17.29 | 5.6 |  |
| 13 | evolution | 365.75 | 10.96 | 9.98 | 8.9 |  |
| 13 | evolution | 374.75 | 10.82 | 11.93 | 9.0 |  |
| 14 | alienvisit | 411.25 | 5.64 | 5.04 | 15.2 |  |
| 14 | alienvisit | 406.75 | 6.73 | 7.32 | 13.3 |  |
| 15 | showdown | 435.75 | 5.57 | 6.19 | 15.4 |  |
| 15 | showdown | 424.75 | 15.74 | 16.54 | 6.5 |  |
| 16 | credits | 451.25 | 0.67 | 0.73 | 45.9 |  |
| 16 | credits | 458.75 | 0.94 | 1.06 | 41.4 |  |

In C, a little before the last changes: 192.75 s 10.3, 62.25 s 10.4, 185.75 s 9.9.

**The budget of the player.** `blur()` in `src/play.c` adds up what a picture costs before it draws copies, from its shapes, points,
edge rows and the boxes of its shapes; the constants are fitted to 55 measurements. It is 12 % off on average, 47 % at 383.75 s. More than the budget leaves
fewer copies, or none: 268 of 946 pictures have some. The eight of them that were measured take 1.2 to 5.7 M clocks, 15.1 pictures a second or more. To look whether
a shape moves costs 2,800 clocks and is in the budget; a copy 8,300 besides its points.
That was for a budget of 5.5 M. On the board (2026-12-28, 14.3 pictures a second over the whole demo, before 11.3) drawing took 1.34 times as long as by these costs, the median
of the scenes (0.94 to 1.88, most in bellydub), and the copy to the card 18.8 ms. So the budget became 4.0 M.
It is 2.2 M since a run of 88 to 178 s on the board with the budget of 5.5 M: 12.7 pictures a second with blur, 17.3 without (stallingangle 14.2 and 21.3,
betterland 13.4 and 20.0).
Growing shapes cost less since decision 5, so more pictures have copies. For the vines the estimate is low: 4.2 M for 37.75 s, which takes 6.1 M.

`tools/counts.py` for every half second, by these costs; pictures a second, median / 10th percentile, with 1.8 M clocks for the copy at 640x360 and 22.2 clocks a pixel for
AGA at 320x180, chip RAM taken to be as fast as other memory:

| # | scene | 640x360 | without blur | 320x180 | without blur |
|---|---|---|---|---|---|
| 1 | flutepart | 27.0 / 21.6 | 28.8 / 21.6 | 35.0 / 31.0 | 44.8 / 32.5 |
| 2 | bellydub | 25.6 / 15.9 | 28.8 / 15.9 | 32.1 / 22.6 | 43.8 / 22.6 |
| 3 | mysticdub | 10.7 / 5.3 | 10.7 / 5.3 | 13.8 / 10.2 | 13.8 / 10.2 |
| 4 | stallingangle | 28.8 / 23.3 | 31.1 / 23.3 | 37.9 / 30.5 | 49.9 / 38.8 |
| 5 | sidrevival | 16.6 / 7.3 | 16.6 / 7.3 | 24.5 / 15.7 | 24.5 / 15.7 |
| 6 | betterland | 23.3 / 19.3 | 23.3 / 19.3 | 36.4 / 30.4 | 38.0 / 30.6 |
| 7 | sugarfairy | 16.9 / 11.1 | 16.9 / 11.1 | 23.4 / 15.4 | 23.4 / 15.4 |
| 8 | itsallright | 35.4 / 25.5 | 43.4 / 31.4 | 59.7 / 37.2 | 67.8 / 50.0 |
| 9 | eternalhappiness | 12.5 / 8.4 | 12.5 / 8.4 | 20.6 / 12.5 | 20.6 / 12.5 |
| 10 | turbulences | 11.2 / 9.0 | 11.2 / 9.0 | 21.0 / 17.4 | 21.0 / 17.4 |
| 11 | aurevoir | 16.2 / 12.7 | 16.2 / 12.7 | 21.9 / 16.0 | 21.9 / 16.0 |
| 12 | readysteadygo | 12.4 / 5.9 | 12.4 / 5.9 | 19.7 / 9.7 | 19.7 / 9.7 |
| 13 | evolution | 9.8 / 7.7 | 9.8 / 7.7 | 14.7 / 11.7 | 14.7 / 11.7 |
| 14 | alienvisit | 15.7 / 12.6 | 15.7 / 12.6 | 20.9 / 17.4 | 20.9 / 17.4 |
| 15 | showdown | 13.9 / 6.2 | 13.9 / 6.2 | 22.4 / 11.1 | 22.4 / 11.1 |
| 16 | credits | 44.9 / 39.7 | 45.0 / 40.0 | 61.3 / 55.6 | 61.5 / 56.2 |
|  | whole demo | 17.6 / 9.0 | 17.6 / 9.0 | 25.4 / 13.6 | 25.6 / 13.6 |

## The copy to the card
`to_card()` leaves out blocks of 8 pixels that stay black or white; `to_card_any()` (`src/copy.h`) those that stay in any one colour,
with 2 bytes a block instead of 1. Rows come from the band, the table (57.6 KB) from memory; each picture goes over the one 0.15 s, three
pictures, before it.

| picture | left out: black and white | any colour | clocks: black and white | any colour |
|---|---|---|---|---|
| 192.75 s | 56 % | 57 % | 1.10 M | 1.16 M |
| 62.25 s | 0 % | 0 % | 1.81 M | 1.91 M |
| 282.25 s | 2 % | 2 % | 1.83 M | 1.87 M |

A block written costs 63 clocks with one, 66 with the other, a block left out 19 and 21. Over all samples `to_card()` leaves out 39 %,
`to_card_any()` 55 %: 1.32 M against 1.19 M clocks a picture. The gain is in the coloured scenes: readysteadygo 53 % against 4 %, evolution
48 against 0, betterland 76 against 36, eternalhappiness 46 against 13; in the black ones it loses 0.1 M. It is worth taking, more so if the
card on the board takes 2.8 M clocks.

## AGA
`aga_32()` (`src/machine.h`), 565 to an index and to planes in uncached memory, takes 8 pixels of one colour at once. Over 118 pictures of the demo at 320x180, one each 4 s,
71 % of the blocks of 8 pixels have one colour: 22.2 clocks a pixel, caches cold. In one of the busiest, from 269 to 293 s, where 9 % have one: 47.2.
How fast chip RAM is was not measured.

## What did not pay
- A prefetch in `move_tilted()` (0.4 %), its scratch on a cache line (0).
- The free list of edges in the order of memory again for each picture (0.1 to 2 %).
- The mask 16 pixels at a time in C: slower. `read_mask()` and `write_mask()` in AMMX instead.

## Not measured, or not sure
- Why the board draws slower than this with RTG: `docs/board.md`, task M05. Memory there may answer later (Mesh found about 13 clocks and 2 a beat).
- Sound and interrupts take time from these pictures a second; AMMX registers across a task switch were not looked at.
- Where code and stack lie moves a picture by 1 to 4 % from build to build, but one with a big mask by much more: 139.25 s takes 20.0, 13.9, 20.6 and 16.9 M clocks
  with the same code 0, 8, 16 and 64 bytes further on (`OFF` of `bench.sh`). In `read_mask()` a branch taken 355,000 times costs 15 clocks each time then, and else 1.
  AmigaDOS puts the program where it likes.
- `src/ammx.S` was checked against C only on this simulated core.
