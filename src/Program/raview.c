/*
 * raview.c - the ReAction window of the text viewer (view.c): scroller, status line and buttons.
 *
 * The text itself is still drawn by view.c, straight into the window: a space.gadget only keeps the place free. So the
 * viewer is as fast as with the classic window (scrolling moves the pixels, see view_doscroll()).
 *
 * Every viewer is a process of its own, and view.c wants the messages of an ordinary window: view_ra_getmsg() makes
 * them from the events of window.class. Mouse buttons, keys (with their qualifiers) and the moving scroller come
 * through a hook and wait in a small queue.
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the GNU General
 * Public License as published by the Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See COPYING / GPL-README.txt.
 */

#include "dopus.h"
#include <intuition/icclass.h>
#include "../ra/radlg.h"

#define RV_QUEUE  32
#define RV_ID(n)  ((n) + 1) /* GA_ID of gadget n of view.h: 0 is no good number for window.class */
#define RV_IDCMP  (IDCMP_MOUSEBUTTONS | IDCMP_RAWKEY | IDCMP_VANILLAKEY | IDCMP_IDCMPUPDATE | IDCMP_REFRESHWINDOW)

struct ViewRa {
    struct RaGui g;
    struct IBox box;
    Object *area, *scroller, *name, *lines, *percent;
    char nametext[108], linetext[2][80], percenttext[2][8]; /* two buffers: a gadget compares the pointers */
    int which, lastpercent;
    struct {
        ULONG class;
        USHORT code, qual, gadget;
    } queue[RV_QUEUE];
    int first, count;
    int damaged; /* draw the text again */
    ULONG seen;  /* the hook gets messages of these classes: do not take the events as well */
    int left, top, right, bottom; /* the place of the text */
};

/* Called for every message before window.class sees it. Must not use global data (see ra.h). */
static void rv_hook(struct RaGui *g, struct IntuiMessage *msg)
{
    struct ViewRa *v = (struct ViewRa *)g->user;
    ULONG class = msg->Class;
    int a;

    if (class == IDCMP_REFRESHWINDOW) {
        v->damaged = 1;
        return;
    }
    v->seen |= class;
    if (class == IDCMP_IDCMPUPDATE) class = IDCMP_MOUSEMOVE; /* only the scroller sends that */
    else if (class == IDCMP_MOUSEBUTTONS) {
        if (msg->Code == SELECTDOWN && (msg->MouseX < v->left || msg->MouseX > v->right || msg->MouseY < v->top ||
                                        msg->MouseY > v->bottom))
            return;
    }
    else if (class != IDCMP_RAWKEY && class != IDCMP_VANILLAKEY)
        return;
    if (class == IDCMP_MOUSEMOVE && v->count) { /* the last position is enough */
        a = (v->first + v->count - 1) % RV_QUEUE;
        if (v->queue[a].class == IDCMP_MOUSEMOVE) return;
    }
    if (v->count == RV_QUEUE) return;
    a = (v->first + v->count++) % RV_QUEUE;
    v->queue[a].class = class;
    v->queue[a].code = msg->Code;
    v->queue[a].qual = msg->Qualifier;
    v->queue[a].gadget = VIEW_SCROLLGADGET;
}

/*
 * Open the window NW (position, size, screen, with or without a border). Returns 0 if there is no ReAction or not
 * enough room: then view.c opens the classic one.
 */
