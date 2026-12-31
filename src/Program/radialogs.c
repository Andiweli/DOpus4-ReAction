/*
 * radialogs.c - ReAction versions of DOpus's requesters: Rename, Select, Protect, MakeLink, Search, Parent list.
 *
 * Every function has the arguments and the result of its classic twin (renamedata.c, selectdata.c, protectdata.c,
 * makelinkdata.c, searchdata.c, parentmulti.c), which calls it first and goes on with the classic requester when
 * it returns RA_FAILED (no ReAction: AmigaOS 3.0/3.1).
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the GNU General
 * Public License as published by the Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See COPYING / GPL-README.txt.
 */

#include "dopus.h"
#include "searchdata.h"
#include "../ra/radlg.h"
#include "../ra/iconpic.h"
#include <workbench/icon.h>
#include "radialogs.h"

/* Rename: returns 0 = cancel, 1 = okay, 2 = skip (enum of renamedata.c). */
int ra_getrenamedata(char *src, char *dst)
{
    enum { RID_OKAY = 1, RID_SKIP, RID_CANCEL, RID_OLD, RID_NEW };
    char *buttons[3] = { globstring[STR_OKAY], globstring[STR_SKIP], globstring[STR_CANCEL] };
    struct RaGui *g;
    Object *oldname, *newname, *names, *root;
    int id, code, event, ret = -1;

    if (!(g = ra_dialog(Window, RAF(RA_STRING)))) return (RA_FAILED);

    oldname = ra_string(g, RID_OLD, src, FILEBUF_SIZE, 36);
    newname = ra_string(g, RID_NEW, dst, FILEBUF_SIZE, 36);
    names = ra_new(g, RA_LAYOUT, VGROUP, ADD(oldname), CHILD_Label, (ULONG)ra_label(g, globstring[STR_RENAME]),
                   ADD(newname), CHILD_Label, (ULONG)ra_label(g, globstring[STR_AS]), TAG_END);
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(names), ADD(ra_buttonrow(g, RID_OKAY, buttons, 3)), CHILD_WeightedHeight, 0,
                  TAG_END);

    if (!ra_open(g, globstring[STR_ENTER_NEW_NAME], Window, root)) {
        ra_enddialog(g);
        return (RA_FAILED);
    }
    ra_activate(g, root, newname);

    while (ret < 0) {
        event = ra_event(g, &id, &code);
        if (event == EV_GADGET) {
            switch (id) {
                case RID_OKAY: event = EV_OKAY; break;
                case RID_CANCEL: event = EV_CANCEL; break;
                case RID_SKIP: ret = 2; break;
                case RID_NEW: event = ra_stringevent(code); break;
                case RID_OLD:
                    if ((event = ra_stringevent(code)) == EV_OKAY) {
                        ra_activate(g, root, newname);
                        event = EV_NONE;
                    }
                    break;
            }
        }
        if (event == EV_CANCEL)
            ret = 0;
        else if (event == EV_OKAY) {
            ra_getstring(oldname, src, FILEBUF_SIZE);
            ra_getstring(newname, dst, FILEBUF_SIZE);
            ret = 1;
        }
    }
    ra_enddialog(g);
    return (ret);
}

/* Select: *BASE and *TYPE are the remembered settings of selectdata.c, BUFFER[base] the pattern of each kind. */
int ra_getselectdata(char **buffer, int *base, int *type)
{
    enum { RID_OKAY = 1, RID_CANCEL, RID_BASE, RID_TYPE, RID_PATTERN };
    char *buttons[2] = { globstring[STR_OKAY], globstring[STR_CANCEL] };
    char *bases[5], *types[4];
    struct RaGui *g;
    Object *basegad, *typegad, *pattern, *root, *fields, *line;
    int a, id, code, event, ret = -1;

    for (a = 0; a < 3; a++) {
        types[a] = globstring[STR_SELECT_ALL_ENTRIES + a];
        bases[a] = globstring[STR_SELECT_NAME + a];
    }
    bases[3] = globstring[STR_SELECT_COMMENT];
    bases[4] = types[3] = NULL;

    if (!(g = ra_dialog(Window, RAF(RA_STRING) | RAF(RA_CHOOSER)))) return (RA_FAILED);

    basegad = ra_chooser(g, RID_BASE, bases, *base);
    pattern = ra_string(g, RID_PATTERN, buffer[*base], 80, 28);
    typegad = ra_chooser(g, RID_TYPE, types, *type);
    line = ra_new(g, RA_LAYOUT, HGROUP, ADD(basegad), CHILD_WeightedWidth, 30, ADD(pattern), CHILD_WeightedWidth, 70,
                  TAG_END);
    fields = ra_new(g, RA_LAYOUT, VGROUP, ADD(line), ADD(typegad), TAG_END);
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(fields), ADD(ra_buttonrow(g, RID_OKAY, buttons, 2)), CHILD_WeightedHeight, 0,
                  TAG_END);

    if (!ra_open(g, globstring[STR_ENTER_SELECT_PATTERN], Window, root)) {
        ra_enddialog(g);
        return (RA_FAILED);
    }
    ra_activate(g, root, pattern);

    while (ret < 0) {
        event = ra_event(g, &id, &code);
        if (event == EV_GADGET) {
            switch (id) {
                case RID_OKAY: event = EV_OKAY; break;
                case RID_CANCEL: event = EV_CANCEL; break;
                case RID_PATTERN: event = ra_stringevent(code); break;
                case RID_BASE:
                    ra_getstring(pattern, buffer[*base], 80);
                    if ((a = ra_get(basegad, CHOOSER_Selected)) >= 0 && a < 4) *base = a;
                    ra_set(g, pattern, STRINGA_TextVal, (ULONG)buffer[*base], TAG_END);
                    ra_activate(g, root, pattern);
                    break;
                case RID_TYPE:
                    if ((a = ra_get(typegad, CHOOSER_Selected)) >= 0 && a < 3) *type = a;
                    ra_activate(g, root, pattern);
                    break;
            }
        }
        if (event == EV_CANCEL)
            ret = 0;
        else if (event == EV_OKAY)
            ret = *type + 1;
    }
    ra_getstring(pattern, buffer[*base], 80);
    ra_enddialog(g);
    return (ret);
}

