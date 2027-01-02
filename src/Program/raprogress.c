/*
 * raprogress.c - ReAction progress window.
 *
 * The classic progress window belongs to the hotkey task (tasks.c). ReAction needs a process (its classes may use
 * DOS) and more stack than that task has, so this window has a small process of its own. It is started with the
 * first PROGRESS_OPEN and understands the same PROGRESS_ messages; dotaskmsg() (main20.c) sends them here when
 * ra_progressport() returns a port, otherwise to the hotkey task as before.
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the GNU General
 * Public License as published by the Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See COPYING / GPL-README.txt.
 */

#include "dopus.h"
#include <dos/dostags.h>
#include "../ra/ra.h"
#include "radialogs.h"

#define ID_ABORT    1
#define GAUGE_MAX   1000
#define BARS        3 /* all entries, the present file, the whole job in bytes */
#define PROGRESS_STACK 16384

static struct MsgPort *rp_port;   /* the process's message port, NULL = not running */
static struct Task *rp_parent;    /* waits for the start of the process */
static int rp_unusable;           /* no ReAction on this system: do not try again */
static int rp_extra;              /* files inside drawers (PROGRESS_INCREASE), on top of the number of the entry */

struct RaBar {
    Object *gad;
    int curr, max, incignore;
    char text[2][80]; /* the gauge compares pointers, so a new text needs the other buffer */
    int which;
};

/* Current value in 0..GAUGE_MAX, without an overflow for large numbers. */
static int rp_level(int curr, int max)
{
    if (max < 1 || curr < 0) return (0);
    if (curr >= max) return (GAUGE_MAX);
    return ((max > 1000000) ? curr / (max / GAUGE_MAX) : curr * GAUGE_MAX / max);
}

/* Show the values of BAR and the text for them (see progresstext() in tasks.c for the meaning of VALUE). */
static void rp_show(struct RaGui *g, struct RaBar *bar, int value, int total, char *text, int file)
{
    char *buf;

    if (!bar->gad) return;
    buf = bar->text[bar->which];
    if (value == -1) {
        if (file && !text) return;
        text = globstring[total ? STR_ABORTED : STR_COMPLETED];
    }
    if (text || !file) {
        buf = bar->text[bar->which ^= 1];
        if (text) {
            LStrnCpy(buf, text, 79);
            buf[79] = 0;
        }
        else
            num_printf(buf, globstring[STR_REMAINING], value, total);
    }
    ra_set(g, bar->gad, FUELGAUGE_Level, rp_level(bar->curr, bar->max), GA_Text, (ULONG)buf, TAG_END);
}

static Object *rp_gauge(struct RaGui *g, struct RaBar *bar)
{
    return (bar->gad = ra_new(g, RA_FUELGAUGE, FUELGAUGE_Min, 0, FUELGAUGE_Max, GAUGE_MAX, FUELGAUGE_Level, 0,
                              FUELGAUGE_Percent, FALSE, FUELGAUGE_Ticks, 0, FUELGAUGE_ShortTicks, FALSE,
                              FUELGAUGE_TickSize, 0, FUELGAUGE_Justification, FGJ_CENTER, GA_Text,
                              (ULONG)bar->text[0], TAG_END));
}

/*
 * Open the window. FLAG: 1 = second bar for the current file, 0x40 = third bar for the whole job in bytes, 0x80 = ignore
 * PROGRESS_INCREASE.
 */
static int rp_open(struct RaGui *g, struct RaBar *bar, char *title, int value, int total, int flag)
{
    static char titlebuf[128]; /* the window keeps the pointer, the sender's buffer may change */
    char *buttons[1] = { globstring[STR_ABORT] };
    Object *root, *bars;
    int width, a, n;
    struct TagItem tags[BARS * 2 + 2];
    static const char order[BARS] = { 1, 0, 2 }; /* from top to bottom */

    memset(bar, 0, sizeof(struct RaBar) * BARS);
    rp_extra = 0;
    if (!Window || !ra_begin(g, Window->WScreen, RAF(RA_FUELGAUGE))) return (0);

    LStrnCpy(titlebuf, title ? title : "Directory Opus", 127);
    titlebuf[127] = 0;
    bar[0].curr = value;
    bar[0].max = total;
    bar[0].incignore = bar[1].incignore = (flag & 0x80) ? 1 : 0;

    rp_gauge(g, &bar[0]);
    if (flag & ~(0x80 | 0x40)) rp_gauge(g, &bar[1]);
    if (flag & 0x40) rp_gauge(g, &bar[2]);
    width = g->dri->dri_Font->tf_XSize * 44;
    if (width > g->screen->Width - 60) width = g->screen->Width - 60;

    /* above: the current file, below: all entries, and the whole job in bytes */
    tags[0].ti_Tag = LAYOUT_Orientation;
    tags[0].ti_Data = LAYOUT_ORIENT_VERT;
    for (a = 0, n = 1; a < BARS; a++) {
        if (!bar[(int)order[a]].gad) continue;
        tags[n].ti_Tag = LAYOUT_AddChild;
        tags[n++].ti_Data = (ULONG)bar[(int)order[a]].gad;
        tags[n].ti_Tag = CHILD_MinHeight;
        tags[n++].ti_Data = g->dri->dri_Font->tf_YSize + 6;
    }
    tags[n].ti_Tag = TAG_END;
    bars = ra_newa(g, RA_LAYOUT, tags);
    root = ra_new(g, RA_LAYOUT, LAYOUT_Orientation, LAYOUT_ORIENT_VERT, LAYOUT_SpaceOuter, TRUE, LAYOUT_DeferLayout,
                  TRUE, LAYOUT_AddChild, (ULONG)bars, CHILD_MinWidth, width, LAYOUT_AddChild,
                  (ULONG)ra_buttonrow(g, ID_ABORT, buttons, 1), CHILD_WeightedHeight, 0, TAG_END);
    if (!ra_open(g, titlebuf, Window, root)) return (0);

    rp_show(g, &bar[0], value, total, NULL, 0);
    return (1);
}

