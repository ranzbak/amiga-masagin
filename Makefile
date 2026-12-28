# The reference pictures on the PC; see tools/README.md
PY = nice -n 19 python3 -I
T ?= 100

build/rast: tools/rast.c
	mkdir -p build
	gcc -O2 -Wall -Wextra -o $@ $< -lm

ref: build/rast                 # make ref T=370
	$(PY) tools/dump.py $(T) build/ref.ppm

cmpvideo: build/rast            # about 8 minutes
	$(PY) tools/cmpvideo.py

.PHONY: ref cmpvideo
