/*
 * ra.c - small ReAction helper layer, see ra.h. Included by Library/ra_lib.c and Program/ra_prog.c, which bring
 * the system headers and library bases of their component.
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the GNU General
 * Public License as published by the Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See COPYING / GPL-README.txt.
 */

#include "ra.h"
#include <dos/var.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/utility.h>
#include <proto/layout.h>
#include <proto/chooser.h>
#include <proto/listbrowser.h>

#ifndef RA_VERSION
#define RA_VERSION   44   /* AmigaOS 3.5 */
#endif
#define RA_STACKFREE 7000 /* bytes of free stack needed to build and handle a ReAction window */

static const char *const ra_classname[RA_NUMCLASSES] = {
    "window.class",           "gadgets/layout.gadget",      "gadgets/button.gadget",
    "images/label.image",     "gadgets/string.gadget",      "gadgets/checkbox.gadget",
    "gadgets/chooser.gadget", "gadgets/listbrowser.gadget", "gadgets/fuelgauge.gadget",
    "gadgets/slider.gadget",  "gadgets/space.gadget",       "gadgets/scroller.gadget",
    "images/bitmap.image"
};

#ifdef RA_DEBUG
static void ra_log(char *text, long a, long b)
{
    BPTR fh = Open("SYS:ra.log", MODE_READWRITE);
    char buf[80], *p = buf;
    int i;

    while (*text) *p++ = *text++;
    for (i = 0; i < 2; i++, a = b) {
        int s;
        *p++ = ' ';
        for (s = 28; s >= 0; s -= 4) *p++ = "0123456789abcdef"[(a >> s) & 15];
    }
    *p++ = '\n';
    if (fh) {
        Seek(fh, 0, OFFSET_END);
        Write(fh, buf, p - buf);
        Close(fh);
    }
}
#else
#define ra_log(text, a, b)
#endif

static int ra_missing; /* window.class is not installed: do not search the disk again for every requester */

#ifdef RA_TESTFILL
#include "testfill.h"
#endif

/* Every class library returns its class with its first function (offset -30). */
static Class *ra_class(struct Library *base)
{
    register Class *cl __asm("d0");
    register struct Library *lib __asm("a6") = base;

    __asm volatile("jsr a6@(-30:W)" : "=r"(cl) : "r"(lib) : "d1", "a0", "a1", "cc", "memory");
    return (cl);
}

/* DoMethodA() of amiga.lib. */
static ULONG ra_method(Object *obj, APTR msg)
{
    return (CallHookPkt((struct Hook *)OCLASS(obj), obj, msg));
}

/*
 * Open CLASSES (RAF_ bits) for a requester on SCREEN. Returns 0 if ReAction cannot be used here. ra_end() must be
 * called in both cases.
 */
int ra_begin(struct RaGui *g, struct Screen *screen, ULONG classes)
{
    struct Task *task = FindTask(NULL);
    struct Library *lib;
    char buf[4];
    int a;

    memset(g, 0, sizeof(*g));

    /* The classes may be loaded from disk and use DOS: only a process can do that. */
    if (ra_missing || !screen || task->tc_Node.ln_Type != NT_PROCESS) return (0);
    if ((char *)&a < (char *)task->tc_SPLower || (char *)&a > (char *)task->tc_SPUpper ||
        (char *)&a - (char *)task->tc_SPLower < RA_STACKFREE)
        return (0);
    if (GetVar("DOpusNoReAction", buf, sizeof(buf), 0) >= 0) return (0);

    if (!(classes & RAF_ONLY)) classes |= RAF_BASIC;
    for (a = 0; a < RA_NUMCLASSES; a++) {
        if (!(classes & RAF(a))) continue;
        if (!(g->base[a] = OpenLibrary((char *)ra_classname[a], RA_VERSION))) {
            ra_log("class missing", a, 0);
            if (a == RA_WINDOW) ra_missing = 1;
            return (0);
        }
    }
#ifndef RA_TESTSYMBOL /* the ClassAct classes on AROS */
    if ((lib = OpenLibrary("aros.library", 0))) {
        CloseLibrary(lib);
        g->aros = 1;
    }
#endif
    g->screen = screen;
    if (!(g->dri = GetScreenDrawInfo(screen))) return (0);
    return (1);
}

#ifdef RA_WITHPREFS /* only DirectoryOpus */
#include <reaction/reaction_prefs.h>
#ifdef RA_TESTSYMBOL /* the ClassAct classes on AROS */
#define RA_PREFSNAME "CLASSACT-PREFS"
#else
#define RA_PREFSNAME RAPREFSSEMAPHORE
#endif

static ULONG ra_sumup(ULONG sum, APTR mem, int len)
{
    UBYTE *p = mem;

    while (len-- > 0) sum = ((sum << 5) | (sum >> 27)) ^ *p++;
    return (sum);
}

static ULONG ra_sumfont(ULONG sum, struct TextAttr *font)
{
    if (!font) return (sum + 1);
    if (font->ta_Name) sum = ra_sumup(sum, font->ta_Name, strlen((char *)font->ta_Name));
    return (ra_sumup(sum, &font->ta_YSize, sizeof(font->ta_YSize) + sizeof(font->ta_Style)));
}

/*
 * A checksum of what the user has set in the ReAction preferences: another value = the look has changed. IPrefs keeps
 * the settings in a public semaphore, where the classes read them when an object is made. 0 = there are none.
 */