/* The process. */
static void __saveds rp_process(void)
{
    struct RaGui *g;
    struct RaBar *bar;
    struct MsgPort *port;
    struct dopustaskmsg *msg, *quitmsg = NULL;
    ULONG event, wait;
    int code, isopen = 0, id;

    port = CreateMsgPort();
    g = AllocVec(sizeof(struct RaGui) + sizeof(struct RaBar) * BARS, MEMF_ANY | MEMF_CLEAR);
    bar = (struct RaBar *)(g + 1);

    /* Try ReAction now, so that the main program knows whether it can use this process. */
    if (port && g && !ra_begin(g, Window->WScreen, RAF(RA_FUELGAUGE))) {
        ra_end(g);
        DeleteMsgPort(port);
        port = NULL;
    }
    else if (port && g)
        ra_end(g);

    if (!port || !g) {
        if (port) DeleteMsgPort(port);
        FreeVec(g);
        Forbid(); /* until this process is gone */
        rp_unusable = 1;
        Signal(rp_parent, SIGF_SINGLE);
        return;
    }
    rp_port = port;
    Signal(rp_parent, SIGF_SINGLE);

    while (!quitmsg) {
        wait = 1L << port->mp_SigBit;
        if (isopen) wait |= g->sigmask;
        Wait(wait);

        if (isopen) {
            while ((event = ra_poll(g, &code)) != WMHI_LASTMSG) {
                if ((event & WMHI_CLASSMASK) == WMHI_CLOSEWINDOW || event == (WMHI_GADGETUP | ID_ABORT) ||
                    ((event & WMHI_CLASSMASK) == WMHI_VANILLAKEY && (event & WMHI_KEYMASK) == 27)) {
                    status_haveaborted = status_rexxabort = 1;
                    Signal((struct Task *)main_proc, INPUTSIG_ABORT);
                }
            }
        }

        while (!quitmsg && (msg = (struct dopustaskmsg *)GetMsg(port))) {
            id = (msg->flag > 0 && msg->flag < BARS) ? msg->flag : 0; /* (not for PROGRESS_OPEN) */
            switch (msg->command) {
                case PROGRESS_OPEN:
                    if (!isopen && !(isopen = rp_open(g, bar, msg->data, msg->value, msg->total, msg->flag)))
                        ra_end(g);
                    break;

                case PROGRESS_UPDATE:
                    if (!isopen) break;
                    if (msg->value > -1) {
                        bar[id].curr = msg->value;
                        bar[id].max = msg->total;
                        if (id == 0 && rp_extra) {
                            bar[0].curr += rp_extra;
                            if (bar[0].curr > bar[0].max) bar[0].curr = bar[0].max;
                            msg->value = bar[0].curr;
                        }
                    }
                    else if (msg->value == -1 && id == 0 && !msg->total) /* completed: always a full bar */
                        bar[0].curr = bar[0].max;
                    rp_show(g, &bar[id], msg->value, msg->total, msg->data, id);
                    break;

                case PROGRESS_INCREASE:
                    if (!isopen || bar[id].incignore) break;
                    if (id == 0) rp_extra += msg->value;
                    bar[id].curr += msg->value;
                    if (bar[id].curr > bar[id].max) bar[id].curr = bar[id].max;
                    rp_show(g, &bar[id], bar[id].curr, bar[id].max, NULL, id);
                    break;

                case PROGRESS_CLOSE:
                    if (isopen) ra_end(g);
                    isopen = 0;
                    break;

                case TASK_QUIT: quitmsg = msg; break;
            }
            if (!quitmsg) ReplyMsg((struct Message *)msg);
        }
    }

    if (isopen) ra_end(g);
    FreeVec(g);
    rp_port = NULL;
    DeleteMsgPort(port);
    Forbid(); /* the main program may only go on (and be unloaded) when this process is gone */
    ReplyMsg((struct Message *)quitmsg);
}

/* Port of the ReAction progress process for COMMAND, or NULL: use the hotkey task. Starts the process if needed. */
struct MsgPort *ra_progressport(int command)
{
    if (command < PROGRESS_OPEN || command > PROGRESS_INCREASE) return (NULL);
    if (!rp_port && !rp_unusable && command == PROGRESS_OPEN && Window) {
        rp_parent = FindTask(NULL);
        SetSignal(0, SIGF_SINGLE);
        if (CreateNewProcTags(NP_Entry, (ULONG)rp_process, NP_Name, (ULONG) "dopus_progress", NP_StackSize,
                              PROGRESS_STACK, NP_Priority, config->priority + 1, TAG_END))
            Wait(SIGF_SINGLE);
    }
    return (rp_port);
}

/* End the process (before the program quits). */
void ra_progressquit(void)
{
    if (rp_port) dotaskmsg(rp_port, TASK_QUIT, 0, 0, NULL, 0);
}