int view_ra_open(struct ViewData *vdata, struct NewWindow *nw)
{
    struct ViewRa *v;
    struct RaGui *g;
    struct RastPort rp;
    struct IBox *area;
    Object *button[7], *root;
    char *names, *p, buf[80];
    int a, w;

    if (!(v = AllocVec(sizeof(struct ViewRa), MEMF_ANY | MEMF_CLEAR))) return (0);
    g = &v->g;
    if (!ra_begin(g, nw->Screen, RAF(RA_SPACE) | RAF(RA_SCROLLER))) goto fail;

    g->keymode = RA_NOKEY; /* the keys belong to the viewer */
    /* seven names, one line each, in the order of the numbers VIEW_PAGEUP... */
    if (!(names = ra_alloc(g, strlen(globstring[STR_RV_BUTTONS]) + 1))) goto fail;
    strcpy(names, globstring[STR_RV_BUTTONS]);
    for (a = 0; a < 7; a++) {
        for (p = names; *p && *p != '\n'; p++);
        if (*p) *p++ = 0;
        button[a] = ra_button(g, RV_ID(VIEW_PAGEUP + a), names);
        names = p;
    }

    v->area = ra_new(g, RA_SPACE, GA_ID, RV_ID(VIEW_GAD_COUNT), GA_ReadOnly, TRUE, SPACE_BevelStyle, BVS_FIELD,
                     SPACE_MinWidth, 100, SPACE_MinHeight, vdata->view_font->tf_YSize * 3, TAG_END);
    v->scroller = ra_new(g, RA_SCROLLER, GA_ID, RV_ID(VIEW_SCROLLGADGET), GA_RelVerify, TRUE, SCROLLER_Orientation,
                         SORIENT_VERT, SCROLLER_Arrows, TRUE, SCROLLER_Total, 1, SCROLLER_Visible, 1, SCROLLER_Top, 0,
                         ICA_TARGET, ICTARGET_IDCMP, TAG_END);
    v->name = ra_new(g, RA_BUTTON, GA_ReadOnly, TRUE, GA_Underscore, 0, BUTTON_BevelStyle, BVS_FIELD,
                     BUTTON_Justification, BCJ_LEFT, GA_Text, (ULONG)v->nametext, TAG_END);
    v->lines = ra_button(g, RV_ID(VIEW_JUMPTOLINE), v->linetext[0]);
    v->percent = ra_button(g, RV_ID(VIEW_JUMPTOPERCENT), v->percenttext[0]);

    InitRastPort(&rp);
    SetFont(&rp, g->dri->dri_Font);
    num_printf(buf, globstring[STR_RV_LINES], 100000, 100000, 100000);
    w = TextLength(&rp, buf, strlen(buf)) + 12;

    root = ra_new(g, RA_LAYOUT, VGROUP, LAYOUT_SpaceOuter, FALSE, LAYOUT_SpaceInner, TRUE, LAYOUT_DeferLayout, FALSE,
                  ADD(ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_SpaceInner, FALSE, ADD(v->area), ADD(v->scroller),
                             CHILD_WeightedWidth, 0, CHILD_MinWidth, 18, TAG_END)),
                  ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(v->name), CHILD_MinWidth, 60, ADD(v->lines), CHILD_WeightedWidth, 0,
                             CHILD_MinWidth, w, ADD(v->percent), CHILD_WeightedWidth, 0, CHILD_MinWidth,
                             TextLength(&rp, " 100 % ", 7) + 12, TAG_END)),
                  CHILD_WeightedHeight, 0,
                  ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(button[0]), ADD(button[1]), ADD(button[2]), ADD(button[3]),
                             ADD(button[4]), ADD(button[5]), ADD(button[6]), TAG_END)),
                  CHILD_WeightedHeight, 0, TAG_END);

    v->box.Left = nw->LeftEdge;
    v->box.Top = nw->TopEdge;
    v->box.Width = nw->Width;
    v->box.Height = nw->Height;
    g->box = &v->box;
    g->borderless = (nw->Flags & WFLG_BORDERLESS) ? 1 : 0;
    g->idcmp = RV_IDCMP;
    g->msghook = rv_hook;
    g->user = v;
    v->right = v->lastpercent = -1;
    if (!ra_open(g, globstring[STR_TEXT_VIEWER_TITLE], NULL, root)) goto fail;

    /* The inner box of the space gadget; without an answer the gadget itself less the usual frame. */
    if ((area = (struct IBox *)ra_get(v->area, SPACE_AreaBox)) && area->Width > 40) {
        v->left = area->Left;
        v->top = area->Top;
        v->right = area->Left + area->Width - 2; /* one pixel free: view_doscroll() moves one more than it needs */
        v->bottom = area->Top + area->Height - 1;
    }
    else {
        struct Gadget *gad = (struct Gadget *)v->area;

        v->left = gad->LeftEdge + 4;
        v->top = gad->TopEdge + 2;
        v->right = gad->LeftEdge + gad->Width - 6;
        v->bottom = gad->TopEdge + gad->Height - 3;
    }
    if (v->right - v->left < 40 || v->bottom - v->top < vdata->view_font->tf_YSize) goto fail;

    vdata->view_ra = v;
    vdata->view_window = g->win;
    vdata->view_screen = g->win->WScreen;
    vdata->view_rastport = g->win->RPort;
    vdata->view_display_left = v->left;
    vdata->view_display_top = v->top;
    vdata->view_display_right = v->right;
    vdata->view_display_bottom = v->bottom;
    vdata->view_status_bar_ypos = v->bottom + 3; /* view_displayall() clears down to this - 3 */
    return (1);

