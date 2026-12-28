# The reference: the original's pictures, rendered on the PC

Every later phase compares itself with these pictures, so they were compared with a video of the original first.
The scripts only read the PC release and the video, and write to `build/`, which is not in git.

## Set-up and use
Debian or Ubuntu; any Linux with Python 3.10+, numpy, Pillow, gcc and ffmpeg will do:
```sh
sudo apt install python3-numpy python3-pil python3-fonttools gcc make ffmpeg
```
Needed and not in the repository:
```sh
ls ~/.cache/masagin/pc/masagin.pak      # from the PC release of the demo
ls ~/.cache/masagin/masagin.mp4         # the video of the original, 1280x720, 60 pictures a second; for cmpvideo only
ls ~/.cache/masagin/fonts/dinish        # the font of the two cards, SIL Open Font License, from github.com/playbeing/dinish
```
Then, in the top folder of the checkout:
```sh
make ref T=100                                                      # build/ref.ppm, 640x360, time 100 s
python3 -I tools/dump.py 100 build/big.ppm 1280 720 16              # any size; 16 = the original's motion blur
make cmpvideo                                                       # the 48 standard times, about 10 minutes
python3 -I tools/cmpvideo.py 100 370                                # any other times
make build/masagin.dat                                              # the Amiga's data, about 25 minutes on 2 cores; if only tools/hide.c changed, 3
make datcheck                                                       # its pictures against the reference, 96 times, 2 minutes
python3 -I tools/datcheck.py build/masagin.dat 100 370              # any other times
python3 -I tools/datview.py build/masagin.dat 100 build/dat.ppm     # one picture; start or end instead of 100 for a card
make datstat                                                        # what the file asks of the player, 1 minute
make test                                                           # the Amiga's player and renderer on the PC, 1 minute
make preview preview-aga                                            # build/masagin.mp4, build/masagin-aga.mp4: the demo with its song
build/host build/masagin.dat 100 100.01 1 > build/ours.ppm          # one picture; src/host.c says what else it can do
python3 -I tools/drawcheck.py build/masagin.dat 100 370             # any times against the reference, without and with blur
python3 -I tools/counts.py build/masagin.dat                        # what the renderer has to do in each scene, and how fast that would be
```
`make test` compiles for the Amiga, too, with the compiler in the VS Code extension "Amiga C/C++" (`bartmanabyss.amiga-debug`):
```sh
code --install-extension bartmanabyss.amiga-debug
```
`make build/rast` first if you call the scripts directly in a fresh checkout.

| file | what it is |
|---|---|
| `msgfmt.py` | readers for `masagin.pak`, the compiled script and the models |
| `models.py` | all models, read once and kept in `build/models.pkl` |
| `engine.py` | the script engine: `World().frame(t)` is the state at any time t |
| `dump.py` | the state as triangles on the screen, and from there a picture |
| `rast.c` | draws the triangles the way the original's graphics card did |
| `cmpvideo.py` | the comparison with the video |
| `bake.py` | bakes `build/baked.dat`, which `hide.c` makes `build/masagin.dat` of; the format is `src/data.h` |
| `hide.c` | writes into its keys what nobody sees, so that the player leaves it out |
| `cards.py` | the text of the start and the end card |
| `datview.py` | reads `masagin.dat` and nothing else, the way `src/data.h` says, and draws pictures from it |
| `datcheck.py`, `datstat.py` | its pictures against the reference; its numbers for the player |
| `test.sh`, `drawcheck.py` | the checks of `src/play.c` and `src/draw.c`; their pictures against the reference |
| `counts.py` | what the renderer has to do in each scene, and what `docs/bench.md` makes of it in pictures a second |

## How the comparison works
The number is the mean absolute difference per colour channel, 0 to 255, with both pictures reduced to 160x90.
`build/cmp/T.png` shows the reference, the reference with blur and bloom, and the video.
- **Motion blur**: 16 pictures over 1/30 s, each sampled at another point of the pixel. Like the original.
- **Bloom**: three quarters of the picture plus one quarter of it blurred, sigma 4 pixels. The original does this at
  its own resolution. The video looks as if made at 2560x1440: both the width of the bloom and the soft ends of the
  arrows in scene 4 fit that size and not 1280x720. This is a conclusion from the pictures, not a known fact.
- **Time**: the video's sound is the song, 9.6 ms late. Its pictures are later still: about 20 ms at the start,
  growing to 70-110 ms at the end, and up to 30 ms uneven from one picture to the next. So the script tries every
  1/480 s within 33 ms of the expected lag and prints the lag that fits best. The lag runs through all scenes alike,
  so it belongs to the recording, not to the script engine. Why it grows is not known.

The script fails if a difference with blur and bloom is above 8.