ULONG ra_prefssum(void)
{
    struct UIPrefs *p;
    ULONG sum = 1;

    Forbid();
    if ((p = (struct UIPrefs *)FindSemaphore(RA_PREFSNAME))) ObtainSemaphoreShared(&p->cap_Semaphore);
    Permit();
    if (!p) return (0);
    sum = ra_sumup(sum, &p->cap_BevelType, sizeof(p->cap_BevelType));
    sum = ra_sumup(sum, &p->cap_LayoutSpacing, sizeof(p->cap_LayoutSpacing));
    sum = ra_sumup(sum, &p->cap_3DLook, sizeof(p->cap_3DLook));
    sum = ra_sumup(sum, &p->cap_LabelPen, sizeof(p->cap_LabelPen));
    sum = ra_sumup(sum, &p->cap_LabelPlace, sizeof(p->cap_LabelPlace));
    sum = ra_sumup(sum, &p->cap_3DLabel, sizeof(p->cap_3DLabel));
    sum = ra_sumup(sum, &p->cap_SimpleRefresh, sizeof(p->cap_SimpleRefresh));
    sum = ra_sumup(sum, p->cap_Pattern, sizeof(p->cap_Pattern));
    sum = ra_sumup(sum, &p->cap_3DProp, sizeof(p->cap_3DProp));
    sum = ra_sumup(sum, &p->cap_GlyphType, sizeof(p->cap_GlyphType));
    sum = ra_sumfont(sum, p->cap_FallbackAttr);
    sum = ra_sumfont(sum, p->cap_LabelAttr);
    ReleaseSemaphore(&p->cap_Semaphore);
    return (sum);
}
#endif

/* Close the window and free everything. Safe after a failed ra_begin() and when called twice. */
void ra_end(struct RaGui *g)
{
    struct Library *ChooserBase = g->base[RA_CHOOSER];
    struct Library *ListBrowserBase = g->base[RA_LISTBROWSER];
    struct Node *node;
    int a;

    /* parents were made after their children: go backwards, only over objects nobody owns */
    for (a = g->num - 1; a >= 0; a--)
        if (!g->owned[a]) DisposeObject(g->obj[a]);
    g->num = 0;
    g->winobj = NULL;
    g->win = NULL;

    for (a = 0; a < g->numlists; a++) {
        while ((node = RemHead(&g->list[a]))) {
            if (g->listclass[a] == RA_CHOOSER)
                FreeChooserNode(node);
            else
                FreeListBrowserNode(node);
        }
    }
    g->numlists = 0;

    for (a = 0; a < g->nummem; a++) FreeVec(g->mem[a]);
    g->nummem = 0;

    if (g->dri) FreeScreenDrawInfo(g->screen, g->dri);
    g->dri = NULL;
    if (g->publock) UnlockPubScreen(NULL, g->publock);
    g->publock = NULL;

    if (g->pagebase) CloseLibrary(g->pagebase);
    g->pagebase = NULL;
    for (a = RA_NUMCLASSES - 1; a >= 0; a--) {
        if (g->base[a]) CloseLibrary(g->base[a]);
        g->base[a] = NULL;
    }
}

/* Cleared memory that lives until ra_end(). */
APTR ra_alloc(struct RaGui *g, ULONG size)
{
    APTR mem;

    if (g->nummem == RA_MAXMEM || !(mem = AllocVec(size, MEMF_ANY | MEMF_CLEAR))) {
        g->failed = 1;
        return (NULL);
    }
    return (g->mem[g->nummem++] = mem);
}

static Class *ra_pageclass(struct RaGui *g)
{
    struct Library *LayoutBase = g->base[RA_LAYOUT];
    Class *cl;

    cl = PAGE_GetClass();
    ra_log("pageclass", (long)cl, 0);
    if (cl) return (cl);
    if (!g->pagebase) g->pagebase = OpenLibrary("gadgets/page.gadget", RA_VERSION);
    return (g->pagebase ? ra_class(g->pagebase) : NULL);
}

static Object *ra_make(struct RaGui *g, int class, struct TagItem *alltags, struct TagItem *tags);

/* NewObjectA(). The objects named in TAGS (children, labels, the window's layout) belong to the new object. */
Object *ra_newa(struct RaGui *g, int class, struct TagItem *tags)
{
    struct TagItem *tag, tight[4];

    if (g->compact && class == RA_LAYOUT) {
        for (tag = tags; tag->ti_Tag != TAG_END; tag++) {
            if (tag->ti_Tag != LAYOUT_Orientation || tag->ti_Data != LAYOUT_ORIENT_VERT) continue;
            tight[0].ti_Tag = LAYOUT_InnerSpacing;
            tight[1].ti_Tag = LAYOUT_TopSpacing;
            tight[2].ti_Tag = LAYOUT_BottomSpacing;
            tight[0].ti_Data = tight[1].ti_Data = tight[2].ti_Data = 1;
            tight[3].ti_Tag = TAG_MORE;
            tight[3].ti_Data = (ULONG)tags;
            return (ra_make(g, class, tight, tags));
        }
    }
    return (ra_make(g, class, tags, tags));
}

