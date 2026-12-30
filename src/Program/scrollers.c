/*
Directory Opus 4 - the scroll bars of the listers as gadgets of ReAction (ReAction edition, not part of the original
sources). GPL, like the rest of the program.

Each lister has a vertical and a horizontal scroller.gadget with its own arrows. They take the place of the sliders
and arrows that DirectoryOpus draws itself (vert_propgad, horiz_propgad, screen_gadgets SCRGAD_MOVE...): the layout in
main8.c stays the one of those, a scroller covers its slider with both arrows. The main window is an ordinary Intuition
window; the scrollers tell about a new position with IDCMP_IDCMPUPDATE.

DirectoryOpus's own ones are used if ReAction is missing or switched off, and if the user prefers them
(SCR_GENERAL_OLDBARS: they have sizes and colours of their own).
*/

#include "dopus.h"
#include "../ra/ra.h"
#include <intuition/icclass.h>

#undef MIN
#undef MAX
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

static struct RaGui *sc_gui;
static struct Gadget *sc_gad[4]; /* vertical left, right, horizontal left, right; NULL = not in use */
static struct ScrollPos {
    LONG total, visible, top; /* what the gadget shows */
} sc_pos[4];
static int sc_moved; /* an IDCMP_IDCMPUPDATE has come */

int scrollers_on()
{
    return (sc_gui != NULL);
}

/* Take the scrollers out of the window and free them. Before the window is closed. */
void scrollers_free()
{
    struct Gadget *gad;
    int a;

    if (!sc_gui) return;
    for (a = 0; a < 4; a++) {
        if (!sc_gad[a] || !Window) continue;
        for (gad = Window->FirstGadget; gad && gad != sc_gad[a]; gad = gad->NextGadget);
        if (gad) RemoveGList(Window, gad, 1);
    }
    ra_end(sc_gui);
    FreeVec(sc_gui);
    sc_gui = NULL;
    for (a = 0; a < 4; a++) sc_gad[a] = NULL;
    sc_moved = 0;
}

static struct Gadget *sc_new(int horiz, int x, int y, int w, int h)
{
    return ((struct Gadget *)ra_new(sc_gui, RA_SCROLLER, GA_Left, x, GA_Top, y, GA_Width, w, GA_Height, h, GA_RelVerify,
                                    TRUE, GA_DrawInfo, (ULONG)sc_gui->dri, SCROLLER_Orientation,
                                    horiz ? SORIENT_HORIZ : SORIENT_VERT, SCROLLER_Arrows, TRUE, SCROLLER_Total, 100,
                                    SCROLLER_Visible, 10, SCROLLER_Top, 5, SCROLLER_ArrowDelta,
                                    horiz ? scrdata_font_xsize : 1, ICA_TARGET, ICTARGET_IDCMP, TAG_END));
}

/* Make the scrollers for the present layout of the window. They are added by scrollers_add(). */
void scrollers_make()
{
    struct Gadget *left, *right, *prop;
    int a, x, x2;

    scrollers_free();
    if (config->generalscreenflags & SCR_GENERAL_OLDBARS || !Window) return;
    if (!(sc_gui = AllocVec(sizeof(struct RaGui), MEMF_CLEAR))) return;
    /* the class of AROS has no arrows and does nothing outside of a layout.gadget */
    if (ra_begin(sc_gui, Window->WScreen, RAF_ONLY | RAF(RA_SCROLLER)) && !sc_gui->aros) {
        for (a = 0; a < 2; a++) {
            sc_gad[a] = sc_new(0, vert_propgad[a].LeftEdge - 4, scrdata_dispwin_ypos - 1, config->sliderwidth + 8,
                               scrdata_dispwin_height + 2);
            prop = &horiz_propgad[a];
            left = &screen_gadgets[SCRGAD_MOVELEFT1 + a];
            right = &screen_gadgets[SCRGAD_MOVERIGHT1 + a];
            x = MIN(left->LeftEdge, MIN(right->LeftEdge, prop->LeftEdge - 4));
            x2 = MAX(left->LeftEdge + left->Width, right->LeftEdge + right->Width);
            x2 = MAX(x2, prop->LeftEdge + prop->Width + 4);
            sc_gad[a + 2] = sc_new(1, x, prop->TopEdge - 2, x2 - x, config->sliderheight + 4);
        }
        for (a = 0; a < 4 && !sc_gui->failed; a++) {
            if (ra_get((Object *)sc_gad[a], SCROLLER_Top) != 5) sc_gui->failed = 1; /* a class that can do less */
            sc_pos[a].total = sc_pos[a].visible = 1;
            sc_pos[a].top = 0;
            ra_set(sc_gui, (Object *)sc_gad[a], SCROLLER_Total, 1, SCROLLER_Visible, 1, SCROLLER_Top, 0, TAG_END);
        }
        if (!sc_gui->failed) return;
    }
    scrollers_free();
}

/* Add the scrollers to the window and draw them. */
void scrollers_add()
{
    struct gpLayout layout;
    int a;

    if (!sc_gui) return;
    sc_gui->win = Window;
    for (a = 0; a < 4; a++) {
        AddGList(Window, sc_gad[a], -1, 1, NULL);
        layout.MethodID = GM_LAYOUT; /* as layout.gadget does: Intuition sends it to relative gadgets only */
        layout.gpl_GInfo = NULL;
        layout.gpl_Initial = TRUE;
        DoGadgetMethodA(sc_gad[a], Window, NULL, (Msg)&layout);
        RefreshGList(sc_gad[a], Window, NULL, 1);
    }
}

/* Show a position. BAR = lister, + 2 for the horizontal one. */
void scrollers_set(int bar, int total, int visible, int top)
{
    struct ScrollPos *p = &sc_pos[bar];

    if (!sc_gui || !sc_gui->win) return;
    if (total < 1) total = 1;
    if (visible > total) visible = total;
    if (top > total - visible) top = total - visible;
    if (top < 0) top = 0;
    if (p->total == total && p->visible == visible && p->top == top) return;
    p->total = total;
    p->visible = visible;
    p->top = top;
    ra_set(sc_gui, (Object *)sc_gad[bar], SCROLLER_Total, total, SCROLLER_Visible, visible, SCROLLER_Top, top, TAG_END);
}

/* The position that BAR shows. */
int scrollers_top(int bar)
{
    return (sc_pos[bar].top);
}

/* Is MSG of the main window one of the scrollers? They are asked for their positions later, by scrollers_event(). */
int scrollers_msg(struct IntuiMessage *msg)
{
    int a;

    if (msg->Class == IDCMP_IDCMPUPDATE) return (sc_moved = 1);
    if (sc_gui && msg->Class == IDCMP_GADGETUP) {
        for (a = 0; a < 4; a++)
            if (msg->IAddress == (APTR)sc_gad[a]) return (sc_moved = 1);
    }
    return (0);
}

/* The user has moved a scroller: show that part of the list. */
void scrollers_event()
{
    int a, win, top;

    if (!sc_moved) return;
    sc_moved = 0;
    if (!sc_gui || !Window || status_iconified || Window->FirstRequest) return;
    for (a = 0; a < 4; a++) {
        top = ra_get((Object *)sc_gad[a], SCROLLER_Top);
        if (top == sc_pos[a].top) continue;
        sc_pos[a].top = top;
        win = a & 1;
        if (config->generalflags & GENERAL_ACTIVATE) makeactive(win, 0);
        if (a < 2)
            dopus_curwin[win]->offset = top;
        else {
            dopus_curwin[win]->hoffset = top;
            dopus_curwin[win]->oldoff = -1;
        }
        displaydir(win);
    }
}