/*
 * Protect: left column = the new bits, right column = MASK (bits that keep the value each file has now). The
 * bits r, w, e, d are stored inverted, hence the ^ 15. Returns 0 = cancel, 1 = okay, 2 = all.
 */
int ra_getprotectdata(int *prot, int *mask)
{
    enum { RID_OKAY = 1, RID_ALL, RID_CANCEL, RID_SETALL, RID_SETNONE, RID_TOGGLE, RID_REVERT, RID_BIT = 20, RID_MASK = 30 };
    char *buttons[3] = { globstring[STR_PROTECT_OKAY], globstring[STR_PROTECT_ALL], globstring[STR_PROTECT_CANCEL] };
    char oldtext[64], bits[10];
    struct RaGui *g;
    Object *bit[8], *keep[8], *bitcol, *keepcol, *presets, *middle, *root;
    int a, id, code, event, newprot = *prot, newmask = *mask, ret = -1, change;

    if (!(g = ra_dialog(Window, RAF(RA_CHECKBOX)))) return (RA_FAILED);

    /* first line = highest bit (hidden), as in "hsparwed" */
    for (a = 0; a < 8; a++) {
        bit[a] = ra_check(g, RID_BIT + 7 - a, globstring[STR_PROTECT_HIDDEN + a], ((newprot ^ 15) >> (7 - a)) & 1);
        keep[a] = ra_check(g, RID_MASK + 7 - a, "", (newmask >> (7 - a)) & 1);
    }
    getprot(*prot, bits);
    lsprintf(oldtext, "%s %s", globstring[STR_PROTECT_OLD], bits);

    bitcol = ra_new(g, RA_LAYOUT, VGROUP, LAYOUT_AddImage, (ULONG)ra_text(g, globstring[STR_PROTECT_NEW], 0),
                    ADD(bit[0]), ADD(bit[1]), ADD(bit[2]), ADD(bit[3]), ADD(bit[4]), ADD(bit[5]), ADD(bit[6]),
                    ADD(bit[7]), TAG_END);
    keepcol = ra_new(g, RA_LAYOUT, VGROUP, LAYOUT_AddImage, (ULONG)ra_text(g, globstring[STR_PROTECT_MASK], 0),
                     ADD(keep[0]), ADD(keep[1]), ADD(keep[2]), ADD(keep[3]), ADD(keep[4]), ADD(keep[5]), ADD(keep[6]),
                     ADD(keep[7]), TAG_END);
    presets = ra_new(g, RA_LAYOUT, VGROUP, LAYOUT_AddImage, (ULONG)ra_text(g, oldtext, 1),
                     ADD(ra_button(g, RID_SETALL, globstring[STR_PROTECT_ALL_BITS])), CHILD_WeightedHeight, 0,
                     ADD(ra_button(g, RID_SETNONE, globstring[STR_PROTECT_NONE])), CHILD_WeightedHeight, 0,
                     ADD(ra_button(g, RID_TOGGLE, globstring[STR_PROTECT_TOGGLE])), CHILD_WeightedHeight, 0,
                     ADD(ra_button(g, RID_REVERT, globstring[STR_PROTECT_REVERT])), CHILD_WeightedHeight, 0, TAG_END);
    middle = ra_new(g, RA_LAYOUT, HGROUP, FRAME, ADD(bitcol), ADD(keepcol), CHILD_WeightedWidth, 0, ADD(presets),
                    TAG_END);
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(middle), ADD(ra_buttonrow(g, RID_OKAY, buttons, 3)), CHILD_WeightedHeight, 0,
                  TAG_END);

    if (!ra_open(g, globstring[STR_SELECT_PROTECTION_BITS], Window, root)) {
        ra_enddialog(g);
        return (RA_FAILED);
    }

    while (ret < 0) {
        event = ra_event(g, &id, &code);
        change = 0;
        if (event == EV_GADGET) {
            switch (id) {
                case RID_OKAY: event = EV_OKAY; break;
                case RID_CANCEL: event = EV_CANCEL; break;
                case RID_ALL: ret = 2; break;
                case RID_SETALL: newprot = 240; change = 1; break;
                case RID_SETNONE: newprot = 15; change = 1; break;
                case RID_TOGGLE: newprot = ~newprot & 255; change = 1; break;
                case RID_REVERT: newprot = *prot; change = 1; break;
                default:
                    if (id >= RID_BIT && id < RID_BIT + 8) {
                        a = id - RID_BIT;
                        newprot &= ~(1 << a);
                        if (!ra_get(bit[7 - a], GA_Selected) == (a < 4)) newprot |= 1 << a;
                    }
                    else if (id >= RID_MASK && id < RID_MASK + 8) {
                        a = id - RID_MASK;
                        newmask &= ~(1 << a);
                        if (ra_get(keep[7 - a], GA_Selected)) newmask |= 1 << a;
                    }
                    break;
            }
        }
        if (change)
            for (a = 0; a < 8; a++) ra_set(g, bit[a], GA_Selected, ((newprot ^ 15) >> (7 - a)) & 1, TAG_END);
        if (event == EV_CANCEL)
            ret = 0;
        else if (event == EV_OKAY)
            ret = 1;
    }
    if (ret) {
        *prot = newprot;
        *mask = newmask;
    }
    ra_enddialog(g);
    return (ret);
}

