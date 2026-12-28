# M05 Find out why drawing takes a fifth to a third longer with RTG than with AGA

**Waits for: Paul, board runs with the program of 67c1da8.**

## Goal
Drawing takes 1.34 times the simulated time with RTG and Toccata, 1.04 times with AGA, Paula and the OS off (medians of the scenes). Causes that are possible: the Toccata and AHI; the OS; the DDR3, which holds both the screen of the card and the memory the demo runs from, about 400 MB/s for both together (Paul).

## Acceptance
One cause named, from board figures. It decides between M14, M15 and M16.

## Notes
- 2026-12-28: the mixing of AHI is not it, see M22.
- 2026-12-28: runs to compare, all from 88 for 90 s: `NOBLUR`, `NOBLUR PAULA`. Without the Toccata drawing should fall by about a fifth if that is it: sidrevival 78.4 ms, stallingangle 27.1, betterland 31.9. The last three lines of `STATS` say what the sound takes, where the memory is and how fast it answers.
- 2026-12-28: a third run, `STATS AGA FROM 88 TIME 10`: the time for 64 bytes not in the cache is taken when the sound has stopped and the OS is back, with the demo's screen still in front. So between
  RTG and AGA only the display differs there (advice of the core session). By calculation the display takes 23 MB/s of the DDR3's 454, about 5 %; what it adds to a single read is not measured.
