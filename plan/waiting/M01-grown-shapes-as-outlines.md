# M01 Shapes that have grown fully are drawn by their outline, not by their triangles

**Waits for: a board run with the new program and the new `masagin.dat` (it goes with M02): the scenes from 23 to 46 s and from 235 to 265 s.**

## Goal
A trail has up to 2,400 triangles where about 100 outline points would do. In the vines, finished parts are about 80 % of the cost, 90 % and more from 34 to 46 s (counted).

## Acceptance
The pictures stay within the limits of `make test`. Clocks by `tools/bench/budget.py` for bellydub, mysticdub and eternalhappiness, before and after. Then a board run.

## Notes
- 2026-12-28: in work with M02 and M03, one agent, worktree `../masagin-p9-layer`, branch `layer`. Committed there: 2f49cbc. Not reviewed, not merged.
- 2026-12-28: reviewed and merged. `make test`, `make test-machine` pass; 12 s from 30 s run in the emulator with RTG and with AGA. Simulated, with M02, M clocks a picture: 37.75 s 12.45 -> 6.09, 252.75 s 16.54 -> 11.32,
  264.25 s 12.27 -> 7.05. By the costs the median of the whole demo goes from 15.3 to 17.6 pictures a second. Not measured on the board.
