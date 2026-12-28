PAK    ?= $(HOME)/.cache/masagin/pc/masagin.pak
# The Bartman/Abyss "Amiga C/C++" VSCode extension brings the compiler.
TOOLS  ?= $(lastword $(wildcard $(HOME)/.vscode/extensions/bartmanabyss.amiga-debug-*/bin/linux))
CROSS   = $(TOOLS)/opt/bin/m68k-amiga-elf-
WARN    = -Wall -Wextra
# -malign-int alone makes GCC pass each 32-bit argument in two halves
M68K    = -m68060 -mhard-float -malign-int -mno-strict-align -O3 -fno-math-errno -ffinite-math-only -fno-signed-zeros -fno-trapping-math -nostdlib -fomit-frame-pointer -fno-tree-loop-distribute-patterns

BAD     = \s(fint\.|fintx|fmovecr|f[sd]?(sin|cos|tan|etox|log|mod|rem|scale|sgl)|(mul|div)[su]\.l .*,d[0-7],d[0-7]|movep)
CORE    = src/play.c src/draw.c src/lines.S src/ammx.S

all: Masagin

.DELETE_ON_ERROR:
# elf2hunk makes a far PC-relative jump an absolute one: LoadSeg then sends it astray
NEAR    = @! $(CROSS)objdump -r $< | grep R_68K_PC32 || { echo "$<: a jump that elf2hunk breaks"; false; }
# no instruction that a 68060 or 68080 leaves to software: fmovecr, sines and the like, 64 bit mul and div, movep
Masagin: build/masagin.elf
	$(NEAR)
	@! $(CROSS)objdump -d $< | awk '/^[0-9a-f]+ </ { am = /<am_/ } !am' | grep -E '$(BAD)' || { echo "$<: not for a 68060"; false; }
	$(TOOLS)/elf2hunk $< $@ > /dev/null
