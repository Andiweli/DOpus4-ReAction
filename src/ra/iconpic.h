/*
 * iconpic.h - the image of an icon as a picture with a transparent background. Included by DOpus_Icon/raicon.c and
 * Program/radialogs.c. GPL, see ra.h.
 */

/* Double the size of a picture of W x H pixels. Slanted edges are followed (Scale2x), so that no new colours are needed. */
static void icon_double(UWORD *from, UWORD *to, int w, int h)
{
    int x, y, w2 = w * 2;
    UWORD c, up, down, left, right;

    for (y = 0; y < h; y++, to += w2) {
        for (x = 0; x < w; x++, from++, to += 2) {
            c = *from;
            up = y ? from[-w] : c;
            down = (y < h - 1) ? from[w] : c;
            left = x ? from[-1] : c;
            right = (x < w - 1) ? from[1] : c;
            to[0] = to[1] = to[w2] = to[w2 + 1] = c;
            if (up == down || left == right) continue;
            if (left == up) to[0] = left;
            if (up == right) to[1] = right;
            if (left == down) to[w2] = left;
            if (down == right) to[w2 + 1] = right;
        }
    }
}

/*
 * Picture P shows IMAGE, SCALE = 1 or 2 times as large. MASK = the mask of icon.library or NULL: then the pixels with
 * the colour of the background that touch the edge are the ones around the icon.
 */
static int icon_picture(struct RaGui *g, struct RaPicture *p, struct Image *image, PLANEPTR mask, int scale)
{
    struct RastPort rp;
    struct BitMap *bm;
    UWORD *pix, *all; /* pen + 256 * mask */
    UBYTE *pens, *masks;
    UWORD count[256];
    int w = image->Width, h = image->Height, depth = g->dri->dri_Depth, x, y, a, b, row = ((w + 15) >> 4) * 2, num = w * h, more;

    if (depth > 8) depth = 8;
    if (!p->mask && !ra_picalloc(g, p, w * scale, h * scale, depth)) return (0);
    if (!(all = AllocVec(num * 5 * sizeof(UWORD) + num * 8, MEMF_ANY | MEMF_CLEAR))) return (0);
    if (!(bm = AllocBitMap(w, h, depth, BMF_CLEAR, NULL))) {
        FreeVec(all);
        return (0);
    }
    InitRastPort(&rp);
    rp.BitMap = bm;
    DrawImage(&rp, image, -image->LeftEdge, -image->TopEdge);
    WaitBlit();
    if (mask) { /* AROS: the masks of old icons are (nearly) empty */
        for (a = b = 0; a < row * h; a++)
            for (x = mask[a]; x; x &= x - 1) b++;
        if (b < num / 8) mask = NULL;
    }
    for (y = 0, pix = all; y < h; y++) {
        for (x = 0; x < w; x++, pix++) {
            for (a = b = 0; a < depth; a++)
                if (bm->Planes[a][y * bm->BytesPerRow + (x >> 3)] & (0x80 >> (x & 7))) b |= 1 << a;
            if (!mask || (mask[y * row + (x >> 3)] & (0x80 >> (x & 7)))) b |= 256;
            *pix = b;
        }
    }
    FreeBitMap(bm);
    if (mask) { /* outside the mask is nothing but the transparent colour; if not, the mask is wrong (AROS, 16 colours) */
        memset(count, 0, sizeof(count));
        for (a = x = y = 0; a < num; a++) {
            if (all[a] & 256) continue;
            x++;
            if (++count[all[a]] > y) y = count[all[a]];
        }
        if (y < x - x / 4) {
            for (a = 0; a < num; a++) all[a] |= 256;
            mask = NULL;
        }
    }
    for (more = !mask; more;) {
        for (y = more = 0, pix = all; y < h; y++) {
            for (x = 0; x < w; x++, pix++) {
                if (*pix != 256 + g->dri->dri_Pens[BACKGROUNDPEN]) continue;
                if (x && x < w - 1 && y && y < h - 1 && (pix[-1] & 256) && (pix[1] & 256) && (pix[-w] & 256) && (pix[w] & 256))
                    continue;
                *pix = 0;
                more = 1;
            }
        }
    }
    pix = all;
    if (scale > 1) {
        icon_double(all, all + num, w, h);
        pix += num;
        num *= 4;
    }
    pens = (UBYTE *)(all + w * h * 5);
    masks = pens + num;
    for (a = 0; a < num; a++) {
        pens[a] = pix[a];
        masks[a] = pix[a] >> 8;
    }
    ra_picpixels(p, pens, masks);
    FreeVec(all);
    return (1);
}
