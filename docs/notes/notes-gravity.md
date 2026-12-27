# Renderer/speed lessons from the Intrinsic Gravity session (2026-12-27). sim = simulated core (~5 % of board), est = estimate
RENDERER
- Many flat opaque triangles: not the edge accumulator as is; try opaque spans, blended pixels only on the shape's OUTER edges. Not built for this case: bench early.
- Accumulator (sim): edge row 135 clocks, per-band edge piece ~275 more, am_edge call 45; ~5 px triangle 3,500-5,500 in all. Resolve per marked 8-px block: grey 94-111, masked 131, colour tables ~337. Pays for ADD/XOR or few large outlines; no depth order.
- Do not anti-alias shared inner edges. Take the outline of each flat-colour mesh (edges used once), fill as one polygon.
- Opaque torus filler (C, s16 buffer > cache, sim): 9-16 clocks/pixel, ~2,000 set-up per triangle (floats). Est. integer: ~250 set-up, ~3 clocks/pixel, ~30 per span start, with a band buffer inside the 64 KB D-cache. Not built.
- fmove.l FPn,Dn 10 clocks, Dn,FPn ~25; divu.l ~6; mulu.l 4. Floats once a picture, integers per shape.
- 16 blur passes at 15 fps = ~0.4 M clocks a pass: unrealistic. They vary copies with movement (1..9, half pixels moved), weighted, still shapes skipped.
RTG 640x360 RGB565
- Board 12.3-13.1 ms a picture with unchanged 8-px blocks skipped (src/copy.h). Sim: written block 61-69 clocks; everything written ~1.9 M clocks (~16 ms).
- Untried: draw straight to card (est. -1..1.4 M clocks busy), CLUT8 (est. -0.9 M; check depth change does not blank the display). Never read back from the card.
- Card blits ~140 us a call, no alpha. ChangeScreenBuffer x3, flip 0.3-0.4 ms.
AMMX
- Paid: LOAD/STORE PADDW PSUBW PMUL88 PMINSW/PMAXSW PAND/POR VPERM TRANSHI/LO PACKUSWB PACK3216. Reg-reg 1 clock, memory 2, VPERM 2, TRANS 3.
- Not: per-pixel table lookups from E registers. Colour curves by arithmetic.
- None known broken on p6a. Documented encodings only (must run on a real 68080); core's AMMX.md lists them; macros at top of src/ammx.S.
BENCH demo-intrinic/tools/bench: copy the folder, set SRC, replace main.c; ld.x bench_start.h elf2bin.py prof.py carry over. ~3 min a picture; bench two nearby times (cold caches). Copy CHECK and IRQ=1. PC32 guard = Makefile variable NEAR (23a8613).
TRAPS: far BRA.L via elf2hunk; tables > cache (miss 35-80 clocks, write-through ~5 clocks/byte); FS-UAE speed meaningless; code position (OFF=4,12); STATS per scene on the board early.
Read: demo-intrinic/docs/design.md, /home/paul/.cache/intrinsic/fable-plan.md

# Second answer, 2026-12-27 23:45, after commits 73da404..4926419 (AMMX, 640x360; sim unless noted)
- Edges: whole am_edge at 195 s 3.65 M clocks for ~4,500 edges, ~0.37 M of it calls and set-up per band. Making an edge in C with floats ~400 clocks. Per row: not measured since.
- Triangles (am_tri, side distances): whole bounding box, 22 instructions per 8 pixels, same cost inside/edge/empty. At 115 s am_tri 3.56 M + C caller ~3.2 M; picture 23-25 -> 9.8 M. One brightness byte, no colour, no drawing order. Coverage blending in order should show seams on shared edges (reasoning, not tested). Their advice: not for our meshes, keep outlines.
- Discs: 418-490 clocks a row before 8aeab27; lace at 37 s 7.06 -> 6.76 M, 6.48 M with alignment. am_sides takes any edge piece within one row, adds to the accumulator, fills no spans.
- Opaque/alpha span and span start: never measured there. They expect the span start to outweigh the pixels with many short spans.
- Card: squares picture 2.15 -> 1.96 M. BOARD, average over the demo: 11.2 ms to the screen, 34.8 ms drawing, 0.3 ms flip.
- Alignment: -malign-int and "#pragma pack(push, 2)" round the system includes (OS structures keep their layout). Gain from misaligned stack slots.
- Sim against board: 195 s 7.0 a second, board 7.5 as scene average (p6a).
- Did not pay: reuse of old tiles (0-2 % repeat); disc loop as its own function (6.48 -> 6.93 M); blending edges after table lookups on every pixel (+12 %). Index out of an AMMX register for a table: ~28 clocks a pixel.
- Copy as they are, from commit 4926419: src/copy.h, the instruction macros at the top of src/ammx.S.
- On our estimates (judgement): 60 per edge set-up low with floats; 18 per crossing only in straight assembly; 3 per opaque pixel pessimistic with 8-byte stores; 9 per blended about right; bands of 21 KB, since edge lists share the cache.

# Third answer, 2026-12-28 (sim, from a profile)
- -malign-int needs -mno-strict-align beside it: alone it makes GCC 13.2 pass and read 32-bit arguments in two 16-bit halves (checked on our compiler: a*b+c 4 -> 21 instructions).
- Counter ending a short inner loop: predicted wrong, 17 clocks a row. Write spans of 1 to 3 blocks out in full.
- STORE straight after the PSUBUSB that makes its value waits 4 clocks. PMULH, PMUL88, PACKUSWB, AMMX loads/stores 2 clocks; PADDW, PSUBW, PMINSW, PSUBUSB 1. Executed padding nops 19 clocks each.
- 8-byte accesses off a multiple of 8 matter little: 15.33 -> 14.86 M in one busy picture when avoided.