## Result (2026-12-28)
| | reference | with blur | with blur and bloom |
|---|---|---|---|
| median of the 48 times | 3.22 | 1.95 | 1.79 |
| worst of the 48 times | 17.85 | 6.81 | 5.44 |

All 48 pairs were looked at, and 48 more at other times (worst: 7.5 at 285.54 s). Geometry, colours, gradients, masks
and text agree in all 16 scenes. What is left has four causes:
1. **Level**. The video is 1 to 2.4 steps of 255 darker wherever the picture is not black: white is 253. The offset is
   the same in every scene and for every blend mode, so it is not in the script engine. Rounding down in the
   original's 8-bit blur and bloom, or the video's encoding, would do this; which of them it is was not established.
2. **Colour detail lost in the video**. It stores colour at half the resolution and compresses it hard, which greys thin
   coloured lines. The brightness of the same pictures agrees much better. Checked on 285.54 s: along circles through
   the rays the brightness correlates 0.98 with the video and no turn above 0.03 degrees is left.
3. **Chance in the original**, see "The last step": leaves and thorns in scene 2 sit a little earlier or later along their stem.
4. **Thin moving detail**: fine lines and moving edges, where a fraction of a pixel or of a millisecond counts.

The times above the median, worst first. "Level removed" is the difference left after one straight line per colour
channel is fitted between the pictures; "brightness" is the same for the brightness alone.

| time | reference | + blur, bloom | level removed | brightness | what is left |
|---|---|---|---|---|---|
| 290.46 | 7.51 | 5.44 | 4.81 | 2.11 | lost colour detail: red, green and blue rays one pixel wide |
| 34.46 | 5.98 | 5.07 | 4.78 | 4.78 | chance: leaves and thorns up to 8 pixels along the stem; the stems match |
| 44.31 | 4.31 | 3.74 | 2.54 | 2.53 | chance: thorns, as above |
| 379.08 | 8.26 | 2.91 | 2.09 | 1.34 | level, colour detail in the gold |
| 270.77 | 7.55 | 2.88 | 2.74 | 2.74 | thin rays and fast arrows |
| 54.15 | 3.75 | 2.87 | 1.11 | 1.11 | level; edges of the leaves in fast motion |
| 359.38 | 9.12 | 2.80 | 1.71 | 1.21 | level, colour detail |
| 349.54 | 7.34 | 2.71 | 2.51 | 1.65 | colour detail of the pattern, thin lines in the bones |
| 370.00 | 4.55 | 2.51 | 1.31 | 0.89 | level |
| 73.85 | 17.85 | 2.50 | 2.14 | 1.10 | colour detail, level; without blur the flicker of the shapes shows |
| 260.92 | 3.97 | 2.29 | 1.76 | 1.13 | level, colour detail |
| 418.46 | 4.67 | 2.22 | 1.92 | 1.41 | level, colour detail, fast rays |
| 408.62 | 7.71 | 2.20 | 1.46 | 1.46 | level, thin moving lines |
| 64.00 | 2.45 | 2.13 | 1.78 | 0.87 | colour detail: yellow on blue |
| 162.46 | 5.25 | 2.03 | 1.04 | 0.72 | level |
| 4.92 | 2.17 | 2.00 | 0.31 | 0.28 | level |
| 14.77 | 1.99 | 1.99 | | | level: the picture is white |
| 132.92 | 5.17 | 1.95 | 1.00 | 0.92 | level |
| 142.77 | 7.74 | 1.95 | 1.57 | 1.20 | level, moving edges |
| 24.62 | 2.19 | 1.92 | 0.35 | 0.35 | level |
| 83.69 | 3.41 | 1.87 | 1.59 | 0.99 | colour detail |
| 388.92 | 2.86 | 1.85 | 0.44 | 0.34 | level |
| 251.08 | 2.18 | 1.81 | 0.67 | 0.47 | level |
| 398.77 | 4.22 | 1.79 | 1.32 | 1.16 | level, moving edges |

## Errors that the comparison found, all fixed
- **Background at 370 s near black instead of dark navy.** To draw a child whose parent has ended, the engine goes
  back to the parent's last moment. That also ran the "set background colour" of that earlier scene again, over the
  colour of the present one. `World.aside()` keeps the two apart.
- **The red shape at 100 s brighter than in the video.** The shape flashes, and the video's picture is 38 ms late. At
  the right moment the two are equally bright.
- **Empty pictures in scene 3**, for example around 73.8 s. The camera is a weighted mean, and its weights were summed
  in floats. At a zoom below 1e-16 the rounding error moved the camera off the picture.
- **Everything from 118 s on 3.7 % too large**, and the spirals of scene 2 misplaced: the next section.
- **Hard ends on the growing arrows of scene 4.** The original cuts growing shapes with a filtered texture, and these
  arrows are so wide in it that the filter shows. `texels()` in `rast.c`.

