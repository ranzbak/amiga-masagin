# M02 Shapes that are still growing get levels of detail

**Waits for: the board run of M01.**

## Goal
They are drawn as strips of the finest triangles, whatever their size on the screen: vines, trails, monks.

## Acceptance
As M01. `masagin.dat` changes: the new file has to go to the board as well (SD card, or about 12 minutes by ZModem, zipped).

## Notes
- 2026-12-28: committed on `layer`: fe8a8e3 (`masagin.dat` becomes 'MSG2'). Not reviewed, not merged.
- 2026-12-28: reviewed and merged with M01; `masagin.dat` is 13,598,064 bytes, format MSG2. The old program refuses the new file and the other way round.
