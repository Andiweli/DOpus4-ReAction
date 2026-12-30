#!/usr/bin/env python3
"""Draws the four message symbols -> src/Library/ra_symbols.h (needs Pillow; second argument: a preview picture).

A symbol has four materials: 0 the background of the window, 1 the rim, 2 the colour, 3 the sign in the middle. It is drawn
32 times as large; every pixel then gets the "tone" (mix of two materials) that is nearest to what it covers. So the edges
are smooth: ra_lib.c mixes the real colours, the one of the window included, and asks the screen for them.
Two versions: 32 x 32, and 32 x 16 for screens with high pixels (640 x 256)."""
import math, sys
from PIL import Image, ImageDraw

S = 32
BG, RIM, COL, SIGN = range(4)
# tones: the four materials and the mixes of neighbours; (material, material, sixteenths of the second one)
TONES = [(0, 0, 0), (1, 1, 0), (2, 2, 0), (3, 3, 0)]
for a, b in ((BG, RIM), (RIM, COL), (COL, SIGN)): TONES += [(a, b, 4), (a, b, 8), (a, b, 12)]
TONES += [(0, 0, 0)] * (16 - len(TONES))

def canvas():
    i = Image.new('P', (32 * S, 32 * S), BG); return i, ImageDraw.Draw(i)
def disc(d, r, col, x=16, y=16): d.ellipse([(x - r) * S, (y - r) * S, (x + r) * S - 1, (y + r) * S - 1], fill=col)
def rect(d, x0, y0, x1, y1, col): d.rectangle([x0 * S, y0 * S, x1 * S - 1, y1 * S - 1], fill=col)
def line(d, pts, w, col):
    """a line with round ends"""
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        n = max(1, int(math.hypot(x1 - x0, y1 - y0) * S / 4))
        for k in range(n + 1): disc(d, w / 2, col, x0 + (x1 - x0) * k / n, y0 + (y1 - y0) * k / n)
def button(d): disc(d, 15.5, RIM); disc(d, 14, COL)

def info():
    i, d = canvas(); button(d)
    disc(d, 2.3, SIGN, 16, 8.6)
    rect(d, 12, 13, 18, 15.6, SIGN); rect(d, 14, 13, 18, 24.5, SIGN); rect(d, 11.5, 22, 20.5, 24.6, SIGN); return i
def question():
    i, d = canvas(); button(d)
    p = [(16 + 4.4 * math.cos(math.radians(a)), 11.4 + 4.4 * math.sin(math.radians(a))) for a in range(190, 395, 5)]
    line(d, p + [(17.4, 16.0), (16, 17.6), (16, 18.8)], 3.8, SIGN)
    disc(d, 2.3, SIGN, 16, 24.2); return i
def warning():
    i, d = canvas()
    line(d, [(16, 2.7), (29.4, 28.9), (2.6, 28.9), (16, 2.7)], 4.4, RIM)
    d.polygon([(16 * S, 2.7 * S), (29.4 * S, 28.9 * S), (2.6 * S, 28.9 * S)], fill=COL)
    line(d, [(16, 2.7), (29.4, 28.9), (2.6, 28.9), (16, 2.7)], 1.6, COL)
    d.polygon([(13.7 * S, 10.5 * S), (18.3 * S, 10.5 * S), (17.3 * S, 20.5 * S), (14.7 * S, 20.5 * S)], fill=SIGN)
    disc(d, 2.3, SIGN, 16, 10.6); disc(d, 1.3, SIGN, 16, 20.3)
    disc(d, 2.1, SIGN, 16, 25.1); return i
def error():
    i, d = canvas(); button(d)
    line(d, [(10.4, 10.4), (21.6, 21.6)], 4, SIGN); line(d, [(21.6, 10.4), (10.4, 21.6)], 4, SIGN); return i

def shrink(i, h):
    p = i.load(); ph = 32 * S // h; out = []
    for y in range(h):
        row = []
        for x in range(32):
            n = [0] * 4
            for yy in range(0, ph, 2):
                for xx in range(0, S, 2): n[p[x * S + xx, y * ph + yy]] += 1
            t = sum(n); n = [v / t for v in n]; best = None
            for k, (a, b, w) in enumerate(TONES[:13]):
                m = [0] * 4; m[a] += 1 - w / 16; m[b] += w / 16
                e = sum((u - v) ** 2 for u, v in zip(m, n))
                if best is None or e < best[0] - 1e-9: best = (e, k)
            row.append(best[1])
        out.append(row)
    return out

if __name__ == '__main__':
    names = ['info', 'question', 'warning', 'error']
    # preview only; the colours are in ra_lib.c: rim, colour, sign
    cols = [((0x18, 0x38, 0x90), (0x40, 0x78, 0xf0), (255, 255, 255))] * 2 + [((0x80, 0x58, 0), (0xff, 0xd0, 0x20), (0, 0, 0)),
            ((0x80, 0, 0), (0xdc, 0x18, 0x18), (255, 255, 255))]
    grey = (153, 153, 153)
    o = ['/*', ' * Made by tools/symbols/mksymbols.py: four planes for each symbol, every pixel is the number of a tone. A tone is a mix',
         ' * of two materials (0 background, 1 rim, 2 colour, 3 sign): first, second, sixteenths of the second one.', ' */', '',
         'static const UBYTE ra_tones[13][3] = { ' + ', '.join('{ %d, %d, %d }' % t for t in TONES[:13]).replace('}, { 0, 1, 4', '},\n                                       { 0, 1, 4').replace('}, { 2, 3, 4', '},\n                                       { 2, 3, 4') + ' };', '']
    sheet = Image.new('RGB', (4 * 36, 72), grey)
    for h in (32, 16):
        o.append('static const ULONG ra_symbol%d[4][4][%d] = {' % (h, h))
        for n, f in enumerate((info, question, warning, error)):
            g = shrink(f(), h); mat = (grey,) + cols[n]
            for y in range(h):
                for x in range(32):
                    a, b, w = TONES[g[y][x]]
                    v = tuple((mat[a][c] * (16 - w) + mat[b][c] * w) // 16 for c in range(3))
                    for k in range(32 // h): sheet.putpixel((n * 36 + 2 + x, (0 if h == 32 else 36) + 2 + y * (32 // h) + k), v)
            o.append('    { /* %s */' % names[n])
            for p in range(4):
                w = ['0x%08X' % sum(((g[y][x] >> p) & 1) << (31 - x) for x in range(32)) for y in range(h)]
                o.append('        { ' + ',\n          '.join(', '.join(w[a:a + 8]) for a in range(0, h, 8)) + ' },')
            o.append('    },')
        o.append('};')
    open(sys.argv[1], 'w').write('\n'.join(o) + '\n')
    if len(sys.argv) > 2:
        s = Image.new('RGB', (144 * 6, 72 * 6 + 80), grey); s.paste(sheet.resize((144 * 6, 72 * 6), 0), (0, 0)); s.paste(sheet, (10, 72 * 6 + 4)); s.save(sys.argv[2])