## The last step
A child keeps using its parent's state after the parent has ended: the state of the parent's last step. The original
steps once per picture and per blur sample, so the last step lies 0 to 16.7 ms before the end, by chance, and
every run of the demo looks slightly different. Usually nobody can see it. It shows when the parent moves fast as it
ends: scene 4's camera is still tilting when scene 5 copies its zoom, and scenes 5 to 16 inherit that size.

For the ten parents that matter most `LAST_STEP` in `engine.py` holds the value of the run in the video, found by trying
values until the pictures fit best. They are not free to hide an error: each value has to lie between 0 and 16.7 ms,
and all ten do. The other parents use the mean, 8.3 ms. For the leaves and thorns in scene 2 the positions for 0 and
16.7 ms were drawn over the video at 34.46 and 44.31 s: the video's lie between the two, or on one of them.

## Limits
- The video is the only witness. What it does not show, such as an error of less than about 2 steps in a colour, is
  not tested.
- Times between the 96 were not compared.

# masagin.dat (2026-12-28)

How it is made and why is in `docs/plan.md` 4.1, how to read it in `src/data.h`. 13,876,680 bytes: outlines 2,912,480, meshes
202,784, their pieces 292,832, rows of growing shapes 125,352, gradients 58,128, entities 26,352, records 9,743,620, keys 515,100. That is
`build/baked.dat`; `tools/hide.c` makes more keys of it and writes into them what nobody sees: 14,431,044 bytes, keys 1,069,464.

**Against the reference**, mean absolute difference of the 640x360 pictures without blur, 0 to 255; `make datcheck` fails at 1.0:

| | median | worst |
|---|---|---|
| the 48 times of the comparison with the video, and 48 halfway between two records | 0.172 | 0.910 at 430.769 s |
| 200 random times, before the outlines got pieces | 0.141 | 0.929 at 345.757 s |

The worst are scene 12's woven pattern, white rays on black and white lettering: many hard edges, each up to 1/8 pixel off.
Looked at by eye: the worst ten, all 16 scenes, both cards. No difference to be seen without enlarging it.

**What it asks of the player**, every 0.5 s, median / 90th percentile / maximum, without blur:

| scene | entities | meshes | points | edges on the picture | their rows | rows left of it |
|---|---|---|---|---|---|---|
| 1 | 6/7/8 | 12/18/18 | 2701/3921/4828 | 2701/3909/4497 | 10256/12664/16073 | 0/0/8696 |
| 2 | 30/80/94 | 31/303/318 | 3991/6040/8220 | 2092/4621/5417 | 6054/14110/15999 | 693/4767/10076 |
| 3 | 3/8/12 | 6/11/75 | 20489/27925/36581 | 4256/6245/7363 | 15812/22670/30337 | 4620/10754/18124 |
| 4 | 18/30/32 | 17/32/34 | 448/868/9195 | 147/282/4287 | 4084/7648/24864 | 2168/13202/26837 |
| 5 | 4/4/5 | 24/72/105 | 6918/12189/12228 | 655/1676/2212 | 11556/26413/51182 | 3817/14460/22744 |
| 6 | 5/6/6 | 9/18/27 | 3342/6353/7543 | 988/1242/1600 | 4246/6034/7269 | 1882/2790/8871 |
| 7 | 49/64/68 | 113/158/168 | 8176/13045/16734 | 5730/12041/13045 | 4762/14215/18969 | 1466/7994/14433 |
| 8 | 3/3/4 | 8/24/58 | 82/1367/4182 | 61/488/4179 | 1679/3024/7518 | 0/384/3956 |
| 9 | 12/25/33 | 85/307/614 | 7110/10274/11034 | 3850/6352/7454 | 18472/35936/46986 | 1866/3097/4112 |
| 10 | 9/25/38 | 9/25/39 | 1525/1849/1948 | 1286/1849/1948 | 108290/157619/158654 | 0/0/13134 |
| 11 | 5/8/8 | 315/587/623 | 2803/4421/4635 | 2171/4338/4548 | 8521/13064/16951 | 1256/3517/6691 |
| 12 | 7/14/16 | 57/88/169 | 7453/15540/15742 | 2071/6222/9315 | 14897/73273/83249 | 861/14024/23221 |
| 13 | 16/16/18 | 361/529/626 | 5189/6693/10567 | 2996/3824/7019 | 38680/46487/63144 | 742/5685/13326 |
| 14 | 5/9/11 | 28/66/111 | 6212/13287/14318 | 2517/5242/6221 | 4707/11382/15054 | 4058/6101/14235 |
| 15 | 4/5/5 | 138/162/182 | 4107/5005/13248 | 3671/4534/5084 | 19085/49017/58347 | 803/2164/5610 |
| 16 | 1/1/4 | 2/9/30 | 911/1174/2534 | 911/1174/2494 | 1358/2794/11304 | 0/0/360 |
| all | 5/28/94 | 20/303/626 | 3683/11214/36581 | 1835/5182/13045 | 8325/45557/158654 | 920/6690/26837 |

