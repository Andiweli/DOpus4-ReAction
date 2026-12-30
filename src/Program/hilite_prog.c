/* The Hilite core (src/Hilite/hilitecore.h) compiled into DirectoryOpus: syntax colouring + Markdown for the viewer (see view_hilite() in view.c). */
#include "dopus.h"
#include <strings.h>
#include "../Hilite/hilitecore.h"

/*
 * The colouring asks for ANSI colours (ESC[31m red ... ESC[36m cyan), but the console simply draws ESC[3Xm in
 * pen X of the screen, whatever colour that pen has: with a typical DOpus palette "blue" came out orange on grey.
 * hilite_fit_pens() looks at the real colours of screen SCR and rewrites ESC[3Xm in BUF (N bytes, in place, same
 * length): a pen that is clearly lighter or darker than the background (pen 0) is kept; an unreadable one (or one
 * the screen does not have) is replaced by the readable pen closest to the intended colour, preferring pens no
 * other colour uses, so comments, strings, keywords... stay distinguishable.
 */
#define HL_READABLE(p) ((p) < npens && (lum[p] > lum[0] ? lum[p] - lum[0] : lum[0] - lum[p]) >= 64)
void hilite_fit_pens(char *buf, long n, struct Screen *scr)
{
    static const UBYTE want[8][3] = { { 0, 0, 0 },     { 210, 30, 30 },  { 20, 160, 20 }, { 190, 150, 0 },
                                      { 30, 60, 220 }, { 190, 30, 190 }, { 0, 160, 190 }, { 255, 255, 255 } };
    UBYTE map[8], rgb[8][3], used[8];
    long lum[8];
    ULONG c[3];
    long i, npens, k, p, best, bestd, d;
    int same = 1;

    if (!scr || !buf || n < 5) return;
    npens = 1L << scr->RastPort.BitMap->Depth;
    if (npens > 8) npens = 8;
    if (npens < 2) return;
    for (p = 0; p < 8; p++) {
        used[p] = 0;
        lum[p] = 0;
        if (p >= npens) continue;
        GetRGB32(scr->ViewPort.ColorMap, p, 1, c);
        rgb[p][0] = c[0] >> 24;
        rgb[p][1] = c[1] >> 24;
        rgb[p][2] = c[2] >> 24;
        lum[p] = (299 * rgb[p][0] + 587 * rgb[p][1] + 114 * rgb[p][2]) / 1000;
    }
    for (k = 1; k < 7; k++)
        if (HL_READABLE(k)) used[k] = 1;
    map[0] = 0;
    map[7] = 7;
    for (k = 1; k < 7; k++) {
        if (HL_READABLE(k)) {
            map[k] = k;
            continue;
        }
        best = 1;
        bestd = 0x7fffffff;
        for (p = 1; p < npens; p++) {
            if (!HL_READABLE(p)) continue;
            d = used[p] ? 0x100000 : 0;
            for (i = 0; i < 3; i++) d += ((long)rgb[p][i] - want[k][i]) * ((long)rgb[p][i] - want[k][i]);
            if (d < bestd) {
                bestd = d;
                best = p;
            }
        }
        map[k] = best;
        used[best] = 1;
        same = 0;
    }
    if (same) return;
    for (i = 0; i + 4 < n; i++)
        if (buf[i] == 0x1b && buf[i + 1] == '[' && buf[i + 2] == '3' && buf[i + 3] >= '1' && buf[i + 3] <= '6' &&
            buf[i + 4] == 'm')
            buf[i + 3] = '0' + map[buf[i + 3] - '0'];
}
#undef HL_READABLE