/* NewObjectA() with ALLTAGS; TAGS = the part of them that may name other objects. */
static Object *ra_make(struct RaGui *g, int class, struct TagItem *alltags, struct TagItem *tags)
{
    struct TagItem *tag;
    Class *cl;
    Object *obj;
    int a;

    ra_log("new", class, g->num);
    if (g->failed || g->num == RA_MAXOBJ ||
        !(cl = (class == RA_PAGE) ? ra_pageclass(g) : ra_class(g->base[class])) || !(obj = NewObjectA(cl, NULL, alltags))) {
        ra_log("NewObject failed", class, g->num);
        g->failed = 1;
        return (NULL);
    }
    for (tag = tags; tag->ti_Tag != TAG_END; tag++) {
        if (tag->ti_Tag == LAYOUT_AddChild || tag->ti_Tag == LAYOUT_AddImage || tag->ti_Tag == CHILD_Label ||
            tag->ti_Tag == WINDOW_Layout || tag->ti_Tag == PAGE_Add) {
            for (a = 0; a < g->num; a++)
                if (g->obj[a] == (Object *)tag->ti_Data) g->owned[a] = 1;
        }
    }
    g->obj[g->num++] = obj;
    return (obj);
}

Object *ra_new(struct RaGui *g, int class, ...)
{
    Object *obj;
    va_list ap;

    va_start(ap, class);
    obj = ra_newa(g, class, (struct TagItem *)ap); /* m68k: the variable arguments are an array of longwords */
    va_end(ap);
    return (obj);
}

/* Row of NUM buttons of the same size with the IDs FIRST, FIRST + 1... */
Object *ra_buttonrow(struct RaGui *g, int first, char **texts, int num)
{
    struct TagItem *tags, *tag;
    int a;

    if (!(tag = tags = ra_alloc(g, sizeof(struct TagItem) * (num + 3)))) return (NULL);
    tag->ti_Tag = LAYOUT_Orientation;
    (tag++)->ti_Data = LAYOUT_ORIENT_HORIZ;
    tag->ti_Tag = LAYOUT_EvenSize;
    (tag++)->ti_Data = TRUE;
    for (a = 0; a < num; a++, tag++) {
        tag->ti_Tag = LAYOUT_AddChild;
        tag->ti_Data = (ULONG)ra_button(g, first + a, texts[a]);
    }
    tag->ti_Tag = TAG_END;
    return (ra_newa(g, RA_LAYOUT, tags));
}

/* The bit of letter C in g->usedkeys, 0 = no letter that is on the keyboard (a to z and the German umlauts). */
static ULONG ra_keybit(UBYTE c)
{
    static const UBYTE umlaut[3] = { 0xe4, 0xf6, 0xfc };
    int a;

    c |= 0x20;
    if (c >= 'a' && c <= 'z') return (1L << (c - 'a'));
    for (a = 0; a < 3; a++)
        if (c == umlaut[a]) return (1L << (26 + a));
    return (0);
}

/* The letter that is underlined in TEXT (0 = none) is taken: returns 1 if it was already. */
static int ra_usekey(struct RaGui *g, char *text, UBYTE *key)
{
    ULONG bit;

    *key = 0;
    for (; text && *text; text++) {
        if (*text != '_' || !text[1]) continue;
        *key = text[1] | 0x20;
        bit = ra_keybit(text[1]);
        if (g->usedkeys & bit) return (1);
        g->usedkeys |= bit;
        break;
    }
    return (0);
}

/* KEY belongs to the button with number OBJ in g->obj[]. */
static void ra_addkey(struct RaGui *g, UBYTE key, int id, int obj, int page)
{
    if (g->numkeys == RA_MAXKEYS) return;
    g->key[g->numkeys] = key;
    g->keyid[g->numkeys] = id;
    g->keyobj[g->numkeys] = obj;
    g->keypage[g->numkeys++] = page;
}

Object *ra_button(struct RaGui *g, int id, char *text)
{
    Object *obj;
    struct RaAuto *a;
    UBYTE key;
    int used;

    obj = ra_new(g, RA_BUTTON, GA_ID, id, GA_RelVerify, TRUE, GA_TabCycle, TRUE, GA_Text, (ULONG)text, TAG_END);
    if (!obj || !text) return (obj);

    /* Remember the underlined letter for ra_poll(). */
    used = ra_usekey(g, text, &key);
    if (key && !used)
        ra_addkey(g, key, id, g->num - 1, 0);
    else if (g->keymode != RA_NOKEY && text[0] && text[1] && g->numauto < RA_MAXKEYS) {
        a = &g->autokey[g->numauto++];
        a->text = text;
        a->id = id;
        a->obj = g->num - 1;
        a->first = (g->keymode == RA_FIRSTKEY);
        a->page = 0;
    }
    return (obj);
}

/* Find out which of the PAGES each button is on. They have been made one after the other, each after its gadgets. */
void ra_keypages(struct RaGui *g, Object **pages, int num, int current)
{
    int a, b, n;

    for (a = 0; a < g->numauto; a++) {
        for (b = g->autokey[a].obj; b < g->num && !g->autokey[a].page; b++)
            for (n = 0; n < num; n++)
                if (g->obj[b] == pages[n]) g->autokey[a].page = n + 1;
    }
    g->page = current;
}

/*
 * Underline a letter in every button of g->autokey[]: the first one if it is free, else the first one of another word,
 * else any. The buttons get copies of their texts.
 */
