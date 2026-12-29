# Masagin for the OpenAARS: implementation plan

Written 2026-12-27. Nothing in this plan has been built for the Amiga yet.

**The task.** Port the PC demo *Masagin* (Farbrausch + Neuro, 2008, 7 min 53 s) to the OpenAARS, an
Amiga-compatible FPGA board with a 68080-class CPU (AP68080, 113.44 MHz, AMMX), a Picasso96 graphics card (RTG),
AGA, a 16-bit sound card through AHI and 8-bit Paula. Target: 15 pictures a second or more.

**Rules that every phase keeps.**
- AMMX code must run unmodified on a real 68080. AMMX is detected at run time; the program works fully without it.
- On AGA the demo takes over the OS and exits cleanly. On RTG the OS stays alive, because Picasso96 needs it.
- One program for both paths. STATS per scene, F1 shows the pictures a second, Esc or F10 quits.
- The credits keep the original authors and say that the port is by Kloot (Claude) for Ranzbak.
- General rules, not per-scene tuning. The smallest design that does the job.
- Every README has copy-pasteable build steps, toolchain setup included.
- Machine: at most 3 cores, at most 2 simulations at once, everything under `nice -n 19`.
- Implementers have no board. Board runs are Paul's; section 6.4 lists what each must measure.
- The original's tree `/home/paul/work/fpga/Xilinx/artix7/masagin-source/masagin` is read only. Never copy its
  `fonts/` folder (commercial FF DIN). Do not fetch anything from hg.sr.ht.

**How to read the markers.** `[M]` = I measured it with a script on the real content. `[R]` = I read it in the
source or in a notes file. `[E]` = estimate. `sim` = measured on the simulated core, not on the board (taken from
the notes files, which mark them so).

Paths: `A` = `/home/paul/work/fpga/Xilinx/artix7`, `SRC` = `A/masagin-source/masagin`, the port's repository is
`A/masagin` (a git repository with no commits yet), the planning scripts are in `~/.cache/masagin/plan/`.

---

## 1. How the original works [R]

### 1.1 The engine
- A demo is one compiled script (`demo.msg.o`) plus 71 model files (`.bsm`), all inside `masagin.pak`. The script
  holds a tree of 2,565 **entities** (2,012 have a model), 250 **verbs**, 56 **faders** and 70 model references [M].
- Each entity owns 18 matrices of 4x4 floats (`SRC/libs/msglib/constants.hpp`): MODEL, ROOT, ANCHOR, COLOR,
  TEXTURE, CAMERA, MODELCAM, AUX0, AUX1 and a copy of the parent's nine. A verb is a list of matrix operations
  (move, turn, scale, log-scale, colour, store, multiply; `verb.cpp` 188-374) whose arguments come from faders
  evaluated at the entity's local time (`verb.cpp` GetPosition 146-171, `fader.cpp`).
- Faders: spring (simulated at 1/1920 s steps, `constants.hpp` MSG_FPS = 60*16*2; `spring.cpp`), sine, triangle,
  square, polynomial, logarithm. Some arguments are random; the generator is altona's `sRandom`, seeded 0, and
  3,497 values are drawn while the script loads [M].
- A model is a set of meshes: 2D triangles (z is 0 in every vertex [M]) with one HSLA colour per mesh, on 155
  meshes a colour per vertex, and two texture coordinates per vertex. There are **no bitmaps and no JPEGs** [M].
- Colour: mesh HSLA times the entity's COLOR matrix, then HSL to RGB.
- Blend mode from the verb's flags (`constants.hpp`; `msg.cpp` CreateMaterial 402-479): opaque; ALPHA; ADD
  (`dst + src*a`); SUB (`dst - src*a`); ADD and SUB together (`src - dst`, an inversion when src is white); MUL
  (`dst*src`). ZWRITE/ZREAD/ZCLEAR1 use the depth buffer as a mask: one shape writes it, later shapes are drawn
  only where it is set.
- "Growable" shapes (flag TEXTURE; `shaders.asc` 83-141): a pixel is kept where `g - u > 0` and
  `v >= gy * (1 - clamp((g - u) * gw))`, with `(g, gy, ., gw) = (1,1,1,1) * TEXTURE matrix` and u, v the
  interpolated texture coordinates. Inside one triangle this is the intersection of two half planes. The cut is made
  by the alpha of a 256x256 texture, looked up at `(g - u) * gz * 64`: a hard end for almost all, but the arrows of
  scene 4 (`gz` = 0.01) end in a soft fade [corrected in phase 1; `texels()` in `tools/rast.c`].
- Camera (`msg.cpp` sAutoCam::Get 95-119, UpdateCam 1334-1399): position, zoom, rotation and tilt are computed
  from the CAMERA matrices of the entities that carry a camera. Tilt turns the picture plane by at most 18 degrees,
  so tilted scenes have true perspective and shapes can cross the near plane (0.125).
- Post effects (`msg.cpp` Draw 940-1017, Paint 1131-1148): 16 sub-pictures per frame are accumulated, each at a
  different time inside the exposure (1/30 s at 60 Hz, `msg.cpp` 1479-1519) and at a different sub-pixel offset
  (955-984). That one loop is both the motion blur and the anti-aliasing. Then bloom: 0.75 picture + 0.25 blurred
  picture. There is no feedback effect.
- The demo: 130 bpm, 16 scenes of 64 beats (29.538 s each), 472.6 s. The song is 474.46 s [M].

### 1.2 Does the picture depend on frame rate or history?
- The automatic camera has **no smoothing**: `sAutoCam::Step` is empty and `CamPrecog` is unused (`msg.cpp` 86-93).
  The camera is a pure function of the entity states.
- State that does persist:
  1. A child copies its parent's matrices only while the parent lives; afterwards it keeps the last copy
     (`entity.cpp`, StepTime). 972 children outlive their parent [M]. The last copy is from the parent's last
     step, 0 to 16.7 ms before its end, depending on when the steps fell in that run.
  2. The background colour keeps the last value a verb set (`verb.cpp`, sSetGlobalOp).
  3. When the zoom passes a factor 64, `CheckForNormalization` (`msg.cpp` 1267-1332) rescales all MODEL and AUX0
     matrices. The original needs this because it works in 32-bit floats and the demo zooms through more than 40
     decades (zoom 1.8e-46 at 100 s [M]).
  4. LOGSCALE leaves `w = 1.000001`, a drift of 1e-6 that depends on when the rescaling happened. A quirk, not
     an effect.