build/masagin.elf: src/amiga.c $(CORE) $(wildcard src/*.h) | build
	$(CROSS)gcc $(M68K) -fsingle-precision-constant $(WARN) -Wno-parentheses -Wno-sign-compare -Wno-misleading-indentation -Wno-pointer-sign \
	  -Wno-volatile-register-var -Wno-unused-parameter -Wno-array-bounds -g -flto -flto-partition=one -fwhole-program \
	  -Wl,--emit-relocs,-Ttext=0,-Map=build/masagin.map src/amiga.c $(CORE) -o $@
dist: Masagin.zip
Masagin.zip: Masagin build/masagin.snd build/masagin.dat build/Masagin.info
	rm -rf build/dist $@; mkdir -p build/dist/Masagin
	cp Masagin build/masagin.snd build/masagin.dat build/Masagin.info build/dist/Masagin
	cp build/Drawer.info build/dist/Masagin.info
	cd build/dist && nice -n 19 zip -qrX ../../$@ Masagin Masagin.info
build/Masagin.info: tools/mkicon.py build/host build/masagin.dat
	build/host build/masagin.dat start > build/start.ppm
	python3 -I tools/mkicon.py build/start.ppm
test-machine: tools/machine_test.c $(wildcard src/*.h) | build
	gcc -g -O1 -fsanitize=address,undefined -fno-sanitize-recover $(WARN) -Wno-parentheses -Wno-unused-function $< -lm -o build/machine_test
	build/machine_test

# how long a write to the Toccata takes on the board; which toccata.library is there
TocTest TocLib: Toc%: build/toc%.elf
	$(NEAR)
	$(TOOLS)/elf2hunk $< $@ > /dev/null
build/tocTest.elf build/tocLib.elf: build/toc%.elf: tools/toctest/toc%.c | build
	$(CROSS)gcc -m68040 -mhard-float -Os -nostdlib -fomit-frame-pointer -fsingle-precision-constant $(WARN) -Wno-volatile-register-var -Wno-array-bounds -Wl,--emit-relocs,-Ttext=0 $< -o $@

build:
	mkdir -p $@

# the demo's own code on the PC: src/host.c says how to call it
RENDER  = src/play.c src/draw.c
HOST    = gcc -g -DHOST -fno-math-errno -ffinite-math-only -fno-signed-zeros -fno-trapping-math -fsingle-precision-constant $(WARN) -Wno-parentheses -Wno-unused-function src/host.c $(RENDER) -lm
FILM    = nice -n 19 ffmpeg -nostdin -loglevel error -y -f image2pipe -framerate 30 -c:v ppm -i - -i build/masagin.ogg -c:v libx264 -threads 2 -crf 18 -pix_fmt yuv420p -c:a aac -b:a 192k -shortest
build/host: src/host.c $(RENDER) $(wildcard src/*.h) | build
	$(HOST) -O2 -o $@
build/host_san: src/host.c $(RENDER) $(wildcard src/*.h) | build
	$(HOST) -O1 -fsanitize=address,undefined -fno-sanitize-recover -o $@
# the same for the Amiga, linked as Masagin is: no warning, no library, none of what the two guards above look for. Not in am_: AMMX comes out as other instructions
build/render68k.elf: $(RENDER) src/lines.S src/ammx.S $(wildcard src/*.h) | build
	$(CROSS)gcc $(M68K) -fsingle-precision-constant $(WARN) -Wno-parentheses -Werror -flto -flto-partition=one \
	  -Wl,--emit-relocs,-Ttext=0,-e,play_init,-u,play_frame,-u,play_card $(RENDER) src/lines.S src/ammx.S -o $@
	@! $(CROSS)objdump -d $@ | awk '/^[0-9a-f]+ </ { am = /<am_/ } !am' | grep -E '$(BAD)' || { echo "$@: not for a 68060"; false; }
	@! $(CROSS)objdump -r $@ | grep R_68K_PC32 || { echo "$@: a jump that elf2hunk breaks"; false; }
test: build/host build/host_san build/render68k.elf build/rast build/masagin.dat       # a minute
	tools/test.sh
# the whole demo as a film
preview: build/host build/masagin.dat build/masagin.ogg
	build/host build/masagin.dat 0 474.4 .0333333333 | $(FILM) build/masagin.mp4
preview-aga: build/host build/masagin.dat build/masagin.ogg
	build/host -a build/masagin.dat 0 474.4 .0333333333 | $(FILM) -vf scale=960:540:flags=neighbor build/masagin-aga.mp4

# sound: the song from the PC release, decoded, and as ADPCM for the Amiga
build/masagin.ogg: tools/msgfmt.py $(PAK) | build
	python3 -I -c 'import sys; sys.path.insert(0, "tools"); import msgfmt; open(sys.argv[2], "wb").write(msgfmt.Pak(sys.argv[1]).get("masagin.ogg"))' $(PAK) $@
build/masagin.pcm: build/masagin.ogg
	nice -n 19 ffmpeg -loglevel error -y -threads 1 -i $< -f s16le -c:a pcm_s16le $@
build/mkmusic: tools/mkmusic.c src/adpcm.h | build
	gcc -O2 $(WARN) $< -o $@
build/masagin.snd: build/mkmusic build/masagin.pcm
	nice -n 19 build/mkmusic 44100 < build/masagin.pcm > $@

build/adpcm.so: src/adpcm.h | build
	gcc -O2 $(WARN) -shared -fPIC -x c $< -o $@
# the same source for the Amiga: no warning, and nothing left for a library
build/adpcm68k.o: src/adpcm.h | build
	$(CROSS)gcc $(M68K) $(WARN) -Werror -c -x c $< -o $@
	@$(CROSS)objdump -t $@ | awk '/UND/ { print; bad = 1 } END { exit bad || !NR }' || { echo "$@: calls a library"; false; }
test-sound: build/adpcm.so build/adpcm68k.o build/masagin.snd build/masagin.pcm
	OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 nice -n 19 python3 -I tools/cmpaudio.py build/masagin.snd build/masagin.pcm build/adpcm.so
paula: build/adpcm.so build/masagin.snd build/masagin.pcm
	OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 nice -n 19 python3 -I tools/paula.py build/masagin.snd build/masagin.pcm build/adpcm.so

# The reference pictures on the PC; see tools/README.md
PY = nice -n 19 python3 -I
T ?= 100
build/rast: tools/rast.c | build
	gcc -O2 $(WARN) -o $@ $< -lm
ref: build/rast                 # make ref T=370
	$(PY) tools/dump.py $(T) build/ref.ppm
cmpvideo: build/rast            # about 10 minutes
	$(PY) tools/cmpvideo.py
# shapes and movement for the Amiga; the format is src/data.h
build/baked.dat: $(addprefix tools/,bake.py cards.py datview.py dump.py engine.py models.py msgfmt.py) $(PAK) | build
	OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 $(PY) tools/bake.py $@
.SECONDARY: build/baked.dat
# and what nobody sees of them, 3 minutes. It holds for the limits that the player has for sample lines and blur: if you change those, touch tools/hide.c. make test tells
build/masagin.dat: build/baked.dat tools/hide.c | build/hide
	nice -n 19 build/hide $< $@
build/hide: tools/hide.c $(RENDER) $(wildcard src/*.h) | build
	gcc -g -O2 -DHOST -fno-math-errno -fno-trapping-math -fsingle-precision-constant $(WARN) -Wno-parentheses -Wno-unused-function $< -lm -o $@
datcheck: build/rast build/masagin.dat
	OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 $(PY) tools/datcheck.py build/masagin.dat
datstat: build/masagin.dat      # what the file asks of the player
	OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 $(PY) tools/datstat.py build/masagin.dat
.PHONY: all dist test preview preview-aga test-machine test-sound paula ref cmpvideo datcheck datstat