static void ra_autokeys(struct RaGui *g)
{
    struct RaAuto *a;
    char *buf, *p, *q;
    ULONG bit;
    int i, pass, turn, len = 0;

    for (i = 0; i < g->numauto; i++) len += strlen(g->autokey[i].text) + 2;
    if (!len || !(buf = ra_alloc(g, len))) return;
    /* the turns: buttons like "Okay", all others that are always visible, buttons on pages */
    for (pass = 0; pass < 9; pass++) {
        for (i = 0, a = g->autokey; i < g->numauto; i++, a++) {
            turn = a->first ? 0 : a->page ? 2 : 1;
            if (!a->text || turn != pass / 3) continue;
            for (p = a->text, q = buf + 1; *p; p++)
                if (*p != '_') *q++ = *p;
            *q = 0;
            for (p = buf + 1; *p; p++) {
                if (pass % 3 < 2 && p > buf + 1 && (pass % 3 == 0 || p[-1] != ' ')) continue;
                if ((bit = ra_keybit(*p)) && !(g->usedkeys & bit)) break;
            }
            if (!*p) continue;
            g->usedkeys |= bit;
            ra_addkey(g, *p | 0x20, a->id, a->obj, a->page);
            len = p - (buf + 1);
            memmove(buf, buf + 1, len);
            buf[len] = '_';
            ra_set(g, g->obj[a->obj], GA_Text, (ULONG)buf, TAG_END);
            a->text = NULL;
            buf = q + 1;
        }
    }
    g->numauto = 0;
}

Object *ra_check(struct RaGui *g, int id, char *text, int on)
{
    UBYTE key;

    ra_usekey(g, text, &key);
    return (ra_new(g, RA_CHECKBOX, GA_ID, id, GA_RelVerify, TRUE, GA_TabCycle, TRUE, GA_Text, (ULONG)text,
                   GA_Selected, on ? TRUE : FALSE, TAG_END));
}

/* String gadget for a text of SIZE bytes (with the final 0). It edits its own copy: read it with ra_getstring(). */
Object *ra_string(struct RaGui *g, int id, char *value, int size, int visible)
{
    char *buf;
    int max = (size < SG_DEFAULTMAXCHARS) ? SG_DEFAULTMAXCHARS : size;

    if (!(buf = ra_alloc(g, max * 3))) return (NULL);
    return (ra_new(g, RA_STRING, GA_ID, id, GA_RelVerify, TRUE, GA_TabCycle, TRUE, STRINGA_Buffer, (ULONG)buf,
                   STRINGA_WorkBuffer, (ULONG)(buf + max), STRINGA_UndoBuffer, (ULONG)(buf + max * 2),
                   STRINGA_MaxChars, size, STRINGA_MinVisible, visible, STRINGA_TextVal, (ULONG)value, TAG_END));
}

/* Memory for a picture of WIDTH x HEIGHT pixels in DEPTH planes and its mask; it lives until ra_end(). */
int ra_picalloc(struct RaGui *g, struct RaPicture *p, int width, int height, int depth)
{
    ULONG size;
    UBYTE *mem;
    int a;

    if (depth > 8) depth = 8;
    p->width = width;
    p->height = height;
    InitBitMap(&p->bitmap, depth, width, height);
    size = p->bitmap.BytesPerRow * height;
    if (g->nummem == RA_MAXMEM || !(mem = AllocVec(size * (depth + 1), MEMF_CHIP | MEMF_CLEAR))) return (0);
    g->mem[g->nummem++] = mem;
    for (a = 0; a < depth; a++, mem += size) p->bitmap.Planes[a] = mem;
    p->mask = mem;
    return (1);
}

/* Fill the picture: PENS = the pen of each pixel, MASK = 0 where the background shall be seen. */
void ra_picpixels(struct RaPicture *p, UBYTE *pens, UBYTE *mask)
{
    int x, y, a, off = 0, bit;

    for (y = 0; y < p->height; y++, off += p->bitmap.BytesPerRow) {
        for (x = 0; x < p->width; x++, pens++, mask++) {
            bit = 0x80 >> (x & 7);
            for (a = 0; a < p->bitmap.Depth; a++) {
                if (*mask && (*pens & (1 << a)))
                    p->bitmap.Planes[a][off + (x >> 3)] |= bit;
                else
                    p->bitmap.Planes[a][off + (x >> 3)] &= ~bit;
            }
            if (*mask)
                p->mask[off + (x >> 3)] |= bit;
            else
                p->mask[off + (x >> 3)] &= ~bit;
        }
    }
}

/*
 * The picture as an image object: the background of the window is seen where its mask is empty. SELECT (or NULL) is shown
 * by a button that is pressed. Returns NULL without bitmap.image, that is no error.
 */
Object *ra_picture(struct RaGui *g, struct RaPicture *p, struct RaPicture *select)
{
    if (!g->base[RA_BITMAP] && !(g->base[RA_BITMAP] = OpenLibrary((char *)ra_classname[RA_BITMAP], RA_VERSION))) return (NULL);
    return (ra_new(g, RA_BITMAP, BITMAP_Screen, (ULONG)g->screen, BITMAP_Masking, TRUE, BITMAP_BitMap, (ULONG)&p->bitmap,
                   BITMAP_Width, p->width, BITMAP_Height, p->height, BITMAP_MaskPlane, (ULONG)p->mask,
                   select ? BITMAP_SelectBitMap : TAG_END, select ? (ULONG)&select->bitmap : 0, BITMAP_SelectWidth,
                   select ? select->width : 0, BITMAP_SelectHeight, select ? select->height : 0, BITMAP_SelectMaskPlane,
                   select ? (ULONG)select->mask : 0, TAG_END));
}

/* Start a new node list of g; CLASS says how its nodes are freed. */
static struct List *ra_newlist(struct RaGui *g, int class)
{
    struct List *list;

