# What the demo asks of the renderer, scene by scene, and what docs/bench.md makes of that in pictures a second.
# usage: python3 -I tools/counts.py DAT         after make build/host; two tables, without and with blur
import csv, os, subprocess, sys; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'bench'))
import numpy as np
import budget
C = budget.COST['AMMX']; COPY = 1.8e6
MASK = 8                                        # clocks for a block of 4 pixels of a shape that goes by the mask: a guess, not measured
COLUMNS = {'points': ['points'], 'edges': ['edges'], 'crossings': ['hits', 'clamped'], 'marked blocks': ['blocks'], 'runs': ['fullruns', 'blendruns']}

def count(*how):
    out = subprocess.run([os.path.join(os.path.dirname(os.path.abspath(__file__)), '../build/host'), *how, sys.argv[1], 'count'], check=True, capture_output=True, text=True).stdout
    return [{k: float(v) for k, v in r.items()} for r in csv.DictReader(out.splitlines())]
def clocks(r, size=1.):
    made = budget.part(r, C, budget.MADE) + (r['points'] - r['tilted']) * C['flat'] + r['tilted'] * C['tilted']
    walk = C['walk'] * r['shapes'] * 45 * size ** .5 + C['walkin'] * r['shapebands']
    return made + budget.part(r, C, budget.EDGES) + budget.part(r, C, budget.SPANS) + walk + MASK * r['masked'] + C['clear'] * size + (COPY if size == 1 else 320 * 180 * C['aga'])

if __name__ == '__main__':
    for name, how in ('without blur', ['-b', '1']), ('with blur', []):
        full, half = count(*how), count('-h', *how); scene = np.array([int(r['t'] / budget.SCENE) for r in full])
        data = [np.array([sum(r[k] for k in ks) for r in full]) for ks in COLUMNS.values()]
        speed = [budget.fps(np.array([clocks(r, size) for r in rs])) for rs, size in ((full, 1.), (half, .25))]
        print('\n**640x360 %s, median / 90th percentile; pictures a second, median / 10th percentile**\n\n| # | scene | %s | 640x360 | 320x180 |\n|---|---|%s' % (name, ' | '.join(COLUMNS), '---|' * 7))
        for s in list(range(16)) + [None]:
            of = scene == s if s is not None else scene >= 0
            print('| %s | %s |' % (('', 'whole demo') if s is None else (s + 1, budget.NAMES[s])), ' | '.join('%d / %d' % tuple(np.percentile(d[of], (50, 90))) for d in data),
                  '|', ' | '.join('%.1f / %.1f' % tuple(np.percentile(v[of], (50, 10))) for v in speed), '|')
