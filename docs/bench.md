# Phase 0: what the renderer's inner loops cost on the AP68080

Measured on 2026-12-28 in the RTL simulation of the core (AP68080 `0547e19`, two pipes, 8 MB; memory answers after 10 clocks, then a beat a
clock, as in Gravity's bench). **Nothing here was measured on the board.** Clocks at 113.44 MHz. "Cold" is a first run after the caches were
emptied, "warm" the same work once more. A picture of the demo is what the original draws at that time, taken from the planning engine by
`tools/bench/shapes.py`: outlines thinned to a quarter of a pixel, partly grown shapes as clipped triangles.

How to run it: `make -f tools/bench/bench.mk bench PART=n` (the parts are in the head of `bench.sh`; all of them take about three hours) and
`make -f tools/bench/bench.mk count` for the pictures a second. The same C runs on the PC; every checksum of the simulated runs, whole
pictures in AMMX included, equals the PC's.

## Decisions
1. **Bands, not a whole-frame buffer.** An opaque pixel of 32 bits costs 1.9 clocks in a band and 16.4 to 22.7 in a frame buffer (rule: at
   most 1.5 times). C gives the same: 2.1 against 16.7 to 22.9.
2. **RGB565 in the band, not 32 bits.** 80 % opaque and 20 % alpha: 1.26 clocks a pixel against 2.12, and 2.57 more to convert to 565 on the
   way out: 73 % cheaper (rule: 20 %). C gives the same: 1.7 against 2.9 + 3.2 to 21. In picture A below 32 bits cost 41 % more, before the
   conversion. The price: blends round to 5 bits a channel, and ramps show steps of 8/255; nobody has judged that by eye yet.
3. **Rule 2 of the plan** (edge work under 2.5 M clocks, the set-up of the edges aside): 4 sample lines a row up to 23,500 edge rows a picture, 2 up to
   28,000, else 1, on average; `budget.py` decides by the cost of each picture instead, and the player can do that too. It buys less than the
   plan thought: two lines instead of four save a third of the edge work, not half, for the entry of an edge into a band stays.
4. **Bands of 8 rows, not 16.** Picture A takes 4.04 M clocks with 8, 4.28 M with 16, 6 % more: band, cells, marks and edges of 16 rows are more than
   the 64 KB cache.
5. **Edges and points in whole numbers.** An edge costs 105 clocks to set up in 16.16, 356 in floats; a point 35 to 48 against 114 to 126.
6. **No triangles.** Two shapes that share an edge blend there twice: `pictures seams` finds pixels up to 32 to 42 % too dark on the inner edges
   of a white polygon cut in 5 to 64 triangles. So Gravity's triangle routine was not timed. Partly grown shapes go in as triangles, but as
   rings of one shape: there the inner edges cancel to the last bit.

## The costs, against the plan's estimates

| item | plan | AMMX and assembly | C |
|---|---|---|---|
| point moved, whole numbers (floats / tilted, with a division) | 40 | - | 35 warm, 48 cold (114 / 175; 126 / 186 cold) |
| edge set up | 60 | - | 105 warm, 131 cold; 13 to 20 when it crosses no line |
| the same from floats | - | - | 356 warm, 382 cold |
| edge crossing, 4 lines a row, 30 rows high, steep | 18 | 11.6 | 15.8 |
| ... 60 pixels wide over 30 rows | 18 | 18.9 | 40.4 |
| ... 4 rows high, with the entry into the band | 18 | 25.8 | 31.3 |
| ... 1 row high, with the entry | 18 | 69 | 75 |
| **an edge enters a band** (fitted: 90 + 30 a crossing that counts) | none | about 90 to 150 | about the same |
| **a shape enters a band** (fitted; edges and spans together) | 2,000 an entity | about 525 | about the same |
| span 4 / 16 / 64 / 128 wide, opaque, 565, both soft ends and the gap | none | 192 / 295 / 368 / 444 | 250 / 376 / 483 / 599 |
| the same, alpha | none | 203 / 353 / 443 / 533 | 365 / 570 / 762 / 952 |
| the same, opaque, 32 bits | none | 250 / 376 / 506 / 616 | 290 / 431 / 587 / 734 |
| the same, alpha, 32 bits | none | 263 / 426 / 605 / 783 | 368 / 595 / 930 / 1,315 |
| pixel in a long opaque run, 565 (32 bits) | 3 | 1.1 (1.9) | 1.4 (2.1) |
| blended pixel over one colour, 565 (32 bits) | 9 | 1.7 (3.0) | 2.9 (6.0) |
| blended pixel over ever new colours: alpha | 9 | 10.0 (17.3) | 22.7 (37.7) |
| ... add / subtract / invert | 9 | 10.5 / 10.5 / 11.4 | 36.2 / 37.2 / 32.2 |
| ... multiply | 9 | 12.2 | 52.4 |
| pixel of a colour ramp, opaque | none | 5.5 | 22.3 |
| ... alpha / add / subtract / invert / multiply | none | 13.0 / 13.5 / 13.5 / 14.5 / 11.8 | 47 / 62 / 64 / 51 / 93 |
| row of a shape with nothing in it, 640 wide | none | 180 | 384 |
| the band cleared, a picture | 0.3 M | 0.15 to 0.2 M | the same |
| 32 bits to 565, one colour / each pixel another | none | 2.6 / 2.6 | 3.2 / 21.2 |
| 640x360 to the card, every block written | 1.8 M | - | 1.82 M; as table of any colour 1.91 M |
| ADPCM, a stereo sample (`src/adpcm.h`) | - | - | 114 warm, 121 cold: 21 s for the song, not 13 |
| AGA: 565 to 252 colours, dithered | with the next: 1.0 M a picture | - | 39 a pixel |
| AGA: chunky to planes, to uncached memory | 1.0 M | - | 8.9 a pixel; both 2.8 M a picture |

The plan's largest gap is the first bold row and the spans: it counted pixels and crossings, but the demo is drawn in small pieces. Half of
the pictures have more than 2,750 edge pieces, 9,600 blocks of 4 pixels with an edge in them and 1,560 runs between them; 10 % have more than
12,000, 40,000 and 8,900.

**How the soft ends work out.** A row is looked at in blocks of 4 pixels; a mark says where an edge fell. A marked block costs about 87 clocks
in AMMX whatever is in it, the start of a run 86, a row 197 (fitted on the pictures below). Where a span begins matters only by how many
blocks its ends touch: 290 clocks for 32 pixels from x mod 4 = 0, 1 or 2, 388 from 3; the same in 32 bits (374, 489). A run writes whole
blocks, so it always starts on a multiple of 8 bytes in 565. There is no function call for a span, only one for a shape in a band, and shapes
are drawn one after the other: the order of an edge list changes nothing.

**One change to the plan's edge loop.** Where an edge moves at most half a pixel in a row, its four crossings count as one at their middle;
up to one pixel a row, as two. This is off by at most 20 of 255 in a pixel in five pictures looked at (mean 0.003 to 0.22) and saves 40 % of
the crossings. `src/lines.S` is the loop for whole rows in plain 68k assembly: an address waits 5 clocks for its number, so two crossings are
under way at once.

## Whole pictures of the demo
AMMX, 4 lines a row, bands of 8, 565. M clocks, from empty caches; the copy writes every block.

| picture | set-up | clear | edges | spans | drawn | copy | a second |
|---|---|---|---|---|---|---|---|
| A 192.75 s, sugarfairy, an ordinary one | 0.49 | 0.20 | 1.30 | 2.07 | **4.07** | 1.96 | 18.5 |
| B 62.25 s, mysticdub, nine full-screen ramps that multiply | 0.48 | 0.19 | 2.28 | 16.40 | **19.35** | 1.99 | 5.3 |
| C 282.25 s, turbulences, 527,000 crossings, inverted | 0.26 | 0.18 | 13.22 | 9.87 | **23.53** | 2.00 | 4.4 |
| 133.25 s, sidrevival | 0.24 | 0.17 | 1.21 | 2.53 | **4.14** | 1.92 | 18.5 |
| 340.25 s, readysteadygo | 0.88 | 0.19 | 3.96 | 6.22 | **11.25** | 1.98 | 8.4 |
| 370.25 s, evolution | 0.78 | 0.18 | 1.99 | 3.61 | **6.56** | 1.98 | 12.6 |
| 430.25 s, showdown | 0.54 | 0.18 | 2.12 | 4.70 | **7.54** | 1.99 | 11.9 |

"Drawn" is the four parts. Between them each band looks at every shape for whether it is there, about 33 clocks each: 0.03 to 0.45 M a picture
(the most in evolution, 226 shapes), in "a second" and in the budget, not in "drawn". A list of shapes per band would save most of it.
The points come ready in these; moving them costs 48 clocks each more (0.2 M for A).

| the same picture | drawn |
|---|---|
| A in C only | 6.21 |
| A with 2 lines a row | 3.53 |
| A in bands of 16 | 4.28 |
| A in 32 bits, not yet converted; its ramps are C | 5.70 |
| C with 2 lines a row | 18.33 |
| sidrevival in C only | 7.01 |
| evolution in C only | 12.07 |

**Edge work against the stop limit of 40 clocks a crossing.** The loops stay under it (11.6 to 19 in assembly). All edge work of a picture,
divided by its crossings, is 38 in A, 25 in C, 26 to 33 in the last three, but 62 in B and 49 in sidrevival: there short pieces and rows left of the screen
dominate, not the loop. An opaque pixel stays under its limit of 6; an opaque pixel of a ramp in C does not (22).

## Pictures a second, recomputed
`tools/bench/budget.py` over the plan's 946 samples, with the costs above. Checked against the whole pictures above
it is off by at most 6.5 % (AMMX) and 7 % (C).
Rules 1 (hidden shapes removed), 3 and 4 of the plan are not in it, nor blur, masks and sound. Each cell: median / 10th percentile / share of
the samples below 15. x1.25 stands for a board that is slower than the simulation by that much; which factor is right is not known.

**640x360, AMMX, every block copied**

| # | scene | copy 1.8 M, x1 | copy 1.8 M, x1.25 | copy 2.8 M, x1 | copy 2.8 M, x1.25 |
|---|---|---|---|---|---|
|  1 | flutepart        |  19.5 / 13.3 / 27 % |  15.6 / 10.6 / 49 % |  16.6 / 11.9 / 42 % |  13.3 /  9.5 / 63 % |
|  2 | bellydub         |  19.3 / 13.8 / 31 % |  15.4 / 11.0 / 49 % |  16.5 / 12.3 / 47 % |  13.2 /  9.8 / 53 % |
|  3 | mysticdub        |  13.7 /  4.9 / 54 % |  11.0 /  4.0 / 66 % |  12.2 /  4.7 / 59 % |   9.8 /  3.8 / 80 % |
|  4 | stallingangle    |  29.0 / 19.4 /  5 % |  23.2 / 15.5 /  7 % |  23.1 / 16.6 /  5 % |  18.5 / 13.3 / 34 % |
|  5 | sidrevival       |  14.2 / 12.1 / 61 % |  11.3 /  9.7 / 88 % |  12.6 / 10.9 / 78 % |  10.1 /  8.7 / 95 % |
|  6 | betterland       |  23.5 / 19.0 /  0 % |  18.8 / 15.2 / 10 % |  19.5 / 16.2 /  0 % |  15.6 / 13.0 / 47 % |
|  7 | sugarfairy       |  23.7 / 18.8 /  0 % |  18.9 / 15.1 / 10 % |  19.6 / 16.1 /  5 % |  15.7 / 12.9 / 45 % |
|  8 | itsallright      |  39.8 / 28.2 /  0 % |  31.8 / 22.5 /  0 % |  29.5 / 22.6 /  0 % |  23.6 / 18.1 /  0 % |
|  9 | eternalhappiness |  12.4 /  7.5 / 69 % |   9.9 /  6.0 / 85 % |  11.2 /  7.0 / 75 % |   8.9 /  5.6 / 88 % |
| 10 | turbulences      |   8.2 /  6.4 / 98 % |   6.6 /  5.1 / 98 % |   7.7 /  6.0 / 98 % |   6.1 /  4.8 / 98 % |
| 11 | aurevoir         |  16.5 / 12.7 / 27 % |  13.2 / 10.2 / 71 % |  14.4 / 11.4 / 61 % |  11.5 /  9.1 / 97 % |
| 12 | readysteadygo    |  12.1 /  6.6 / 56 % |   9.7 /  5.3 / 64 % |  10.9 /  6.3 / 63 % |   8.7 /  5.0 / 80 % |
| 13 | evolution        |  11.9 /  8.5 / 97 % |   9.5 /  6.8 /100 % |  10.7 /  7.9 / 98 % |   8.6 /  6.3 /100 % |
| 14 | alienvisit       |  21.3 / 16.7 /  5 % |  17.1 / 13.4 / 25 % |  18.0 / 14.5 / 14 % |  14.4 / 11.6 / 63 % |
| 15 | showdown         |  13.7 /  8.7 / 73 % |  11.0 /  7.0 / 95 % |  12.2 /  8.1 / 93 % |   9.8 /  6.5 /100 % |
| 16 | credits          |  47.3 / 42.0 /  2 % |  37.9 / 33.6 /  2 % |  33.4 / 30.7 /  2 % |  26.7 / 24.5 /  2 % |
|    | whole demo       |  18.5 /  8.6 / 38 % |  14.8 /  6.9 / 51 % |  15.9 /  8.0 / 46 % |  12.7 /  6.4 / 65 % |

**640x360, C, every block copied**

| # | scene | copy 1.8 M, x1 | copy 1.8 M, x1.25 | copy 2.8 M, x1 | copy 2.8 M, x1.25 |
|---|---|---|---|---|---|
|  1 | flutepart        |  15.4 / 12.0 / 44 % |  12.3 /  9.6 / 66 % |  13.6 / 10.8 / 63 % |  10.9 /  8.7 / 75 % |
|  2 | bellydub         |  16.1 / 11.5 / 47 % |  12.9 /  9.2 / 53 % |  14.1 / 10.5 / 53 % |  11.3 /  8.4 / 54 % |
|  3 | mysticdub        |  10.3 /  1.1 / 73 % |   8.2 /  0.9 / 81 % |   9.4 /  1.1 / 81 % |   7.6 /  0.9 / 81 % |
|  4 | stallingangle    |  22.7 / 13.9 / 24 % |  18.1 / 11.1 / 44 % |  18.9 / 12.4 / 39 % |  15.1 /  9.9 / 49 % |
|  5 | sidrevival       |   9.9 /  8.8 / 92 % |   8.0 /  7.0 / 97 % |   9.1 /  8.2 / 95 % |   7.3 /  6.5 / 98 % |
|  6 | betterland       |  18.3 / 14.3 / 22 % |  14.6 / 11.4 / 53 % |  15.8 / 12.7 / 44 % |  12.6 / 10.1 / 78 % |
|  7 | sugarfairy       |  18.1 / 12.7 / 33 % |  14.5 / 10.1 / 53 % |  15.6 / 11.4 / 45 % |  12.5 /  9.1 / 82 % |
|  8 | itsallright      |  34.4 / 23.7 /  0 % |  27.5 / 19.0 /  2 % |  26.4 / 19.6 /  0 % |  21.1 / 15.7 /  7 % |
|  9 | eternalhappiness |  10.2 /  5.2 / 85 % |   8.2 /  4.2 / 88 % |   9.4 /  5.0 / 88 % |   7.5 /  4.0 / 90 % |
| 10 | turbulences      |   4.8 /  3.6 / 98 % |   3.8 /  2.9 / 98 % |   4.6 /  3.5 / 98 % |   3.7 /  2.8 /100 % |
| 11 | aurevoir         |  12.9 /  9.7 / 75 % |  10.3 /  7.8 / 98 % |  11.5 /  9.0 / 97 % |   9.2 /  7.2 /100 % |
| 12 | readysteadygo    |   9.0 /  4.2 / 66 % |   7.2 /  3.4 / 81 % |   8.3 /  4.1 / 78 % |   6.7 /  3.3 / 92 % |
| 13 | evolution        |   7.3 /  5.4 /100 % |   5.9 /  4.4 /100 % |   6.9 /  5.2 /100 % |   5.5 /  4.2 /100 % |
| 14 | alienvisit       |  17.4 / 13.3 / 29 % |  13.9 / 10.6 / 75 % |  15.1 / 11.9 / 49 % |  12.1 /  9.5 / 85 % |
| 15 | showdown         |   6.8 /  3.6 /100 % |   5.4 /  2.9 /100 % |   6.4 /  3.5 /100 % |   5.1 /  2.8 /100 % |
| 16 | credits          |  44.4 / 36.9 /  2 % |  35.6 / 29.5 /  2 % |  31.9 / 27.9 /  2 % |  25.5 / 22.3 /  2 % |
|    | whole demo       |  13.9 /  5.2 / 55 % |  11.1 /  4.2 / 68 % |  12.4 /  5.0 / 64 % |   9.9 /  4.0 / 74 % |

**The whole demo, blocks that stay left out (`to_card_any()`)**

| | copy 1.8 M, x1 | copy 1.8 M, x1.25 | copy 2.8 M, x1 | copy 2.8 M, x1.25 |
|---|---|---|---|---|
| AMMX |  21.0 /  8.7 / 30 % |  16.8 /  7.0 / 46 % |  19.5 /  8.2 / 36 % |  15.6 /  6.5 / 48 % |
| C |  15.4 /  5.2 / 48 % |  12.3 /  4.2 / 61 % |  14.5 /  5.0 / 51 % |  11.6 /  4.0 / 63 % |

**The whole demo, 320x180 for AGA, chip RAM taken to be as fast as other memory**

| | x1 | x1.25 |
|---|---|---|
| AMMX |  22.6 / 13.0 / 16 % |  18.1 / 10.4 / 36 % |
| C |  18.9 /  9.4 / 35 % |  15.1 /  7.5 / 49 % |

The plan had 27.5 as the median of the demo and 1 % of the samples below 15.

## The copy to the card
`to_card()` leaves out blocks of 8 pixels that stay black or white; `to_card_any()` (now in `src/copy.h`) those that stay in any one colour,
with 2 bytes a block instead of 1. Rows come from the band, the table (57.6 KB) from memory; each picture goes over the one 0.15 s, three
pictures, before it.

| picture | left out: black and white | any colour | clocks: black and white | any colour |
|---|---|---|---|---|
| A | 56 % | 57 % | 1.10 M | 1.16 M |
| B | 0 % | 0 % | 1.81 M | 1.91 M |
| C | 2 % | 2 % | 1.83 M | 1.87 M |

A block written costs 63 clocks with one, 66 with the other, a block left out 19 and 21. Over all samples `to_card()` leaves out 39 %,
`to_card_any()` 55 %: 1.32 M against 1.19 M clocks a picture. The gain is in the coloured scenes: readysteadygo 53 % against 4 %, evolution
48 against 0, betterland 76 against 36, eternalhappiness 46 against 13; in the black ones it loses 0.1 M. It is worth taking, more so if the
card on the board takes 2.8 M clocks.

## AGA: the colour step takes 8 pixels of one colour at once
`aga_32()` (`src/machine.h`), the program's own code, not `to_index()` of the table above. 118 pictures of the demo at 320x180, one each 4 s, from
`shapes.py` and `host shots`: 71 % of the blocks of 8 pixels have one colour, 61 % that of the last such block in their row; 8 pictures, 7 of
them from 269 to 293 s and one at 349 s, are below 25 %. Same bytes as before for all 118. Clocks a pixel, caches cold, 24 rows, `ACK=10 WAIT=0`:

| | before | now |
|---|---|---|
| rows drawn from all pictures, 71 % of one colour | 45.3 | 22.2 |
| rows of one of the busiest pictures, 9 % | 45.3 | 47.2 |

That is 1.3 M clocks less a picture on average, 0.1 M more in the busiest.

## Not measured, or not sure
- The board: memory there may answer later (Mesh found about 13 clocks and 2 a beat). The factor 1.25 stands in for that.
- Masks (`ZWRITE`, `ZREAD`) are drawn as if they were not there; ramps that one plane does not fit are not split as 4.1 wants, so the scenes
  with such meshes will have more, smaller shapes than counted.
- Blur: up to four copies cost up to four times the set-up, and the crossings of a row then no longer count as one.
- One row of cells instead of a band's: not tried. Chip RAM speed for AGA: unknown, the figure uses uncached memory.
- Points beyond 8,000 pixels are clipped by the PC tool here; the Amiga needs that too, or wider arithmetic.
- The memory in the simulation is 8 MB with everything close together; AMMX registers across a task switch were not looked at.

## Where the time is, for phase 4
Spans are more than half. A marked block is a chain of about 40 AMMX instructions that wait for each other, one a clock; the search for the
next mark stands still meanwhile and costs another 86. Worth trying: two blocks at a time, the search between the arithmetic, and one pass
for several full-screen ramps that multiply (all of picture B). `r_multiply` in C, 93 clocks a pixel, makes mysticdub about one picture a
second without AMMX.
