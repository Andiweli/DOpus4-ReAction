/*
 * radisk.c - ReAction versions of DOpus_Disk's requesters: DiskCopy, Format and Install.
 *
 * They only replace the window and its event loop. The work is done by the functions of diskcopy.c, format.c and
 * install.c, which show their messages with border_text() (here: ra_showinfo()) and look for "abort" in the
 * messages of req.rb_window. Each function returns 0 if ReAction cannot be used; then the classic requester opens.
 * Unlike there, the Return key does not start anything: these operations erase disks.
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the GNU General
 * Public License as published by the Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See COPYING / GPL-README.txt.
 */

#include "diskop.h"
#include "../ra/radlg.h"

static struct RaGui *info_gui; /* the open requester */
static Object *info_gad;       /* its line for messages */
static char info_text[2][100];
static int info_num;

/* border_text() for the ReAction window. Returns 0 if there is none. */
int ra_showinfo(char *text)
{
    if (!info_gui) return (0);
    info_num ^= 1; /* the gadget does not copy its text: leave the one on display alone */
    LStrnCpy(info_text[info_num], text ? text : "", 99);
    info_text[info_num][99] = 0;
    ra_set(info_gui, info_gad, GA_Text, (ULONG)info_text[info_num], TAG_END);
    return (1);
}

static struct RaGui *disk_begin(ULONG classes)
{
    return (ra_dialogon((req.rb_flags & RBF_WINDOWCENTER) ? req.rb_window : NULL, req.rb_screen, classes));
}

/* Open the window; from now on it is the requester of the functions that do the work. */
static int disk_open(struct RaGui *g, int title, Object *root, Object *info)
{
    struct Window *window;

    g->idcmp = IDCMP_DISKINSERTED | IDCMP_DISKREMOVED | IDCMP_MOUSEBUTTONS;
    g->freeheight = 1;
    if (!(window = ra_open(g, string_table[title], (req.rb_flags & RBF_WINDOWCENTER) ? req.rb_window : NULL, root))) {
        ra_enddialog(g);
        return (0);
    }
    req.rb_window = window;
    info_gui = g;
    info_gad = info;
    return (1);
}

static void disk_close(struct RaGui *g)
{
    info_gui = NULL;
    ra_enddialog(g);
}

/* The number of the chosen line, OLD if there is none. */
static int disk_selected(Object *list, char **items, int old)
{
    int a, sel = ra_get(list, LISTBROWSER_Selected);

    for (a = 0; items[a]; a++)
        if (a == sel) return (a);
    return (old);
}

static int find_item(char **items, char *name)
{
    int a;

    for (a = 0; items[a]; a++)
        if (LStrCmpI(name, items[a]) == 0) return (a);
    return (-1);
}

#define LISTSIZE(g, chars) \
    CHILD_MinWidth, (g)->dri->dri_Font->tf_XSize * (chars), CHILD_MinHeight, (g)->dri->dri_Font->tf_YSize * 8