/* MakeLink: NAME receives the full path of the link, DEST the target, *TYPE 0 = soft, 1 = hard. */
int ra_getmakelinkdata(char *namebuf, char *destbuf, int *type)
{
    enum { RID_OKAY = 1, RID_CANCEL, RID_TYPE, RID_NAME, RID_DEST, RID_FILE };
    char *buttons[2] = { globstring[STR_OKAY], globstring[STR_CANCEL] };
    char *types[3] = { globstring[STR_MAKELINK_TYPE_SOFT], globstring[STR_MAKELINK_TYPE_HARD], NULL };
    struct RaGui *g;
    Object *typegad, *name, *dest, *file, *fields, *destline, *root;
    int id, code, event, ret = -1;

    if (!(g = ra_dialog(Window, RAF(RA_STRING) | RAF(RA_CHOOSER)))) return (RA_FAILED);

    typegad = ra_chooser(g, RID_TYPE, types, *type ? 1 : 0);
    name = ra_string(g, RID_NAME, namebuf, 107, 36);
    dest = ra_string(g, RID_DEST, destbuf, 255, 36);
    file = ra_new(g, RA_BUTTON, GA_ID, RID_FILE, GA_RelVerify, TRUE, GA_TabCycle, TRUE, BUTTON_AutoButton, BAG_POPFILE,
                  TAG_END);
    destline = ra_new(g, RA_LAYOUT, HGROUP, ADD(dest), ADD(file), CHILD_WeightedWidth, 0, TAG_END);
    fields = ra_new(g, RA_LAYOUT, VGROUP, ADD(typegad), CHILD_Label, (ULONG)ra_label(g, globstring[STR_MAKELINK_TYPE]),
                    ADD(name), CHILD_Label, (ULONG)ra_label(g, globstring[STR_MAKELINK_NAME]), ADD(destline),
                    CHILD_Label, (ULONG)ra_label(g, globstring[STR_MAKELINK_DESTINATION]), TAG_END);
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(fields), ADD(ra_buttonrow(g, RID_OKAY, buttons, 2)), CHILD_WeightedHeight, 0,
                  TAG_END);

    if (!ra_open(g, globstring[STR_ENTER_MAKELINK_PARAMS], Window, root)) {
        ra_enddialog(g);
        return (RA_FAILED);
    }
    ra_activate(g, root, name);

    while (ret < 0) {
        event = ra_event(g, &id, &code);
        if (event == EV_GADGET) {
            switch (id) {
                case RID_OKAY: event = EV_OKAY; break;
                case RID_CANCEL: event = EV_CANCEL; break;
                case RID_NAME:
                case RID_DEST: /* Return only leaves the field: both must be filled in */
                    if ((event = ra_stringevent(code)) == EV_OKAY) event = EV_NONE;
                    break;
                case RID_FILE: {
                    struct DOpusFileReq filereq;
                    char text[256], dirbuf[256], filebuf[FILEBUF_SIZE], *ptr;

                    ra_getstring(dest, text, 256);
                    memset(&filereq, 0, sizeof(filereq));
                    filereq.dirbuf = dirbuf;
                    filereq.filebuf = filebuf;
                    filereq.window = g->win;
                    filereq.x = -2;
                    filereq.y = -2;
                    filereq.lines = 15;
                    filereq.title = globstring[STR_FILE_REQUEST];

                    filebuf[0] = 0;
                    LStrCpy(dirbuf, text);
                    if ((ptr = BaseName(dirbuf)) > dirbuf) {
                        LStrnCpy(filebuf, ptr, FILEBUF_SIZE - 1);
                        filebuf[FILEBUF_SIZE - 1] = 0;
                        *ptr = 0;
                    }
                    else if (CheckExist(dirbuf, NULL) < 1) {
                        dirbuf[0] = 0;
                        LStrnCpy(filebuf, text, FILEBUF_SIZE - 1);
                        filebuf[FILEBUF_SIZE - 1] = 0;
                    }
                    ra_busy(g, 1);
                    if (FileRequest(&filereq)) {
                        TackOn(dirbuf, filebuf, 256);
                        if (strlen(dirbuf) < 255) ra_set(g, dest, STRINGA_TextVal, (ULONG)dirbuf, TAG_END);
                    }
                    ra_busy(g, 0);
                    break;
                }
            }
        }
        if (event == EV_CANCEL)
            ret = 0;
        else if (event == EV_OKAY)
            ret = 1;
    }
    if (ret) {
        char text[108];

        ra_getstring(name, text, 108);
        strcpy(namebuf, str_pathbuffer[data_active_window]);
        TackOn(namebuf, text, 256);
        ra_getstring(dest, destbuf, 256);
        *type = ra_get(typegad, CHOOSER_Selected) ? 1 : 0;
    }
    ra_enddialog(g);
    return (ret);
}

