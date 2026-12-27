# What already exists

Paul, 2026-12-27: work together with the sessions that made these demos; do not invent what is already solved.
Before writing anything in this table's left column, take the right one and change only what Masagin needs.
A = /home/paul/work/fpga/Xilinx/artix7. All three are ours, so copying is fine; note the source commit in the commit message.

| needed | take from | what still has to change |
|---|---|---|
| Amiga program (phase 6): start, stack, options, Picasso96 16-bit screen, AGA with the OS off, F1, STATS, clean exit | A/amiga-ink/src/amiga.c (95f95c4): both displays in one program, with a `Row(int y, const u32 *)` like ours | sizes, three buffers, our options, file loading |
| lines to the card, changed blocks only | A/demo-intrinic/src/copy.h, `row_rtg()` in src/amiga.c (4926419) | nothing |
| chunky to planar | c2p.h, `row_aga()` in A/amiga-ink/src | our palette instead of `aga_lut` |
| palette and lookup made on the PC | A/amiga-ink/tools/mkpal.py | our colours; compare with the fixed 6x7x6 palette of plan 4.4 |
| 16-bit sound through AHI | A/mesh-amiga-rtg/src/amiga.c, `ahi_call()` to `ahi_close()` (ee52a75) | one 16-bit stereo sound of 84 MB, untested |
| timer interrupt, with the OS on and off | `irq()`, `lev6()` in Mesh and Ink | fills Paula's ring (plan 4.5) instead of playing a module |
| STATS clock with the OS off | Mesh `cclock()` | nothing |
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