int ra_diskcopy(char *portname, int argc, char *argv[])
{
    enum { RID_COPY = 1, RID_CHECK, RID_EXIT, RID_SRC, RID_DST, RID_VERIFY, RID_BUMP };
    char *buttons[3] = { string_table[STR_DISKCOPY_DISKCOPY], string_table[STR_DISKCOPY_CHECK],
                         string_table[STR_FORMAT_EXIT] };
    char *none[1] = { NULL };
    struct DOpusListView srclist = { 0 }, dstlist = { 0 };
    struct DOpusRemember *srckey = NULL, *dstkey = NULL;
    struct diskcopyP prefs = { 0 };
    struct RaGui *g;
    Object *src, *dst, *verify, *bump, *info, *lists, *options, *root;
    int a, id, code, event, source = -1, dest = -1, startcheck = 0, ignorechange = 0, done = 0;

    if (!(g = disk_begin(RAF(RA_LISTBROWSER) | RAF(RA_CHECKBOX)))) return (0);

    prefs.srclist = &srclist;
    prefs.dstlist = &dstlist;
    dstlist.items = none;
    if (!(srclist.items = get_device_list(&srckey, NULL)) || !srclist.items[0]) {
        LFreeRemember(&srckey);
        ra_enddialog(g);
        return (0);
    }
    select_device(&srclist, NULL);
    get_env((union DD_Prefs *)&prefs, PREFS_DISKCOPY);

    /* arguments: [source [destination]] [verify] [bump] [check]. With both drives the copy starts at once. */
    for (a = 0; a < argc && source < 0; a++) source = find_item(srclist.items, argv[a]);
    if (source >= 0) srclist.itemselected = source;
    if (!(dstlist.items = get_device_list(&dstkey, srclist.items[srclist.itemselected]))) dstlist.items = none;
    select_device(&dstlist, srclist.items[srclist.itemselected]);
    if (source < 0) get_env((union DD_Prefs *)&prefs, PREFS_DISKCOPY); /* now with the list of destinations */

    for (; a < argc && source >= 0 && dest < 0; a++) dest = find_item(dstlist.items, argv[a]);
    if (dest >= 0) dstlist.itemselected = dest;
    for (a = 0; a < argc; a++) {
        if (LStrCmpI(argv[a], "verify") == 0)
            prefs.verify = 1;
        else if (LStrnCmpI(argv[a], "bump", 4) == 0)
            prefs.bump = 1;
        else if (LStrnCmpI(argv[a], "check", 5) == 0)
            startcheck = 1;
    }

    src = ra_listbrowser(g, RID_SRC, srclist.items, srclist.itemselected);
    dst = ra_listbrowser(g, RID_DST, dstlist.items, dstlist.itemselected);
    verify = ra_check(g, RID_VERIFY, string_table[STR_FORMAT_VERIFY], prefs.verify);
    bump = ra_check(g, RID_BUMP, string_table[STR_BUMP_NAMES], prefs.bump);
    info = ra_infobox(g);

    lists = ra_new(g, RA_LAYOUT, HGROUP,
                   ADD(ra_new(g, RA_LAYOUT, VGROUP, LAYOUT_AddImage,
                              (ULONG)ra_text(g, string_table[STR_DISKCOPY_FROM], 1), CHILD_WeightedHeight, 0, ADD(src),
                              LISTSIZE(g, 18), TAG_END)),
                   ADD(ra_new(g, RA_LAYOUT, VGROUP, LAYOUT_AddImage, (ULONG)ra_text(g, string_table[STR_DISKCOPY_TO], 1),
                              CHILD_WeightedHeight, 0, ADD(dst), LISTSIZE(g, 18), TAG_END)),
                   TAG_END);
    options = ra_new(g, RA_LAYOUT, HGROUP, FRAME, ADD(verify), ADD(bump), TAG_END);
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(lists), ADD(options), CHILD_WeightedHeight, 0, ADD(info),
                  CHILD_WeightedHeight, 0, ADD(ra_buttonrow(g, RID_COPY, buttons, 3)), CHILD_WeightedHeight, 0, TAG_END);

    if (!disk_open(g, STR_WINDOW_DISKCOPY, root, info)) {
        LFreeRemember(&srckey);
        LFreeRemember(&dstkey);
        return (0);
    }
    show_diskcopy_info(&req, NULL, srclist.items[srclist.itemselected]);

    if (dest >= 0) {
        if (do_diskcopy(&req, NULL, &prefs, startcheck))
            dopus_message(DOPUSMSG_UPDATEDRIVE, (APTR)dstlist.items[dstlist.itemselected], portname);
        done = 2; /* started with arguments: the settings are not saved */
    }

    while (!done) {
        event = ra_event(g, &id, &code);
        if (g->diskchange) {
            g->diskchange = 0;
            if (!ignorechange) show_diskcopy_info(&req, NULL, srclist.items[srclist.itemselected]);
            ignorechange = 0;
        }
        if (event == EV_CANCEL) done = 1;
        if (event != EV_GADGET) continue;

        switch (id) {
            case RID_EXIT: done = 1; break;

            case RID_SRC:
                a = disk_selected(src, srclist.items, srclist.itemselected);
                if (a == srclist.itemselected) break;
                srclist.itemselected = a;
                ra_listset(g, dst, none, -1);
                LFreeRemember(&dstkey);
                dstkey = NULL;
                if (!(dstlist.items = get_device_list(&dstkey, srclist.items[a]))) dstlist.items = none;
                select_device(&dstlist, srclist.items[a]);
                ra_listset(g, dst, dstlist.items, dstlist.itemselected);
                show_diskcopy_info(&req, NULL, srclist.items[a]);
                break;

            case RID_COPY:
            case RID_CHECK:
                dstlist.itemselected = disk_selected(dst, dstlist.items, dstlist.itemselected);
                prefs.verify = ra_get(verify, GA_Selected) ? 1 : 0;
                prefs.bump = ra_get(bump, GA_Selected) ? 1 : 0;
                if (do_diskcopy(&req, NULL, &prefs, id == RID_CHECK)) {
                    ignorechange = 1;
                    dopus_message(DOPUSMSG_UPDATEDRIVE, (APTR)dstlist.items[dstlist.itemselected], portname);
                }
                break;
        }
    }
    if (done == 1 && dstlist.items[0]) {
        dstlist.itemselected = disk_selected(dst, dstlist.items, dstlist.itemselected);
        prefs.verify = ra_get(verify, GA_Selected) ? GFLG_SELECTED : 0; /* set_env() stores that bit */
        prefs.bump = ra_get(bump, GA_Selected) ? GFLG_SELECTED : 0;
        set_env((union DD_Prefs *)&prefs, PREFS_DISKCOPY);
    }
    disk_close(g);
    LFreeRemember(&srckey);
    LFreeRemember(&dstkey);
    return (1);
}

