#!/usr/bin/env python3
"""budget.py: pictures a second in each scene, from what the 946 sample pictures of docs/plan.md are made of (build/bench/count.csv, half.csv,
   skips.csv: make -f tools/bench/bench.mk count) and the clocks that bench.sh measured. docs/bench.md says where each number comes from."""
import csv, os
import numpy as np
PLAN = os.environ.get('PLAN', os.path.expanduser('~/.cache/masagin/plan'))
HZ, SCENE = 113.44e6, 64 * 60 / 130
NAMES = 'flutepart bellydub mysticdub stallingangle sidrevival betterland sugarfairy itsallright eternalhappiness turbulences aurevoir readysteadygo evolution alienvisit showdown credits'.split()
EDGEWORK = 2.5e6                                        # rule 2: fewer sample lines when the edges of a picture take more, set-up aside: that stays
# Clocks for one of each. A pixel of a run and its kinds: bench.sh, warm. The others: fitted to the pictures of the demo that bench.sh drew, cache
# misses and all. walk: each band looks at every shape; walkin: more if it is in there (some of that is the bench's clock). clear: for a picture of 640x360; flat, tilted: a point moved in whole numbers, in floats with a division, bench.sh, cold. skip: for a block of 8 pixels that stays; aga: a pixel to an index, to planes
COST = {'AMMX': dict(points=42, edges=106, rings=105, shapes=550, shapebands=525, pieces=90, hits=30.5, clamped=13.5, leftrows=149,
                     flat=48, tilted=186, rows=197, blocks=87, fullruns=86, blendruns=86, fullpx=.95, blendpx=1.75, blendnew=33, ramppx=5.6, rampblendpx=12, clear=185e3, walk=33, walkin=87, skip=20, aga=48)}
COST['C'] = dict(COST['AMMX'], hits=41, blocks=215, rows=230, fullruns=130, blendruns=130, fullpx=1.4, blendpx=2.9, blendnew=45, ramppx=22.3, rampblendpx=82)
MADE, EDGES, SPANS = ('shapes', 'rings', 'points', 'edges'), ('shapebands', 'pieces', 'hits', 'clamped', 'leftrows'), ('rows', 'blocks', 'fullruns', 'blendruns', 'fullpx', 'blendpx', 'blendnew', 'ramppx', 'rampblendpx')

def read(f):
    out = {}
    for r in csv.DictReader(open('build/bench/' + f)):
        out.setdefault(float(r['t']), {})[int(r.get('lines', 0))] = {k: float(v) for k, v in r.items()}
    return out
def part(r, c, keys): return sum(c[k] * r[k] for k in keys)
def draw(p, c, tilt, size=1.):
    """clocks for a picture, by parts, and how many sample lines a row it gets"""
    for lines in (4, 2, 1):
        r = p[lines]; made = part(r, c, MADE) + r['points'] * c['tilted' if tilt else 'flat']; e = part(r, c, EDGES)
        if e < EDGEWORK: break
    walk = c['walk'] * r['shapes'] * 45 * size ** .5 + c['walkin'] * r['shapebands']
    return np.array([made, part(r, c, EDGES), part(r, c, SPANS) + walk, c['clear'] * size, lines])
def fps(clocks): return HZ / clocks
def columns(a): return '%5.1f /%5.1f /%3.0f %%' % (np.median(a), np.percentile(a, 10), 100 * np.mean(a < 15))
def table(name, heads, scene, clocks):
    """clocks: for each column an array over the pictures"""
    print('\n**%s**\n\n| # | scene | %s |\n|---|---|%s' % (name, ' | '.join(heads), '---|' * len(heads)))
    for s in range(1, 17): print('| %2d | %-16s |' % (s, NAMES[s - 1]), ' | '.join(columns(fps(c[scene == s])) for c in clocks), '|')
    print('|    | whole demo       |', ' | '.join(columns(fps(c)) for c in clocks), '|')

if __name__ == '__main__':
    full, half, skips = read('count.csv'), read('half.csv'), read('skips.csv')
    tilts = {float(r['t']): abs(float(r['tilt'])) > 1e-4 for f in 'ab' for r in csv.DictReader(open(PLAN + '/data/m_%s.csv' % f))}      # the plan's list
    times = sorted(full); scene = np.array([int(t / SCENE) + 1 for t in times])
    skip = np.array([skips[t][0]['skipany'] / 28800 for t in times])
    for by in ('AMMX', 'C'):
        c = COST[by]; d = np.array([draw(full[t], c, tilts[t]) for t in times]); work = d[:, :4].sum(1)
        print('\n==', by, '  set-up, edges, spans, clear: median %s, 90th percentile %s (M clocks)' % tuple(' '.join('%.2f' % (x / 1e6) for x in np.percentile(d[:, :4], q, axis=0)) for q in (50, 90)))
        print('4, 2, 1 sample lines a row: %s %% of the pictures' % ' '.join('%.0f' % (100 * np.mean(d[:, 4] == n)) for n in (4, 2, 1)))
        heads = ['copy %s M, x%s' % (c_, f) for c_ in (1.8, 2.8) for f in (1, 1.25)]
        table('640x360, %s, every block copied' % by, heads, scene,
              [(work + copy) * f for copy in (1.8e6, 2.8e6) for f in (1, 1.25)])
        table('640x360, %s, blocks that stay left out' % by, heads, scene, [(work + copy * (1 - skip) + c['skip'] * 28800 * skip) * f for copy in (1.8e6, 2.8e6) for f in (1, 1.25)])
        h = np.array([draw(half[t], c, tilts[t], .25) for t in times])[:, :4].sum(1) + 320 * 180 * c['aga']
        table('320x180 for AGA, %s' % by, ['x1', 'x1.25'], scene, [h, h * 1.25])
