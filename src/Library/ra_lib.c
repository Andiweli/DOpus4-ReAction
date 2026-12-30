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

/* The symbol of a message: number in ra_symbol32[], and the pens it was drawn with */
struct RaSymbol {
    struct Image image;
    long pen[4], got[4];
};

/*
 * Symbol NUM as an ordinary image in the depth of the screen (requester.class V47 has symbols too, but on a real Amiga
 * it ended in alert 0100000F, a bad FreeMem()). Returns a label with it or NULL: then there is no symbol.
 */
static Object *ra_symbol(struct RaGui *g, struct RaSymbol *s, int num)
{
    static const UBYTE rgb[4][3] = { { 0x50, 0x80, 0xff }, { 0x50, 0x80, 0xff }, { 0xff, 0xdc, 0x00 }, { 0xdc, 0x00, 0x00 } };
    struct ColorMap *cm = g->screen->ViewPort.ColorMap;
    struct Library *aros;
    ULONG *data, bits, col;
    const ULONG *src;
    int a, p, y, h, depth = g->dri->dri_Depth;

    if (g->nummem == RA_MAXMEM) return (NULL);
#ifndef RA_TESTSYMBOL /* AROS with the ClassAct classes */
    if ((aros = OpenLibrary("aros.library", 0))) { /* its label.image hangs with an ordinary image */
        CloseLibrary(aros);
        return (NULL);
    }
#endif
    if (depth > 8) depth = 8;
    /* high pixels, as with 640 x 256: half the lines */
    h = (g->dri->dri_Resolution.Y * 2 >= g->dri->dri_Resolution.X * 3) ? 16 : 32;
    src = (h == 16) ? &ra_symbol16[num][0][0] : &ra_symbol32[num][0][0];
    if (!(data = AllocVec(depth * h * 4, MEMF_CHIP | MEMF_CLEAR))) return (NULL);
    g->mem[g->nummem++] = data;

    s->pen[0] = g->dri->dri_Pens[BACKGROUNDPEN];
    for (a = 1; a < 4; a++) {
        col = (a == 1) ? 0 : (a == 2) ? (rgb[num][0] << 16) | (rgb[num][1] << 8) | rgb[num][2] : 0xffffff;
#define RA_C32(n) ((((col) >> (n)) & 0xff) * 0x01010101)
        s->got[a] = ObtainBestPen(cm, RA_C32(16), RA_C32(8), RA_C32(0), OBP_FailIfBad, FALSE, TAG_END);
        s->pen[a] = (s->got[a] >= 0) ? s->got[a] : FindColor(cm, RA_C32(16), RA_C32(8), RA_C32(0), -1);
    }
    for (p = 0; p < depth; p++) {
        for (y = 0; y < h; y++) {
            bits = 0;
            if (s->pen[0] & (1 << p)) bits |= ~src[y] & ~src[h + y];
            if (s->pen[1] & (1 << p)) bits |= src[y] & ~src[h + y];
            if (s->pen[2] & (1 << p)) bits |= ~src[y] & src[h + y];
            if (s->pen[3] & (1 << p)) bits |= src[y] & src[h + y];
            *data++ = bits;
        }
    }
    s->image.Width = 32;
    s->image.Height = h;
    s->image.Depth = depth;
    s->image.ImageData = (UWORD *)g->mem[g->nummem - 1];
    s->image.PlanePick = (1 << depth) - 1;
    return (ra_new(g, RA_LABEL, LABEL_DrawInfo, (ULONG)g->dri, LABEL_Image, (ULONG)&s->image, TAG_END));
}

/* Give the pens back. */
static void ra_freesymbol(struct Screen *screen, struct RaSymbol *s)
{
    int a;

    for (a = 1; a < 4; a++)
        if (s->got[a] >= 0) ReleasePen(screen->ViewPort.ColorMap, s->got[a]);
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
    symbol.got[1] = symbol.got[2] = symbol.got[3] = -1;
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
        Object *text = ra_text(g, buf, !(simple->flags & SRF_NOCENTER));
        Object *field = root;

        if (!string)
            icon = ra_symbol(g, &symbol, (simple->flags & SRF_ERROR) ? 3 : (simple->flags & SRF_WARNING) ? 2 : (num > 1) ? 1 : 0);
        text = ra_new(g, RA_LAYOUT, LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ, LAYOUT_BevelStyle, BVS_GROUP,
                      LAYOUT_SpaceOuter, TRUE, LAYOUT_VertAlignment, LALIGN_CENTER, icon ? LAYOUT_AddImage : TAG_IGNORE,
                      (ULONG)icon, icon ? CHILD_WeightedWidth : TAG_IGNORE, 0, LAYOUT_AddImage, (ULONG)text, TAG_END);
        root = ra_new(g, RA_LAYOUT, LAYOUT_Orientation, LAYOUT_ORIENT_VERT, LAYOUT_SpaceOuter, TRUE, LAYOUT_DeferLayout,
                      TRUE, LAYOUT_AddChild, (ULONG)text, string ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)field,
                      string ? CHILD_WeightedHeight : TAG_IGNORE, 0, LAYOUT_AddChild, (ULONG)rows, CHILD_WeightedHeight,
                      0, TAG_END);
    }

    if (!ra_open(g, ((simple->flags & SRF_BORDERS) && simple->title) ? simple->title : "Directory Opus", window, root))
        goto end;
    if (string) ra_activate(g, root, string);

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
    ra_freesymbol(screen, &symbol);
    ra_end(g);
    FreeVec(g);
    return (ret);
}