fail:
    ra_end(g);
    FreeVec(v);
    return (0);
}

/* Close it and free everything (not the screen). */
void view_ra_close(struct ViewData *vdata)
{
    struct ViewRa *v = vdata->view_ra;

    ra_end(&v->g);
    FreeVec(v);
    vdata->view_ra = NULL;
    vdata->view_window = NULL;
}

/* The next message as view_idcmp() (view.c) knows them, or 0. Does not wait. */
int view_ra_getmsg(struct ViewData *vdata, ULONG *class, USHORT *code, USHORT *qual, USHORT *gadgetid)
{
    struct ViewRa *v = vdata->view_ra;
    ULONG event;
    int c, last = 0;

    for (;;) {
        if (v->count) {
            *class = v->queue[v->first].class;
            *code = v->queue[v->first].code;
            *qual = v->queue[v->first].qual;
            *gadgetid = v->queue[v->first].gadget;
            v->first = (v->first + 1) % RV_QUEUE;
            --v->count;
            return (1);
        }
        if (last) {
            if (!v->damaged) return (0);
            v->damaged = 0; /* window.class has drawn its gadgets: now the text */
            *class = IDCMP_REFRESHWINDOW;
            return (1);
        }
        event = ra_poll(&v->g, &c);
        *code = *qual = 0;
        switch (event & WMHI_CLASSMASK) {
            case WMHI_CLOSEWINDOW: *class = IDCMP_CLOSEWINDOW; return (1);
            case WMHI_GADGETUP:
                *gadgetid = (event & WMHI_GADGETMASK) - RV_ID(0);
                if (*gadgetid >= VIEW_GAD_COUNT) break;
                *class = IDCMP_GADGETUP;
                return (1);
            case WMHI_VANILLAKEY: /* (the classes of AROS do not call the hook for keys) */
            case WMHI_RAWKEY:
                *class = ((event & WMHI_CLASSMASK) == WMHI_RAWKEY) ? IDCMP_RAWKEY : IDCMP_VANILLAKEY;
                if (v->seen & *class) break;
                *code = event & WMHI_KEYMASK;
                return (1);
        }
        if (event == WMHI_LASTMSG) last = 1;
    }
}

/* Show the position in the text. */
void view_ra_status(struct ViewData *vdata, int percent)
{
    struct ViewRa *v = vdata->view_ra;
    int a, end = vdata->view_text_offset + vdata->view_lines_per_screen;

    if (end > vdata->view_line_count) end = vdata->view_line_count;
    v->which ^= 1;
    num_printf(v->linetext[v->which], globstring[STR_RV_LINES], vdata->view_text_offset + (vdata->view_line_count ? 1 : 0), end,
             vdata->view_line_count);
    ra_set(&v->g, v->lines, GA_Text, (ULONG)v->linetext[v->which], TAG_END);
    if (percent != v->lastpercent) {
        lsprintf(v->percenttext[v->which], "%ld %%", v->lastpercent = percent);
        ra_set(&v->g, v->percent, GA_Text, (ULONG)v->percenttext[v->which], TAG_END);
    }
    a = (vdata->view_line_count >> 15) + 1; /* (as view_fix_scroll_gadget()) */
    ra_set(&v->g, v->scroller, SCROLLER_Total, vdata->view_line_count / a, SCROLLER_Visible,
           vdata->view_lines_per_screen / a, SCROLLER_Top, vdata->view_text_offset / a, TAG_END);
}

/* Show TEXT (file name, "Reading file...") at the left of the status line. */
void view_ra_name(struct ViewData *vdata, char *text)
{
    struct ViewRa *v = vdata->view_ra;
    struct TextExtent ext;
    struct RastPort rp;
    int len = strlen(text), max = ((struct Gadget *)v->name)->Width - 12;

    if (len > sizeof(v->nametext) - 1) len = sizeof(v->nametext) - 1;
    InitRastPort(&rp);
    SetFont(&rp, v->g.dri->dri_Font);
    if (max > 8) len = TextFit(&rp, text, len, &ext, NULL, 1, max, 0x7fff);
    ra_set(&v->g, v->name, GA_Text, (ULONG)"", TAG_END);
    CopyMem(text, v->nametext, len);
    v->nametext[len] = 0;
    ra_set(&v->g, v->name, GA_Text, (ULONG)v->nametext, TAG_END);
}

/* The first line according to the scroller. */
int view_ra_top(struct ViewData *vdata)
{
    return (ra_get(vdata->view_ra->scroller, SCROLLER_Top));
}