    if (g->numlists == RA_MAXLISTS) {
        g->failed = 1;
        return (NULL);
    }
    list = &g->list[g->numlists];
    list->lh_Head = (struct Node *)&list->lh_Tail;
    list->lh_Tail = NULL;
    list->lh_TailPred = (struct Node *)&list->lh_Head;
    g->listclass[g->numlists++] = class;
    return (list);
}

/* Pop-up list (ReAction's cycle gadget) with the NULL-terminated LABELS. */
Object *ra_chooser(struct RaGui *g, int id, char **labels, int selected)
{
    struct Library *ChooserBase = g->base[RA_CHOOSER];
    struct TagItem tags[2];
    struct List *list;
    struct Node *node;
    int num;

    if (!(list = ra_newlist(g, RA_CHOOSER))) return (NULL);
    for (num = 0; *labels; labels++, num++) {
        tags[0].ti_Tag = CNA_Text;
        tags[0].ti_Data = (ULONG)*labels;
        tags[1].ti_Tag = TAG_END;
        if (!(node = AllocChooserNodeA(tags))) {
            g->failed = 1;
            return (NULL);
        }
        AddTail(list, node);
    }
    return (ra_new(g, RA_CHOOSER, GA_ID, id, GA_RelVerify, TRUE, GA_TabCycle, TRUE, CHOOSER_PopUp, TRUE,
                   CHOOSER_Labels, (ULONG)list, CHOOSER_MaxLabels, (num > 12 && num < 17) ? num : 12, /* 12 = default */
                   CHOOSER_Selected, selected, TAG_END));
}

/* Make a list node for each of the NULL-terminated ITEMS. */
static int ra_fillbrowser(struct RaGui *g, struct List *list, char **items, int columns)
{
    struct Library *ListBrowserBase = g->base[RA_LISTBROWSER];
    struct TagItem tags[7];
    struct Node *node;
    char buf[256];
    int a, len;

    for (; items && *items; items++) {
        if (columns == 2) {
            for (len = 0; len < 255 && (*items)[len]; len++) buf[len] = (*items)[len];
            buf[len] = 0;
            for (a = 0; buf[a] && buf[a] != '\t'; a++);
            buf[a] = 0;
            tags[0].ti_Tag = LBNA_Column;
            tags[0].ti_Data = 0;
            tags[1].ti_Tag = LBNCA_CopyText; /* has to be in front of the text */
            tags[1].ti_Data = TRUE;
            tags[2].ti_Tag = LBNCA_Text;
            tags[2].ti_Data = (ULONG)buf;
            tags[3].ti_Tag = LBNA_Column;
            tags[3].ti_Data = 1;
            tags[4].ti_Tag = LBNCA_CopyText;
            tags[4].ti_Data = TRUE;
            tags[5].ti_Tag = LBNCA_Text;
            tags[5].ti_Data = (ULONG)(a < len ? buf + a + 1 : buf + len);
            tags[6].ti_Tag = TAG_END;
            if (!(node = AllocListBrowserNodeA(2, tags))) return (0);
            AddTail(list, node);
            continue;
        }
        tags[0].ti_Tag = LBNA_Column;
        tags[0].ti_Data = 0;
        tags[1].ti_Tag = LBNCA_Text;
        tags[1].ti_Data = (ULONG)*items;
        tags[2].ti_Tag = TAG_END;
        if (!(node = AllocListBrowserNodeA(1, tags))) return (0);
        AddTail(list, node);
    }
    return (1);
}

/* List with one column, or two if the first has a WIDTH (percent). */
static Object *ra_browser(struct RaGui *g, int id, char **items, int selected, int width)
{
    struct ColumnInfo *ci;
    struct List *list;
    Object *obj;
    int a;

    if (!(ci = ra_alloc(g, sizeof(struct ColumnInfo) * 3)) || !(list = ra_newlist(g, RA_LISTBROWSER))) return (NULL);
    ci[0].ci_Width = width ? width : 100;
    ci[1].ci_Width = 100 - width;
    a = width ? 2 : 1;
    ci[a].ci_Width = -1;
    ci[a].ci_Title = (STRPTR)-1;
    ci[a].ci_Flags = -1;
    g->listcols[g->numlists - 1] = a;

    if (!ra_fillbrowser(g, list, items, a)) {
        g->failed = 1;
        return (NULL);
    }
    obj = ra_new(g, RA_LISTBROWSER, GA_ID, id, GA_RelVerify, TRUE, GA_TabCycle, TRUE, LISTBROWSER_ColumnInfo, (ULONG)ci,
                 LISTBROWSER_Labels, (ULONG)list, LISTBROWSER_ShowSelected, TRUE, LISTBROWSER_Selected, selected,
                 TAG_END);
    g->listgad[g->numlists - 1] = obj;
    return (obj);
}

/* One-column list of the NULL-terminated ITEMS (the texts must stay valid until ra_end() or ra_listset()). */
Object *ra_listbrowser(struct RaGui *g, int id, char **items, int selected)
{
    return (ra_browser(g, id, items, selected, 0));
}

/* Two columns, separated by a tab in each of the ITEMS (these are copied). WIDTH = percent for the first one. */
Object *ra_listcolumns(struct RaGui *g, int id, char **items, int selected, int width)
{
    return (ra_browser(g, id, items, selected, width));
}

