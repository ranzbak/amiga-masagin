# M05 Find out why drawing takes a fifth to a third longer with RTG than with AGA

## Goal
Drawing takes 1.34 times the simulated time with RTG and Toccata, 1.04 times with AGA, Paula and the OS off (medians of the scenes). Causes that are possible: the Toccata and AHI; the OS; the DDR3, which holds both the screen of the card and the memory the demo runs from, about 400 MB/s for both together (Paul).

## Acceptance
One cause named, from board figures. It decides between M14, M15 and M16.

## Notes
- 2026-12-28: the mixing of AHI is not it, see M22.
- 2026-12-28: runs to compare, all from 88 for 90 s: `NOBLUR`, `NOBLUR PAULA`. Without the Toccata drawing should fall by about a fifth if that is it: sidrevival 78.4 ms, stallingangle 27.1, betterland 31.9. The last three lines of `STATS` say what the sound takes, where the memory is and how fast it answers.
- 2026-12-28: a third run, `STATS AGA FROM 88 TIME 10`: the time for 64 bytes not in the cache is taken when the sound has stopped and the OS is back, with the demo's screen still in front. So between
  RTG and AGA only the display differs there (advice of the core session). By calculation the display takes 23 MB/s of the DDR3's 454, about 5 %; what it adds to a single read is not measured.
- 2026-12-28, from the HDMI session, by the RTL (not measured): the display reads 23 MB/s, the CPU goes first, and a read of the CPU waits 1 to 3 clocks longer on average, 25 to 30 at worst. With an AGA screen
  in front nothing is read. So the display should cost a few percent, not 30: the Toccata, AHI and the OS are more likely.
- Note the core image with each run: p8a now, p9a may come today.
- 2026-12-28, board (`docs/board.md`, 88 to 98 s): **the display is not it**, a cache miss takes 0 to 5 % longer with the RTG screen in front. **Paula costs nothing** (0.0 %).
  The memory of the board is half as fast as the simulated one (139 clocks for 64 bytes, not 68), with RTG and AGA alike: that explains about 5 to 17 % (simulated earlier with `ACK=25`), not the difference between the two.
  By the costs, scene by scene, runs 2 and 3 differ by a factor of 1.23 (1.12 to 1.46). Left are the Toccata and the OS.
- Still missing: the same 10 seconds with the Toccata, `STATS FROM 88 TIME 10`, against 55.9 ms with Paula. Its line `the sound takes` says it directly.

## Result
2026-12-28, board, program 67c1da8, image p8a:
- **The Toccata through AHI takes 11.9 % of the processor**, Paula 0.0 %. By the costs drawing takes 1.37 times the simulated time with the Toccata (80 to 90 s) and 1.20 times with Paula (88 to 98 s): a factor of 1.14, just what 11.9 % less
  processor gives. The two stretches are not the same, so that agreement is an indication.
- What is left with Paula is in good part the memory, half as fast as simulated.
- The display costs 0 to 5 % of a cache miss. Nothing points to the OS.
So: M15 is worth doing, M16 (the OS out with RTG) has no known gain in speed, M14 stays an idea.