/* Search (also used by the text viewer, which runs as its own process with WINDOW). 1 = search, 0 = cancel. */
int ra_get_search_data(char *buffer, int *flagptr, struct Window *window)
{
    enum { RID_OKAY = 1, RID_CANCEL, RID_TEXT, RID_CASE, RID_WILD, RID_WORD };
    char *buttons[2] = { globstring[STR_OKAY], globstring[STR_CANCEL] };
    struct RaGui *g;
    Object *text, *nocase, *wild, *word, *options, *root;
    int id, code, event, flags, ret = -1;

    if (!(g = ra_dialog(window, RAF(RA_STRING) | RAF(RA_CHECKBOX)))) return (RA_FAILED);

    text = ra_string(g, RID_TEXT, buffer, 80, 38);
    nocase = ra_check(g, RID_CASE, globstring[STR_SEARCH_NO_CASE], *flagptr & SEARCH_NOCASE);
    wild = ra_check(g, RID_WILD, globstring[STR_SEARCH_WILD], *flagptr & SEARCH_WILDCARD);
    word = ra_check(g, RID_WORD, globstring[STR_SEARCH_ONLYWORD], *flagptr & SEARCH_ONLYWORDS);
    options = ra_new(g, RA_LAYOUT, VGROUP, FRAME, ADD(nocase), ADD(wild), ADD(word), TAG_END);
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(text), CHILD_WeightedHeight, 0, ADD(options),
                  ADD(ra_buttonrow(g, RID_OKAY, buttons, 2)), CHILD_WeightedHeight, 0, TAG_END);

    if (!ra_open(g, globstring[STR_ENTER_SEARCH_STRING], window, root)) {
        ra_enddialog(g);
        return (RA_FAILED);
    }
    ra_activate(g, root, text);

    while (ret < 0) {
        event = ra_event(g, &id, &code);
        if (event == EV_GADGET) {
            switch (id) {
                case RID_OKAY: event = EV_OKAY; break;
                case RID_CANCEL: event = EV_CANCEL; break;
                case RID_TEXT: event = ra_stringevent(code); break;
                case RID_CASE:
                case RID_WILD:
                case RID_WORD: ra_activate(g, root, text); break;
            }
        }
        if (event == EV_CANCEL)
            ret = 0;
        else if (event == EV_OKAY)
            ret = 1;
    }

    /* the classic requester edits buffer and flags in place: they are kept after Cancel, too */
    ra_getstring(text, buffer, 80);
    flags = *flagptr & ~(SEARCH_NOCASE | SEARCH_WILDCARD | SEARCH_ONLYWORDS);
    if (ra_get(nocase, GA_Selected)) flags |= SEARCH_NOCASE;
    if (ra_get(wild, GA_Selected)) flags |= SEARCH_WILDCARD;
    if (ra_get(word, GA_Selected)) flags |= SEARCH_ONLYWORDS;
    *flagptr = flags;

    ra_enddialog(g);
    return (ret);
}

