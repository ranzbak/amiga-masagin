# The reference: the original's pictures, rendered on the PC

Every later phase compares itself with these pictures, so they were compared with a video of the original first.
The scripts only read the PC release and the video, and write to `build/`, which is not in git.

## Set-up and use
Debian or Ubuntu; any Linux with Python 3.10+, numpy, Pillow, gcc and ffmpeg will do:
```sh
sudo apt install python3-numpy python3-pil gcc make ffmpeg
```
Two files are needed and are not in the repository:
```sh
ls ~/.cache/masagin/pc/masagin.pak      # from the PC release of the demo
ls ~/.cache/masagin/masagin.mp4         # the video of the original, 1280x720, 60 pictures a second; for cmpvideo only
```
Then, in the top folder of the checkout:
```sh
make ref T=100                                                      # build/ref.ppm, 640x360, time 100 s
python3 -I tools/dump.py 100 build/big.ppm 1280 720 16              # any size; 16 = the original's motion blur
make cmpvideo                                                       # the 48 standard times, about 10 minutes
python3 -I tools/cmpvideo.py 100 370                                # any other times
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