/* Show other ITEMS in listbrowser GAD. SELECTED = -1: none. */
void ra_listset(struct RaGui *g, Object *gad, char **items, int selected)
{
    struct Library *ListBrowserBase = g->base[RA_LISTBROWSER];
    struct Node *node;
    int a;

    for (a = 0; a < g->numlists; a++) {
        if (g->listgad[a] == gad) {
            ra_set(g, gad, LISTBROWSER_Labels, ~0, TAG_END);
            while ((node = RemHead(&g->list[a]))) FreeListBrowserNode(node);
            ra_fillbrowser(g, &g->list[a], items, g->listcols[a]);
            ra_set(g, gad, LISTBROWSER_Labels, (ULONG)&g->list[a], LISTBROWSER_Selected, selected, TAG_END);
            if (selected >= 0) ra_set(g, gad, LISTBROWSER_MakeVisible, selected, TAG_END);
            break;
        }
    }
}

static void ra_numtext(char *buf, int value)
{
    char tmp[12];
    int a = 0;

    do tmp[a++] = '0' + value % 10;
    while ((value /= 10) && a < 11);
    while (a) *buf++ = tmp[--a];
    *buf = 0;
}

/*
 * String gadget for a number from 0 to MAX. Not integer.gadget: that shows nothing on AROS. The limits are checked by
 * ra_getnumber().
 */
Object *ra_number(struct RaGui *g, int id, int value, int max)
{
    char buf[12];
    int digits, a;

    for (digits = 1, a = max; a > 9; a /= 10) digits++;
    ra_numtext(buf, value);
    return (ra_string(g, id, buf, digits + 1, digits + 1));
}

void ra_setnumber(struct RaGui *g, Object *gad, int value)
{
    char buf[12];

    ra_numtext(buf, value);
    ra_set(g, gad, STRINGA_TextVal, (ULONG)buf, TAG_END);
}

/* The number in GAD, but at least MIN and at most MAX. */
int ra_getnumber(Object *gad, int min, int max)
{
    char buf[12], *p = buf;
    int value = 0;

    ra_getstring(gad, buf, 12);
    while (*p == ' ') p++;
    for (; *p >= '0' && *p <= '9' && value < 100000000; p++) value = value * 10 + *p - '0';
    return (value < min ? min : value > max ? max : value);
}

/*
 * Text flush left, "\n" starts a new line; VALIGN = LALIGN_TOP or LALIGN_CENTER. The label.image of AROS shows "\n" as
 * a character, so there every line is an image of its own.
 */
Object *ra_textlines(struct RaGui *g, char *text, int valign)
{
    struct TagItem tags[36];
    char *buf, *p;
    int a = 4;

    if (!g->aros)
        return (ra_new(g, RA_LAYOUT, LAYOUT_Orientation, LAYOUT_ORIENT_VERT, LAYOUT_HorizAlignment, LALIGN_LEFT,
                       LAYOUT_VertAlignment, valign, LAYOUT_AddImage, (ULONG)ra_text(g, text, 0), TAG_END));
    if (!(buf = ra_alloc(g, strlen(text) + 1))) return (NULL);
    strcpy(buf, text);
    tags[0].ti_Tag = LAYOUT_Orientation;
    tags[0].ti_Data = LAYOUT_ORIENT_VERT;
    tags[1].ti_Tag = LAYOUT_HorizAlignment;
    tags[1].ti_Data = LALIGN_LEFT;
    tags[2].ti_Tag = LAYOUT_VertAlignment;
    tags[2].ti_Data = valign;
    tags[3].ti_Tag = LAYOUT_InnerSpacing;
    tags[3].ti_Data = 1;
    while (buf && a < 35) {
        for (p = buf; *p && *p != '\n'; p++);
        p = *p ? (*p = 0, p + 1) : NULL;
        tags[a].ti_Tag = LAYOUT_AddImage;
        tags[a++].ti_Data = (ULONG)ra_text(g, *buf ? buf : " ", 0);
        buf = p;
    }
    tags[a].ti_Tag = TAG_END;
    return (ra_newa(g, RA_LAYOUT, tags));
}

/* A framed line of text for messages: change it with GA_Text (the text is not copied). */
Object *ra_infobox(struct RaGui *g)
{
    return (ra_new(g, RA_BUTTON, GA_ReadOnly, TRUE, GA_Underscore, 0, BUTTON_BevelStyle, BVS_FIELD,
                   BUTTON_Justification, BCJ_CENTER, GA_Text, (ULONG)"", TAG_END));
}

/* Bring page CURRENT of PAGE (class RA_PAGE) to the front. */
void ra_setpage(struct RaGui *g, Object *root, Object *page, int current)
{
    struct Library *LayoutBase = g->base[RA_LAYOUT];
    struct TagItem tags[2];

    tags[0].ti_Tag = PAGE_Current;
    tags[0].ti_Data = current;
    tags[1].ti_Tag = TAG_END;
    SetGadgetAttrsA((struct Gadget *)page, g->win, NULL, tags);
    if (g->win) RethinkLayout((struct Gadget *)root, g->win, NULL, TRUE);
    g->page = current;
}

/* ra_set() for a gadget that is on a page: it may be hidden. */
void ra_setinpage(struct RaGui *g, Object *page, Object *gad, ...)
{
    struct Library *LayoutBase = g->base[RA_LAYOUT];
    va_list ap;

    va_start(ap, gad);
    if (SetPageGadgetAttrsA((struct Gadget *)gad, page, g->win, NULL, (struct TagItem *)ap) && g->win)
        RefreshPageGadget((struct Gadget *)gad, page, g->win, NULL);
    va_end(ap);
}

