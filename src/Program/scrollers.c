/*
Directory Opus 4 - the scroll bars of the listers as gadgets of ReAction (ReAction edition, not part of the original
sources). GPL, like the rest of the program.

Each lister has a vertical and a horizontal scroller.gadget. They take the place of the sliders and arrows that
DirectoryOpus draws itself (vert_propgad, horiz_propgad, screen_gadgets SCRGAD_MOVE...): the layout in main8.c stays the
one of those, a scroller covers its slider with both arrows. The main window is an ordinary Intuition window; the
scrollers tell about a new position with IDCMP_IDCMPUPDATE.

The arrows of the horizontal scrollers and those beside the path fields are button.gadgets, with the IDs of the gadgets
they replace (SCRGAD_MOVELEFT..., SCRGAD_BUFFER...). So they have the same size: the size of the arrows that belong to a
scroller.gadget is different in each version of the class and cannot be asked for.

The user can switch off the arrows of both rows (arrow_hidden()) and the horizontal scrollers (HBARS_ON).

DirectoryOpus's own ones are used if ReAction is missing or switched off, and if the user prefers them
(SCR_GENERAL_OLDBARS: they have sizes and colours of their own).

All of them are made anew when the user changes the ReAction preferences (scrollers_prefs()): the classes read these
settings only when an object is made.
*/

#include "dopus.h"
#include "../ra/ra.h"
#include <intuition/icclass.h>
#include <dos/notify.h>
#include <devices/input.h>
#include <proto/input.h>

#undef MIN
#undef MAX
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

static struct RaGui *sc_gui;
#define SC_NUM 12
/*
 * 4 scrollers: vertical left, right, horizontal left, right; 4 arrows of the path fields (left 2x, right 2x); 4 arrows
 * of the horizontal scrollers. NULL = not in use or hidden
 */
static struct Gadget *sc_gad[SC_NUM];
static struct ScrollPos {
    LONG total, visible, top; /* what the gadget shows */
} sc_pos[4];
static int sc_low; /* a screen with less than 300 lines */
static int sc_moved; /* an IDCMP_IDCMPUPDATE has come */
static struct NotifyRequest *sc_notify; /* the file of the ReAction preferences */
static int sc_signal = -1;
static ULONG sc_prefs; /* ra_prefssum() of the present gadgets */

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
    for (a = 0; a < SC_NUM; a++) {
        if (!sc_gad[a] || !Window) continue;
        for (gad = Window->FirstGadget; gad && gad != sc_gad[a]; gad = gad->NextGadget);
        if (gad) RemoveGList(Window, gad, 1);
    }
    ra_end(sc_gui);
    FreeVec(sc_gui);
    sc_gui = NULL;
    for (a = 0; a < SC_NUM; a++) sc_gad[a] = NULL;
    sc_moved = 0;
}

static struct Gadget *sc_new(int horiz, int x, int y, int w, int h)
{
    return ((struct Gadget *)ra_new(sc_gui, RA_SCROLLER, GA_Left, x, GA_Top, y, GA_Width, w, GA_Height, h, GA_RelVerify,
                                    TRUE, GA_DrawInfo, (ULONG)sc_gui->dri, SCROLLER_Orientation,
                                    horiz ? SORIENT_HORIZ : SORIENT_VERT, SCROLLER_Arrows, !horiz, SCROLLER_Total, 100,
                                    SCROLLER_Visible, 10, SCROLLER_Top, 5, SCROLLER_ArrowDelta,
                                    horiz ? scrdata_font_xsize : 1, ICA_TARGET, ICTARGET_IDCMP, TAG_END));
}

/* An arrow at X: GAD is the gadget of DirectoryOpus. HOLD = it works as long as it is pressed. */
static struct Gadget *sc_arrow(struct Gadget *gad, int x, int right, int hold)
{
    return ((struct Gadget *)ra_new(sc_gui, RA_BUTTON, GA_ID, gad->GadgetID, GA_Left, x, GA_Top, gad->TopEdge, GA_Width,
                                    gad->Width, GA_Height, gad->Height, GA_RelVerify, TRUE, GA_Immediate, hold,
                                    GA_DrawInfo, (ULONG)sc_gui->dri, BUTTON_AutoButton,
                                    right ? BAG_RTARROW : BAG_LFARROW, TAG_END));
}