/* Choose one of the directories TABLE (NULL-terminated); its text goes to BUF. 1 = okay, 0 = cancel. */
int ra_choosedir(char **table, char *buf)
{
    enum { RID_OKAY = 1, RID_CANCEL, RID_LIST };
    char *buttons[2] = { globstring[STR_OKAY], globstring[STR_CANCEL] };
    struct RaGui *g;
    Object *list, *root;
    int a, count, id, code, event, ret = -1;

    for (count = 0; table[count]; count++);
    if (!count || !(g = ra_dialog(Window, RAF(RA_LISTBROWSER)))) return (RA_FAILED);

    list = ra_listbrowser(g, RID_LIST, table, 0);
    root = ra_new(g, RA_LAYOUT, ROOT, LAYOUT_AddImage, (ULONG)ra_text(g, globstring[STR_PARENT_MULTI], 1),
                  CHILD_WeightedHeight, 0, ADD(list), CHILD_MinWidth, g->dri->dri_Font->tf_XSize * 44, CHILD_MinHeight,
                  g->dri->dri_Font->tf_YSize * 9, ADD(ra_buttonrow(g, RID_OKAY, buttons, 2)), CHILD_WeightedHeight, 0,
                  TAG_END);
    g->freeheight = 1;

    if (!ra_open(g, globstring[STR_SELECT_A_DIRECTORY], Window, root)) {
        ra_enddialog(g);
        return (RA_FAILED);
    }

    while (ret < 0) {
        event = ra_event(g, &id, &code);
        if (event == EV_GADGET) {
            switch (id) {
                case RID_OKAY: event = EV_OKAY; break;
                case RID_CANCEL: event = EV_CANCEL; break;
                case RID_LIST:
                    if (ra_get(list, LISTBROWSER_RelEvent) == LBRE_DOUBLECLICK) event = EV_OKAY;
                    break;
            }
        }
        if (event == EV_CANCEL)
            ret = 0;
        else if (event == EV_OKAY) {
            a = ra_get(list, LISTBROWSER_Selected);
            if (a >= 0 && a < count) {
                strcpy(buf, table[a]);
                ret = 1;
            }
        }
    }
    ra_enddialog(g);
    return (ret);
}

/* Pixels of the widest line of TEXT. */
static int ra_linewidth(struct RaGui *g, char *text)
{
    struct RastPort rp;
    int len, w, max = 0;

    InitRastPort(&rp);
    SetFont(&rp, g->dri->dri_Font);
    while (*text) {
        for (len = 0; text[len] && text[len] != '\n'; len++);
        if ((w = TextLength(&rp, text, len)) > max) max = w;
        text += len;
        if (*text) text++;
    }
    return (max);
}

/* A frame with two columns: NAMES (WIDTH pixels) and VALUES, each a text with one line for every entry. */
static Object *ra_table(struct RaGui *g, char *title, char *names, char *values, int width)
{
    return (ra_new(g, RA_LAYOUT, HGROUP, FRAME, LAYOUT_Label, (ULONG)title, LAYOUT_InnerSpacing, 16,
                   ADD(ra_textlines(g, names, LALIGN_TOP)), CHILD_WeightedWidth, 0, CHILD_MinWidth, width,
                   ADD(ra_textlines(g, values, LALIGN_TOP)), TAG_END));
}

/* The icon of the program as an image (*ICON has to be freed after the window is closed), NULL = there is none. */
static Object *about_icon(struct RaGui *g, struct RaPicture *pic, struct DiskObject **icon)
{
    char name[120], *file;
    struct DiskObject *dobj = NULL;
    PLANEPTR mask = NULL;
    Object *picture;
    int a;

    memset(pic, 0, sizeof(*pic));
    *icon = NULL;
    if (!IconBase) return (NULL);
    for (a = 0; a < 2 && !dobj; a++) { /* the file can have another name: then it is the one of the process */
        strcpy(name, "PROGDIR:");
        file = a ? "DirectoryOpus" : FilePart(main_proc->pr_Task.tc_Node.ln_Name);
        if (!file || strlen(file) > 100) continue;
        strcat(name, file);
        if (IconBase->lib_Version >= 44)
            dobj = GetIconTags(name, ICONGETA_Screen, (ULONG)g->screen, TAG_END);
        else
            dobj = GetDiskObject(name);
    }
    if (!(*icon = dobj) || !dobj->do_Gadget.GadgetRender) return (NULL);
    if (IconBase->lib_Version >= 44) IconControl(dobj, ICONCTRLA_GetImageMask1, (ULONG)&mask, TAG_END);
    if (!icon_picture(g, pic, (struct Image *)dobj->do_Gadget.GadgetRender, mask, 1) || !(picture = ra_picture(g, pic, NULL)))
        return (NULL);
    return (ra_new(g, RA_BUTTON, GA_ReadOnly, TRUE, BUTTON_BevelStyle, BVS_NONE, BUTTON_Transparent, TRUE,
                   BUTTON_RenderImage, (ULONG)picture, TAG_END));
}