int ra_format(char *portname, int argc, char *argv[])
{
    enum { RID_FORMAT = 1, RID_QUICK, RID_EXIT, RID_DEV, RID_NAME, RID_CACHING, RID_NOREC, RID_OPTION };
    /* the check boxes and their flags; the first six belong to a file system */
    static const struct {
        short string, flag;
    } opt[8] = {
        { STR_FORMAT_FFS, FORMATFLAG_FFS },           { STR_FORMAT_INTERNATIONAL, FORMATFLAG_INTERNATIONAL },
        { STR_FORMAT_CACHING, FORMATFLAG_CACHING },   { STR_FORMAT_SFS_CASE, FORMATFLAG_SFS_CASE },
        { STR_FORMAT_SFS_SHOWREC, FORMATFLAG_SFS_SHOWREC }, { STR_FORMAT_SFS_NOREC, FORMATFLAG_SFS_NOREC },
        { STR_FORMAT_TRASHCAN, FORMATFLAG_TRASHCAN }, { STR_FORMAT_VERIFY, FORMATFLAG_VERIFY },
    };
    char *buttons[3] = { string_table[STR_FORMAT_FORMAT], string_table[STR_FORMAT_QUICKFORMAT],
                         string_table[STR_FORMAT_EXIT] };
    struct DOpusListView devlist = { 0 };
    struct DOpusRemember *key = NULL;
    struct formatP prefs;
    struct RaGui *g;
    Object *dev, *name, *check[8], *deldir, *fnsize, *page, *info, *right, *upper, *root;
    int a, b, id, code, event, start = -1, quick = 0, ignorechange = 0, done = 0;

    if (!(g = disk_begin(RAF(RA_LISTBROWSER) | RAF(RA_CHECKBOX) | RAF(RA_STRING)))) return (0);

    memset(&prefs, 0, sizeof(prefs));
    prefs.pfsdeldir = 2;
    prefs.pfsfnsize = 31;
    prefs.flags = FORMATFLAG_TRASHCAN;
    prefs.srclist = &devlist;
    LStrnCpy(prefs.name, string_table[STR_FORMAT_EMPTY], 30);

    if (!(devlist.items = get_device_list(&key, NULL)) || !devlist.items[0]) {
        LFreeRemember(&key);
        ra_enddialog(g);
        return (0);
    }
    get_env((union DD_Prefs *)&prefs, PREFS_FORMAT);

    /* arguments: [device [name]] and options. With a device the formatting starts at once. */
    for (a = 0; a < argc; a++) {
        if (LStrCmpI(argv[a], "quick") == 0)
            quick = 1;
        else if (LStrCmpI(argv[a], "ffs") == 0)
            prefs.flags |= FORMATFLAG_FFS;
        else if (LStrCmpI(argv[a], "cache") == 0)
            prefs.flags |= FORMATFLAG_CACHING;
        else if (LStrnCmpI(argv[a], "inter", 5) == 0)
            prefs.flags |= FORMATFLAG_INTERNATIONAL;
        else if (LStrCmpI(argv[a], "noicons") == 0)
            prefs.flags &= ~FORMATFLAG_TRASHCAN;
        else if (LStrCmpI(argv[a], "verify") == 0)
            prefs.flags |= FORMATFLAG_VERIFY;
        else if (start < 0) {
            if ((start = find_item(devlist.items, argv[a])) >= 0) devlist.itemselected = start;
        }
        else
            LStrnCpy(prefs.name, argv[a], 30);
    }
    prefs.name[30] = 0;
    if (prefs.pfsdeldir > 32) prefs.pfsdeldir = 32;
    if (prefs.pfsfnsize < 31 || prefs.pfsfnsize > 107) prefs.pfsfnsize = 31;
    add_dostypes(devlist.items);

    dev = ra_listbrowser(g, RID_DEV, devlist.items, devlist.itemselected);
    name = ra_string(g, RID_NAME, prefs.name, 31, 24);
    for (a = 0; a < 8; a++) {
        id = (opt[a].flag == FORMATFLAG_CACHING) ? RID_CACHING :
             (opt[a].flag == FORMATFLAG_SFS_NOREC) ? RID_NOREC : RID_OPTION;
        check[a] = ra_check(g, id, string_table[opt[a].string], prefs.flags & opt[a].flag);
    }
    deldir = ra_number(g, RID_OPTION, prefs.pfsdeldir, 32);
    fnsize = ra_number(g, RID_OPTION, prefs.pfsfnsize, 107);
    info = ra_infobox(g);

    page = ra_new(g, RA_PAGE, PAGE_Add, (ULONG)ra_new(g, RA_LAYOUT, VGROUP, TAG_END), PAGE_Add,
                  (ULONG)ra_new(g, RA_LAYOUT, VGROUP, ADD(check[0]), ADD(check[1]), ADD(check[2]), TAG_END), PAGE_Add,
                  (ULONG)ra_new(g, RA_LAYOUT, VGROUP, ADD(check[3]), ADD(check[4]), ADD(check[5]), TAG_END), PAGE_Add,
                  (ULONG)ra_new(g, RA_LAYOUT, VGROUP, ADD(deldir), CHILD_Label,
                                (ULONG)ra_label(g, string_table[STR_FORMAT_PFS_DELDIR]), CHILD_WeightedHeight, 0,
                                ADD(fnsize), CHILD_Label, (ULONG)ra_label(g, string_table[STR_FORMAT_PFS_FNSIZE]),
                                CHILD_WeightedHeight, 0, TAG_END),
                  PAGE_Current, format_mode(devlist.items[devlist.itemselected]), TAG_END);
    right = ra_new(g, RA_LAYOUT, VGROUP, ADD(name), CHILD_Label, (ULONG)ra_label(g, string_table[STR_FORMAT_NAME]),
                   CHILD_WeightedHeight, 0, ADD(page), ADD(check[6]), CHILD_WeightedHeight, 0, ADD(check[7]),
                   CHILD_WeightedHeight, 0, TAG_END);
    upper = ra_new(g, RA_LAYOUT, HGROUP, ADD(dev), LISTSIZE(g, 16), ADD(right), TAG_END);
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(upper), ADD(info), CHILD_WeightedHeight, 0,
                  ADD(ra_buttonrow(g, RID_FORMAT, buttons, 3)), CHILD_WeightedHeight, 0, TAG_END);

    if (!disk_open(g, STR_WINDOW_FORMAT, root, info)) {
        LFreeRemember(&key);
        return (0);
    }
    /* directory caching implies the international mode; no recycled drawer: nothing to show */
    if (prefs.flags & FORMATFLAG_CACHING) ra_setinpage(g, page, check[1], GA_Selected, TRUE, GA_Disabled, TRUE, TAG_END);
    if (prefs.flags & FORMATFLAG_SFS_NOREC) ra_setinpage(g, page, check[4], GA_Disabled, TRUE, TAG_END);
    show_device_info(&req, NULL, devlist.items[devlist.itemselected]);

    if (start >= 0) {
        if (do_format(&req, NULL, devlist.items[start], &prefs, quick))
            dopus_message(DOPUSMSG_UPDATEDRIVE, (APTR)devlist.items[start], portname);
        done = 2;
    }

    while (!done) {
        event = ra_event(g, &id, &code);
        if (g->diskchange) {
            g->diskchange = 0;
            if (!ignorechange) show_device_info(&req, NULL, devlist.items[devlist.itemselected]);
            ignorechange = 0;
        }
        if (event == EV_CANCEL || (event == EV_GADGET && id == RID_EXIT)) done = 1;
        if (event != EV_GADGET && !done) continue;

        /* the settings as they are now */
        ra_getstring(name, prefs.name, 31);
        for (a = 0; a < 8; a++) {
            if (ra_get(check[a], GA_Selected))
                prefs.flags |= opt[a].flag;
            else
                prefs.flags &= ~opt[a].flag;
        }
        prefs.pfsdeldir = ra_getnumber(deldir, 0, 32);
        prefs.pfsfnsize = ra_getnumber(fnsize, 31, 107);
        if (done) break;

        switch (id) {
            case RID_CACHING:
                b = (prefs.flags & FORMATFLAG_CACHING) ? TRUE : FALSE;
                ra_setinpage(g, page, check[1], GA_Disabled, b, b ? GA_Selected : TAG_IGNORE, TRUE, TAG_END);
                break;

            case RID_NOREC:
                ra_setinpage(g, page, check[4], GA_Disabled, (prefs.flags & FORMATFLAG_SFS_NOREC) ? TRUE : FALSE,
                             TAG_END);
                break;

            case RID_DEV:
                a = disk_selected(dev, devlist.items, devlist.itemselected);
                if (a == devlist.itemselected) break;
                b = format_mode(devlist.items[devlist.itemselected]);
                devlist.itemselected = a;
                if (format_mode(devlist.items[a]) != b) ra_setpage(g, root, page, format_mode(devlist.items[a]));
                show_device_info(&req, NULL, devlist.items[a]);
                break;

            case RID_FORMAT:
            case RID_QUICK:
                if (do_format(&req, NULL, devlist.items[devlist.itemselected], &prefs, id == RID_QUICK)) {
                    ignorechange = 1;
                    dopus_message(DOPUSMSG_UPDATEDRIVE, (APTR)devlist.items[devlist.itemselected], portname);
                }
                break;
        }
    }
    if (done == 1) set_env((union DD_Prefs *)&prefs, PREFS_FORMAT);
    disk_close(g);
    LFreeRemember(&key);
    return (1);
}

