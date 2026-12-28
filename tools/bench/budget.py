#!/usr/bin/env python3
"""budget.py DAT: the pictures that bench.sh measured, against what the costs below make of what build/host counts in them. tools/counts.py makes
   pictures a second of the costs for each scene; docs/bench.md says how good they are"""
import csv, os, subprocess, sys
HZ, SCENE, COPY = 113.44e6, 64 * 60 / 130, 1.8e6       # COPY: a picture of 640x360 to the card
NAMES = 'flutepart bellydub mysticdub stallingangle sidrevival betterland sugarfairy itsallright eternalhappiness turbulences aurevoir readysteadygo evolution alienvisit showdown credits'.split()
# clocks for one of each with AMMX, fitted to the pictures below, cache misses and all; clear: a picture of 640x360
COST = {'points': 202, 'tilted': 82.7, 'edges': 149, 'rings': 100, 'shapes': 1500, 'views': 1130, 'shapebands': 425, 'pieces': 171,
        'hits': 22.4, 'clamped': 7.83, 'rows': 307, 'blocks': 20.6, 'fullruns': 37.1, 'blendruns': 209, 'fullpx': 0.753, 'blendpx': 0.988, 'blendnew': 12.8,
        'chunks': 11.8, 'stillpx': 0.999, 'stillblendpx': 12.1, 'masked': 11.9, 'clear': 109000,
        'looks': 180}     # not fitted: sight(), pick() and the points it copies by PROFILE=1 at 77.75, 80.25 and 370.75 s
# M clocks of play_frame() in the simulation, caches empty before each: time, as the player draws it, and without copies where it draws some
MEASURED = [(23.25, 3.13, 2.48), (28.25, 4.10, 3.52), (41.75, 3.05, 0), (37.75, 6.09, 0), (73.75, 9.40, 0), (60.25, 21.51, 0),
            (90.75, 2.85, 1.65), (89.25, 5.86, 0), (121.75, 4.86, 0), (139.25, 15.15, 0), (158.25, 4.94, 2.67), (174.25, 3.77, 0),
            (183.75, 4.82, 0), (198.25, 7.56, 0), (223.25, 1.16, 0.96), (225.75, 3.34, 0), (264.25, 7.05, 0), (252.75, 11.32, 0),
            (275.25, 7.84, 0), (291.25, 10.08, 0), (309.75, 5.40, 0), (309.25, 4.91, 0), (336.75, 3.59, 0), (349.25, 18.31, 0),
            (365.75, 10.96, 0), (374.75, 10.82, 0), (411.25, 5.64, 0), (406.75, 6.73, 0), (435.75, 5.57, 0), (424.75, 15.74, 0),
            (451.25, 0.67, 0), (458.75, 0.94, 0)]

def count(dat, *how):
    """what the pictures of the demo ask of the renderer, one each 0.5 s"""
    out = subprocess.run([os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../build/host'), *how, dat, 'count'], check=True, capture_output=True, text=True).stdout
    return [{k: float(v) for k, v in r.items()} for r in csv.DictReader(out.splitlines())]
def clocks(r, size=1.):
    return sum(c * r[k] for k, c in COST.items() if k != 'clear') + COST['clear'] * size

if __name__ == '__main__':
    still, drawn = ({r['t']: r for r in count(sys.argv[1], *how)} for how in (['-w', '-b', '1'], ['-w']))        # -w: they were measured with what nobody sees
    print('| # | scene | s | M clocks | costs say | pictures a second | without blur |\n|---|---|---|---|---|---|---|')
    for t, m, without in MEASURED:
        fps = lambda m: HZ / (m * 1e6 + COPY)
        print('| %d | %s | %.2f | %.2f | %.2f | %.1f | %s |' % (int(t / SCENE) + 1, NAMES[int(t / SCENE)], t, m, clocks(drawn[t]) / 1e6, fps(m), '%.2f: %.1f' % (without, fps(without)) if without else ''))
