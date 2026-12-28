#!/usr/bin/env python3
"""join.py NAMES LOG: the bench's output on the PC (name|unit|count|checksum) and the simulator's (three numbers each: clocks cold and warm,
   checksum) as one table: clocks for a unit. It ends with an error where a checksum differs."""
import re, sys
names = [l.rstrip('\n') for l in open(sys.argv[1])]
log = open(sys.argv[2]).read()
v = [int(x, 16) for x in re.findall(r'^\s*log[^\n]*?([0-9a-f]{8})\s*$', log, re.M)]
empty = v[1] if v else 0; bad = 0; i = 0
print('%-52s %14s %9s %9s %9s' % ('', 'unit', 'units', 'cold', 'warm'))
for l in names:
    if l[0] == '#': print(l); continue
    name, unit, n, want = l.split('|'); n = int(n)
    if i + 3 > len(v): print('the simulator stopped before:', name); bad = 1; break
    cold, warm, got = v[i:i + 3]; i += 3
    if got != int(want, 16): bad += 1; name += '  WRONG %08x, not %s' % (got, want)
    f = (lambda c: '%9d' % c) if unit in ('picture', 'part', '-') else (lambda c: '%9.2f' % ((c - empty) / n))
    print('%-52s %14s %9d %s %s' % (name, unit, n, f(cold), f(warm)))
if not re.search(r'^PASS', log, re.M): print(log[-300:]); bad += 1
sys.exit(bad != 0)