/* About: PROGRAM = names and authors, LICENCE = the text of the licence. Returns RA_FAILED or 0. */
int ra_about(char *program, char *licence)
{
    char *button[1] = { globstring[STR_CONTINUE] };
    struct RaGui *g;
    struct RaPicture pic;
    struct DiskObject *icon;
    Object *root, *upper, *image;
    int id, code, event;

    if (!(g = ra_dialog(Window, 0))) return (RA_FAILED);
    image = about_icon(g, &pic, &icon);
    upper = ra_new(g, RA_LAYOUT, HGROUP, FRAME, LAYOUT_Label, (ULONG)globstring[STR_ABOUT_PROGRAM], LAYOUT_VertAlignment,
                   LALIGN_TOP, ADD(ra_textlines(g, program, LALIGN_TOP)), image ? LAYOUT_AddChild : TAG_END, (ULONG)image,
                   CHILD_WeightedWidth, 0, CHILD_WeightedHeight, 0, CHILD_MinWidth, pic.width + 4, CHILD_MinHeight,
                   pic.height + 4, TAG_END);
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(upper),
                  ADD(ra_new(g, RA_LAYOUT, VGROUP, FRAME, LAYOUT_Label, (ULONG)globstring[STR_ABOUT_LICENCE],
                             ADD(ra_textlines(g, licence, LALIGN_TOP)), TAG_END)),
                  ADD(ra_buttonrow(g, 1, button, 1)), CHILD_WeightedHeight, 0, TAG_END);
    code = ra_open(g, globstring[STR_ABOUT_TITLE], Window, root) ? 0 : RA_FAILED;
    if (code != RA_FAILED) {
        do event = ra_event(g, &id, &code);
        while (event == EV_NONE || event == EV_OTHER);
        code = 0;
    }
    ra_enddialog(g);
    if (icon) FreeDiskObject(icon); /* its colours were needed until now */
    return (code);
}

/* Version: the values of about.c, one line each. Returns RA_FAILED or 0. */
int ra_versioninfo(char *program, char *system, char *configfile)
{
    char *button[1] = { globstring[STR_CONTINUE] };
    struct RaGui *g;
    Object *root;
    int id, code, event, w, w2;

    if (!(g = ra_dialog(Window, 0))) return (RA_FAILED);
    w = ra_linewidth(g, globstring[STR_VER_PROGNAMES]);
    if ((w2 = ra_linewidth(g, globstring[STR_VER_SYSNAMES])) > w) w = w2;
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(ra_table(g, globstring[STR_VER_PROGRAM], globstring[STR_VER_PROGNAMES], program, w)),
                  ADD(ra_table(g, globstring[STR_VER_SYSTEM], globstring[STR_VER_SYSNAMES], system, w)),
                  ADD(ra_new(g, RA_LAYOUT, VGROUP, FRAME, LAYOUT_Label, (ULONG)globstring[STR_VER_CONFIG],
                             ADD(ra_textlines(g, configfile, LALIGN_TOP)), TAG_END)),
                  ADD(ra_buttonrow(g, 1, button, 1)), CHILD_WeightedHeight, 0, TAG_END);
    if (!ra_open(g, globstring[STR_VERSION_HEADER], Window, root)) {
        ra_enddialog(g);
        return (RA_FAILED);
    }
    do event = ra_event(g, &id, &code);
    while (event == EV_NONE || event == EV_OTHER);
    ra_enddialog(g);
    return (0);
}

#define RID_GAUGE_MAX 1000

/*
 * DiskInfo: HEADS and VALUES are the eleven lines of dodiskinfo() (main12.c), USED is the used part in tenths of a
 * percent (-1 = unknown). Returns RA_FAILED, 1 = closed, or 2 when CHANGED() said that the disk has to be read again.
 */
