# M01 Shapes that have grown fully are drawn by their outline, not by their triangles

## Goal
A trail has up to 2,400 triangles where about 100 outline points would do. In the vines, finished parts are about 80 % of the cost, 90 % and more from 34 to 46 s (counted).

## Acceptance
The pictures stay within the limits of `make test`. Clocks by `tools/bench/budget.py` for bellydub, mysticdub and eternalhappiness, before and after. Then a board run.

## Notes
- 2026-12-28: in work with M02 and M03, one agent, worktree `../masagin-p9-layer`, branch `layer`. Committed there: 2f49cbc. Not reviewed, not merged.
- 2026-12-28: reviewed and merged. `make test`, `make test-machine` pass; 12 s from 30 s run in the emulator with RTG and with AGA. Simulated, with M02, M clocks a picture: 37.75 s 12.45 -> 6.09, 252.75 s 16.54 -> 11.32,
  264.25 s 12.27 -> 7.05. By the costs the median of the whole demo goes from 15.3 to 17.6 pictures a second. Not measured on the board.

## Result
2026-12-28, board, program 8c19dc5, before (a0ff4ea) -> after, drawing a picture: bellydub 92.0 -> 29.8 ms, flutepart 57.3 -> 26.8, stallingangle 49.0 -> 21.6, eternalhappiness 92.5 -> 53.8.
The whole demo 14.3 -> 19.0 pictures a second, with a smaller budget for blur (M04) and the second patch of toccata.library (M15) in it as well: `docs/board.md`. The shares were not measured apart.