/* Label for a gadget (CHILD_Label). */
Object *ra_label(struct RaGui *g, char *text)
{
    UBYTE key;

    ra_usekey(g, text, &key);
    return (ra_new(g, RA_LABEL, LABEL_DrawInfo, (ULONG)g->dri, LABEL_Text, (ULONG)text, TAG_END));
}

/* Text for LAYOUT_AddImage, "\n" starts a new line. Underscores are shown (file names!), they are no shortcuts. */
Object *ra_text(struct RaGui *g, char *text, int center)
{
    return (ra_new(g, RA_LABEL, LABEL_DrawInfo, (ULONG)g->dri, LABEL_Underscore, 0, LABEL_Justification,
                   center ? LJ_CENTER : LJ_LEFT, LABEL_Text, (ULONG)text, TAG_END));
}

/* Called by window.class for each disk change and key: it has no event of its own for the first, and does not tell
   the qualifier of the second. */
static ULONG ra_idcmphook(register struct Hook *hook __asm("a0"), register Object *obj __asm("a2"),
                          register struct IntuiMessage *msg __asm("a1"))
{
    struct RaGui *g = (struct RaGui *)hook->h_Data;

    if (msg->Class & (IDCMP_DISKINSERTED | IDCMP_DISKREMOVED)) g->diskchange = 1;
    if (msg->Class == IDCMP_RAWKEY) {
        g->rawcode = msg->Code;
        g->rawqual = msg->Qualifier;
    }
    if (g->msghook) g->msghook(g, msg);
    return (0);
}

/*
 * Open the window with layout ROOT, centered on REF or on the screen. Returns NULL if that or any object before
 * failed.
 */
struct Window *ra_open(struct RaGui *g, char *title, struct Window *ref, Object *root)
{
    ULONG method = WM_OPEN;
    struct Library *LayoutBase = g->base[RA_LAYOUT];
    struct LayoutLimits limits = { 0 };
    struct Screen *scr = g->screen;
    ULONG hookbits;
    int x, y, w, h, sizing = TRUE;

    ra_log("open", g->failed, (long)root);
    if (g->failed || !root) return (NULL);
    if (!g->rawkeys) ra_autokeys(g);
    if (ref && (ref->WScreen != scr || ref->Width < 20)) ref = NULL; /* (ConfigOpus has a window that is only a point) */

    /*
     * Center it here: WPOS_CENTERWINDOW does not do it on every version of window.class. The width is the minimum
     * plus the borders (18 = size gadget).
     */
    LayoutLimits((struct Gadget *)root, &limits, g->dri->dri_Font, scr);
    w = limits.MinWidth + scr->WBorLeft + 18;
    h = limits.MinHeight + scr->WBorTop + scr->Font->ta_YSize + 1 + scr->WBorBottom;
    if (w > scr->Width) { /* there is just enough room: without the size gadget the right border is narrow */
        w -= 18 - scr->WBorRight;
        sizing = FALSE;
    }
    if (h > scr->Height + 6) return (NULL); /* the buttons at the bottom would be cut off: use the classic window */
    x = ref ? ref->LeftEdge + (ref->Width - w) / 2 : (scr->Width - w) / 2;
    y = ref ? ref->TopEdge + (ref->Height - h) / 2 : (scr->Height - h) / 2;
    ra_log("size", w, h);
    ra_log("screen", scr->Width, scr->Height);
    if (x + w > scr->Width) x = scr->Width - w;
    if (y + h > scr->Height) y = scr->Height - h;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (g->box) {
        x = g->box->Left;
        y = g->box->Top;
        w = limits.MinWidth + (g->borderless ? 0 : scr->WBorLeft + scr->WBorRight);
        if (g->borderless) h = limits.MinHeight;
        if (g->borderless && (g->box->Width < w || g->box->Height < h)) return (NULL);
        /* A window with a border may become a little larger than wanted. */
        if (g->box->Width < w) g->box->Width = w;
        if (g->box->Height < h) g->box->Height = h;
        if (x + g->box->Width > scr->Width) x = scr->Width - g->box->Width;
        if (y + g->box->Height > scr->Height) y = scr->Height - g->box->Height;
        if (x < 0 || y < 0) return (NULL);
        sizing = FALSE;
    }

    g->hook.h_Entry = (HOOKFUNC)ra_idcmphook;
    g->hook.h_Data = g;
    hookbits = g->idcmp & (g->msghook ? ~0 : IDCMP_DISKINSERTED | IDCMP_DISKREMOVED | IDCMP_RAWKEY);

    g->winobj = ra_new(g, RA_WINDOW, g->borderless ? TAG_IGNORE : WA_Title, (ULONG)title, WA_DragBar,
                       !g->borderless, WA_DepthGadget, !g->borderless, WA_CloseGadget, !g->borderless,
                       WA_Borderless, g->borderless ? TRUE : FALSE, WA_SizeGadget, sizing,
#ifdef RA_TESTFILL
                       WA_BackFill, (ULONG)ra_testfill(),
#endif
                       g->box ? WA_SmartRefresh : TAG_IGNORE, TRUE, /* the program draws into it */
                       g->box ? WA_Width : TAG_IGNORE, g->box ? g->box->Width : 0,
                       g->box ? WA_Height : TAG_IGNORE, g->box ? g->box->Height : 0, WA_Activate, TRUE, WA_RMBTrap, TRUE,
                       /* WA_CustomScreen wins and also works for private screens; AROS only looks at WA_PubScreen */
                       WA_PubScreen, (ULONG)g->screen, WA_CustomScreen, (ULONG)g->screen, WA_IDCMP,
                       IDCMP_GADGETUP | IDCMP_CLOSEWINDOW | (g->rawkeys ? 0 : IDCMP_VANILLAKEY) | g->idcmp,
                       hookbits ? WINDOW_IDCMPHook : TAG_IGNORE, (ULONG)&g->hook,
                       hookbits ? WINDOW_IDCMPHookBits : TAG_IGNORE, hookbits, WINDOW_LockHeight,
                       (g->freeheight || g->box) ? FALSE : TRUE,
                       WA_Left, x, WA_Top, y, WINDOW_Layout, (ULONG)root, TAG_END);
    if (!g->winobj) return (NULL);

