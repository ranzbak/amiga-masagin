#!/usr/bin/env python3
"""prof.py ELF PREFIX < the simulator's output with +commits: where the clocks went, by function and by instruction, from the first
   STAMP to the last. A wait counts for the instruction that commits after it."""
import bisect, collections, subprocess, sys
elf, T = sys.argv[1:3]
sym = sorted((int(l.split()[0], 16), l.split()[-1]) for l in subprocess.run([T+'objdump', '-t', elf], capture_output=True, text=True).stdout.splitlines()
             if ' .text' in l and (' F ' in l or l.split()[-1].startswith(('am_', 'edges_', 'ring_', 'move_', 'view_'))))
at, n, last, on, keep = collections.Counter(), collections.Counter(), 0, 0, None
for l in sys.stdin:
    if l.startswith('STAMP'): on += 1; keep = (at.copy(), n.copy()); continue
    f = l.split(None, 3)
    if len(f) < 3 or f[1][0] != 'C' or not f[0].isdigit(): continue
    c = int(f[0]); pc = int(f[2], 16)
    if on: at[pc] += c-last; n[pc] += 1
    last = c
if on > 1: at, n = keep                        # up to the last STAMP; else it was cut short: all there is
total = sum(at.values()); start = [a for a, _ in sym]; by = collections.Counter()
for pc, c in at.items(): by[sym[max(0, bisect.bisect(start, pc)-1)][1]] += c
print(f'{total/1e6:.2f} M clocks')
# by function as it is written, inlined or not
src = subprocess.run([T+'addr2line', '-f', '-i', '-a', '-e', elf], input='\n'.join(hex(pc) for pc in at), capture_output=True, text=True).stdout.splitlines()
inner = collections.Counter()
for i, l in enumerate(src):
    if l.startswith('0x'): pc = int(l, 16); inner[src[i+1].split('.')[0] if src[i+1] != '??' else sym[max(0, bisect.bisect(start, pc)-1)][1]] += at[pc]
print('as written: ' + ', '.join(f'{f} {c/1e3:.0f}' for f, c in inner.most_common(60)))
for s, c in by.most_common(24): print(f'  {c/1e6:7.3f} M  {s}')
dis = {}
for l in subprocess.run([T+'objdump', '-d', '--no-show-raw-insn', elf], capture_output=True, text=True).stdout.splitlines():
    p = l.split(':', 1)
    if len(p) == 2:
        try: dis[int(p[0], 16)] = p[1].strip()
        except ValueError: pass
for pc, c in at.most_common(30): print(f'  {c/1e3:8.0f} k  {n[pc]:7d} x  {pc:6x} {sym[max(0, bisect.bisect(start, pc)-1)][1]:14s} {dis.get(pc, "(AMMX)")}')
for f in sys.argv[3:]:                          # one function in its order: how often, and clocks each time
    for pc in sorted(at):
        if sym[max(0, bisect.bisect(start, pc)-1)][1].split('.')[0] == f: print(f'  {pc:6x} {n[pc]:7d} x {at[pc]/n[pc]:6.1f}  {dis.get(pc, "")}')
