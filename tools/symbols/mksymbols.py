#!/usr/bin/env python3
"""Draws the four message symbols -> src/Library/ra_symbols.h (needs Pillow). Pens: 0 background, 1 black, 2 colour, 3 white.
Two versions: 32 x 32, and 32 x 16 for screens with high pixels (640 x 256)."""
import sys
from PIL import Image, ImageDraw
S = 16
K, C, W = 1, 2, 3
def canvas():
    i = Image.new('P', (32 * S, 32 * S), 0); return i, ImageDraw.Draw(i)
def disc(d, r, col): d.ellipse([(16 - r) * S, (16 - r) * S, (16 + r) * S, (16 + r) * S], fill=col)
def rect(d, x0, y0, x1, y1, col): d.rectangle([x0 * S, y0 * S, x1 * S - 1, y1 * S - 1], fill=col)
def info():
    i, d = canvas(); disc(d, 15.5, K); disc(d, 14, C)
    rect(d, 14, 6, 18, 10, W); rect(d, 12, 12, 18, 14, W); rect(d, 14, 12, 18, 24, W); rect(d, 12, 23, 20, 26, W); return i
def question():
    i, d = canvas(); disc(d, 15.5, K); disc(d, 14, C)
    d.arc([9.5 * S, 5 * S, 22.5 * S, 17 * S], 175, 440, fill=W, width=4 * S)
    rect(d, 14, 15, 18, 20, W); rect(d, 14, 22, 18, 26, W); return i
def warning():
    i, d = canvas()
    d.polygon([(16 * S, 0), (32 * S - 1, 31 * S), (0, 31 * S)], fill=K)
    d.polygon([(16 * S, 3.4 * S), (29.4 * S, 29.6 * S), (2.6 * S, 29.6 * S)], fill=C)
    rect(d, 14, 10, 18, 20, K); rect(d, 14, 22, 18, 26, K); return i
def error():
    i, d = canvas(); disc(d, 15.5, K); disc(d, 14, C)
    for a, b in (((9.5, 9.5), (22.5, 22.5)), ((22.5, 9.5), (9.5, 22.5))):
        d.line([tuple(v * S for v in a), tuple(v * S for v in b)], fill=W, width=int(4.5 * S))
    return i
def shrink(i, h):
    p = i.load(); ph = 32 * S // h; out = []
    for y in range(h):
        row = []
        for x in range(32):
            n = [0] * 4
            for yy in range(0, ph, 2):
                for xx in range(0, S, 2): n[p[x * S + xx, y * ph + yy]] += 1
            row.append(n.index(max(n)))
        out.append(row)
    return out
o = ['/* Made by tools/symbols/mksymbols.py: two planes for each symbol; pens 0 background, 1 black, 2 colour, 3 white. */', '']
sheet = Image.new('RGB', (4 * 36, 72), (170, 170, 170)); cols = [(90, 140, 255), (90, 140, 255), (255, 220, 0), (220, 0, 0)]
for h in (32, 16):
    o.append('static const ULONG ra_symbol%d[4][2][%d] = {' % (h, h))
    for n, f in enumerate((info, question, warning, error)):
        g = shrink(f(), h)
        for y in range(h):
            for x in range(32):
                c = g[y][x]
                if c:
                    v = [None, (0, 0, 0), cols[n], (255, 255, 255)][c]
                    for k in range(32 // h): sheet.putpixel((n * 36 + 2 + x, (0 if h == 32 else 36) + 2 + y * (32 // h) + k), v)
        o.append('    { /* %s */' % f.__name__)
        for p in (0, 1):
            w = ['0x%08X' % sum(((g[y][x] >> p) & 1) << (31 - x) for x in range(32)) for y in range(h)]
            o.append('        { ' + ',\n          '.join(', '.join(w[a:a + 8]) for a in range(0, h, 8)) + ' },')
        o.append('    },')
    o.append('};')
open(sys.argv[1], 'w').write('\n'.join(o) + '\n')
if len(sys.argv) > 2: sheet.resize((144 * 5, 72 * 5), 0).save(sys.argv[2])