int ra_diskinfo(short *heads, char **values, int used, int (*changed)(void))
{
    /* the lines of the two tables; line 5 (percent) is the gauge */
    static const char volume[5] = { 1, 0, 9, 8, 10 }, space[5] = { 2, 3, 4, 6, 7 };
    char *button[1] = { globstring[STR_CONTINUE] }, *names[2], *texts[2];
    struct RaGui *g;
    Object *table[2], *gauge = NULL, *root;
    int a, b, id, code, event, w = 0, w2, len[2] = { 1, 1 }, ret = RA_FAILED;

    if (!(g = ra_dialog(Window, used >= 0 ? RAF(RA_FUELGAUGE) : 0))) return (RA_FAILED);
    g->idcmp = IDCMP_DISKINSERTED | IDCMP_DISKREMOVED;
    for (a = 0; a < 11; a++) {
        len[0] += strlen(globstring[heads[a]]) + 1;
        len[1] += strlen(values[a]) + 1;
    }
    for (a = 0; a < 2; a++) {
        if (!(names[a] = ra_alloc(g, len[0])) || !(texts[a] = ra_alloc(g, len[1]))) goto end;
        names[a][0] = texts[a][0] = 0;
        for (b = 0; b < 5; b++) {
            id = a ? space[b] : volume[b];
            strcat(names[a], globstring[heads[id]]);
            strcat(texts[a], values[id]);
            if (b < 4) {
                strcat(names[a], "\n");
                strcat(texts[a], "\n");
            }
        }
        if ((w2 = ra_linewidth(g, names[a])) > w) w = w2;
    }
    if (used >= 0)
        gauge = ra_new(g, RA_FUELGAUGE, FUELGAUGE_Min, 0, FUELGAUGE_Max, RID_GAUGE_MAX, FUELGAUGE_Level, used,
                       FUELGAUGE_Percent, FALSE, FUELGAUGE_Ticks, 0, FUELGAUGE_ShortTicks, FALSE, FUELGAUGE_TickSize, 0,
                       FUELGAUGE_Justification, FGJ_CENTER, GA_Text, (ULONG)values[5], TAG_END);
    table[0] = ra_table(g, globstring[STR_RA_VOLUME], names[0], texts[0], w);
    table[1] = ra_table(g, globstring[STR_RA_SPACE], names[1], texts[1], w);
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(table[0]), ADD(table[1]), gauge ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)gauge,
                  gauge ? CHILD_MinHeight : TAG_IGNORE, g->dri->dri_Font->tf_YSize + 6,
                  ADD(ra_buttonrow(g, 1, button, 1)), CHILD_WeightedHeight, 0, TAG_END);
    if (!ra_open(g, globstring[STR_RA_DISKINFO], Window, root)) goto end;
    for (ret = 0; !ret;) {
        event = ra_event(g, &id, &code);
        if (event == EV_OTHER) {
            g->diskchange = 0;
            if (changed()) ret = 2;
        }
        else if (event != EV_NONE)
            ret = 1;
    }
end:
    ra_enddialog(g);
    return (ret);
}

/*
 * The columns of a lister: NAMES are the COUNT columns that can be hidden, bit n of *SHOWN = column n is shown.
 * Returns RA_FAILED, 0 = cancel, 1 = okay, 2 = back to the default columns.
 */
int ra_columns(char **names, int count, ULONG *shown)
{
    enum { RID_OKAY = 1, RID_DEFAULTS, RID_CANCEL, RID_CHECK };
    char *buttons[3] = { globstring[STR_OKAY], globstring[STR_RA_DEFAULTS], globstring[STR_CANCEL] };
    struct TagItem tags[24];
    struct RaGui *g;
    Object *check[16], *root;
    int a, n = 0, id, code, event, ret = -1;

    if (count > 16 || !(g = ra_dialog(Window, RAF(RA_CHECKBOX)))) return (RA_FAILED);
    tags[n].ti_Tag = LAYOUT_Orientation;
    tags[n++].ti_Data = LAYOUT_ORIENT_VERT;
    tags[n].ti_Tag = LAYOUT_BevelStyle;
    tags[n++].ti_Data = BVS_GROUP;
    tags[n].ti_Tag = LAYOUT_SpaceOuter;
    tags[n++].ti_Data = TRUE;
    for (a = 0; a < count; a++) {
        check[a] = ra_check(g, RID_CHECK + a, names[a], *shown & (1 << a));
        tags[n].ti_Tag = LAYOUT_AddChild;
        tags[n++].ti_Data = (ULONG)check[a];
    }
    tags[n].ti_Tag = TAG_END;
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(ra_newa(g, RA_LAYOUT, tags)), ADD(ra_buttonrow(g, RID_OKAY, buttons, 3)),
                  CHILD_WeightedHeight, 0, TAG_END);
    if (!ra_open(g, globstring[STR_RA_COLUMNS], Window, root)) {
        ra_enddialog(g);
        return (RA_FAILED);
    }
    while (ret < 0) {
        event = ra_event(g, &id, &code);
        if (event == EV_GADGET && id == RID_DEFAULTS)
            ret = 2;
        else if (event == EV_CANCEL || (event == EV_GADGET && id == RID_CANCEL))
            ret = 0;
        else if (event == EV_OKAY || (event == EV_GADGET && id == RID_OKAY)) {
            ret = 1;
            for (*shown = a = 0; a < count; a++)
                if (ra_get(check[a], GA_Selected)) *shown |= 1 << a;
        }
    }
    ra_enddialog(g);
    return (ret);
}

/*
 * Print picture: NAMES and VALUES describe the picture (one line each). SEL are the settings of gfxprint() (iffload.c):
 * aspect, image, shade and placement; *FORMFEED and *TITLE its check boxes. The window opens on the screen of DOpus: the
 * one of the picture has the colours and the size of the picture. Returns RA_FAILED, 0 = cancel, 1 = print.
 */