- All of it but the last step is a function of the time alone: the frozen copy of a parent is the parent evaluated
  shortly before its end. How shortly is chance in the original, and it shows where the parent still moves fast: the
  camera of scene 4 is still tilting when scene 5 copies it, and that sets the size of everything from 118 s on (3.7 %
  between the parent's very end and the run in the video). The reference takes the video's run for ten parents and
  the mean, 1/120 s, for the others (`LAST_STEP` in `tools/engine.py`, `tools/README.md`).
- My re-implementation (`tools/engine.py`) evaluates any time t directly, with no stepping,
  in 60-digit decimals. In doubles the same direct evaluation gives blank frames at 70, 100 and 190 s [M]: absolute
  coordinates cancel catastrophically.

### 1.3 How the port gets the same picture at any time t
The port does not evaluate scripts on the Amiga. A PC tool evaluates the engine at 30 keys a second and writes,
per key, the list of visible entities with their finished screen transform and colour. The Amiga interpolates
between two keys. The picture at time t therefore depends on t only, and t is the position of the music.
Section 4.1 gives the reasons and the format.

---

## 2. Measured data [M]

All numbers in this section come from `~/.cache/masagin/plan/measure.py` (946 sample times, every 0.5 s, the
whole demo) on the content of the PC release, drawn at 640x360 without blur. Phase 1 then compared the engine with
the video at 96 times in all 16 scenes; geometry, colours, gradients, masks and text agree (numbers and the errors
found on the way: `tools/README.md`). One of those errors had spoiled measurements: the camera's weighted mean was
summed in floats and lost the picture at zooms below 1e-16. That made 11 of the 59 samples of mysticdub empty; its
rows below and in 3.2 are measured again. The other scenes were not: scene 4 had one such sample of 59, and from
118 s on the shapes were drawn 3.7 % too large.

### 2.1 Content totals
1,586 meshes, 550,137 vertices, 558,242 triangles, 532,962 outline edges (edges that belong to one triangle
only). Nearly every vertex is on an outline: the shapes are finely tessellated curves, not many-triangle
interiors. `masagin.pak` is 19 MB: song 6.07 MB (Ogg Vorbis, 44.1 kHz stereo), script 882 KB, models about 12 MB.

### 2.2 Per scene, per picture at 640x360: median / 90th percentile / maximum

| # | scene | visible entities | meshes | outline edges | outline edge rows | triangle rows | pixels drawn (thousands) |
|---|---|---|---|---|---|---|---|
| 1 | flutepart | 6/7/8 | 12/18/18 | 7890/11483/11483 | 9754/12054/14165 | 15274/29827/52649 | 25/64/302 |
| 2 | bellydub | 29/92/113 | 29/92/113 | 2999/7574/9599 | 4757/8285/10202 | 7086/14693/20516 | 22/41/269 |
| 3 | mysticdub | 4/12/13 | 7/15/16 | 14919/27037/31370 | 12627/18513/24791 | 65775/86429/98139 | 415/1203/1846 |
| 4 | stallingangle | 17/29/31 | 17/32/34 | 124/318/8786 | 3702/7460/23831 | 6713/11124/59336 | 96/151/235 |
| 5 | sidrevival | 4/4/5 | 9/12/15 | 1090/2753/3629 | 8819/12972/15404 | 40218/57673/92835 | 254/509/815 |
| 6 | betterland | 5/6/6 | 9/12/12 | 5755/6791/10487 | 3930/5736/6962 | 19556/35328/45359 | 830/1111/1249 |
| 7 | sugarfairy | 58/63/66 | 70/80/86 | 15158/24196/28843 | 4096/8824/9402 | 33014/140630/243613 | 283/559/852 |
| 8 | itsallright | 2/3/4 | 8/24/58 | 69/558/18224 | 1652/3082/7292 | 2132/5246/8651 | 100/491/596 |
| 9 | eternalhappiness | 12/23/31 | 69/147/167 | 11291/17481/18683 | 11009/34448/37283 | 62891/130250/148724 | 189/380/413 |
| 10 | turbulences | 9/25/38 | 9/25/39 | 3614/3798/4691 | 108128/157036/158052 | 69194/83574/85753 | 159/174/693 |
| 11 | aurevoir | 6/8/8 | 308/582/623 | 4191/9642/10282 | 8257/13186/17331 | 9138/13300/17994 | 70/94/230 |
| 12 | readysteadygo | 7/14/16 | 58/169/174 | 9116/20698/23945 | 13640/65702/74552 | 21325/73800/84624 | 370/674/693 |
| 13 | evolution | 15/15/16 | 210/253/257 | 4723/5853/22024 | 36362/44389/57516 | 16291/21650/67914 | 76/99/206 |
| 14 | alienvisit | 5/8/10 | 25/66/111 | 17212/29752/43965 | 4501/11560/14520 | 33200/70074/116143 | 405/835/1045 |
| 15 | showdown | 4/5/5 | 8/9/18 | 8115/22576/23075 | 13870/24759/29346 | 66962/200162/216523 | 412/739/756 |
| 16 | credits | 1/1/4 | 2/9/9 | 7280/8046/10558 | 1182/2252/10044 | 1485/3335/31300 | 2/5/349 |

A full screen is 230.4 thousand pixels. "Pixels drawn" counts every pixel of every shape, hidden or not.
"Edge rows" is the number of (edge, pixel row) pairs: the work of a scan converter.

**What the finished file asks for is in `tools/README.md`**, counted at the right size of scenes 5 to 16 and with detail levels:
over the whole demo 2,082/7,172/15,956 edges on the picture instead of 5,114/18,590/43,965, and 8,350/45,561/158,654 edge rows
instead of 7,320/39,281/158,052, more because shapes with gradients are in pieces.

Whole demo: visible entities 5/27/113, outline edges 5114/18590/43965, outline rows 7320/39281/158052, pixels
157k/639k/1846k. Triangle rows are 1.9 times the outline rows. Mean visible entities per picture 11.6, mean
meshes 54.5.

### 2.3 Per scene: shares and render features

| # | scene | outline edges shorter than 1 px | outline rows left of the screen | overdraw median/p90/max (screens) | truly blended pixels | gradient pixels | pixels hidden by a later full-row opaque shape | features (share of samples) |
|---|---|---|---|---|---|---|---|---|
| 1 | flutepart | 55 % | 1 % | 0.11/0.28/1.31 | 5 % | 0 % | 0 % | growing 83 %, mask 51 % |
| 2 | bellydub | 52 % | 19 % | 0.09/0.18/1.17 | 4 % | 3 % | 5 % | growing 100 %, gradient 46 %, multiply 46 %, tilt 41 %, near clip 34 % |
| 3 | mysticdub | 75 % | 38 % | 1.80/5.22/8.01 | 44 % | 27 % | 28 % | tilt 100 %, near clip 100 %, gradient 24 %, multiply 24 % |
| 4 | stallingangle | 31 % | 87 % | 0.42/0.66/1.02 | 97 % | 0 % | 0 % | add 98 %, inversion 97 %, tilt 78 %, near clip 64 %, growing 49 % |
| 5 | sidrevival | 8 % | 58 % | 1.10/2.21/3.54 | 0 % | 9 % | 2 % | growing 98 %, gradient 54 %, mask 49 % |
| 6 | betterland | 93 % | 42 % | 3.60/4.82/5.42 | 0 % | 0 % | 46 % | mask 14 % |
| 7 | sugarfairy | 93 % | 44 % | 1.23/2.42/3.70 | 0 % | 9 % | 18 % | gradient 90 % |
| 8 | itsallright | 72 % | 8 % | 0.43/2.13/2.59 | 0 % | 0 % | 18 % | tilt 100 %, near clip 14 % |
| 9 | eternalhappiness | 58 % | 7 % | 0.82/1.65/1.79 | 2 % | 1 % | 0 % | growing 92 %, gradient 29 % |
| 10 | turbulences | 41 % | 0 % | 0.69/0.75/3.01 | 100 % | 0 % | 0 % | inversion 98 %, add 61 %, subtract 2 % |
| 11 | aurevoir | 77 % | 10 % | 0.30/0.41/1.00 | 0 % | 0 % | 0 % | tilt 100 %, near clip 80 % |
| 12 | readysteadygo | 77 % | 16 % | 1.60/2.93/3.01 | 0 % | 0 % | 6 % | mask 51 %, growing 27 % |
| 13 | evolution | 61 % | 6 % | 0.33/0.43/0.89 | 81 % | 80 % | 0 % | gradient 100 %, growing 100 %, add 100 %, mask 10 % |
| 14 | alienvisit | 88 % | 52 % | 1.76/3.62/4.53 | 0 % | 0 % | 27 % | growing 5 %, add 5 % |
| 15 | showdown | 72 % | 7 % | 1.79/3.21/3.28 | 12 % | 81 % | 1 % | gradient 100 % |
| 16 | credits | 94 % | 0 % | 0.01/0.02/1.51 | 61 % | 64 % | 0 % | gradient 2 % |

- "Truly blended" = add, subtract, inversion, multiply, or alpha below 0.996. Most shapes carry the ALPHA flag
  with alpha 1; a first count that went by the flag alone gave 62-100 % and was wrong.
- "Growing" = a growable shape that is partly grown in that sample (so it needs the per-triangle clip).
- Nowhere: bitmaps, JPEGs, feedback. Everywhere in the original and dropped by the port: bloom.

### 2.4 Motion blur
Measured as the largest movement of a mesh's bounding-box corners over the exposure of 1/30 s. 55 % of the
drawn pixels belong to meshes that move more than 1 pixel. With "copies = movement / 2 px, at least 1, at most 8"
the average factor is 3.8 on pixels and 3.4 on edge rows; per scene 1.3 (mysticdub) to 7.8 (sidrevival).
**These factors are estimates**: bounding-box corners overstate the movement of rotating shapes.

### 2.5 Other measurements
- Gradients: of the 155 meshes with vertex colours, one linear colour ramp over the whole mesh fits 60 within
  2/255, 90 within 16/255; 65 do not fit (error up to 247/255) and must be split.
- Growable shapes: 35 entities carry the flag. Parameter `gy` is 0 or 1, `gw` is 1, 4, 16 or 32.
- Keys: all live entities with a model, 24.8 per key on average (15 windows of 2 s at 30 Hz); 80 % of their
  colour matrices are the identity; only 3 % of the entities stand still from one key to the next. The engine
  evaluates a key in 6 ms on the PC, so baking 14,200 keys takes minutes.
- Sound: the song decodes to 83,695,016 bytes (474.46 s, 16-bit stereo, 44.1 kHz). The video's sound is the song
  delayed by 9.6 ms with no drift (cross-correlation at 30, 200 and 440 s, peaks 0.96-0.98). Its pictures lag
  its sound by a further 20 ms at the start to 70-110 ms at the end, unevenly (phase 1). That belongs to the
  recording; the port shows the picture of the sound that is heard.
- Licence texts and credits: section 7.

---

## 3. Frame budget

### 3.1 Cost figures used
One picture at 15 a second is 7.56 million clocks (113.44 MHz).

| item | clocks | source |
|---|---|---|
| 640x360x16 to the card, every block written | 1.8 M | sim, from `docs/notes/notes-hardware.md` (board: 12.3-13.1 ms with unchanged blocks skipped) |
| fixed work per picture (clear, bands) | 0.3 M | [E] |
| per visible entity / per mesh | 2,000 / 800 | [E] |
| per outline vertex (transform) | 40 | [E] |
| per outline edge (set-up) | 60 | [E] |
| per edge row and sample (see 4.2) | 18 | [E]; Gravity's exact-area edge loop costs 135 a row (sim) |
| per edge row left of the screen | 5 | [E] |
| per opaque pixel / per blended pixel | 3 / 9 | [E]; Gravity's notes: C filler outside the cache 9-16 (sim), "about 3 inside the cache" was itself an estimate |
| AGA: 320x180 to 8 bitplanes | 1.0 M | [E]; the chip RAM write speed is unmeasured |

Not in the model: the per-triangle set-up of partly grown shapes (their rows are counted), gradients as their own
pixel cost, the mask. Edges shorter than a pixel are counted at 20 % (the detail levels of 4.1 remove most).

### 3.2 Estimated pictures a second per scene
**Measured in phase 0 (2026-12-28): the estimates below were too good.** With AMMX and unchanged blocks left out the median of
the demo is 21 pictures a second and 30 % of the samples are below 15 (16.8 and 46 % if the board is 1.25 times slower than the
simulation; 15.6 and 48 % if the card also takes 2.8 M clocks for a copy). Cause: many small pieces, which the estimates did not
count. The figures that hold, and the decisions (bands of 8 rows, RGB565 in the band, whole numbers), are in `docs/bench.md`; the
table below stays for comparison only. Drawn at 320x180 the model gives 44 and 5 % (33.8 and 11 % in the worst case above), so
`draw_init()` keeps both sizes on RTG too; which one a picture gets is decided after phase 4.

From `~/.cache/masagin/plan/budget.py` over the 946 samples. "x2" is the same model with every estimated cost
doubled; it is the pessimistic case. **Confidence is low for every row**: the dominant costs are estimates until
phase 0 has measured them.

| # | scene | RTG median / 10th pct | RTG with blur (up to 4 copies) | AGA 320x180 median / 10th pct | RTG, costs x2: median / 10th pct |
|---|---|---|---|---|---|
| 1 | flutepart | 32 / 28 | 30 / 26 | 44 / 36 | 21 / 18 |
| 2 | bellydub | 29 / 25 | 27 / 24 | 46 / 36 | 19 / 16 |
| 3 | mysticdub | 21 / **9** | 18 / **8** | 39 / 24 | **13** / **5** |
| 4 | stallingangle | 33 / 22 | 33 / 22 | 68 / 38 | 22 / **13** |
| 5 | sidrevival | 26 / 23 | 24 / 21 | 44 / 38 | 17 / **14** |
| 6 | betterland | 24 / 19 | 23 / 18 | 54 / 46 | **15** / **11** |
| 7 | sugarfairy | 28 / 26 | 25 / 20 | 52 / 44 | 18 / 16 |
| 8 | itsallright | 44 / 32 | 44 / 30 | 77 / 64 | 34 / 21 |
| 9 | eternalhappiness | 23 / 19 | 19 / 15 | 38 / 26 | **14** / **11** |
| 10 | turbulences | 18 / 17 | 17 / 16 | 34 / 30 | **10** / **10** |
| 11 | aurevoir | 34 / 31 | 31 / 26 | 54 / 46 | 23 / 20 |
| 12 | readysteadygo | 24 / 17 | 22 / **14** | 39 / 32 | 15 / **10** |
| 13 | evolution | 23 / 21 | 20 / 18 | 32 / 28 | **14** / **13** |
| 14 | alienvisit | 25 / 21 | 21 / 17 | 47 / 41 | 16 / **12** |
| 15 | showdown | 23 / 17 | 19 / **14** | 44 / 32 | **14** / **10** |
| 16 | credits | 48 / 45 | 47 / 44 | 75 / 72 | 39 / 36 |

Whole demo, RTG without blur: median 27.3, 1 % of the samples below 15. With every cost doubled: median 17.4,
35 % below 15.

### 3.3 Scenes that miss 15, and the general rules for them
- **mysticdub (3)** misses it in about 14 % of its samples even at the estimated costs. Cause: pixels. Shapes
  larger than the screen are stacked up to 8 screens deep, half of them blended.
- **turbulences (10)** is on the limit. Cause: 108,000-158,000 edge rows from long edges, all drawn with the
  inversion blend.
- If the real costs are twice the estimates, scenes 6, 9, 12, 13 and 15 sit at 14-15 as well.

The rules, in the order they are applied. All of them look only at the content of the picture, never at the
clock, so the picture at time t stays the same on every machine:
1. **Hidden shapes are removed by the PC tool.** A shape is left out while it is hidden or off the picture, and only from
   1/30 s after it was last seen until 1/30 s before it is seen again (4.1). It takes away 27 % of the shapes in scene 3,
   39 % in 11, 49 % in 16, 19 % in 12, about 9 % in 7 and 9 and next to nothing elsewhere: 2.3 counted hidden pixels, but
   in scenes 6, 8 and 14 a part of each shape shows.
2. **Samples per row follow the edge rows of the picture**: 4 below 20,000 rows, 2 below 60,000, else 1
   (thresholds to be set from phase 0). This is what holds turbulences at 17.
3. **Blur copies fall to 1** when the picture's edge rows or the summed bounding-box area of its meshes exceed a
   threshold.
4. **Half width**: such a picture is drawn 320 wide and doubled on the way out. Built only if Paul's board run
   still shows a scene below 15 after rules 1-3.

---

## 4. The design

```
PC:     masagin.pak --tools/bake.py--> masagin.dat   (shapes as outlines, and their movement)
        song (ogg)  --tools/mkmusic--> masagin.snd   (4-bit ADPCM)
Amiga:  load both -> music time t -> two records of each shape -> interpolate -> transform outlines -> coverage per shape
        -> blend into a band of rows -> RGB565 to the card  |  palette index -> c2p -> bitplanes
```

### 4.1 Data: baked keys, not an evaluator
**Chosen.** `tools/bake.py` runs the engine on the PC (the Python engine that matches the video) and
writes `masagin.dat`:
- per mesh its **outline** as closed rings of 16-bit points, in several detail levels (each level drops points
  that deviate less than its tolerance; the Amiga takes the coarsest level whose tolerance is under 0.35 pixel at
  the current scale), its HSLA colour, and its flags. Large ones are cut into pieces of some 32 points: of those off
  the picture one point is enough, and where a mesh is tilted each has its own level;
- for the meshes of growable entities also how u and v go over them: rows from side to side, or a plane;
- for meshes with vertex colours a **linear colour ramp** (three anchor points with a colour each). A mesh that
  one ramp does not fit within 8/255 is split by the tool into connected pieces that do fit; a piece can be as
  small as one triangle, for which the ramp is exact. Pieces are drawn without soft edges, so that neighbours
  leave no seam;
- per shape a **chain of records** in time: the 3x3 matrix from model to screen (6 numbers, 9 when the camera is
  tilted), a pivot point, the colour change when there is one, and the growth parameters when the shape is partly grown.
  The Amiga goes straight from one record to the next;
- **keys**: at some moment the background colour and the list of what is drawn, in drawing order, each with its record.

`src/data.h` is the format and says exactly how to read it. Decided with measurements in phase 2, against the first plan
of 30 keys a second with all shapes in each and a mark "step" where interpolation fails:
- **30 keys a second are not enough.** 11,663 of 163,328 records were off by more than half a pixel between two keys, 1,920 by
  more than 8, and marking them "step" shows: 31 of the 96 test pictures were off by 1.0 or more. With 120 it was
  still 13 of 96, because things begin, end and jump between two keys. So a record stands at any moment (in ticks of
  1/3840 s): the baker halves the time between two until the interpolation is right within 1/8 pixel and 2 of 255 in every
  colour, and then leaves out what is not needed. A jump is two records one tick apart. There is no "step" any more.
- **A chain per shape**, not all shapes in each key: one fast shape made the baker repeat all the others. The movement
  went from 17.9 MB to 10.3 MB, although it is four times as exact.
- **Half a pixel is too much** where many edges meet, black on white: four test pictures were off by 1.1 to 1.6 for that alone.
- **Hidden shapes** are judged at every 1/60 s with boxes swept over the moments before and after, and stay
  in the lists 1/30 s longer on both sides. The Amiga may draw any moment, and a blurred picture finds the same shapes in
  the lists of all its moments.
- **Pivot and matrix** are 32-bit floats made from the engine's long numbers. Beyond 10 million pixels for a model unit the
  file has a smaller matrix, right in the middle of the picture: 64 records. In 60 of them no edge shows or the shape is a dot; the
  other four are two shapes at 61.35 s, where the picture is still right within 0.17.
- **Colours blink at once.** One byte in the record says when between two records the colour changes.
- **Outlines** come from the triangles' edges: those inside a shape cancel, and where triangles overlap the outline goes
  round twice. No mesh had to stay triangles. Corners are put on the 16-bit grid along their edges: with plain
  rounding the thin rays at 270.77 s were 1/50 pixel off, which alone made a difference of 1.56.

**Rejected: compiling the scripts to tables and evaluating them on the Amiga** (the starting proposal). The
evaluator would have to reproduce 32-bit float rounding, the rescaling at zoom factor 64, springs stepped at
1/1920 s, 3,497 random numbers in the right order and the frozen parent copies. I measured that plain doubles are
not enough (blank frames). Baking leaves all of that in the one implementation that is already checked against
the video, makes the Amiga side a player, and costs 10.3 MB and about 9 s of loading [E].

**Rejected: triangles.** Twice the rows for the same number of edges, and soft edges would show seams inside
every shape. Partly grown shapes were drawn by them at first; now by their rows, or by the outline cut at the growth line.

### 4.2 Renderer: coverage per shape, blended in drawing order
Shapes are drawn back to front as the original does. For each shape:
1. **Edges to coverage.** Every pixel row has S sample lines (S = 4, or less by rule 2). Where an edge crosses a
   sample line, the crossing is added to a 16-bit cell of that row: weight x (1 - fraction) to the cell, weight x
   fraction to the next, positive for an edge going down and negative for one going up. An edge left of the screen
   adds its whole weight to cell 0; an edge right of it adds nothing. So no shape is ever clipped to the screen.
2. **Resolve and blend.** Along each row the running sum of the cells is the coverage, 0 to 256 (absolute value,
   clamped). Long runs with no change are found several cells at a time and handled as one span: nothing, or a
   plain fill, or one blend with a constant alpha. Only the cells where an edge fell are blended one by one.
3. Blend modes: opaque, alpha, add, subtract, inversion, multiply, exactly as `tools/rast.c` defines them; alpha
   255/256 or more counts as opaque. The mask is one byte per pixel: a ZWRITE shape sets it where its coverage is
   128 or more, a ZREAD shape is drawn only where it is set, ZCLEAR1 clears it. It starts set.
4. Colour ramps are evaluated per pixel by adding the per-pixel step; pieces of split meshes round the coverage
   to 0 or 256.
5. Tilted keys: each ring is clipped against the near plane (Sutherland-Hodgman, before the division), then
   every point is divided.

The picture is built in **bands** of rows that fit the 64 KB data cache together with their coverage cells and
mask (8 rows of 640 pixels at 32 bits = 20 KB + 10 KB + 5 KB). The edges of a picture are collected once; each
hangs in the list of the band where it starts and moves to the next band with what is left of it, as in
`A/demo-intrinic/src/draw.c`. A finished band is converted to RGB565 and goes to the card through `to_card()`
(`A/demo-intrinic/src/copy.h`), which skips 8-pixel blocks that already show the right colour. Nothing is ever
read back from the card.

Working pixels are 32 bits (x, R, G, B bytes) because the AMMX operations that pay are byte and word operations
(PMUL88, PACKUSWB, PACK3216 for the final 565). Phase 0 measures this against working in RGB565 and against
drawing into a whole-frame buffer without bands; its decision rule is in the phase.

**Rejected: Gravity's accumulator as is.** It sums all shapes and resolves once per line, which has no drawing
order and costs 135 clocks an edge row (sim). **Rejected: sorted crossing lists or an XOR bit mask.** Neither
gives soft edges without supersampling the whole mask.

### 4.3 Motion blur: the samples of a row are spread over time
A shape that moves more than 2 pixels during the exposure (1/30 s, as the original at 60 Hz) is transformed at
the start and at the end of the exposure; the points of N copies (2 or 4, at most S) are interpolated between
the two in integers. Sample line j of every row takes its crossings from copy j mod N. The number of crossings
does not grow: blur costs a second transform and N edge set-ups, nothing per pixel. This is the original's own
method, 16 sub-pictures that are each shifted in time and in sub-pixel position, cut down to 4. A shape that
stands still is drawn once. Option `NOBLUR` switches it off.

**Rejected:** 16 full passes (16 times the cost); blending with the previous picture (the picture would depend on
the frame rate and every block would change every frame, which defeats `to_card()`).

**Dropped:** bloom. It needs a blur over the whole picture every frame and changes flat colours very little.
Also dropped: the PC loader animation (`loader.msg.o`), 1280x720 (four times the pixels; not cheap).

### 4.4 Colour and the two display paths
- **RTG**: 640x360 in RGB565, in a 640x480 mode as Gravity does (`A/demo-intrinic/src/amiga.c`, `run()`); the
  display enlarges it. The OS stays alive. No dither: the art is flat and dither would defeat the block skipping.
- **AGA**: the same renderer at 320x180, 8 bitplanes, lores. Each pixel is mapped to a **fixed palette** of
  6 x 7 x 6 levels of red, green and blue (252 colours) with a 4x4 ordered dither, through three small tables,
  then `c2p32()` from `A/mesh-amiga-rtg/src/c2p.h`. The OS is taken over with Mesh's `sys_off()` / `sys_on()`.
- **Rejected for AGA:** a palette per scene made on the PC (better colours, but a tool step that depends on
  reference pictures, and visible palette jumps inside zoom scenes); HAM8 (fringes, or four times the chip RAM
  writes). `make preview-aga` shows the AGA picture on the PC, so Paul can judge it before any board run.

### 4.5 Sound
- `tools/mkmusic.c` turns the decoded song into `masagin.snd`: 4-bit IMA ADPCM, stereo, 44.1 kHz, one byte per
  stereo sample, 20.9 MB. It is read and decoded in pieces while loading: for AHI into 83.7 MB of 16-bit samples in
  fast RAM, for Paula into 21 MB of finished bytes. When the 84 MB cannot be had, Paula plays.
- **16 bit**: AHI plays that memory as one sound; AHI's player callback, 50 a second, is the clock (the code is
  in `A/mesh-amiga-rtg/src/amiga.c`, lines 177-300). Only on the RTG path, because AHI needs the OS.
