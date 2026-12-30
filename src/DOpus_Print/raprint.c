/*
 * raprint.c - ReAction versions of DOpus_Print's requesters: Print and PrintDir. do_print() and do_printdir() call
 * them before they open the classic requesters. Printing itself is unchanged (doprint.c, printdir.c); it shows its
 * status in an Intuition requester inside our window.
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the GNU General
 * Public License as published by the Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See COPYING / GPL-README.txt.
 */

#include "print.h"
#include "../ra/radlg.h"

void get_print_default(PrintData *printdata);
void printdirectory(struct RequesterBase *reqbase, char *portname, int flags, char *output, int wind);
void save_printdir_env(int flags, int printer, char *filename);
void read_printdir_env(int *flags, int *printer, char *filename);

static Object *file_button(struct RaGui *g, int id)
{
    return (ra_new(g, RA_BUTTON, GA_ID, id, GA_RelVerify, TRUE, GA_TabCycle, TRUE, BUTTON_AutoButton, BAG_POPFILE,
                   TAG_END));
}

/* Choose a file for string gadget GAD (SAVE = 1: to write to). Returns 0 = cancelled. */
static int choose_file(struct RaGui *g, Object *gad, int save)
{
    struct DOpusFileReq filereq;
    char path[256], dirbuf[256], filebuf[FILEBUF_SIZE], *ptr;
    int ok;

    ra_getstring(gad, path, 256);
    memset(&filereq, 0, sizeof(filereq));
    filereq.title = string_table[STR_SELECT_FILE];
    filereq.dirbuf = dirbuf;
    filereq.filebuf = filebuf;
    filereq.window = g->win;
    filereq.x = -2;
    filereq.y = -2;
    filereq.lines = 15;
    filereq.flags = save ? DFRF_SAVE : 0;

    strcpy(dirbuf, path);
    ptr = BaseName(dirbuf);
    LStrnCpy(filebuf, ptr, FILEBUF_SIZE - 1);
    filebuf[FILEBUF_SIZE - 1] = 0;
    *ptr = 0;

    ra_busy(g, 1);
    ok = (FileRequest(&filereq) && filebuf[0]);
    ra_busy(g, 0);
    if (!ok) return (0);

    TackOn(dirbuf, filebuf, 256);
    ra_set(g, gad, STRINGA_TextVal, (ULONG)dirbuf, TAG_END);
    return (1);
}

/* The window of DirectoryOpus, if there is one. */
static struct RaGui *print_begin(struct VisInfo *vis, struct RequesterBase *reqbase, struct Window **ref, ULONG classes)
{
    memset(reqbase, 0, sizeof(*reqbase));
    fill_out_req(reqbase, vis);
    *ref = (reqbase->rb_flags & RBF_WINDOWCENTER) ? reqbase->rb_window : NULL;
    return (ra_dialogon(*ref, reqbase->rb_screen, classes));
}

/* Header (WHICH = 0) or footer (1) between the gadgets and PRINTDATA. */
static void read_headfoot(HeaderFooter *hf, Object *title, Object **check, Object *style)
{
    int a;

    ra_getstring(title, hf->headfoot_title, 40);
    hf->headfoot_flags = 0;
    for (a = 0; a < 3; a++)
        if (ra_get(check[a], GA_Selected)) hf->headfoot_flags |= 1 << a; /* HEADFOOTFLAG_TITLE, _DATE, _PAGE */
    hf->text_style = ra_get(style, CHOOSER_Selected);
}