/* Open the classes. Returns 0 if DirectoryOpus has to draw its own bars; scrollers_free() is needed in both cases. */
static int sc_begin(struct Screen *screen)
{
    if (config->generalscreenflags & SCR_GENERAL_OLDBARS || !screen) return (0);
    if (!(sc_gui = AllocVec(sizeof(struct RaGui), MEMF_CLEAR))) return (0);
    /* the class of AROS has no arrows and does nothing outside of a layout.gadget */
    return (ra_begin(sc_gui, screen, RAF_ONLY | RAF(RA_SCROLLER) | RAF(RA_BUTTON)) && !sc_gui->aros);
}

/*
 * The height of the rows with the horizontal sliders and with the path fields for the layout of the window on SCREEN
 * (without the 4 lines of their frames), 0 = DirectoryOpus draws its own ones. These can be very low; a scroller.gadget
 * needs the usual size, or its knob is only a few lines. So it gets the size of the vertical ones, on screens with flat
 * pixels less, but at least PATH, the height that the path fields need.
 */
int scrollers_height(struct Screen *screen, int path)
{
    struct Screen *pub = NULL;
    struct Gadget *gad;
    int h = 0, need;

    scrollers_free();
    if (!screen) screen = pub = LockPubScreen("Workbench");
    if (sc_begin(screen) && (gad = sc_new(1, 0, 0, 100, 12)) && ra_get((Object *)gad, SCROLLER_Top) == 5) {
        sc_low = (screen->Height < 300);
        need = sc_low ? 6 : MIN(MAX(config->sliderwidth, 6) + 4, 16);
        h = MAX(MAX(config->sliderheight, need), path);
    }
    scrollers_free();
    if (pub) UnlockPubScreen(NULL, pub);
    return (h);
}

/*
 * The width of the arrows in rows of HEIGHT, both without the frame (8 and 4): squares, on screens with flat pixels
 * wider. The class draws the arrow as high as the button, so in a narrower one it would become very steep.
 */
int scrollers_arrow(int height)
{
    return (MAX(height - (sc_low ? 0 : 4), 5));
}

/* An arrow of a horizontal scroller is pressed: scroll as long as it is held down. */
void scrollers_hold(struct Gadget *gad, int win, int dir)
{
    struct IOStdReq req;
    struct Device *InputBase; /* for PeekQualifier() */
    int x, y, wait = 12;

    memset(&req, 0, sizeof(req));
    if (OpenDevice("input.device", 0, (struct IORequest *)&req, 0)) {
        horizontalscroll(win, dir);
        return;
    }
    InputBase = req.io_Device;
    for (;;) {
        horizontalscroll(win, dir);
        do {
            Delay(wait);
            wait = 2;
            if (!(PeekQualifier() & IEQUALIFIER_LEFTBUTTON)) {
                CloseDevice((struct IORequest *)&req);
                /* the class can leave an immediate button in the pressed state */
                Delay(1);
                ra_set(sc_gui, (Object *)gad, GA_Selected, FALSE, TAG_END);
                RefreshGList(gad, Window, NULL, 1);
                return;
            }
            x = Window->MouseX - gad->LeftEdge;
            y = Window->MouseY - gad->TopEdge;
        } while (x < 0 || y < 0 || x >= gad->Width || y >= gad->Height);
    }
}

