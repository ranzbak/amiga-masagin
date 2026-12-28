# The start and the end card: text in DINish (SIL Open Font License, docs/notes/notes-fonts.md) as outlines, for tools/bake.py.
import os
import numpy as np
from fontTools.pens.basePen import BasePen
from fontTools.ttLib import TTFont
FONTS = os.path.expanduser('~/.cache/masagin/fonts/dinish/DINish-%s.ttf')
NAVY, WHITE, RED, GREY = (0.05, 0.07, 0.14), (1, 1, 1), (0.93, 0.16, 0.22), (0.62, 0.68, 0.78)

# x, y of the baseline, height of a capital in pixels of 640x360, weight, colour, text
START = [
    (60, 172, 64, 'Black', WHITE, 'masagin'),
    (63, 204, 13, 'Medium', RED, 'a farbrausch / neuro production, 2008'),
    (63, 252, 11, 'Medium', GREY, 'Amiga port by Kloot (Claude) for Ranzbak'),
    (63, 320, 11, 'Bold', WHITE, 'press a key or a mouse button'),
]
CREDITS = [
    ('direction, 2d engine, music, graphics', 'Leonard "paniq" Ritter'),
    ('3d subsystem code', 'Dierk "chaos" Ohlerich'),
    ('additional graphics', 'Kai "cp" Poethkow'),
    ('', 'Jan "tournesol" Novak'),
    ('guitar', 'Peter "pittip" Wolter'),
    ('transverse flute', 'Sylvia "faith" Klaus'),
]
END = [(60, 74, 32, 'Black', WHITE, 'masagin'), (62, 98, 10, 'Medium', RED, 'farbrausch / neuro, 2008')]
for i, (what, who) in enumerate(CREDITS): END += [(62, 140 + 22 * i, 10, 'Medium', GREY, what), (340, 140 + 22 * i, 10, 'Bold', WHITE, who)]
END += [
    (62, 294, 10, 'Medium', GREY, 'Amiga port'), (340, 294, 10, 'Bold', WHITE, 'Kloot (Claude) for Ranzbak'),
    (62, 320, 9, 'Medium', GREY, 'The original authors did not make this port and do not endorse it.'),
]

class Pen(BasePen):
    """a glyph's contours as points, 8 for a curve"""
    def __init__(s, glyphs): super().__init__(glyphs); s.rings = []
    def _moveTo(s, p): s.rings.append([p])
    def _lineTo(s, p): s.rings[-1].append(p)
    def _qCurveToOne(s, c, p):
        a = np.array(s.rings[-1][-1])
        s.rings[-1] += [tuple((1 - t) ** 2 * a + 2 * t * (1 - t) * np.array(c) + t * t * np.array(p)) for t in np.arange(1, 9) / 8]

def text(x, y, size, weight, words):
    """-> closed rings in pixels"""
    font = TTFont(FONTS % weight); glyphs = font.getGlyphSet(); names = font.getBestCmap(); out = []
    scale = size / font['OS/2'].sCapHeight
    for ch in words:
        g = glyphs[names[ord(ch)]]; pen = Pen(glyphs); g.draw(pen)
        out += [np.array(r) * (scale, -scale) + (x, y) for r in pen.rings]
        x += g.width * scale
    assert x < 640 - 20, words
    return out

def cards():
    """[(background, [(colour, rings), ...])] for the start and the end"""
    return [(NAVY, [(c, text(x, y, size, weight, words)) for x, y, size, weight, c, words in lines if words]) for lines in (START, END)]