int ra_printpicture(char *names, char *values, char *sel, int *formfeed, int *title)
{
    enum { RID_PRINT = 1, RID_CANCEL, RID_FORMFEED, RID_TITLE, RID_CHOOSER };
    static const short first[4] = { STR_PORTRAIT, STR_POSITIVE, STR_BLACK_WHITE, STR_CENTER }, count[4] = { 2, 2, 3, 2 };
    char *buttons[2] = { globstring[STR_PRINT], globstring[STR_CANCEL] }, *labels[4][4];
    struct RaGui *g;
    Object *choose[4], *feed, *head, *root;
    int a, b, id, code, event, ret = -1;

    if (!(g = ra_dialog(Window, RAF(RA_CHOOSER) | RAF(RA_CHECKBOX)))) return (RA_FAILED);
    for (a = 0; a < 4; a++) {
        for (b = 0; b < count[a]; b++) labels[a][b] = globstring[first[a] + b];
        labels[a][b] = NULL;
        choose[a] = ra_chooser(g, RID_CHOOSER + a, labels[a], sel[a]);
    }
    feed = ra_check(g, RID_FORMFEED, globstring[STR_ASPECT + 4], *formfeed);
    head = ra_check(g, RID_TITLE, globstring[STR_PRINTTITLE], *title);
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(ra_table(g, globstring[STR_DESCRIPTION], names, values, ra_linewidth(g, names))),
                  ADD(ra_new(g, RA_LAYOUT, VGROUP, FRAME, LAYOUT_Label, (ULONG)globstring[STR_PRINT_CONTROL],
                             ADD(choose[0]), CHILD_Label, (ULONG)ra_label(g, globstring[STR_ASPECT]), ADD(choose[1]),
                             CHILD_Label, (ULONG)ra_label(g, globstring[STR_ASPECT + 1]), ADD(choose[2]), CHILD_Label,
                             (ULONG)ra_label(g, globstring[STR_ASPECT + 2]), ADD(choose[3]), CHILD_Label,
                             (ULONG)ra_label(g, globstring[STR_ASPECT + 3]),
                             ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(feed), ADD(head), TAG_END)), TAG_END)),
                  ADD(ra_buttonrow(g, RID_PRINT, buttons, 2)), CHILD_WeightedHeight, 0, TAG_END);
    if (!ra_open(g, globstring[STR_RA_PRINTPIC], Window, root)) {
        ra_enddialog(g);
        return (RA_FAILED);
    }
    ScreenToFront(g->win->WScreen);
    while (ret < 0) {
        event = ra_event(g, &id, &code);
        if (event == EV_CANCEL || (event == EV_GADGET && id == RID_CANCEL))
            ret = 0;
        else if (event == EV_OKAY || (event == EV_GADGET && id == RID_PRINT)) {
            ret = 1;
            for (a = 0; a < 4; a++) sel[a] = ra_get(choose[a], CHOOSER_Selected);
            *formfeed = ra_get(feed, GA_Selected) ? 1 : 0;
            *title = ra_get(head, GA_Selected) ? 1 : 0;
        }
    }
    ra_enddialog(g);
    return (ret);
}

/* A small window with TEXT and a button to abort what the caller does (printing). NULL = no ReAction. */
struct RaGui *ra_openabort(char *title, char *text, char *abort)
{
    char *button[1] = { abort };
    struct RaGui *g;
    Object *root;

    if (!(g = ra_dialog(Window, 0))) return (NULL);
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(ra_new(g, RA_LAYOUT, VGROUP, FRAME, ADD(ra_textlines(g, text, LALIGN_CENTER)), TAG_END)),
                  CHILD_MinWidth, TextLength(&Window->WScreen->RastPort, title, strlen(title)) + 70, /* the title fits */
                  ADD(ra_buttonrow(g, 1, button, 1)), CHILD_WeightedHeight, 0, TAG_END);
    if (ra_open(g, title, Window, root)) return (g);
    ra_enddialog(g);
    return (NULL);
}

/* The signals of its window. */
ULONG ra_abortsig(struct RaGui *g)
{
    return (g->sigmask);
}

/* Was the button of ra_openabort() used? Never waits. */
int ra_checkabort(struct RaGui *g)
{
    ULONG event;
    int code, ret = 0;

    while ((event = ra_poll(g, &code)) != WMHI_LASTMSG) {
        event &= WMHI_CLASSMASK | WMHI_KEYMASK;
        if ((event & WMHI_CLASSMASK) == WMHI_GADGETUP || (event & WMHI_CLASSMASK) == WMHI_CLOSEWINDOW ||
            event == (WMHI_VANILLAKEY | 27))
            ret = 1;
    }
    return (ret);
}

void ra_closeabort(struct RaGui *g)
{
    ra_enddialog(g);
}
