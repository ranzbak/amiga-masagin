# M02 Shapes that are still growing get levels of detail

## Goal
They are drawn as strips of the finest triangles, whatever their size on the screen: vines, trails, monks.

## Acceptance
As M01. `masagin.dat` changes: the new file has to go to the board as well (SD card, or about 12 minutes by ZModem, zipped).

## Notes
- 2026-12-28: committed on `layer`: fe8a8e3 (`masagin.dat` becomes 'MSG2'). Not reviewed, not merged.
- 2026-12-28: reviewed and merged with M01; `masagin.dat` is 13,598,064 bytes, format MSG2. The old program refuses the new file and the other way round.

## Result
2026-12-28, board, program 8c19dc5, before (a0ff4ea) -> after, drawing a picture: bellydub 92.0 -> 29.8 ms, flutepart 57.3 -> 26.8, stallingangle 49.0 -> 21.6, eternalhappiness 92.5 -> 53.8.
The whole demo 14.3 -> 19.0 pictures a second, with a smaller budget for blur (M04) and the second patch of toccata.library (M15) in it as well: `docs/board.md`. The shares were not measured apart.