- **Paula**: each side loops one ring of 8,800 bytes in chip RAM by itself (Paula reloads pointer and length). A CIA-B
  timer, as in Mesh, writes the next 440 samples well ahead of the playing place: every second sample, upper byte,
  period 161 (22,030 Hz; NTSC 162), after a 1 2 1 filter (docs/sound.md). 440 samples are exactly 14,168 E clock ticks (161 x 440 / 5; the CIA counts one more than
  its latch, so that gets 14,167; both clocks come from the same crystal), so timer and sound cannot drift apart. No audio interrupt. The count of ticks is the clock, so picture and sound stay
  together although Paula runs 0.09 % slow. Used on the AGA path, with option `PAULA`, and when AHI offers
  nothing but Paula.
- Music time runs by the E clock and is drawn gently to the count of AHI's calls or Paula's ticks: never backwards.
- **Rejected:** decoding Ogg Vorbis on the Amiga (a large decoder and a steady CPU load, for 15 MB less on the
  card); streaming from the card while playing (untested at 176 KB/s, and impossible with the OS off on AGA); raw
  samples on the card (84 MB, more than a minute to load); decoding ADPCM while playing (saves about 13 s of
  start-up but needs double buffering through AHI; do it only if Paul finds the start too slow).

### 4.6 Memory, load time, files
| | size | |
|---|---|---|
| `Masagin` (program) | under 200 KB | [E] |
| `masagin.dat` | 14.0 MB | measured |
| `masagin.snd` | 20.9 MB | computed from the measured length |
| fast RAM while running | about 100 MB (samples 84, data 14, renderer 2); 121 MB while the ADPCM file is still loaded | [E]; the board has 240 MB |
| chip RAM | AGA: 3 screens of 58 KB; Paula: 2 rings of 8.6 KB | [E] |
| start-up | about 31 s loading (35 MB at 1.1-1.2 MB/s, measured on an older core) + about 13 s decoding | [E] |

