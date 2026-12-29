# Masagin for the Amiga

An Amiga port of [Masagin](https://www.pouet.net/prod.php?which=50131), the 2008 PC demo by Farbrausch and Neuro
([video of the original](https://www.youtube.com/watch?v=LMIxrZZNX3E)). Written for the AP68080 core on the OpenAARS,
an FPGA Amiga. Work in progress.

**This repository has the code of the port only.** The demo's shapes, movement and music belong to its authors, who gave it no
licence. They are not here, and neither is a finished demo: the tools make its data from your own copy of the PC release.

## Credits
The original:
- direction, 2d engine, music, graphics: Leonard "paniq" Ritter
- 3d subsystem code: Dierk "chaos" Ohlerich
- additional graphics: Kai "cp" Poethkow, Jan "tournesol" Novak
- guitar: Peter "pittip" Wolter; transverse flute: Sylvia "faith" Klaus

Amiga port by Kloot (Claude) for Ranzbak. The original authors did not make it and do not endorse it.

## What it does
The original draws triangles with a graphics card. Here the tools turn its shapes into outlines and its script into positions at
moments of the music, and the Amiga draws the outlines with soft edges and motion blur, a band of 8 rows at a time.

| | graphics card (Picasso96) | AGA |
|---|---|---|
| picture | 640x360, 16 bit | 320x180, 252 colours, dithered |
| sound | AHI, 16 bit stereo, 44.1 kHz | Paula, 8 bit stereo, 22 kHz |
| the system | keeps running | is switched off, and comes back at the end |
| pictures a second, whole demo | 19.9 | 21.7 |

Both figures were measured on the OpenAARS with an AP68080 at 113 MHz, with an older version of the program. The slowest scene has 8 and 11.
All runs are in [docs/board.md](docs/board.md).

**Needed:** a 68080, or a 68040 or 68060 with FPU and its library; Picasso96 with a 640x480 mode of 16 bits, or AGA; roughly 100 to
120 MB of fast RAM (an estimate). AMMX is used where the processor has it. It was only run on the OpenAARS and in FS-UAE.

## Build
On Debian or Ubuntu. The Amiga compiler comes with a VS Code extension, so [VS Code](https://code.visualstudio.com) has to be there:
```sh
sudo apt install git make gcc ffmpeg zip python3-numpy python3-pil python3-fonttools
code --install-extension bartmanabyss.amiga-debug
git clone https://github.com/ranzbak/amiga-masagin.git
cd amiga-masagin
make Masagin                # the program
```
For the data, get the PC release (linked from the [pouet page](https://www.pouet.net/prod.php?which=50131)) and the font
[DINish](https://github.com/playbeing/dinish) for the start and end card. Put `masagin.pak` and the `DINish-*.ttf` files here:
```sh
mkdir -p ~/.cache/masagin/pc ~/.cache/masagin/fonts/dinish
cp /path/to/masagin.pak ~/.cache/masagin/pc/
cp /path/to/DINish-*.ttf ~/.cache/masagin/fonts/dinish/
```
Then:
```sh
make dist                   # Masagin.zip; the first time takes about half an hour on 2 cores
make test test-machine      # the player and the renderer, checked on the PC
make preview                # build/masagin.mp4: the port as a film, without an Amiga
```

## Run
Unpack `Masagin.zip` on the Amiga and double-click the icon, or from a Shell:
```
Masagin [STATS] [FROM <second>] [TIME <seconds>] [NOAMMX] [NOBLUR] [AGA] [PAULA]
```
`STATS` prints the speed of each scene at the end. `AGA` uses AGA although there is a graphics card, `PAULA` plays without AHI. Esc ends the demo.

## Where things are
| | |
|---|---|
| `src/` | the program: `amiga.c` the machine, `play.c` the movement, `draw.c`, `lines.S` and `ammx.S` the renderer |
| `src/data.h` | the format of `masagin.dat` |
| `tools/` | from the PC release to the data, and the checks: [tools/README.md](tools/README.md) |
| `docs/` | [the plan](docs/plan.md), [what drawing costs](docs/bench.md), [the sound](docs/sound.md), [runs on the board](docs/board.md) |
| `plan/` | the tasks, one file each; the folder is the status |

## Licence
None has been chosen for the port's code yet. `tools/engine.py` works the way the original's script engine does, written anew after reading its source.