A key lists at most 94 shapes. "Points" are those of whole outlines; the player leaves out those of pieces that are off the picture or far away. "Edges" are those of the detail level in use that touch the picture, "rows" how many pixel rows
they cross; the rows left of the picture are extra. Partly grown shapes are counted by their outline.

**Records per scene.** Alive, on the picture and kept (what is left without hidden shapes) are sums over 30 moments a second. A
jump is two records 0.26 ms apart, a flip a colour that changes at once.

| scene | alive | on the picture | kept | keys | records | jumps | flips |
|---|---|---|---|---|---|---|---|
| 1 | 4605 | 4546 | 4474 | 243 | 1487 | 4 | 4 |
| 2 | 79103 | 34937 | 34988 | 652 | 7200 | 138 | 0 |
| 3 | 4983 | 4641 | 3407 | 288 | 13595 | 7 | 506 |
| 4 | 29528 | 16741 | 17284 | 894 | 31718 | 183 | 3151 |
| 5 | 4430 | 3494 | 3492 | 249 | 4229 | 4 | 0 |
| 6 | 4430 | 4395 | 4395 | 247 | 11956 | 3026 | 0 |
| 7 | 46442 | 37014 | 34048 | 710 | 14893 | 106 | 2 |
| 8 | 2713 | 2100 | 2206 | 286 | 7708 | 391 | 0 |
| 9 | 19662 | 13975 | 12660 | 300 | 4463 | 4 | 3 |
| 10 | 10050 | 10050 | 9608 | 412 | 12170 | 1565 | 1 |
| 11 | 7088 | 7088 | 4353 | 229 | 2678 | 0 | 0 |
| 12 | 8945 | 8660 | 6987 | 317 | 7691 | 754 | 0 |
| 13 | 14928 | 13503 | 14127 | 278 | 27853 | 230 | 2 |
| 14 | 5288 | 4609 | 4701 | 239 | 3087 | 10 | 171 |
| 15 | 3833 | 3833 | 3821 | 291 | 12551 | 1476 | 6 |
| 16 | 1814 | 1814 | 928 | 242 | 213 | 0 | 1 |
| all | 247842 | 171400 | 161479 | 5877 | 163492 | 7898 | 3847 |

**Limits**: points lie on a 16-bit grid per mesh. In a few very fast zooms (60.5, 118 and 316 s) a grid step is 4 to 6 pixels
for a moment, so that a corner can be up to about 3 off. Something that begins and ends again within 1/60 s is missed.

# The player and the renderer (2026-12-28)

`src/play.c` and `src/draw.c` on the PC against `datview.py`, mean absolute difference of the 640x360 pictures without blur:

| | median | 3.0 or above | worst |
|---|---|---|---|
| the 96 times, 4 sample lines a row in every picture | 0.84 | 2 | 9.41 at 273.232 s |
| the 96 times as the demo shows them (rule 2: fewer lines in pictures with many edges) | 0.84 | 8 | 19.02 at 273.232 s |
| 225 other times, 4 lines, before the outlines got pieces | 0.82 | 10 | 9.30 at 270.5 s |

- **266 to 280 s**, all differences above 4 with 4 lines: two fans of rays lie over each other almost exactly and both invert. The renderer
  blends shape by shape and cannot know that two shapes cover the same part of a pixel. With exact coverage of each shape it would
  still be 6.5 and 7.3 off at the two times. Datview's own picture, with 16 samples a pixel, is 4 off from one with 256.
- **Rule 2** gives scene 10 one line a row: rays that are nearly level are dotted there (9.5 to 10). With two, 4.1 to 4.6.
- The three others of the 225 are 3.0 to 3.1, at 75.2, 362.9 and 379.7 s: flat colours rounded to RGB565 make up much of it.
- **The end card** is 3.2 off: its dark blue has no closer colour in RGB565.

**Blur** against the reference's (`dump.py`), one time a scene: `make test` prints it into `build/t-pictures`. Where there is blur it is
0.0 to 3.1 off, and without it up to 10.5. Where a picture is too slow for it (rule 3) that picture is sharp and the original's is not:
the woven pattern of scene 12 shows it most (26.0 at 340 s), then scenes 10, 3 and 13.

**What looks different** when enlarged: pieces of split gradients have hard edges (mostly scenes 2, 5, 7, 9, 13, 15), as each would show a seam
otherwise; a blurred shape on top of another with the same outline lets a rim of the lower one through (the flags of scene 8); gradients show
the steps of RGB565 in scenes 7 and 15, faintly.
