/*
 * ra.h - small ReAction helper layer for Directory Opus 4 (dopus.library and DirectoryOpus).
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the GNU General
 * Public License as published by the Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See COPYING / GPL-README.txt.
 *
 * Design:
 *  - The ReAction classes (AmigaOS 3.5+) are opened at run time. Without them (OS 3.0/3.1), without enough stack,
 *    or with "SetEnv DOpusNoReAction 1", ra_begin() returns 0 and the caller uses the classic DOpus requester.
 *  - No global class bases: everything lives in a struct RaGui, so the code can be used by several tasks at once
 *    (dopus.library is shared).
 *  - ra_new() keeps track of every object. ra_end() disposes what was never attached to a parent, so callers do
 *    not have to check each NewObject().
 */
#ifndef DOPUS_RA_H
#define DOPUS_RA_H

#include <exec/types.h>
#include <exec/lists.h>
#include <exec/libraries.h>
#include <intuition/intuition.h>
#include <intuition/classes.h>
#include <intuition/classusr.h>
#include <intuition/gadgetclass.h>
#include <reaction/reaction.h>
#include <classes/window.h>
#include <gadgets/layout.h>
#include <gadgets/button.h>
#include <gadgets/string.h>
#include <gadgets/checkbox.h>
#include <gadgets/chooser.h>
#include <gadgets/listbrowser.h>
#include <gadgets/fuelgauge.h>
#include <gadgets/slider.h>
#include <gadgets/page.h>
#include <gadgets/space.h>
#include <gadgets/scroller.h>
#include <utility/hooks.h>
#include <images/label.h>
#include <images/bevel.h>
#include <images/bitmap.h>

enum {
    RA_WINDOW, /* the first four and the label are needed by every requester */
    RA_LAYOUT,
    RA_BUTTON,
    RA_LABEL,
    RA_STRING,
    RA_CHECKBOX,
    RA_CHOOSER,
    RA_LISTBROWSER,
    RA_FUELGAUGE,
    RA_SLIDER,
    RA_SPACE,
    RA_SCROLLER,
    RA_BITMAP, /* opened by ra_picture() */
    RA_NUMCLASSES,
    RA_PAGE = RA_NUMCLASSES /* comes with layout.gadget */
};
#define RAF(x)    (1L << (x))
#define RAF_ONLY  (1L << 31) /* ra_begin(): not the basic classes, only the named ones */
#define RAF_BASIC (RAF(RA_WINDOW) | RAF(RA_LAYOUT) | RAF(RA_BUTTON) | RAF(RA_LABEL))

#ifndef RA_MAXOBJ /* ConfigOpus needs more */
#define RA_MAXOBJ   100
#define RA_MAXMEM   24
#define RA_MAXLISTS 6
#endif

/* A picture with a transparent background (ra_picture()): planes and mask are one block of chip memory. */
struct RaPicture {
    struct BitMap bitmap;
    PLANEPTR mask;
    int width, height;
};

/* "not done with ReAction, use the classic requester" */
#define RA_FAILED ((int)0x80000001)

#ifndef RA_MAXKEYS
#define RA_MAXKEYS 16
#endif

/* A button whose text has no underlined letter (or one that another button has already): ra_open() finds one. */
struct RaAuto {
    char *text;
    UWORD id, obj; /* obj = its index in the list of the objects */
    UBYTE first;   /* chooses its letter before the others */
    UBYTE page;    /* only while page PAGE - 1 is on top (0 = always) */
};
enum { RA_AUTOKEY, RA_FIRSTKEY, RA_NOKEY }; /* RaGui.keymode */