/* The Print requester. Returns 0 if ReAction cannot be used. Arguments: see do_print(). */
int ra_print(struct VisInfo *vis, char *portname, struct DOpusArgsList *argslist, int argc, char *argv[])
{
    enum { RID_PRINT = 1, RID_EXIT, RID_FILE, RID_FILEREQ, RID_WHICH, RID_OUTPUT, RID_OUTFILE, RID_OUTREQ, RID_OTHER };
    char *buttons[2] = { string_table[STR_PRINT], string_table[STR_EXIT] };
    char *pitches[4], *qualities[3], *styles[7], *which[3], *outputs[3];
    char filename[256];
    struct RequesterBase reqbase;
    struct Window *ref;
    struct MsgPort *appport = NULL;
    struct AppWindow *appwindow = NULL;
    struct AppMessage *appmsg;
    struct Requester busyreq;
    PrintData *pd;
    struct RaGui *g;
    Object *file, *filebut, *margin[4], *tab, *pitch, *quality, *eject, *head, *title, *check[3], *style, *output,
        *outfile, *outbut, *page, *headbox, *outbox, *root;
    int a, id, code, event, hf = 0, done = 0;

    for (a = 0; a < 3; a++) pitches[a] = string_table[STR_PICA + a];
    for (a = 0; a < 6; a++) styles[a] = string_table[STR_NORMAL + a];
    for (a = 0; a < 2; a++) {
        qualities[a] = string_table[STR_DRAFT + a];
        which[a] = string_table[STR_HEADER + a];
    }
    outputs[0] = string_table[STR_PRINTER];
    outputs[1] = string_table[STR_TOFILE];
    pitches[3] = qualities[2] = styles[6] = which[2] = outputs[2] = NULL;

    if (!(g = print_begin(vis, &reqbase, &ref, RAF(RA_STRING) | RAF(RA_CHECKBOX) | RAF(RA_CHOOSER))))
        return (0);
    if (!(pd = AllocMem(sizeof(PrintData), MEMF_CLEAR))) {
        ra_enddialog(g);
        return (0);
    }
    get_print_default(pd);
    get_print_env(pd);
    if (pd->top_margin < 1) pd->top_margin = 1;
    if (pd->left_margin < 1) pd->left_margin = 1;
    if (pd->tab_size < 1 || pd->tab_size > 10) pd->tab_size = 8;

    filename[0] = 0;
    if (!portname && argc > 0) {
        LStrnCpy(filename, argv[0], 255);
        filename[255] = 0;
    }

    file = ra_string(g, RID_FILE, filename, 256, 34);
    filebut = file_button(g, RID_FILEREQ);
    margin[0] = ra_number(g, RID_OTHER, pd->top_margin, 999);
    margin[1] = ra_number(g, RID_OTHER, pd->bottom_margin, 999);
    margin[2] = ra_number(g, RID_OTHER, pd->left_margin, 999);
    margin[3] = ra_number(g, RID_OTHER, pd->right_margin, 999);
    tab = ra_number(g, RID_OTHER, pd->tab_size, 10);
    pitch = ra_chooser(g, RID_OTHER, pitches, pd->print_pitch);
    quality = ra_chooser(g, RID_OTHER, qualities, pd->text_quality);
    eject = ra_check(g, RID_OTHER, string_table[STR_EJECT], pd->print_flags & PRINTFLAG_EJECT);

    head = ra_chooser(g, RID_WHICH, which, 0);
    title = ra_string(g, RID_OTHER, pd->headfoot[0].headfoot_title, 40, 24);
    for (a = 0; a < 3; a++)
        check[a] = ra_check(g, RID_OTHER, string_table[STR_TITLE + a], pd->headfoot[0].headfoot_flags & (1 << a));
    style = ra_chooser(g, RID_OTHER, styles, pd->headfoot[0].text_style);

    output = ra_chooser(g, RID_OUTPUT, outputs, (pd->print_flags & PRINTFLAG_FILE) ? 1 : 0);
    outfile = ra_string(g, RID_OUTFILE, pd->output_file, 256, 24);
    outbut = file_button(g, RID_OUTREQ);

#define LABEL(n)      CHILD_Label, (ULONG)ra_label(g, string_table[n])
#define FIXED         CHILD_WeightedHeight, 0
#define WITHBUTTON(s, b) ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(s), ADD(b), CHILD_WeightedWidth, 0, TAG_END))
    page = ra_new(g, RA_LAYOUT, HGROUP, FRAME,
                  ADD(ra_new(g, RA_LAYOUT, VGROUP, ADD(margin[0]), LABEL(STR_TOP_MARGIN), ADD(margin[1]),
                             LABEL(STR_BOTTOM_MARGIN), ADD(margin[2]), LABEL(STR_LEFT_MARGIN), ADD(margin[3]),
                             LABEL(STR_RIGHT_MARGIN), TAG_END)),
                  ADD(ra_new(g, RA_LAYOUT, VGROUP, ADD(tab), LABEL(STR_TAB_SIZE), ADD(pitch), LABEL(STR_PRINT_PITCH),
                             ADD(quality), LABEL(STR_QUALITY), ADD(eject), TAG_END)),
                  TAG_END);
    headbox = ra_new(g, RA_LAYOUT, VGROUP, FRAME,
                     ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(head), ADD(style), LABEL(STR_TEXT_STYLE), TAG_END)),
                     ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(check[0]), CHILD_WeightedWidth, 0, ADD(title), TAG_END)),
                     ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(check[1]), ADD(check[2]), TAG_END)), TAG_END);
    outbox = ra_new(g, RA_LAYOUT, HGROUP, FRAME,
                    ADD(output), CHILD_WeightedWidth, 20, LABEL(STR_OUTPUT_TO), WITHBUTTON(outfile, outbut), TAG_END);
    root = ra_new(g, RA_LAYOUT, ROOT,
                  ADD(ra_new(g, RA_LAYOUT, VGROUP, WITHBUTTON(file, filebut), LABEL(STR_FILE), TAG_END)), FIXED,
                  ADD(page), ADD(headbox), ADD(outbox), FIXED, ADD(ra_buttonrow(g, RID_PRINT, buttons, 2)), FIXED,
                  TAG_END);

    g->idcmp = IDCMP_MOUSEBUTTONS;
    if (!(reqbase.rb_window = ra_open(g, string_table[STR_PRINTWIN], ref, root))) {
        FreeMem(pd, sizeof(PrintData));
        ra_enddialog(g);
        return (0);
    }

    if (portname) { /* DirectoryOpus tells us the files, one after the other */
        argslist->file_data = filename;
        dopus_message(DOPUSMSG_GETNEXTFILE, (APTR)argslist, portname);
        ra_set(g, file, STRINGA_TextVal, (ULONG)filename, GA_Disabled, TRUE, TAG_END);
        ra_set(g, filebut, GA_Disabled, TRUE, TAG_END);
    }
    else if (WorkbenchBase && (appport = LCreatePort(NULL, 0))) {
        if ((appwindow = AddAppWindowA(0, 0, g->win, appport, NULL))) g->extrasig = 1L << appport->mp_SigBit;
    }

    while (!done) {
        event = ra_event(g, &id, &code);

        while (appport && (appmsg = (struct AppMessage *)GetMsg(appport))) {
            char buf[256];

            buf[0] = 0;
            if (appmsg->am_Type == AMTYPE_APPWINDOW && appmsg->am_NumArgs > 0 && appmsg->am_ArgList[0].wa_Lock) {
                PathName(appmsg->am_ArgList[0].wa_Lock, buf, 256);
                TackOn(buf, appmsg->am_ArgList[0].wa_Name, 256);
            }
            if (buf[0] && CheckExist(buf, NULL) < 0)
                ra_set(g, file, STRINGA_TextVal, (ULONG)buf, TAG_END);
            else
                DisplayBeep(NULL);
            ReplyMsg((struct Message *)appmsg);
        }

        if (event == EV_CANCEL) done = 1;
        if (event == EV_OKAY) {
            event = EV_GADGET;
            id = RID_PRINT;
        }
        if (event != EV_GADGET) continue;

        switch (id) {
            case RID_EXIT: done = 1; break;

            case RID_WHICH: /* header <-> footer */
                a = ra_get(head, CHOOSER_Selected) ? 1 : 0;
                if (a == hf) break;
                read_headfoot(&pd->headfoot[hf], title, check, style);
                hf = a;
                ra_set(g, title, STRINGA_TextVal, (ULONG)pd->headfoot[hf].headfoot_title, TAG_END);
                for (a = 0; a < 3; a++)
                    ra_set(g, check[a], GA_Selected, (pd->headfoot[hf].headfoot_flags & (1 << a)) ? TRUE : FALSE, TAG_END);
                ra_choose(g, style, pd->headfoot[hf].text_style);
                break;

            case RID_FILEREQ: choose_file(g, file, 0); break;

            case RID_OUTREQ:
                if (!choose_file(g, outfile, 1)) break;
            case RID_OUTFILE: ra_choose(g, output, 1); break;

            case RID_PRINT:
                read_headfoot(&pd->headfoot[hf], title, check, style);
                pd->top_margin = ra_getnumber(margin[0], 1, 999);
                pd->bottom_margin = ra_getnumber(margin[1], 1, 999);
                pd->left_margin = ra_getnumber(margin[2], 1, 999);
                pd->right_margin = ra_getnumber(margin[3], 1, 999);
                if (pd->bottom_margin < pd->top_margin + 5 || pd->right_margin <= pd->left_margin) {
                    /* no room for text: correct it and let the user look at it */
                    if (pd->bottom_margin < pd->top_margin + 5) pd->bottom_margin = pd->top_margin + 5;
                    if (pd->right_margin <= pd->left_margin) pd->right_margin = pd->left_margin + 1;
                    ra_setnumber(g, margin[1], pd->bottom_margin);
                    ra_setnumber(g, margin[3], pd->right_margin);
                    DisplayBeep(NULL);
                    break;
                }
                if (!portname) ra_getstring(file, filename, 256);
                /* fall through: the rest of the settings */
            default:
                pd->tab_size = ra_getnumber(tab, 1, 10);
                pd->print_pitch = ra_get(pitch, CHOOSER_Selected);
                pd->text_quality = ra_get(quality, CHOOSER_Selected);
                pd->print_flags = (ra_get(eject, GA_Selected) ? PRINTFLAG_EJECT : 0) |
                                  (ra_get(output, CHOOSER_Selected) ? PRINTFLAG_FILE : 0);
                ra_getstring(outfile, pd->output_file, 256);
                if (id != RID_PRINT) break;

                SetBusyPointer(g->win);
                while (filename[0]) {
                    InitRequester(&busyreq);
                    busyreq.Width = g->win->RPort->Font->tf_XSize * 22;
                    busyreq.Height = g->win->RPort->Font->tf_YSize * 7;
                    busyreq.LeftEdge = (g->win->Width - busyreq.Width) / 2;
                    busyreq.TopEdge = (g->win->Height - busyreq.Height) / 2;
                    busyreq.Flags = NOISYREQ;
                    busyreq.BackFill = reqbase.rb_bg;

                    if (!printfile(&reqbase, filename, pd, &busyreq) || !portname) break;
                    dopus_message(DOPUSMSG_UNSELECTFILE, (APTR)argslist, portname);
                    dopus_message(DOPUSMSG_GETNEXTFILE, (APTR)argslist, portname);
                    ra_set(g, file, STRINGA_TextVal, (ULONG)filename, TAG_END);
                }
                ClearPointer(g->win);
                if (portname) done = 1;
                break;
        }
    }

    if (appwindow) RemoveAppWindow(appwindow);
    if (appport) {
        while ((appmsg = (struct AppMessage *)GetMsg(appport))) ReplyMsg((struct Message *)appmsg);
        LDeletePort(appport);
    }
    read_headfoot(&pd->headfoot[hf], title, check, style);
    pd->top_margin = ra_getnumber(margin[0], 1, 999);
    pd->bottom_margin = ra_getnumber(margin[1], 1, 999);
    pd->left_margin = ra_getnumber(margin[2], 1, 999);
    pd->right_margin = ra_getnumber(margin[3], 1, 999);
    pd->tab_size = ra_getnumber(tab, 1, 10);
    pd->print_flags = (ra_get(eject, GA_Selected) ? PRINTFLAG_EJECT : 0) |
                      (ra_get(output, CHOOSER_Selected) ? PRINTFLAG_FILE : 0);
    ra_getstring(outfile, pd->output_file, 256);
    ra_enddialog(g);
    set_print_env(pd);
    FreeMem(pd, sizeof(PrintData));
    return (1);
}

