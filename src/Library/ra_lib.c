/* ra_lib.c - ReAction version of DOpus's message requester (dopus.library). GPL, see ../ra/ra.h. */

#include "dopuslib.h"
#include <dopus/filereq.h>
#include "../ra/ra.c"
#include "ra_symbols.h"

#define RASR_STRING 100
#define RASR_GLASS  101
#define RASR_MAXGADS 16

/*
 * Copy TEXT to BUF with a line break wherever a line gets wider than WIDTH pixels, at a blank if there is one, or longer
 * than CHARS characters (only at a blank: a long name stays in one piece).
 * BUF needs strlen(TEXT) * 2 + 1 bytes. Returns the number of lines.
 */
static int ra_wrap(struct RastPort *rp, char *text, char *buf, int width, int chars)
{
    int lines = 1, len, brk;

    while (*text) {
        for (len = 0, brk = 0; text[len] && text[len] != '\n'; len++) {
            if (text[len] == ' ') brk = len;
            if ((len >= chars && brk) || TextLength(rp, text, len + 1) > width) break;
        }
        if (text[len] && text[len] != '\n') {
            if (brk)
                len = brk;
            else if (!len)
                len = 1;
        }
        CopyMem(text, buf, len);
        buf += len;
        text += len;
        if (*text) {
            if (*text == '\n' || *text == ' ') text++;
            if (*text) {
                *buf++ = '\n';
                ++lines;
            }
        }
    }
    *buf = 0;
    return (lines);
}

/* The magnifying glass button: choose the file or directory with DOpus's file requester. */
static void ra_glass(struct RaGui *g, Object *string, int flags, int max)
{
    struct DOpusFileReq filereq;
    char text[300], dirbuf[300], filebuf[FILEBUF_SIZE], *ptr;

    ra_getstring(string, text, 256);
    memset(&filereq, 0, sizeof(filereq));
    filereq.dirbuf = dirbuf;
    filereq.filebuf = filebuf;
    filereq.window = g->win;
    filereq.x = -2;
    filereq.y = -2;
    filereq.lines = 15;
    filereq.flags = (flags & SRF_DIRGLASS) ? DFRF_DIRREQ : 0;
    filereq.title = string_table[(flags & SRF_DIRGLASS) ? STR_SELECT_DIR : STR_SELECT_FILE];
    filereq.filearraykey = NULL;

    filebuf[0] = 0;
    LStrCpy(dirbuf, text);
    if (!(flags & SRF_DIRGLASS)) {
        if ((ptr = DoBaseName(dirbuf)) > dirbuf) {
            LStrnCpy(filebuf, ptr, FILEBUF_SIZE - 1);
            filebuf[FILEBUF_SIZE - 1] = 0;
            *ptr = 0;
        }
        else if (DoCheckExist(dirbuf, NULL) < 1) {
            dirbuf[0] = 0;
            LStrnCpy(filebuf, text, FILEBUF_SIZE - 1);
            filebuf[FILEBUF_SIZE - 1] = 0;
        }
    }

    ra_busy(g, 1);
    if (DoFileRequest(&filereq)) {
        if (!(flags & SRF_DIRGLASS)) DoTackOn(dirbuf, filebuf, 256);
        if (strlen(dirbuf) <= max) ra_set(g, string, STRINGA_TextVal, (ULONG)dirbuf, TAG_END);
    }
    ra_busy(g, 0);
}

#define RASR_LINELEN 38 /* characters in a line of a message */

#define RASY_TONES 13

/* The symbol of a message: its picture and the pens it was drawn with, one for each tone (ra_symbols.h) */
struct RaSymbol {
    struct RaPicture pic;
    int num;                /* which one */
    int mat[4][3];          /* red, green, blue of the background, rim, colour and sign */
    int pen[RASY_TONES];    /* tone 0 = the background: transparent */
    LONG got[RASY_TONES];   /* to be given back; -1 = none */
};

/* A pen for the colour RGB (red, green, blue). Returns how far the colour of the screen is away from it. */
static ULONG ra_getpen(struct ColorMap *cm, int *rgb, int *pen, LONG *got)
{
    ULONG real[3], err = 0;
    int a, d;

#define RA_C32(n) ((ULONG)(n) * 0x01010101)
    *got = ObtainBestPen(cm, RA_C32(rgb[0]), RA_C32(rgb[1]), RA_C32(rgb[2]), OBP_Precision, PRECISION_EXACT,
                         OBP_FailIfBad, FALSE, TAG_END);
    *pen = (*got >= 0) ? *got : FindColor(cm, RA_C32(rgb[0]), RA_C32(rgb[1]), RA_C32(rgb[2]), -1);
    GetRGB32(cm, *pen, 1, real);
    for (a = 0; a < 3; a++) {
        d = (int)(real[a] >> 24) - rgb[a];
        err += d * d;
    }
    return (err);
}

