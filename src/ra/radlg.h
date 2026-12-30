/*
 * radlg.h - what the ReAction requesters of DirectoryOpus and its modules have in common: events and layout tags.
 * Included once by each file with requesters (after the system headers). GPL, see ra.h.
 */
#ifndef DOPUS_RADLG_H
#define DOPUS_RADLG_H

#include "ra.h"

/* What a requester should do next. */
enum { EV_NONE, EV_OKAY, EV_CANCEL, EV_GADGET, EV_OTHER };

/*
 * Wait for the next event and sort it: close gadget and Esc = cancel, Return = okay, else the gadget (ID, CODE).
 * EV_OTHER = disk change or g->extrasig.
 * Return in a string gadget is reported as EV_GADGET with code 0.
 */
static int ra_event(struct RaGui *g, int *id, int *code)
{
    ULONG event = ra_wait(g, code);

    if (event == WMHI_IGNORE) return (EV_OTHER);
    switch (event & WMHI_CLASSMASK) {
        case WMHI_CLOSEWINDOW: return (EV_CANCEL);
        case WMHI_VANILLAKEY:
            if ((event & WMHI_KEYMASK) == 27) return (EV_CANCEL);
            if ((event & WMHI_KEYMASK) == 13) return (EV_OKAY);
            break;
        case WMHI_GADGETUP: *id = event & WMHI_GADGETMASK; return (EV_GADGET);
    }
    return (EV_NONE);
}

/* The code of a string gadget: Return, Esc or something else (Tab, Help)? */
static int ra_stringevent(int code)
{
    if (code == 0 || code == 13) return (EV_OKAY);
    if (code == 27 || code == 0xffff) return (EV_CANCEL);
    return (EV_NONE);
}

/* Start a requester for WINDOW, on SCREEN or (both NULL) on the default public screen. */
static struct RaGui *ra_dialogon(struct Window *window, struct Screen *screen, ULONG classes)
{
    struct Screen *lock = NULL;
    struct RaGui *g;

    if (window) screen = window->WScreen;
    if (!screen && !(screen = lock = LockPubScreen(NULL))) return (NULL);
    if ((g = AllocVec(sizeof(struct RaGui), MEMF_ANY | MEMF_CLEAR))) {
        if (ra_begin(g, screen, classes)) {
            g->publock = lock;
            return (g);
        }
        ra_end(g);
        FreeVec(g);
    }
    if (lock) UnlockPubScreen(NULL, lock);
    return (NULL);
}

#define ra_dialog(window, classes) ((window) ? ra_dialogon(window, NULL, classes) : NULL)

static void ra_enddialog(struct RaGui *g)
{
    ra_end(g);
    FreeVec(g);
}

/* A label column with one gadget per line: TAGS of a vertical group. */
#define VGROUP LAYOUT_Orientation, LAYOUT_ORIENT_VERT
#define HGROUP LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ
#define ADD(x) LAYOUT_AddChild, (ULONG)(x)
#define ROOT   VGROUP, LAYOUT_SpaceOuter, TRUE, LAYOUT_DeferLayout, TRUE
#define FRAME  LAYOUT_BevelStyle, BVS_GROUP, LAYOUT_SpaceOuter, TRUE

#endif