    g->win = (struct Window *)ra_method(g->winobj, &method);
    /*
     * A window on another screen would be invisible, and the program would seem to hang: rather no window, so that
     * the caller uses its classic one.
     */
    if (g->win && g->win->WScreen != scr) {
        ra_log("wrong screen", (long)g->win->WScreen, (long)scr);
        method = WM_CLOSE;
        ra_method(g->winobj, &method);
        g->win = NULL;
    }
    ra_log("window", (long)g->win, (long)g->winobj);
    /* (not every window.class obeys the position) */
    if (g->win && g->box && (g->win->LeftEdge != x || g->win->TopEdge != y))
        MoveWindow(g->win, x - g->win->LeftEdge, y - g->win->TopEdge);
    if (g->win) ra_log("  size", g->win->Width, g->win->Height);
    if (g->win) ra_log("  pos", g->win->LeftEdge, g->win->TopEdge);
    if (g->win) ra_log("  want", x, y);
    if (g->win) g->sigmask = ra_get(g->winobj, WINDOW_SigMask);
    return (g->win);
}

/*
 * Next event (WMHI_..., CODE = its code) without waiting; WMHI_LASTMSG = none. Not every version of window.class
 * handles the underlined letters of the buttons. A key that comes through and belongs to a button counts as a click.
 */
ULONG ra_poll(struct RaGui *g, int *code)
{
    struct {
        ULONG MethodID;
        WORD *code;
    } msg;
    WORD c = 0;
    ULONG result;
    int i;

    msg.MethodID = WM_HANDLEINPUT;
    msg.code = &c;
    result = ra_method(g->winobj, &msg);
    if ((result & WMHI_CLASSMASK) == WMHI_VANILLAKEY && (result & WMHI_KEYMASK) > ' ') {
        for (i = 0; i < g->numkeys; i++) {
            if (g->key[i] == ((result & WMHI_KEYMASK) | 0x20) && (!g->keypage[i] || g->keypage[i] == g->page + 1) &&
                !(((struct Gadget *)g->obj[g->keyobj[i]])->Flags & GFLG_DISABLED)) {
                result = WMHI_GADGETUP | g->keyid[i];
                c = 0;
                break;
            }
        }
    }
    if (code) *code = (UWORD)c;
    if (result != WMHI_LASTMSG) ra_log("event", result, c);
    return (result);
}

/* Wait for the next event. WMHI_IGNORE = look at g->diskchange and at what belongs to g->extrasig. */
ULONG ra_wait(struct RaGui *g, int *code)
{
    ULONG result;

    while ((result = ra_poll(g, code)) == WMHI_LASTMSG) {
        if (g->diskchange || (Wait(g->sigmask | g->extrasig) & g->extrasig)) return (WMHI_IGNORE);
    }
    return (result);
}

/* Set attributes of a gadget in the open window and redraw it if it asks for that. */
void ra_set(struct RaGui *g, Object *gad, ...)
{
    va_list ap;

    va_start(ap, gad);
    if (SetGadgetAttrsA((struct Gadget *)gad, g->win, NULL, (struct TagItem *)ap) && g->win)
        RefreshGList((struct Gadget *)gad, g->win, NULL, 1);
    va_end(ap);
}

/* Select an entry of a chooser. It is always drawn again: chooser.gadget does not ask for that on AROS. */
void ra_choose(struct RaGui *g, Object *gad, int selected)
{
    ra_set(g, gad, CHOOSER_Selected, selected, TAG_END);
    if (g->win) RefreshGList((struct Gadget *)gad, g->win, NULL, 1);
}

ULONG ra_get(Object *obj, ULONG attr)
{
    ULONG value = 0;

    GetAttr(attr, obj, &value);
    return (value);
}

/* Copy the text of a string gadget to BUF (SIZE bytes). */
void ra_getstring(Object *obj, char *buf, int size)
{
    char *text = (char *)ra_get(obj, STRINGA_TextVal);

    if (!text) text = "";
    while (--size > 0 && *text) *buf++ = *text++;
    *buf = 0;
}

/* Put the cursor into string gadget GAD. */
void ra_activate(struct RaGui *g, Object *root, Object *gad)
{
    struct Library *LayoutBase = g->base[RA_LAYOUT];

    ActivateLayoutGadget((struct Gadget *)root, g->win, NULL, (ULONG)gad);
}

/* Block (BUSY = 1) or release the window while another requester is open. */
void ra_busy(struct RaGui *g, int busy)
{
    struct TagItem tags[2];

    tags[0].ti_Tag = WA_BusyPointer;
    tags[0].ti_Data = busy;
    tags[1].ti_Tag = TAG_END;
    SetAttrsA(g->winobj, tags);
}
