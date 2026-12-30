/* ra_lib.c - ReAction version of DOpus's message requester (dopus.library). GPL, see ../ra/ra.h. */

#include "dopuslib.h"
#include <dopus/filereq.h>
#include <classes/requester.h>
#include "../ra/ra.c"

/* requester.class of AmigaOS 3.2. The ones before it do not know Return, Esc and the symbols. */
#ifndef RA_REQVERSION
#define RA_REQVERSION 47
#endif

#define RASR_STRING 100
#define RASR_GLASS  101
#define RASR_MAXGADS 16

/*
 * Copy TEXT to BUF with a line break wherever a line gets wider than WIDTH pixels, at a blank if there is one.
 * BUF needs strlen(TEXT) * 2 + 1 bytes. Returns the number of lines.
 */
static int ra_wrap(struct RastPort *rp, char *text, char *buf, int width)
{
    int lines = 1, len, brk;

    while (*text) {
        for (len = 0, brk = 0; text[len] && text[len] != '\n'; len++) {
            if (text[len] == ' ') brk = len;
            if (TextLength(rp, text, len + 1) > width) break;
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

/*
 * A message with TEXT and one row of NUM buttons as the system shows it, with a symbol (requester.class). Returns the
 * number of the button from 0, or -1 if it cannot be done. The class returns 0 for the last button and also if it
 * could not open its window: so it is only used if the last button is the one that does nothing.
 */
static int ra_message(struct RaGui *g, struct Window *window, struct DOpusSimpleRequest *simple, char *text, int num)
{
    struct orRequest msg;
    struct TagItem tags[6];
    Object *req;
    char *gads;
    int a, len = 0;
    ULONG r;

    if (simple->strbuf || (num > 1 && simple->rets[num - 1]) || strchr(text, '%') || strchr(text, 27)) return (-1);
    for (a = 0; a < num; a++) {
        if (!simple->gads[a][0] || simple->gads[a][0] == '\n' || strchr(simple->gads[a], '|')) return (-1); /* rows */
        len += strlen(simple->gads[a]) + 1;
    }
    if (!(g->base[RA_REQUESTER] = OpenLibrary("requester.class", RA_REQVERSION)) || !(gads = ra_alloc(g, len + 1)))
        return (-1);
    for (a = 0; a < num; a++) {
        if (a) strcat(gads, "|");
        strcat(gads, simple->gads[a]);
    }
    tags[0].ti_Tag = REQ_Type;
    tags[0].ti_Data = REQTYPE_INFO;
    tags[1].ti_Tag = REQ_TitleText;
    tags[1].ti_Data = (ULONG)(((simple->flags & SRF_BORDERS) && simple->title) ? simple->title : "Directory Opus");
    tags[2].ti_Tag = REQ_BodyText;
    tags[2].ti_Data = (ULONG)text;
    tags[3].ti_Tag = REQ_GadgetText;
    tags[3].ti_Data = (ULONG)gads;
    tags[4].ti_Tag = REQ_Image;
    tags[4].ti_Data = (simple->flags & SRF_ERROR) ? REQIMAGE_ERROR
                      : (simple->flags & SRF_WARNING) ? REQIMAGE_WARNING
                      : (num > 1) ? REQIMAGE_QUESTION : REQIMAGE_INFO;
    tags[5].ti_Tag = TAG_END;
    if (!(req = ra_newa(g, RA_REQUESTER, tags))) return (-1);
    msg.MethodID = RM_OPENREQ;
    msg.or_Attrs = tags;
    msg.or_Window = window;
    msg.or_Screen = g->screen;
    ra_log("message", num, simple->flags);
    r = ra_method(req, &msg);
    ra_log("answer", r, 0);
    return ((r >= 1 && r < num) ? r - 1 : num - 1);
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
    Object *root = NULL, *rows, *row, *string = NULL, *glass = NULL;
    char *buf, *texts[RASR_MAXGADS];
    int a, num, lines, code, ret = RA_FAILED, done = 0, id, rowgads;
    ULONG event;

    if (!simple->text || (simple->flags & SRF_LONGINT)) return (RA_FAILED);
    for (a = num = 0; simple->gads[a]; a++)
        if (simple->gads[a][0] && simple->gads[a][0] != '\n') ++num;
    if (!num || num > RASR_MAXGADS) return (RA_FAILED); /* no buttons: a message that closes on a mouse click */

    screen = window ? window->WScreen : IntuitionBase->FirstScreen;

    /* not on the stack: struct RaGui is large */
    if (!(g = AllocVec(sizeof(struct RaGui), MEMF_ANY | MEMF_CLEAR))) return (RA_FAILED);
    if (!ra_begin(g, screen, simple->strbuf ? RAF(RA_STRING) : 0)) goto end;

    if (!(buf = ra_alloc(g, strlen(simple->text) * 2 + 2))) goto end;
    InitRastPort(&rp);
    SetFont(&rp, g->dri->dri_Font);
    lines = ra_wrap(&rp, simple->text, buf, screen->Width * 3 / 4);
    if ((lines + 7) * g->dri->dri_Font->tf_YSize + 50 > screen->Height) goto end; /* classic one shows it in pages */

    if ((a = ra_message(g, window, simple, buf, num)) >= 0) {
        ret = simple->rets[a];
        goto end;
    }
    g->failed = 0;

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

        text = ra_new(g, RA_LAYOUT, LAYOUT_Orientation, LAYOUT_ORIENT_VERT, LAYOUT_BevelStyle, BVS_GROUP,
                      LAYOUT_SpaceOuter, TRUE, LAYOUT_AddImage, (ULONG)text, TAG_END);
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
    ra_end(g);
    FreeVec(g);
    return (ret);
}
