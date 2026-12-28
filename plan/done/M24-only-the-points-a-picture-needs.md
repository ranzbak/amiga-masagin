# M24 Only the points a picture needs

## Goal
The renderer moves 4,900 points a picture, 1,950 would do for the same outline to 1/16 pixel (counted on the PC, 946 pictures, no blur; Douglas-Peucker on the moved points, 16 at a time). By the cost model that is 13 % of all drawing, for the points alone:
alienvisit 33 %, mysticdub 31, sugarfairy 29, sidrevival 21, aurevoir 17, betterland 14, eternalhappiness 9, readysteadygo 9, evolution 7; edges come on top.

Three causes:
1. One level of detail for a whole outline, chosen by its nearest point. In mysticdub a tilted flower reaches behind the eye: `near` is 0.25 for all of it, so the finest of 6 levels. 77.75 s: 13,115 points moved, 33 edges.
2. No look at whether a ring, or a part of one, is on the picture: 1,900 points a picture are in rings outside of it or smaller than half a pixel. The ticker of evolution: 3,574 points, 1.4 M clocks, a quarter of it on the picture.
3. The coarsest level is not coarse: `levels()` in `tools/bake.py` keeps the area of each ring within 5 %, so 80.25 s draws a shape one pixel wide with 2,253 points, 0.7 M clocks.

## Acceptance
The pictures stay within the limits of `make test`. At least 10 % fewer clocks over the demo by the cost model, 25 % in mysticdub.

## Notes
- 2026-12-28: found with a private copy of the renderer that bills each shape. In work, one agent, worktree `../masagin-m24`, branch `points`.
- 2026-12-28: done on branch `points`. Outlines have pieces of some 32 points (`DatPieces`): `pick()` in `src/play.c` leaves out those off the picture and gives each of a tilted shape its own level;
  the levels in `tools/bake.py` are coarser. masagin.dat is 'MSG4'. By the costs, no blur, against 8c00b61: 5.47 to 4.86 M clocks a picture (11.3 % less), mysticdub 31.3, alienvisit 32.8; turbulences 0.04 % more.
  On top of M06 8.6 %, both together 16.3. 2,676 points a picture instead of 4,815. Simulated: 77.75 s 41 % less, 80.25 s 42, 370.75 s 5. Tables in `docs/bench.md`. Not run on the board.
- `tools/hide.c` draws everything where a picture may have blur, and since M24 more pictures are that cheap: M06 gives 5.8 % on top of M24, 8.2 before. Without blur in the program it could hide more.
- 2026-12-28, merged: `make test` and `make test-machine` pass on main.

## Result
Done with 1052d70 and b96bf37: by the costs 11.3 % fewer clocks over the demo, mysticdub 31.3 % (without blur, against 8c00b61); with M06 16.3 % together. Simulated 41 % fewer at 77.75 and 80.25 s.
Turbulences costs 0.04 % more, so "no scene slower" is not met to the letter. Not measured on the board.