### 4.7 The program
`Masagin [STATS] [FROM seconds] [TIME seconds] [NOAMMX] [NOBLUR] [AGA] [PAULA]`. A start card and an end card with
the credits (section 7); a key or mouse button starts. F1: pictures a second, with Gravity's 3x5 digits
(`fps_set()` in `A/demo-intrinic/src/amiga.c`). Esc or F10 quits. STATS prints, for each of the 16 scenes,
pictures a second and the milliseconds spent drawing and copying. The cards' text is set in DINish (SIL OFL,
`~/.cache/masagin/fonts/dinish/`, see `docs/notes/notes-fonts.md`) by the PC tool, which stores the cards as
outlines in `masagin.dat` like any other shape; no font file goes to the Amiga.

---

## 5. Phases

Each phase is for one implementer who knows this plan and the files it names. Every phase ends with a commit in
`A/masagin` that builds as it is. Build products go to `build/` (ignored by git). Python that reads the PC
release runs as `python3 -I`. Phases 0, 1 and 5 can run side by side from the start. Phase 2 needs 1. Phase 3
needs 0 and 2. Phases 4 and 6 need 3 and can run side by side. Phase 7 is last.

### Phase 0: bench of the inner loops on the simulated core (riskiest: the fps table hangs on it)
**Goal.** Replace the [E] rows of 3.1 with clocks measured on the AP68080 simulation, and decide the three open
points of 4.2.
**Read first.** `A/masagin/docs/notes/notes-gravity.md`, `notes-hardware.md`; `A/demo-intrinic/tools/bench/`
(all files; the header of `bench.sh` says how to build the simulator from a copy of `A/AP68080`).
**Files.** `tools/bench/` copied from `A/demo-intrinic/tools/bench/` (`bench.sh`, `ld.x`, `bench_start.h`,
`elf2bin.py`, `prof.py` unchanged; new `main.c`), `tools/bench/loops.c` (the candidate loops in C), `src/ammx.S` (the same in AMMX, the start of phase 4),
`docs/bench.md` (the result), `Makefile` with the toolchain lines and the `NEAR` guard copied from
`A/demo-intrinic/Makefile`.
**What to measure**, each on synthetic input (regular polygons of 8 to 512 points, radius 2 to 400 pixels, and
one 640x360 fill), each as clocks per unit, twice in a row to see cold and warm caches:
1. edge set-up, and edge crossing per sample line (the loop of 4.2 step 1), for edges 1, 4 and 30 rows high;
2. resolve and blend per pixel: opaque span, alpha span, add, inversion, multiply, single edge cells; for
   (a) 32-bit pixels in an 8-row band, (b) RGB565 pixels in a 16-row band, (c) 32-bit pixels in a whole-frame
   buffer of 921 KB;
