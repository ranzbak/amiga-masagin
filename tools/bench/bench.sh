#!/bin/bash
# bench.sh [PART] [gcc flags]: the renderer on an AP68080 in RTL, clocks for each beside what the PC says they should give.
# PART, or a sum of them: 1 rows, 2 edges, 4 only checksums: edges and rows of all kinds, 8 pictures of the demo: '-DTIMES=62.25,192.75',
# -DHOWS=2 in C, 3 in both. A picture takes 2 to 15 minutes.
# Needs build/sim.path, the simulator's path: see bench.mk; DAT: masagin.dat. ACK, WAIT: clocks before the first beat of the memory (10), before
# each beat (0). PROFILE=1: where the clocks go, instead; FUNCS: functions to show line by line.
set -e -o pipefail
cd "$(dirname "$0")/../.."
T=$(ls -d ~/.vscode/extensions/bartmanabyss.amiga-debug-*/bin/linux/opt/bin | tail -1)/m68k-amiga-elf-
part=${1:-7}; shift || true
sim=$(cat build/sim.path) b=build/bench dat=${DAT:-$HOME/.cache/masagin/masagin.dat}
mkdir -p $b; export TMPDIR=$PWD/$b; d=$(mktemp -d); trap 'rm -r "$d"' EXIT
gcc -O2 -DHOST -fno-math-errno -ffinite-math-only -fno-signed-zeros -fno-trapping-math -fsingle-precision-constant "-DPART=$part" "$@" -Wall -Wextra -Wno-parentheses -Wno-unused-function -Isrc tools/bench/main.c src/play.c -lm -o "$d/host"
"$d/host" "$dat" > "$d/names"
# as the Makefile does it for the program
${T}gcc -m68060 -mhard-float -malign-int -mno-strict-align -O3 -fno-math-errno -ffinite-math-only -fno-signed-zeros -fno-trapping-math -nostdlib -fomit-frame-pointer -fno-tree-loop-distribute-patterns -fsingle-precision-constant -w \
  -g -flto -flto-partition=one -fwhole-program "-DPART=$part" "-DDATSIZE=$(stat -c %s "$dat")" "$@" -Isrc -Wl,--defsym=OFF=${OFF:-0},-T,tools/bench/ld.x \
  tools/bench/main.c src/play.c src/ammx.S src/lines.S -o "$d/elf" 2>&1 | { grep -v RWX || true; }
python3 tools/bench/elf2bin.py "$d/elf" "$d/bin"
python3 - "$d/bin" "$dat" > "$d/hex" <<'P'
import sys
for f, at in zip(sys.argv[1:], (0, 0x200000)):
    b = open(f, 'rb').read(); print('@%x' % (at // 2)); print(*(b[i:i + 2].hex() for i in range(0, len(b), 2)), sep='\n')
P
run="nice -n 19 stdbuf -oL $sim +prog=$d/hex +timeout=${CLOCKS:-300000000} +slowack=${ACK:-10} +wait=${WAIT:-0}"
if [ -n "$PROFILE" ]; then $run +commits | python3 tools/bench/prof.py "$d/elf" "$T" $FUNCS; exit; fi
$run > "$d/log" || true
python3 tools/bench/join.py "$d/names" "$d/log"