/* Give the pens FIRST and all after it back. */
static void ra_freesymbol(struct ColorMap *cm, struct RaSymbol *s, int first)
{
    int a;

    for (a = first; a < RASY_TONES; a++) {
        if (s->got[a] >= 0) ReleasePen(cm, s->got[a]);
        s->got[a] = -1;
    }
}

/* Mix the tones and draw the symbol with them. */
static void ra_drawsymbol(struct ColorMap *cm, struct RaSymbol *s)
{
    ULONG *data, bits, mask;
    const ULONG *src;
    int a, b, p, y, w, h = s->pic.height, mix[3];

    /* without a similar colour an edge is as hard as the pixels are */
    for (a = 4; a < RASY_TONES; a++) {
        w = ra_tones[a][2];
        for (b = 0; b < 3; b++)
            mix[b] = (s->mat[ra_tones[a][0]][b] * (16 - w) + s->mat[ra_tones[a][1]][b] * w) / 16;
        if (ra_getpen(cm, mix, &s->pen[a], &s->got[a]) > 3 * 24 * 24)
            s->pen[a] = s->pen[ra_tones[a][(w < 8) ? 0 : 1]];
    }

    src = (h == 16) ? &ra_symbol16[s->num][0][0] : &ra_symbol32[s->num][0][0];
    for (p = 0; p <= s->pic.bitmap.Depth; p++) { /* the last one is the mask */
        data = (ULONG *)((p < s->pic.bitmap.Depth) ? s->pic.bitmap.Planes[p] : s->pic.mask);
        for (y = 0; y < h; y++) {
            bits = 0;
            for (a = 1; a < RASY_TONES; a++) {
                if (s->pen[a] < 0 || (p < s->pic.bitmap.Depth && !(s->pen[a] & (1 << p)))) continue;
                mask = 0xffffffff;
                for (b = 0; b < 4; b++) mask &= (a & (1 << b)) ? src[b * h + y] : ~src[b * h + y];
                bits |= mask;
            }
            *data++ = bits;
        }
    }
}

/*
 * Symbol NUM as a picture in the depth of the screen (requester.class V47 has symbols too, but on a real Amiga it ended
 * in alert 0100000F, a bad FreeMem()). Around it the background of the window is seen, whatever it looks like. Its edges
 * are smooth: they use colours between the symbol and the background, if the screen has them or has pens free for them.
 * Returns NULL if there is no symbol.
 */
static Object *ra_symbol(struct RaGui *g, struct RaSymbol *s, int num)
{
    static const UBYTE colours[4][3][3] = { /* rim, colour, sign */
                                            { { 0x18, 0x38, 0x90 }, { 0x40, 0x78, 0xf0 }, { 0xff, 0xff, 0xff } },
                                            { { 0x18, 0x38, 0x90 }, { 0x40, 0x78, 0xf0 }, { 0xff, 0xff, 0xff } },
                                            { { 0x80, 0x58, 0x00 }, { 0xff, 0xd0, 0x20 }, { 0x00, 0x00, 0x00 } },
                                            { { 0x80, 0x00, 0x00 }, { 0xdc, 0x18, 0x18 }, { 0xff, 0xff, 0xff } }
    };
    struct ColorMap *cm = g->screen->ViewPort.ColorMap;
    ULONG rgb[3];
    int a, b;

    /* high pixels, as with 640 x 256: half the lines */
    a = (g->dri->dri_Resolution.Y * 2 >= g->dri->dri_Resolution.X * 3) ? 16 : 32;
    if (!ra_picalloc(g, &s->pic, 32, a, g->dri->dri_Depth)) return (NULL);

    s->num = num;
    s->pen[0] = -1;
    GetRGB32(cm, g->dri->dri_Pens[BACKGROUNDPEN], 1, rgb);
    for (b = 0; b < 3; b++) s->mat[0][b] = rgb[b] >> 24;
    for (a = 1; a < 4; a++) {
        for (b = 0; b < 3; b++) s->mat[a][b] = colours[num][a - 1][b];
        ra_getpen(cm, s->mat[a], &s->pen[a], &s->got[a]);
        GetRGB32(cm, s->pen[a], 1, rgb); /* mix with what the screen really shows */
        for (b = 0; b < 3; b++) s->mat[a][b] = rgb[b] >> 24;
    }
    ra_drawsymbol(cm, s);
    return (ra_picture(g, &s->pic, NULL));
}

