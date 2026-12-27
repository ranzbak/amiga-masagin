PAK    ?= $(HOME)/.cache/masagin/pc/masagin.pak
# The Bartman/Abyss "Amiga C/C++" VSCode extension brings the compiler.
TOOLS  ?= $(lastword $(wildcard $(HOME)/.vscode/extensions/bartmanabyss.amiga-debug-*/bin/linux))
CROSS   = $(TOOLS)/opt/bin/m68k-amiga-elf-
WARN    = -Wall -Wextra
M68K    = -m68060 -mhard-float -malign-int -Ofast -nostdlib -fomit-frame-pointer -fno-tree-loop-distribute-patterns

.DELETE_ON_ERROR:
build:
	mkdir -p $@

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
.PHONY: test-sound paula
