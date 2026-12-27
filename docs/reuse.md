# What already exists

Paul, 2026-12-27: work together with the sessions that made these demos; do not invent what is already solved.
Before writing anything in this table's left column, take the right one and change only what Masagin needs.
A = /home/paul/work/fpga/Xilinx/artix7. All three are ours, so copying is fine; note the source commit in the commit message.

| needed | take from | what still has to change |
|---|---|---|
| Amiga program (phase 6) | **done: src/amiga.c**, from the three programs: AGA with the OS off from A/amiga-ink (95f95c4); start, stack, Picasso96 screen, F1, STATS from A/demo-intrinic (4926419); AHI from A/mesh-amiga-rtg (ee52a75) | the renderer in place of `test_frame()`, cards, `NOAMMX`, `NOBLUR`, the scenes' table |
| lines to the card, changed blocks only | A/demo-intrinic/src/copy.h, `row_rtg()` in src/amiga.c (4926419) | nothing; it skips only blocks that stay all black or all white, not other colours that stay |
| chunky to planar | **done:** src/c2p.h, `row_aga()`, `aga_32()` in src/machine.h | nothing |
| palette and lookup made on the PC | A/amiga-ink/tools/mkpal.py | our colours; compare with the fixed 6x7x6 palette of plan 4.4, which is in src/machine.h now |
| 16-bit sound through AHI | A/mesh-amiga-rtg/src/amiga.c, `ahi_call()` to `ahi_close()` (ee52a75) | **done**, one 16-bit stereo sound of 84 MB; works with a Toccata in the emulator, not yet run on the board |
| timer interrupt, with the OS on and off | **done**, `irq()`, `lev6()` from Ink | nothing. The CIA counts one more than its latch: 14,167 for 14,168 ticks. Mesh and Ink load the full number, which a module does not notice |
| STATS clock with the OS off | **done**, `cia_clock()`: Mesh's `cclock()`, but read from the sound's own timer | nothing; no second timer needed |
| edges hung in lists per band | A/demo-intrinic/src/draw.c: `Rec`, `head[]`, moving on to the next band, `edge()`'s clipping of whole rows left and right | its lists are last-in first-out; we need drawing order, also for a record that moves on: append at a `tail[]`, or finish one shape at a time per band. New loop on one 16-bit coverage cell per pixel; NOT `put()`, `am_edge` and the accumulator (says its author) |
| a shape that only moves | Gravity's `draw_keep()` / `draw_kept()`: finished edge records plus a shift in x (being changed, take it once committed) | per shape instead of per picture |
| many short pieces in AMMX | the idea of `am_sides`: records in memory, one call for all, beats a call per row | our spans |
| AMMX instruction macros, detection | top of A/demo-intrinic/src/ammx.S, has_ammx.h | nothing |
| speed bench, profile, checks with random interrupts | A/demo-intrinic/tools/bench | main.c |
| each AMMX loop by itself on the board | Gravity's tools/bench/steps.c, Ink's tools/inktest.c | our loops |
| build guards: far jumps (NEAR), 68060-unknown instructions (BAD) | A/demo-intrinic/Makefile | nothing |
| icon, floppy or drawer, PC tests with sanitizers | tools/mkicon.py, tools/test.sh, `dist` in all three | names |

Ours, for them: src/adpcm.h (ADPCM decoder), and from phase 0 the measured cost of span starts, spans, edge set-up and
bands on real shapes (docs/bench.md). Send them those figures when they are there.
