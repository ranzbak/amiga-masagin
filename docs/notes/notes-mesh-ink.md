# Speed lessons from the Mesh and Ink demos (2026-12-27, from the session that made them)
B = board, S = simulated core, E = estimate. 113.44 MHz. Mesh has no AMMX and draws lines, Ink computes every pixel: neither fills spans.
Sources: A/mesh-amiga-rtg/docs/optimise-rtg.md, A/amiga-ink/docs/optimise.md. Copy code from mesh ee52a75 (branch rtg-fast).
- Anti-aliased line step (2 pixels): 13 clocks in an isolated bench, ~35 in a real frame (S). Wrong branch ~15. Bench with real shapes.
- One line piece in one band: 250-300 clocks around its loop before tuning (S). First touch of a 16-byte record: 64 written, 44 read back.
- Float line set-up ~1,000 clocks (S). Integers: divs.l 17 clocks, ~120 a point with the divide. Reciprocal table + Newton slower (266 against 176).
- Bands of 16 rows in a 32-row ring beat a whole-frame buffer: -33 % at 1280x720, -19 % at 640x480 (S). No other sizes tried on the AP68080.
- To the card (B): 1280x720x8 24 ms -> 9 ms, 640x480x8 4 ms; ~24 clocks a long, all included. 640x360x16 all changed: up to ~2.8 M clocks (E).
- Pictures a second, 1280x720 (B): 9.1 -> 14.3 bands + integer set-up (and a newer image) -> 17.4 assembly loops -> 18.5 newer image -> 20.7 integer projection, only non-black longs to the card.
- p96 RectFill waits until it is done: ~4.2 ms for 1280x720x8 (B).
- AGA: never run on the board as far as they know; chip RAM write speed unmeasured. c2p32() to cached memory 8.4 clocks a pixel (S, AP68040 core).
- AHI: works on the board; cost unmeasured; opened for 4 channels, 1 mono 8-bit sound, 32 kHz. One 84 MB stereo sound is untested.
- sys_off() keeps only interrupt levels 2 and 6 (checked in the source): an audio interrupt (level 4) would have to be added. Mesh needs none: Paula loops samples by itself, a CIA-B timer sets the registers. We do the same (plan 4.5).
- No gain: 64-bit stores to the card, MOVE16, a helper task for clearing. Much slower: STOREM3.B to the card.
- Ink's AMMX code was limited by instruction fetch: shorter code helped, reordering did not (S, AP68040 core).
- Board against sim: board ~1.2x slower (Mesh, p3a). Gravity saw the board ~7 % FASTER in one scene (p6a). Unresolved.
- Their forecast was 27-30 pictures a second, the board gave 20.7.
