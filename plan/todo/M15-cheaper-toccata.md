# M15 The Toccata is fed with less work

## Goal
Through AHI it takes **11.9 % of the processor** (board, `docs/board.md`): about 300 clocks for each stereo sample. All times of a picture are 1.14 times as long for it. Without, 14.3 pictures a second would be about 16 (estimate).

Where it goes: `toccata.library` 12.0, below AHI, writes the samples to the card **one byte at a time** (its loop at file offset $3338: four `move.b (a6)+,(a5)` and a `dbf`; or `movep.l`, also a bus cycle a byte).
That is 176,400 writes a second over the chip bus. At four 7 MHz clocks each, about 0.56 us, they are 10 % of the processor (estimate): most of the 11.9. AHI itself, with its mixing, has the small rest.

The card in the core takes 16 bits at once: `rtl/openaars/toccata/toccata.sv`, `CODEC_FIFO`, puts the low byte in first, then the high one. So a sample as the Amiga has it can go out as it is.

Ways:
1. A changed `toccata.library` that writes words: half the writes, about 6 to 7 % left (estimate). For all programs with AHI, without a change to them. For Paul's machine only, the library is not ours to give away.
2. The demo feeds the card itself, without AHI and the library: about 5 % (estimate), with AHI off the card and a clean exit. Gains little over 1.
3. The core: the Toccata reads its samples from memory by itself, about 0 %, or its FIFO is reached over a faster way than the chip bus. Needs a driver as well. Paul decides.

`PAULA` costs 0.0 % today, at 22 kHz and 8 bits.

The measurement: `make TocTest` (`tools/toctest/toctest.c`), on the board `TocTest` in a Shell, no sound playing.

## Acceptance
`the sound takes` of `STATS` at most 7 % on the board with way 1 or 2, at most 1 % with 3, and the sound as before.

## Notes
- 2026-12-28, board, Paul: with `AHItoccataNoTask` set to 1 the sound takes 11.8 % (11.9 before). So the change of tasks is not it; nor is the mixing (M22).
- How long one write to the card takes is not measured. 0.56 us (four 7 MHz clocks) would leave 2 % for AHI and the rest of the library, 0.35 us (a word to chip RAM, if 5.8 MB/s is two words a long) 6 %.
  In the second case way 2 beats way 1 clearly: 3 % against 9. Measure it before building either: a small program that times byte, word and long writes to the FIFO.