/*
 * The user can choose a pattern or a picture as the background of all ReAction windows. If its colours are other ones than
 * the pen for backgrounds, the edges of the symbol are mixed with them: look at the margin of the open window.
 */
static void ra_matchsymbol(struct RaGui *g, struct RaSymbol *s, Object *root)
{
    struct ColorMap *cm = g->screen->ViewPort.ColorMap;
    struct Window *win = g->win;
    ULONG rgb[3];
    int a, b, sum[3], num = 0, pen, diff = 0;

    if (GetBitMapAttr(win->RPort->BitMap, BMA_DEPTH) > 8) return; /* no pens to be read */
    sum[0] = sum[1] = sum[2] = 0;
    for (a = win->BorderLeft + 1; a < win->Width - win->BorderRight - 1; a += 5, num++) {
        pen = ReadPixel(win->RPort, a, win->BorderTop + (num & 1));
        if (pen < 0 || pen > 255) return;
        GetRGB32(cm, pen, 1, rgb);
        for (b = 0; b < 3; b++) sum[b] += rgb[b] >> 24;
    }
    if (!num) return;
    for (b = 0; b < 3; b++) {
        sum[b] /= num;
        diff += abs(sum[b] - s->mat[0][b]);
        s->mat[0][b] = sum[b];
    }
    if (diff < 48) return;
    ra_freesymbol(cm, s, 4);
    ra_drawsymbol(cm, s);
    RefreshGList((struct Gadget *)root, win, NULL, 1);
}

/*
 * ReAction version of DoDoSimpleRequest(): same structure, same result. Returns RA_FAILED if the classic
 * requester must be used.
 */
