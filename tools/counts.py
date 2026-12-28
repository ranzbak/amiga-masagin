# What the demo asks of the renderer, scene by scene, and what docs/bench.md makes of that in pictures a second.
# usage: python3 -I tools/counts.py DAT         after make build/host; two tables, without and with blur
import os, sys; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'bench'))
import numpy as np
import budget
AGA = 22.2                                      # clocks a pixel, to an index and to planes, on average
COLUMNS = {'points': ['points'], 'edges': ['edges'], 'crossings': ['hits', 'clamped'], 'marked blocks': ['blocks'], 'runs': ['fullruns', 'blendruns']}

for name, how in ('without blur', ['-b', '1']), ('with blur', []):
    full, half = budget.count(sys.argv[1], *how), budget.count(sys.argv[1], '-h', *how); scene = np.array([int(r['t'] / budget.SCENE) for r in full])
    data = [np.array([sum(r[k] for k in ks) for r in full]) for ks in COLUMNS.values()]
    speed = [budget.HZ / np.array([budget.clocks(r, size) + send for r in rs]) for rs, size, send in ((full, 1., budget.COPY), (half, .25, 320 * 180 * AGA))]
    print('\n**640x360 %s, median / 90th percentile; pictures a second, median / 10th percentile**\n\n| # | scene | %s | 640x360 | 320x180 |\n|---|---|%s' % (name, ' | '.join(COLUMNS), '---|' * 7))
    for s in list(range(16)) + [None]:
        of = scene == s if s is not None else scene >= 0
        print('| %s | %s |' % (('', 'whole demo') if s is None else (s + 1, budget.NAMES[s])), ' | '.join('%d / %d' % tuple(np.percentile(d[of], (50, 90))) for d in data),
              '|', ' | '.join('%.1f / %.1f' % tuple(np.percentile(v[of], (50, 10))) for v in speed), '|')
