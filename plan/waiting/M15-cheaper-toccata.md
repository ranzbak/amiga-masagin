# M15 The Toccata is fed with less work

**Waits for: Paul, the library that the board has (size, or the file itself), and what the crash looks like.**

## Goal
Through AHI it takes **11.9 % of the processor** (board, `docs/board.md`): about 300 clocks for each stereo sample. All times of a picture are 1.14 times as long for it. Without, 14.3 pictures a second would be about 16 (estimate).

Where it goes: `toccata.library` 12.0, below AHI, writes the samples to the card **one byte at a time** (its loop at file offset $3338: four `move.b (a6)+,(a5)` and a `dbf`; or `movep.l`, also a bus cycle a byte).
That is 176,400 writes a second over the chip bus. They take 10.0 % of the processor (measured, see Notes): most of the 11.9. AHI itself, with its mixing, has the small rest.

The card in the core takes 16 bits at once: `rtl/openaars/toccata/toccata.sv`, `CODEC_FIFO`, puts the low byte in first, then the high one. So a sample as the Amiga has it can go out as it is.

Ways:
1. A changed `toccata.library` that writes words: half the writes, about 6.8 % left. For all programs with AHI, without a change to them. For Paul's machine only, the library is not ours to give away.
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
- 2026-12-28, board, image p8a, `TocTest`: **a write to the FIFO takes 569 ns, a byte or a word**, a long 1,134 (two cycles). All bytes arrive: 64, 128 and 256 of 64 writes, of a word the low byte first
  (what is read back lags by one byte). For 44.1 kHz 16 bit stereo: bytes 10.0 % of the processor, words and longs 5.0 %.
  So of the 11.8 % the library's byte writes take 10.0, AHI and all the rest 1.8. Way 1 leaves about 6.8 %, way 2 about 5.
  Chip RAM takes a long in one cycle (920 ns, a byte 991, with the Workbench in front). If the Toccata in the core did so too, longs would take about 2.5 %.
- 2026-12-28, way 1 made: `tools/toctest/patch_toclib.py` changes the loop at $331C of `toccata.library` 12.0 in place, 40 bytes: 128 longs a block, for every CPU, instead of 512 bytes. The rest of its interrupt is
  one read of the card's status and about 60 instructions a block: nothing more to gain there. Recording still goes by bytes.
  Emulator, 10 s of the song, recorded and held against the song in 54 pieces: likeness 0.985 with the original, 0.985 (left) and 0.988 (right) with the patched one, 0.14 with bytes swapped. The library is in
  `~/.cache/masagin/toclib/`, with the original; it stays off the repository.
- What software can reach with the card as it is: 5.0 % for the writes. Below that only the core helps:
  a. The FIFO takes a long in one cycle, as chip RAM does (`hwr2`, `lwr2`): 2.5 %, with this same library. Order: high word first, of each word the low byte first.
  b. A second address of the FIFO on the fast side, where the card's memory is (12.4 clocks a long): about 0.5 %. The library then needs one more change, the address of the FIFO (at $2B6).
  c. The Toccata reads its samples from memory by itself: about 0 %, and a new driver.
- 2026-12-28, board: **the Amiga crashes when Masagin starts with the patched library**, after a reset too. Not in the emulator (68040). The patch has no relocation and no jump from outside in it. Not known: which version the board has
  (the patch was made from the emulator's copy, 16100 bytes), and what the crash looks like. Next: Paul's own library to the PC, compare.