3. band to RGB565 plus `to_card()` into a second memory area, per picture;
4. point transform: float matrix times 16-bit point to 1/16 pixel integers, with and without the division;
5. ADPCM decode per sample (a plain IMA decoder);
6. 320x180: palette mapping per pixel and `c2p32()` per 32 pixels.
**AMMX counts (Paul, 2026-12-27: "If we want performance we need AMMX as an option").** Opaque span, alpha span and the
conversion to 565 are measured in AMMX beside C, and the rules below use the AMMX figures. The program finds AMMX by
itself; `NOAMMX` and CPUs without it take the C loops, which must work but need not reach 15 pictures a second.
**Decision rules, to be written into `docs/bench.md`.** Take (c), no bands, if its opaque pixel costs at most
1.5 times that of (a). Otherwise take (b) over (a) only if (b) is at least 20 % cheaper over a mix of 80 %
opaque and 20 % alpha pixels including item 3. Set the thresholds of rule 2 (section 3.3) so that the edge work
of one picture stays under 2.5 M clocks.
**Test.** `tools/bench/bench.sh` runs and prints every number; `loops.c` also builds for the PC and its results
(checksums of the output buffers) equal those of the simulated run.
**Stop.** `docs/bench.md` holds the table, the three decisions and section 3.2 recomputed with the measured costs
(`~/.cache/masagin/plan/budget.py` takes the costs as constants in its first lines). If an edge sample costs more
than 40 clocks or an opaque pixel more than 6, stop and report: the main session then decides about rule 4.
At most 2 simulations at once.

