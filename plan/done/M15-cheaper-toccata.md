# M15 The Toccata is fed with less work

## Goal
Through AHI it takes **11.9 % of the processor** (board, `docs/board.md`): about 300 clocks for each stereo sample. All times of a picture are 1.14 times as long for it. Without, 14.3 pictures a second would be about 16 (estimate).

Where it goes: `toccata.library` 12.0, below AHI, writes the samples to the card **one byte at a time** (`T_RawPlayback`, the loop at file offset $3766).
That is 176,400 writes a second over the chip bus. They take 10.0 % of the processor (measured, see Notes): most of the 11.9. AHI itself, with its mixing, has the small rest.

The card in the core takes 16 bits at once: `rtl/openaars/toccata/toccata.sv`, `CODEC_FIFO`, puts the low byte in first, then the high one. So a sample as the Amiga has it can go out as it is.

Ways:
1. A changed `toccata.library` that writes words: half the writes, about 6.8 % left. For all programs with AHI, without a change to them. For Paul's machine only, the library is not ours to give away.
2. The demo feeds the card itself, without AHI and the library: about 5 % (estimate), with AHI off the card and a clean exit. Gains little over 1.
3. The core: the Toccata reads its samples from memory by itself, about 0 %, or its FIFO is reached over a faster way than the chip bus. Needs a driver as well. Paul decides.

`PAULA` costs 0.0 % today, at 22 kHz and 8 bits.

The measurement: `make TocTest` (`tools/toctest/tocTest.c`), on the board `TocTest` in a Shell, no sound playing.

## Acceptance
`the sound takes` of `STATS` at most 7 % on the board with way 1 or 2, at most 1 % with 3, and the sound as before.

## Notes
- 2026-12-28, board, Paul: with `AHItoccataNoTask` set to 1 the sound takes 11.8 % (11.9 before). So the change of tasks is not it; nor is the mixing (M22).
- How long one write to the card takes is not measured. 0.56 us (four 7 MHz clocks) would leave 2 % for AHI and the rest of the library, 0.35 us (a word to chip RAM, if 5.8 MB/s is two words a long) 6 %.
  In the second case way 2 beats way 1 clearly: 3 % against 9. Measure it before building either: a small program that times byte, word and long writes to the FIFO.
- 2026-12-28, board, image p8a, `TocTest`: **a write to the FIFO takes 569 ns, a byte or a word**, a long 1,134 (two cycles). All bytes arrive: 64, 128 and 256 of 64 writes, of a word the low byte first
  (what is read back lags by one byte). For 44.1 kHz 16 bit stereo: bytes 10.0 % of the processor, words and longs 5.0 %.
  So of the 11.8 % the library's byte writes take 10.0, AHI and all the rest 1.8. Way 1 leaves about 6.8 %, way 2 about 5.
  Chip RAM takes a long in one cycle (920 ns, a byte 991, with the Workbench in front). If the Toccata in the core did so too, longs would take about 2.5 %.
- 2026-12-28, first patch: it changed the loop at $331C, **the wrong one**. That is the interrupt of the library's own player of files; AHI uses `T_RawPlayback`, with an interrupt of its own at $372E. So it had no
  effect: 12.2 % on the board. The test in the emulator had passed with a likeness of 0.985 because the new code never ran.
- 2026-12-28, second patch: `tools/toctest/patch_toclib.py` changes the loop at $3766 in place, 22 bytes: longs for samples as the Amiga has them, words for those the other way round. `TocLib` (`make TocLib`) tells which
  library is in LIBS: and which one is in memory. The core takes the low byte of a word first (`toccata.sv`, CODEC_FIFO; `TocTest` read it back so on the board), WinUAE and FS-UAE the high one: there the patched library is
  noise, and it was. With `emulator` the script turns the bytes round before the same loop of longs: likeness with the song 0.985 left, 0.990 right, in 25 pieces of 10 s. The library itself stays off the repository.
- What software can reach with the card as it is: 5.0 % for the writes. Below that only the core helps:
  a. The FIFO takes a long in one cycle, as chip RAM does (`hwr2`, `lwr2`): 2.5 %, with this same library. Order: high word first, of each word the low byte first.
  b. A second address of the FIFO on the fast side, where the card's memory is (12.4 clocks a long): about 0.5 %. The library then needs one more change, the address of the FIFO (at $2B6).
  c. The Toccata reads its samples from memory by itself: about 0 %, and a new driver.
- 2026-12-28, board, first patch: Paul saw what looked like a crash when Masagin started; after a reboot it started, after a wait. The changed loop cannot be the cause, it never ran. Cause not known.
  (the patch was made from the emulator's copy, 16100 bytes), and what the crash looks like. Next: Paul's own library to the PC, compare.
- 2026-12-28, board, second patch: 89.6 ms a picture with the Toccata, 81.4 with Paula, the same program and stretch: 9.2 %. `STATS` itself said 0.0 %, which cannot be: not explained, the next program prints the ticks.

## Result
2026-12-28: way 1, on the board of Paul, who hears no difference: 9.2 % of a picture by the frame times (Paula against Toccata). The acceptance of 7 % is not reached, or not shown; the library has no more to give.
The ways a, b and c change the core: Paul, 2026-12-28: not now, the core has builds to test first.