/* The PrintDir requester. Returns 0 if ReAction cannot be used. */
int ra_printdir(struct VisInfo *vis, char *portname, int wind)
{
    enum { RID_PRINT = 1, RID_EXIT, RID_OUTPUT, RID_OUTFILE, RID_OUTREQ, RID_FLAG };
    static const short names[5] = { STR_SIZE, STR_DATE, STR_PROTECTION, STR_COMMENT, STR_FILETYPE }; /* PD_ bits */
    char *buttons[2] = { string_table[STR_PRINT], string_table[STR_EXIT] };
    char *outputs[3] = { string_table[STR_PRINTER], string_table[STR_FILE], NULL };
    char filename[257];
    struct RequesterBase reqbase;
    struct Window *ref;
    struct Requester busyreq;
    struct RaGui *g;
    Object *check[5], *output, *outfile, *outbut, *flagbox, *outbox, *root;
    int a, id, code, event, flags = 7, printer = 1, done = 0;

    if (!(g = print_begin(vis, &reqbase, &ref, RAF(RA_STRING) | RAF(RA_CHECKBOX) | RAF(RA_CHOOSER)))) return (0);

    memset(filename, 0, sizeof(filename));
    read_printdir_env(&flags, &printer, filename);

    for (a = 0; a < 5; a++) check[a] = ra_check(g, RID_FLAG, string_table[names[a]], flags & (1 << a));
    output = ra_chooser(g, RID_OUTPUT, outputs, printer ? 0 : 1);
    outfile = ra_string(g, RID_OUTFILE, filename, 256, 26);
    outbut = file_button(g, RID_OUTREQ);

    flagbox = ra_new(g, RA_LAYOUT, HGROUP, FRAME,
                     ADD(ra_new(g, RA_LAYOUT, VGROUP, ADD(check[0]), ADD(check[1]), ADD(check[4]), TAG_END)),
                     ADD(ra_new(g, RA_LAYOUT, VGROUP, ADD(check[2]), ADD(check[3]), TAG_END)), TAG_END);
    outbox = ra_new(g, RA_LAYOUT, HGROUP, FRAME, ADD(output), CHILD_WeightedWidth, 20, LABEL(STR_OUTPUT_TO),
                    WITHBUTTON(outfile, outbut), TAG_END);
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(flagbox), ADD(outbox), FIXED, ADD(ra_buttonrow(g, RID_PRINT, buttons, 2)),
                  FIXED, TAG_END);

    g->idcmp = IDCMP_MOUSEBUTTONS;
    if (!(reqbase.rb_window = ra_open(g, string_table[STR_PRINTDIR], ref, root))) {
        ra_enddialog(g);
        return (0);
    }

    while (!done) {
        event = ra_event(g, &id, &code);
        if (event == EV_CANCEL) done = 1;
        if (event == EV_OKAY) {
            event = EV_GADGET;
            id = RID_PRINT;
        }
        if (event != EV_GADGET) continue;

        switch (id) {
            case RID_OUTREQ:
                if (!choose_file(g, outfile, 1)) break;
            case RID_OUTFILE: ra_choose(g, output, 1); break;
            case RID_PRINT: done = 2; break;
            case RID_EXIT: done = 1; break;
        }
    }

    for (a = 0, flags = 0; a < 5; a++)
        if (ra_get(check[a], GA_Selected)) flags |= 1 << a;
    printer = ra_get(output, CHOOSER_Selected) ? 0 : 1;
    ra_getstring(outfile, filename, 256);

    if (done == 2) {
        InitRequester(&busyreq);
        busyreq.Flags = NOISYREQ;
        Request(&busyreq, g->win);
        SetBusyPointer(g->win);
        printdirectory(&reqbase, portname, flags, printer ? "PRT:" : filename, wind);
        EndRequest(&busyreq, g->win);
    }
    save_printdir_env(flags, printer, filename);
    ra_enddialog(g);
    return (1);
}
