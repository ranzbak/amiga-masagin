#!/bin/bash
# Checks of the player and the renderer on the PC, two at a time: the whole demo with the address and undefined-behaviour sanitizers at both
# sizes, with blur; the cards; files that are none; what outlines leave out off the picture; the order of the pictures; and the pictures
# themselves (tools/drawcheck.py).
# A third of the time goes into pictures with what nobody sees and without it, tools/hide.c: at any times, and on both sides of a fourth of the keys.
# host itself fails on rows left out and on shapes that found no room.
cd "$(dirname "$0")/.." || exit 1
export OMP_NUM_THREADS=1 OPENBLAS_NUM_THREADS=1 TMPDIR="$PWD/build"
D=build/masagin.dat; rc=0
check() { local name=$1; shift; if nice -n 19 "$@" > "build/t-$name" 2> "build/e-$name"; then echo "$name: ok"; else echo "$name FAILED"; tail -5 "build/e-$name"; return 1; fi; }
demo() { build/host_san "$@" > /dev/null; }                     # its pictures would fill the disk
same() { build/host "$@" same < build/t-times; }
bad() { "$@" 2>&1 > /dev/null | grep 'not a masagin.dat'; }     # says so, and neither crashes nor plays
export -f demo same bad; export D
python3 -I -c 'import random, sys; sys.path.insert(0, "tools"); import datview, numpy as np
t = datview.Dat(sys.argv[1]).times[1::4]; random.seed(1)
print(*(repr(float(x)) for x in (*t, *np.nextafter(t, np.float32(0)), *(random.uniform(0, 474.4) for i in range(4000)))))' $D > build/t-times || exit 1
{
	check large bash -c 'demo $D 0 474.4 .3' && check cards bash -c 'demo $D start && demo $D end && demo -h $D start && demo -a $D end' &&
	check same bash -c 'same $D' || exit 1
} & one=$!
{
	check small bash -c 'demo -h $D 0 474.4 .3' &&
	check cut-off bash -c 'head -c 9000000 $D > build/bad.dat; bad build/host_san build/bad.dat 0 9 1' &&
	check cut-short bash -c 'head -c 20 $D > build/bad.dat; bad build/host_san build/bad.dat 0 9 1' &&
	check magic bash -c '{ printf nope; tail -c +5 $D; } > build/bad.dat; bad build/host_san build/bad.dat 0 9 1' &&
	check pieces bash -c 'build/host -b 1 $D pieces && build/host -b 1 -h $D pieces' &&
	check order build/host $D order && check same-small bash -c 'same -h $D' || exit 1
} & two=$!
wait $one || rc=1; wait $two || rc=1
check pictures python3 -I tools/drawcheck.py $D || rc=1
grep column build/t-pictures
rm -f build/bad.dat
exit $rc
