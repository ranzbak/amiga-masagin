#!/bin/bash
# bench.sh [PART] [gcc flags]: the loops of loops.c on an AP68080 in RTL, clocks for each beside what the PC says they should give.
# PART, or a sum of them: 1 spans, 2 pixels, 4 edges, 8 the way out and points, 16 sound and AGA, 32 pictures of the demo, 64 the copy of
# whole pictures to the card, 128 polygons and the demo's pictures in C, with fewer lines, in other bands, 256 only checksums: the assembly
# with edges and rows of all kinds (511; that takes hours). -DPICS=mask: which of the pictures in 32; -DBANDS=2: those in bands of 1 << 2 rows.
# Needs build/sim.path, the simulator's path, and build/bench/blob and shots, the pictures: see bench.mk. ACK, WAIT: clocks before the
# first beat of the memory (10), before each beat (0). PROFILE=1: where the clocks go, instead.
set -e -o pipefail
cd "$(dirname "$0")/../.."
T=$(ls -d ~/.vscode/extensions/bartmanabyss.amiga-debug-*/bin/linux/opt/bin | tail -1)/m68k-amiga-elf-
part=${1:-511}; shift || true
sim=$(cat build/sim.path) b=build/bench
d=$(mktemp -d -p $b); trap 'rm -r "$d"' EXIT
gcc -O2 -fwrapv -DHOST "-DPART=$part" "$@" -Wall -Wextra -Wno-parentheses -Wno-sign-compare -Isrc tools/bench/main.c -lm -o $b/host
$b/host $b/blob $b/shots > "$d/names"
# longs at multiples of 4 (-malign-int); without -mno-strict-align GCC then takes each 32-bit argument from the stack in two halves
${T}gcc -m68060 -mhard-float -malign-int -mno-strict-align -Ofast -fsingle-precision-constant -fwrapv -nostdlib -fomit-frame-pointer -fno-tree-loop-distribute-patterns -w \
  -g -flto -flto-partition=one -fwhole-program "-DPART=$part" "$@" -Isrc -Wl,--defsym=OFF=${OFF:-0},-T,tools/bench/ld.x tools/bench/main.c src/ammx.S src/lines.S -o $b/bench.elf 2>&1 | { grep -v RWX || true; }
python3 tools/bench/elf2bin.py $b/bench.elf "$d/bin"
s=; [ $((part & 64)) = 0 ] || s=$b/shots
python3 - "$d/bin" $b/blob $s > "$d/hex" <<'P'
import sys
for f, at in zip(sys.argv[1:], (0, 0x80000, 0x400000)):
    b = open(f, 'rb').read(); print('@%x' % (at // 2)); print(*(b[i:i + 2].hex() for i in range(0, len(b), 2)), sep='\n')
P
run="nice -n 19 stdbuf -oL $sim +prog=$d/hex +timeout=${CLOCKS:-300000000} +slowack=${ACK:-10} +wait=${WAIT:-0}"
if [ -n "$PROFILE" ]; then $run +commits | python3 tools/bench/prof.py $b/bench.elf "$T" $FUNCS; exit; fi
$run > "$d/log" || true
python3 tools/bench/join.py "$d/names" "$d/log"