int ra_install(int argc, char *argv[])
{
    enum { RID_INSTALL = 1, RID_NOBOOT, RID_EXIT, RID_DEV, RID_FFS };
    char *buttons[3] = { string_table[STR_INSTALL_INSTALL], string_table[STR_INSTALL_NOBOOT],
                         string_table[STR_FORMAT_EXIT] };
    struct DOpusListView devlist = { 0 };
    struct DOpusRemember *key = NULL;
    struct installP prefs = { 0 };
    struct RaGui *g;
    Object *dev, *ffs, *info, *upper, *root;
    int a, id, code, event, start = -1, noboot = 0, ignorechange = 0, done = 0;

    if (!(g = disk_begin(RAF(RA_LISTBROWSER) | RAF(RA_CHECKBOX)))) return (0);

    if (!(devlist.items = get_device_list(&key, "DF0:")) || !devlist.items[0]) {
        LFreeRemember(&key);
        ra_enddialog(g);
        return (0);
    }
    prefs.srclist = &devlist;
    get_env((union DD_Prefs *)&prefs, PREFS_INSTALL);

    for (a = 0; a < argc; a++) {
        if (LStrCmpI(argv[a], "ffs") == 0)
            prefs.ffs = 1;
        else if (LStrCmpI(argv[a], "noboot") == 0)
            noboot = 1;
        else if (start < 0 && (start = find_item(devlist.items, argv[a])) >= 0)
            devlist.itemselected = start;
    }

    dev = ra_listbrowser(g, RID_DEV, devlist.items, devlist.itemselected);
    ffs = ra_check(g, RID_FFS, string_table[STR_FORMAT_FFS], prefs.ffs);
    info = ra_infobox(g);
    upper = ra_new(g, RA_LAYOUT, HGROUP, ADD(dev), LISTSIZE(g, 16), ADD(ffs), CHILD_WeightedHeight, 0, TAG_END);
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(upper), ADD(info), CHILD_WeightedHeight, 0,
                  ADD(ra_buttonrow(g, RID_INSTALL, buttons, 3)), CHILD_WeightedHeight, 0, TAG_END);

    if (!disk_open(g, STR_WINDOW_INSTALL, root, info)) {
        LFreeRemember(&key);
        return (0);
    }
    show_install_info(&req, NULL, devlist.items[devlist.itemselected]);

    if (start >= 0) {
        do_install(&req, NULL, devlist.items[start], noboot, prefs.ffs);
        done = 2;
    }

    while (!done) {
        event = ra_event(g, &id, &code);
        if (g->diskchange) {
            g->diskchange = 0;
            if (!ignorechange) show_install_info(&req, NULL, devlist.items[devlist.itemselected]);
            ignorechange = 0;
        }
        if (event == EV_CANCEL) done = 1;
        if (event != EV_GADGET) continue;

        switch (id) {
            case RID_EXIT: done = 1; break;
            case RID_DEV:
                a = disk_selected(dev, devlist.items, devlist.itemselected);
                if (a == devlist.itemselected) break;
                devlist.itemselected = a;
                show_install_info(&req, NULL, devlist.items[a]);
                break;
            case RID_INSTALL:
            case RID_NOBOOT:
                if (do_install(&req, NULL, devlist.items[devlist.itemselected], id == RID_NOBOOT,
                               ra_get(ffs, GA_Selected) ? 1 : 0))
                    ignorechange = 1;
                break;
        }
    }
    if (done == 1) {
        prefs.ffs = ra_get(ffs, GA_Selected) ? GFLG_SELECTED : 0;
        set_env((union DD_Prefs *)&prefs, PREFS_INSTALL);
    }
    disk_close(g);
    LFreeRemember(&key);
    return (1);
}