/* Make the scrollers for the present layout of the window. They are added by scrollers_add(). */
void scrollers_make()
{
    struct Gadget *left, *right, *prop;
    int a, x, x2;

    scrollers_free();
    if (!Window) return;
    if (sc_begin(Window->WScreen)) {
        sc_prefs = ra_prefssum();
        for (a = 0; a < 2; a++) {
            sc_gad[a] = sc_new(0, vert_propgad[a].LeftEdge - 4, scrdata_dispwin_ypos - 1, config->sliderwidth + 8,
                               scrdata_vert_height + 2);
            prop = &horiz_propgad[a];
            left = &screen_gadgets[SCRGAD_MOVELEFT1 + a];
            right = &screen_gadgets[SCRGAD_MOVERIGHT1 + a];
            x = prop->LeftEdge - 4;
            x2 = prop->LeftEdge + prop->Width + 4;
            if (!arrow_hidden(SCRGAD_MOVELEFT1)) {
                x = MIN(x, MIN(left->LeftEdge, right->LeftEdge));
                x2 = MAX(x2, MAX(left->LeftEdge + left->Width, right->LeftEdge + right->Width));
                x2 -= right->Width;
                sc_gad[a + 10] = sc_arrow(right, x2, 1, 1);
                x2 -= left->Width;
                sc_gad[a + 8] = sc_arrow(left, x2, 0, 1);
            }
            if (HBARS_ON) sc_gad[a + 2] = sc_new(1, x, prop->TopEdge - 2, x2 - x, scrdata_sliderheight + 4);
            if (arrow_hidden(SCRGAD_BUFFERLEFT1)) continue;
            left = &screen_gadgets[SCRGAD_BUFFERLEFT1 + a];
            right = &screen_gadgets[SCRGAD_BUFFERRIGHT1 + a];
            sc_gad[a + 4] = sc_arrow(left, left->LeftEdge, 0, 0);
            sc_gad[a + 6] = sc_arrow(right, right->LeftEdge, 1, 0);
        }
        for (a = 0; a < 4 && !sc_gui->failed; a++) {
            if (!sc_gad[a]) continue;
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
    for (a = 0; a < SC_NUM; a++) {
        if (!sc_gad[a]) continue;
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

    if (!sc_gui || !sc_gui->win || !sc_gad[bar]) return;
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
        if (!sc_gad[a]) continue;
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

/* ON: ask the file system for a signal when the ReAction preferences are saved or used. Returns the signal mask. */
ULONG scrollers_watch(int on)
{
    if (on && !sc_notify && sc_signal < 0 && (sc_signal = AllocSignal(-1)) >= 0 &&
        (sc_notify = AllocVec(sizeof(struct NotifyRequest), MEMF_CLEAR | MEMF_PUBLIC))) {
        sc_notify->nr_Name = (UBYTE *)"ENV:Sys/reaction.prefs";
        sc_notify->nr_Flags = NRF_SEND_SIGNAL;
        sc_notify->nr_stuff.nr_Signal.nr_Task = FindTask(NULL);
        sc_notify->nr_stuff.nr_Signal.nr_SignalNum = sc_signal;
        if (!StartNotify(sc_notify)) {
            FreeVec(sc_notify);
            sc_notify = NULL;
        }
    }
    if (!on) {
        if (sc_notify) {
            EndNotify(sc_notify);
            FreeVec(sc_notify);
            sc_notify = NULL;
        }
        if (sc_signal >= 0) FreeSignal(sc_signal);
        sc_signal = -1;
    }
    return ((sc_signal >= 0) ? 1 << sc_signal : 0);
}

/*
 * Have the ReAction preferences changed? Then the main window gets new gadgets. SAVED = the file has been written:
 * IPrefs may still be busy reading it.
 */
void scrollers_prefs(int saved)
{
    char text[256];
    int a;

    if (!sc_gui || !Window || status_iconified || Window->FirstRequest) return;
    for (a = 0; ra_prefssum() == sc_prefs; a++) {
        if (!saved || a == 4) return;
        Delay(25);
    }
    strncpy(text, str_last_statustext, sizeof(text) - 1);
    text[sizeof(text) - 1] = 0;
    sc_prefs = ra_prefssum(); /* once only, whatever happens to the gadgets */
    relayout();
    dostatustext(text);
}