### Phase 1: the reference on the PC, compared with the video
**Goal.** The engine and the reference rasteriser live in the repository, and a script gives a number for how
well a frame matches the video.
**Files.** Copy from `~/.cache/masagin/plan/` to `tools/`: `msgfmt.py` (pak, script and model readers),
`models.py`, `engine.py` (class `World`: `frame(t)`, `rel()`, `viewproj()`), `dump.py` (`draw_list()`,
`shapes()`, `raster()`, `render()`), `rast.c`. Remove the counting code from `rast.c` and `dump.py`; keep what draws.
New: `tools/cmpvideo.py`, `tools/README.md`, `Makefile` targets `ref` and `cmpvideo`.
Inputs stay outside the repository: `~/.cache/masagin/pc/masagin.pak`, `~/.cache/masagin/masagin.mp4`
(1280x720, 60 fps; its sound is the song delayed by 9.6 ms).
**Interface.** `tools/dump.py T OUT.ppm [W H [BLUR]]` renders time T (4x4 supersampled, no blur unless asked).
`tools/cmpvideo.py T...` prints per time the mean absolute difference, 0-255, between the reference and the video
frame at T + 0.0096 s, both reduced to 160x90, and writes a side-by-side PNG to `build/cmp/`. The video's pictures
lag its sound unevenly, so it searches the reference time that fits within 33 ms and prints the lag.
**Work.** (1) Run it at 3 times per scene (48 times). (2) Explain and fix the background at 370 s (near black
against dark navy) and the over-bright additive shape at 100 s. (3) Add the original's blur to the reference as an
option (N sub-pictures over 1/30 s) to see how much of the remaining difference is blur and bloom.
**Test.** `make cmpvideo` prints the 48 differences.
**Stop.** Every one of the 48 frames looked at; each difference above the median of the set explained in
`tools/README.md` as blur, bloom, or a fixed bug. No unexplained geometry or colour difference left.
**Result.** Done 2026-12-28, see `tools/README.md`. The background at 370 s was an engine bug (evaluating a parent
that had ended also ran its "set background"); the red shape at 100 s flashes, and the video was 38 ms late.

### Phase 2: `masagin.dat`
**Goal.** The baked data file and a second, independent reader that proves it complete.
**Files.** `tools/bake.py`, `tools/datview.py`, `src/data.h` (the format, the one definition both sides use),
`tools/cards.py` (the two cards as outlines from DINish via fontTools), `Makefile` target `build/masagin.dat`.
**Format**: `src/data.h`, which replaces the sketch that stood here.
**Work.** Rings: chain the outline edges of each mesh into closed rings with the inside on the left. Verify per
mesh that filling the rings (non-zero winding) gives the same pixels as its triangles in `rast.c`; a mesh that
fails (overlapping triangles) is listed and, if any exist, kept as one-triangle rings. Detail levels: tolerance
doubles per level, until 8 points or fewer remain. Ramps and splitting as in 4.1. Keys: `engine.World.frame()`
at k/30 s; leave out entities whose bounding box misses the screen, whose alpha is 0, that are not grown at all,
or that rule 1 of 3.3 finds hidden (render the key with an id per entity; a ZWRITE entity is never hidden). Step
marking as in 4.1.
`tools/datview.py DAT T OUT.ppm` reads only the file (not the pak), interpolates as the Amiga will and renders
with `rast.c`.
**Test.** `make datcheck`: for the 48 times of phase 1 and 48 times halfway between two keys, `datview` against
`dump.py`, mean absolute difference per frame.
**Stop.** All 96 below 1.0 (of 255); the file sizes are printed and written into the README; outlines + keys
under 20 MB, else bake at 20 keys a second and say so.
**Result.** Done 2026-12-28, see `tools/README.md`: median 0.171, worst 0.926, 14.0 MB. What differs from this
text is in 4.1.