int ra_simplerequest(struct Window *window, struct DOpusSimpleRequest *simple)
{
    struct RaGui *g;
    struct RastPort rp;
    struct Screen *screen;
    Object *root = NULL, *rows, *row, *string = NULL, *glass = NULL, *icon = NULL;
    struct RaSymbol symbol;
    char *buf, *texts[RASR_MAXGADS];
    int a, num, lines, code, ret = RA_FAILED, done = 0, id, rowgads;
    ULONG event;

    if (!simple->text || (simple->flags & SRF_LONGINT)) return (RA_FAILED);
    for (a = num = 0; simple->gads[a]; a++)
        if (simple->gads[a][0] && simple->gads[a][0] != '\n') ++num;
    if (!num || num > RASR_MAXGADS) return (RA_FAILED); /* no buttons: a message that closes on a mouse click */

    memset(&symbol, 0, sizeof(symbol));
    for (a = 0; a < RASY_TONES; a++) symbol.got[a] = -1;
    screen = window ? window->WScreen : IntuitionBase->FirstScreen;

    /* not on the stack: struct RaGui is large */
    if (!(g = AllocVec(sizeof(struct RaGui), MEMF_ANY | MEMF_CLEAR))) return (RA_FAILED);
    if (!ra_begin(g, screen, simple->strbuf ? RAF(RA_STRING) : 0)) goto end;

    if (!(buf = ra_alloc(g, strlen(simple->text) * 2 + 2))) goto end;
    InitRastPort(&rp);
    SetFont(&rp, g->dri->dri_Font);
    /* Short lines read better. Not for a text that has its own lines, as the list of versions, and only if it fits. */
    for (a = lines = 0; simple->text[a]; a++)
        if (simple->text[a] == '\n') ++lines;
    a = screen->Width * 3 / 4;
    if (lines < 3) lines = ra_wrap(&rp, simple->text, buf, a, RASR_LINELEN);
    else lines = 100;
    if ((lines + 7) * g->dri->dri_Font->tf_YSize + 50 > screen->Height) lines = ra_wrap(&rp, simple->text, buf, a, 1000);
    if ((lines + 7) * g->dri->dri_Font->tf_YSize + 50 > screen->Height) goto end; /* classic one shows it in pages */

    /* Rows of buttons: "\n" starts a new row, "" is only a gap in the classic requester. */
    rows = NULL;
    rowgads = 0;
    for (a = id = 0;; a++) {
        if (simple->gads[a] && simple->gads[a][0] && simple->gads[a][0] != '\n')
            texts[rowgads++] = simple->gads[a];
        else if ((!simple->gads[a] || simple->gads[a][0] == '\n') && rowgads) {
            row = ra_buttonrow(g, 1 + id, texts, rowgads);
            rows = rows ? ra_new(g, RA_LAYOUT, LAYOUT_Orientation, LAYOUT_ORIENT_VERT, LAYOUT_AddChild, (ULONG)rows,
                                 LAYOUT_AddChild, (ULONG)row, TAG_END)
                        : row;
            id += rowgads;
            rowgads = 0;
        }
        if (!simple->gads[a]) break;
    }

    if (simple->strbuf) {
        string = ra_string(g, RASR_STRING, simple->strbuf, simple->strlen + 1, 36);
        root = string;
        if (simple->flags & SRF_GLASS) {
            glass = ra_new(g, RA_BUTTON, GA_ID, RASR_GLASS, GA_RelVerify, TRUE, BUTTON_AutoButton,
                           (simple->flags & SRF_DIRGLASS) ? BAG_POPDRAWER : BAG_POPFILE, TAG_END);
            root = ra_new(g, RA_LAYOUT, LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ, LAYOUT_AddChild, (ULONG)glass,
                          CHILD_WeightedWidth, 0, LAYOUT_AddChild, (ULONG)string, TAG_END);
        }
    }

    {
        Object *text = ra_textlines(g, buf, LALIGN_CENTER); /* flush left: easier to read, and the default of label.image */
        Object *field = root;

        if (!string)
            icon = ra_symbol(g, &symbol, (simple->flags & SRF_ERROR) ? 3 : (simple->flags & SRF_WARNING) ? 2 : (num > 1) ? 1 : 0);
        text = ra_new(g, RA_LAYOUT, LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ, LAYOUT_BevelStyle, BVS_GROUP,
                      LAYOUT_SpaceOuter, TRUE, LAYOUT_VertAlignment, LALIGN_CENTER,
                      icon ? LAYOUT_InnerSpacing : TAG_IGNORE, 10, icon ? LAYOUT_AddImage : TAG_IGNORE,
                      (ULONG)icon, icon ? CHILD_WeightedWidth : TAG_IGNORE, 0, LAYOUT_AddChild, (ULONG)text, TAG_END);
        root = ra_new(g, RA_LAYOUT, LAYOUT_Orientation, LAYOUT_ORIENT_VERT, LAYOUT_SpaceOuter, TRUE, LAYOUT_DeferLayout,
                      TRUE, LAYOUT_AddChild, (ULONG)text, string ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)field,
                      string ? CHILD_WeightedHeight : TAG_IGNORE, 0, LAYOUT_AddChild, (ULONG)rows, CHILD_WeightedHeight,
                      0, TAG_END);
    }

    if (!ra_open(g, ((simple->flags & SRF_BORDERS) && simple->title) ? simple->title : "Directory Opus", window, root))
        goto end;
    if (string) ra_activate(g, root, string);
    if (icon) ra_matchsymbol(g, &symbol, root);

    while (!done) {
        event = ra_wait(g, &code);
        a = -1; /* wanted return value, for keys */
        switch (event & WMHI_CLASSMASK) {
            case WMHI_CLOSEWINDOW: a = 0; break;

            case WMHI_VANILLAKEY:
                if ((event & WMHI_KEYMASK) == 27)
                    a = (num == 1) ? simple->rets[0] : 0; /* only "Continue": any way out will do */
                else if ((event & WMHI_KEYMASK) == 13)
                    a = 1;
                break;

            case WMHI_GADGETUP:
                id = event & WMHI_GADGETMASK;
                if (id == RASR_GLASS) {
                    ra_glass(g, string, simple->flags, simple->strlen);
                    ra_activate(g, root, string);
                }
                else if (id == RASR_STRING) {
                    if (code == 0 || code == 13) a = 1; /* Return. The other codes: Tab, Esc... */
                    if (code == 27) a = 0;
                }
                else if (id >= 1 && id <= num) {
                    ret = simple->rets[id - 1];
                    done = 1;
                }
                break;
        }
        if (a >= 0) {
            for (id = 0; id < num; id++) {
                if (simple->rets[id] == a) {
                    ret = a;
                    done = 1;
                    break;
                }
            }
            /* The window's close gadget must always work: without a "Cancel" button it is the last button. */
            if (!done && (event & WMHI_CLASSMASK) == WMHI_CLOSEWINDOW) {
                ret = simple->rets[num - 1];
                done = 1;
            }
        }
    }
    if (ret && simple->strbuf) ra_getstring(string, simple->strbuf, simple->strlen + 1);

end:
    ra_freesymbol(screen->ViewPort.ColorMap, &symbol, 1);
    ra_end(g);
    FreeVec(g);
    return (ret);
}