struct RaGui {
    struct Library *base[RA_NUMCLASSES];
    struct Library *pagebase; /* AROS: page.gadget is a class library of its own */
    Object *obj[RA_MAXOBJ]; /* every object made */
    UBYTE owned[RA_MAXOBJ]; /* 1 = attached: its parent disposes it */
    int num;
    int failed;             /* an object could not be made */
    int aros;               /* 1 = the classes of AROS: their label.image can do less */
    APTR mem[RA_MAXMEM];    /* AllocVec() blocks, freed after the objects */
    int nummem;
    struct List list[RA_MAXLISTS]; /* chooser / listbrowser nodes */
    int listclass[RA_MAXLISTS];
    UBYTE listcols[RA_MAXLISTS]; /* listbrowsers: 2 = a tab in the text starts the second column */
    int numlists;
    struct Screen *screen;
    struct DrawInfo *dri;
    Object *winobj;
    struct Window *win;
    ULONG sigmask;
    UBYTE key[RA_MAXKEYS]; /* underlined letters of the buttons... */
    UBYTE keypage[RA_MAXKEYS]; /* ...the page they are on (see RaAuto)... */
    UWORD keyobj[RA_MAXKEYS]; /* ...their index in obj[]... */
    UWORD keyid[RA_MAXKEYS]; /* ...and their GA_ID */
    int numkeys;
    ULONG usedkeys; /* bit 0 = "a" is underlined somewhere in this window... */
    int keymode;    /* RA_..KEY, for the next ra_button() */
    int page;       /* the page on top (ra_setpage()) */
    struct RaAuto autokey[RA_MAXKEYS];
    int numauto;
    Object *listgad[RA_MAXLISTS]; /* the listbrowser of each list */
    struct Screen *publock;       /* public screen locked by ra_dialogon() */
    ULONG idcmp;                  /* set before ra_open(): more IDCMP classes */
    ULONG extrasig;               /* ra_wait() also returns (WMHI_IGNORE) for these signals */
    int diskchange;               /* a disk was inserted or removed (with IDCMP_DISKINSERTED | IDCMP_DISKREMOVED) */
    int compact;                  /* set before the first ra_new(): little space between lines (low screens) */
    int rawkeys;                  /* set before ra_open(): every key comes as IDCMP_RAWKEY, none as a letter */
    UWORD rawcode, rawqual;       /* the last key (with IDCMP_RAWKEY) */
    struct Hook hook;
    int freeheight; /* set before ra_open(): the user can change the window's height (lists) */
    struct IBox *box; /* set before ra_open(): position and size of the window; it cannot be resized then */
    int borderless;   /* ...and without a border (a window that fills a screen of its own) */
    /* set before ra_open(): sees every message of the classes in g->idcmp first. No global data in it (register a4)! */
    void (*msghook)(struct RaGui *g, struct IntuiMessage *msg);
    APTR user;
};

int ra_begin(struct RaGui *g, struct Screen *screen, ULONG classes);
ULONG ra_prefssum(void);
void ra_end(struct RaGui *g);
APTR ra_alloc(struct RaGui *g, ULONG size);
Object *ra_newa(struct RaGui *g, int class, struct TagItem *tags);
Object *ra_new(struct RaGui *g, int class, ...);
void ra_keypages(struct RaGui *g, Object **pages, int num, int current);
Object *ra_buttonrow(struct RaGui *g, int first, char **texts, int num);
Object *ra_button(struct RaGui *g, int id, char *text);
Object *ra_check(struct RaGui *g, int id, char *text, int on);
Object *ra_string(struct RaGui *g, int id, char *value, int size, int visible);
Object *ra_chooser(struct RaGui *g, int id, char **labels, int selected);
Object *ra_listbrowser(struct RaGui *g, int id, char **items, int selected);
Object *ra_listcolumns(struct RaGui *g, int id, char **items, int selected, int width);
Object *ra_label(struct RaGui *g, char *text);
Object *ra_text(struct RaGui *g, char *text, int center);
struct Window *ra_open(struct RaGui *g, char *title, struct Window *ref, Object *root);
ULONG ra_poll(struct RaGui *g, int *code);
ULONG ra_wait(struct RaGui *g, int *code);
int ra_picalloc(struct RaGui *g, struct RaPicture *p, int width, int height, int depth);
void ra_picpixels(struct RaPicture *p, UBYTE *pens, UBYTE *mask);
Object *ra_picture(struct RaGui *g, struct RaPicture *p, struct RaPicture *select);
void ra_set(struct RaGui *g, Object *gad, ...);
void ra_choose(struct RaGui *g, Object *gad, int selected);
ULONG ra_get(Object *obj, ULONG attr);
void ra_getstring(Object *obj, char *buf, int size);
void ra_activate(struct RaGui *g, Object *root, Object *gad);
void ra_busy(struct RaGui *g, int busy);
Object *ra_number(struct RaGui *g, int id, int value, int max);
void ra_setnumber(struct RaGui *g, Object *gad, int value);
int ra_getnumber(Object *gad, int min, int max);
Object *ra_textlines(struct RaGui *g, char *text, int valign);
Object *ra_infobox(struct RaGui *g);
void ra_listset(struct RaGui *g, Object *gad, char **items, int selected);
void ra_setpage(struct RaGui *g, Object *root, Object *page, int current);
void ra_setinpage(struct RaGui *g, Object *page, Object *gad, ...);

#endif