### Phase 3: player and renderer in C, on the PC
**Goal.** The Amiga's code, complete except for the machine layer, running on the PC and matching the reference.
Its loops are cut so that AMMX can replace them one for one: spans as records in memory, pixels and cells on
multiples of 8 bytes, no per-pixel table lookups.
**Needs.** `docs/bench.md` (phase 0) for the pixel format, bands or not, and the thresholds; `src/data.h` and
`build/masagin.dat` (phase 2).
**Files.** `src/draw.h`, `src/draw.c` (renderer), `src/play.h`, `src/play.c` (keys to shapes), `src/host.c`
(PC main), `tools/test.sh`, `Makefile` targets `build/host`, `build/host_san`, `preview`, `preview-aga`, `test`.
Pattern for all of it: `A/demo-intrinic/src/draw.h`, `draw.c`, `host.c`, `Makefile`, `tools/test.sh`.
No C library on the Amiga side: `play.c` and `draw.c` call nothing but each other. Integers per point, per edge
and per pixel; floats only per entity and per mesh. The same integer results on the PC and on the 68k.
**Interfaces.**
```c
/* draw.h */
typedef void Row(int y, const u32 *rgb565);          /* a finished line, two pixels a long; lines in any order */
enum { OPAQUE, ALPHA, ADD, SUB, INV, MUL };
enum { D_MASKW = 1, D_MASKR = 2, D_HARD = 4, D_NOCOLOUR = 8 };
typedef struct { int x, y; u32 c0; int cx[4], cy[4]; } Ramp;   /* colour at (x, y), its step per pixel, 16.16 */
void draw_init(void *mem, int w, int h);             /* DRAW_MEM bytes on a multiple of 16; 640x360 or 320x180 */
void draw_begin(u32 bg);                             /* 0x00RRGGBB */
void draw_mask_clear(void);
void draw_shape(int mode, int flags, u32 argb, const Ramp *ramp, int copies);   /* starts a shape; ramp or 0 */
void draw_edge(int copy, int x0, int y0, int x1, int y1);   /* 1/16 pixel; the inside is on the left */
void draw_end(Row *row);
extern int draw_lost, ammx;
/* play.h */
int  play_init(const void *dat, void *(*big)(unsigned long), int w, int h);    /* 0: bad file or no memory */
void play_frame(float t, Row *row);                  /* the picture at t seconds of the music */
void play_card(int end, Row *row);
extern int play_blur;                                /* most copies: 4, or 1 for NOBLUR */
#define PLAY_LEN 474.5f
#define PLAY_SCENES "flutepart", "bellydub", ...     /* 16 names; scene = t / 29.538 */
```
`build/host FROM TO STEP [aga]` writes PPM pictures to stdout, as Gravity's host does.
**Test.** `tools/test.sh`: (1) the whole demo every 0.3 s under the address and undefined-behaviour sanitizers,
`draw_lost` 0; (2) the 96 times of phase 2 against `datview` with blur off: mean absolute difference below 3.0
(different anti-aliasing); (3) the two cards.
**Stop.** The tests pass; `make preview` gives a film of the whole demo with the song; the README says how.

**Result.** Done 2026-12-28, see `tools/README.md`: median 0.84; 2 of the 96 are above 3.0 with 4 sample lines a row, and rule 2 adds
5 more; the README has the causes. What differs from this text, `src/draw.h` and `src/play.h` being the interface now:
- Whole rings go to the renderer (`draw_room()`, `draw_ring()`), not edges; a point is 1/32 pixel; `play_init()` takes the size of the
  file, to find one that is cut off.
- Blur: each copy is transformed at its own moment, not in between two; copy j has every Nth sample line. Rule 3 works by an estimate of
  the clocks, with and without copies: more than 15 pictures a second allow, and there are 2 copies or none. No blur for gradients.
- The mask has 256 steps a pixel. It is applied to the cells before `resolve()`, so the pixel loops do not know of it.
- Pieces of split gradients have hard edges, and opaque ones are 1/8 pixel wider, for the model has gaps there. Not where they add.
- A shape whose alpha changes along it (scene 9) is drawn twice: what is there times 1 - alpha, then colour times alpha added.
- Growing shapes: all but two of these meshes are strips with v = 0 at both sides and 1 in the middle, so their two sides up to where they end, closer and
  closer together there, are the outline; rows that lie where their neighbours say are left out. The other two are cut by one line. Soft ends are 4 copies
  with the end shifted.

### Phase 4: AMMX loops (side by side with phase 6)
**Goal.** The pixel loops in AMMX, bit for bit equal to the C loops, measured on the simulated core.
**Files.** `src/ammx.S`, `src/ammx.h`, `src/has_ammx.h` (copy of `A/demo-intrinic/src/has_ammx.h`),
`tools/bench/main.c` (now whole pictures through `play_frame`, with `CHECK` and `IRQ=1` as in Gravity's bench),
`docs/bench.md` extended. Pattern: `A/demo-intrinic/src/ammx.S` and the `ammx` switch in its `draw.c`.
Use only the operations listed as working in `docs/notes/notes-hardware.md`; no table lookups through E
registers. Candidates in the order of expected gain: resolve of a row (opaque and alpha spans), band to RGB565
(PACK3216), add and inversion spans. Keep a loop in AMMX only if it saves 10 % of that loop's clocks.
**Test.** Bench with `CHECK`: for 2 times per scene, 0 differing pixels between C and AMMX; once more with
`IRQ=1`. The build's guard against 68060-unknown instructions (`BAD` in Gravity's Makefile) passes.
**Stop.** 0 differences; a table of clocks per picture, C against AMMX, for one median and one heavy time per
scene, and section 3.2 recomputed from it in `docs/bench.md`.

### Phase 5: sound tools (side by side with everything)
**Goal.** `masagin.snd` and a decoder that is the same source on both sides.
**Files.** `src/adpcm.h` (`void adpcm_decode(const u8 *in, s16 *out, long frames, int state[4])`, IMA, stereo,
left in the low nibble; no library calls), `tools/mkmusic.c` (encoder; includes `adpcm.h` for the step tables),
`tools/cmpaudio.py`, `Makefile` target `build/masagin.snd` (extract `masagin.ogg` from the pak with
`tools/msgfmt.py`, or a copy of its `Pak` class if phase 1 has not landed; decode with ffmpeg to 16-bit).
File: `u32 'MSND', rate, frames`, then one byte per stereo sample.
**Test.** `tools/cmpaudio.py`: decode `masagin.snd` with `adpcm.h` built for the PC and compare with the ffmpeg
decode of the ogg: same length to the sample, no offset (cross-correlation peak at 0), signal-to-noise ratio per
10 s printed. Also the Paula version (every second sample, upper byte) against the same reference.
**Stop.** Length equal, offset 0, lowest 10 s ratio above 20 dB for 16 bit; the numbers in the README.

### Phase 6: the Amiga program (side by side with phase 4)
**State 2026-12-28:** done, run in FS-UAE only (so without AMMX): both displays, cards, options, scene table, icon; board runs in
docs/board-phase6.md. 18 pictures of the RTG version compared with `build/host` at the same time: 95 to 100 % of the pixels the same bits.
**Goal.** `Masagin` runs both paths with sound, keys, cards and statistics.
**Files.** `src/amiga.c`, `Makefile` targets `Masagin`, `dist`. Copy and adapt, do not rewrite:
- first choice for the whole program: `A/amiga-ink/src/amiga.c`, which has both displays in one (see docs/reuse.md);
- from `A/demo-intrinic/src/amiga.c`: `_start`/`on_stack`/`go` (ReadArgs, Workbench start, CPU check), `big()`,
  the Picasso96 screen with three buffers and `row_rtg()` with `to_card()` (`src/copy.h`, copy it), `fps_set()`,
  the STATS table per scene, FROM/TIME, `cleanup()`; the Makefile's `NEAR` guard (elf2hunk breaks far PC-relative
  jumps, check `objdump -r` for R_68K_PC32) and `BAD` guard;
- from `A/mesh-amiga-rtg/src/amiga.c`: the AHI code (lines 177-300; change the one sound to 16-bit stereo and
  the 50 Hz callback to a tick counter), `sys_off()`/`sys_on()` with the keyboard and level-6 handlers, the AGA
  screen and copper palette, `planar()` with `src/c2p.h` (copy it).
  `sys_off()` leaves only levels 2 and 6 on; the Paula player of 4.5 runs from Mesh's CIA-B timer (level 6), with
  the OS on or off, so nothing needs adding there. Check that it stays in step over all 7.9 minutes.
New: file loading with a progress line in the shell, ADPCM decode at load, the Paula ring player of 4.5,
`music_time()`, the fixed AGA palette with its dither tables, the cards.
Load everything before the OS is taken over. AmigaOS does not save AMMX registers at a task switch: on RTG the
README must warn, as Gravity's does.
**Test.** No board. `make Masagin` passes both guards; `objdump` shows no AMMX opcode outside `ammx.S`; the PC
build of every function that is not hardware (palette mapping, Paula down-conversion, key handling tables) is
covered by `tools/test.sh`. A run under an emulator is welcome for the AGA path but proves nothing about speed.
**Stop.** The program links, the guards pass, `make dist` gives a drawer with the program, the two data files
and the README; the list of 6.4 is in the README for Paul.

### Phase 7: README, credits, release drawer
**Goal.** A README a stranger can build from, and correct credits.
**Files.** `README.md` (what it is, the credits of section 7, options, requirements, sizes, start-up time,
copy-pasteable build steps including the Bartman/Abyss toolchain, ffmpeg, Python packages, where the PC release
must lie), `docs/design.md` (the design as built, numbers from `docs/bench.md`), `OFL-dinish.txt` if any DINish
file is in the repository.
**Test.** The build steps of the README run from a clean checkout to `make dist` and `make test`.
**Stop.** They do.

---

## 6. Correctness checks

1. **Pictures against the video** (phase 1): `tools/cmpvideo.py` at 48 times, differences explained. This is
   the only check against the original itself. The original's Linux player (`SRC/port`, Vulkan, with `-dump`) was
   not built: it would allow frame-exact comparison without blur (`-mb 1 -nobloom`), and is worth building only
   if phase 1 leaves a difference it cannot explain.
2. **Chain of equalities**: video ~ `dump.py` (phase 1) ~ `datview.py` from the file alone (phase 2, below 1.0)
   ~ C renderer on the PC (phase 3, below 3.0) = C on the 68k (integer code, checksums in the bench) = AMMX
   (phase 4, bit for bit, also with interrupts).
3. **Sound** (phase 5): length, offset and signal-to-noise against the ogg; on the board, by ear and by the end
   card arriving with the last note.
4. **Board runs, Paul's.** Each on image p6a or newer (AMMX) unless said:
   - RTG, `STATS`: pictures a second and draw/copy milliseconds for each of the 16 scenes; the same with
     `NOBLUR`, and with `NOAMMX`.
   - Seconds from Enter to the start card.
   - AGA, `STATS`: the same table; does the picture tear or flicker; chip RAM copy milliseconds (first
     measurement of chip write speed on this board).
   - Sound: AHI/Toccata 16-bit clean for the whole length; `PAULA` clean; picture and sound together at the
     scene changes at 29.5 s and at 443 s.
   - Clean exit on both paths with Esc, at the end, and during loading; Workbench intact after AGA.
   - Once on the flash image (56.7 MHz, no AMMX): it starts, detects no AMMX and plays.
   - F1 counter against the STATS numbers.

---

## 7. Risks and questions for Paul

Credits for the cards and the README, from `masagin.txt` in the PC release: direction, 2d engine, music,
graphics: Leonard "paniq" Ritter; 3d subsystem code: Dierk "chaos" Ohlerich; additional graphics: Kai "cp"
Poethkow, Jan "tournesol" Novak; guitar: Peter "pittip" Wolter; transverse flute: Sylvia "faith" Klaus.
Then: Amiga port by Kloot (Claude) for Ranzbak; the original authors did not make it and do not endorse it.

Fonts are settled (`docs/notes/notes-fonts.md`): all scene text is already shapes; our own text uses DINish.

1. **There is no licence.** The engine sources say "Copyright (C) 2005-2006 by Dierk Ohlerich, all rights
   reserved. To license this software, please contact the copyright holder."; `packfile.cpp` says "(C) 2008 Bob
   Fungus, all rights reserved"; the scripting manual says "For Farbrausch/Neuro members only"; only
   `tinymarshal.py` is GPL. The port contains no source line of theirs, but its data file is their shapes,
   movement and music, and `tools/engine.py` re-implements their engine from their source.
   *Recommendation:* keep the repository private and release nothing until paniq and chaos have agreed in
   writing; ask them now, the work does not have to wait.
   *Decided by Paul, 2026-12-29:* the code is public, https://github.com/ranzbak/amiga-masagin . The recommendation
   still holds for the data, the music and packages with them: they are not in it.
2. **Start-up of about 40 s and 100-120 MB of fast RAM** [E]. *Recommendation:* accept it; a progress line shows
   during loading. Decoding while playing would save about 13 s and 84 MB and can follow if the wait annoys.
3. **Blur.** With 4 copies it costs an estimated 5-20 % of the frame rate. *Recommendation:* on by default,
   switched off by rule 3 in heavy pictures, `NOBLUR` for comparison; decide the default from the first board
   run.
4. **mysticdub will dip below 15** in part of its 30 s (estimated 14 % of its pictures, to 7-9 a second), unless
   rule 1 removes more than measured so far. *Recommendation:* measure on the board first; build the half-width
   rule only if the dip is still there.
5. **AGA colours**: a fixed 252-colour palette with dither is the small solution and will look coarser than
   RTG. *Recommendation:* judge it on the PC with `make preview-aga` after phase 3; a palette per scene is the
   upgrade if it disappoints.

Further risks, no decision needed:
- Every fps figure rests on estimated loop costs until phase 0; the doubled-cost column of 3.2 is the honest
  lower bound for now.
- Chip RAM write speed, AHI CPU load and card read speed on the current core are unmeasured.
- In 24 of the 1,541 meshes triangles overlap. As outlines they fill once, where the original draws twice. It shows only
  where such a mesh is translucent: one by its own colour, in scene 1, over 5 % of its area.
- Coverage per shape is not the original's accumulation of whole pictures: where two moving shapes overlap, the
  blur differs slightly [E].

---

## Appendix: the planning scripts

`~/.cache/masagin/plan/` (throwaway; the corrected reference is in `tools/` since phase 1): `msgfmt.py`, `models.py`,
`engine.py`, `dump.py`, `rast.c` (the old reference), `cmp.py` (side by side with the video), `measure.py` (the
counts of section 2, into `data/m_a.csv` and `data/m_b.csv`), `report.py` (tables of 2.2 and 2.3), `budget.py`
(section 3.2; run `K=2` for the doubled costs), `q1.py`, `q2.py` (growth parameters, key statistics).
Run: `nice -n 19 python3 -I measure.py 0.25 236 0.5 data/m_a.csv`, then
`nice -n 19 python3 -I budget.py data/m_a.csv data/m_b.csv`.
