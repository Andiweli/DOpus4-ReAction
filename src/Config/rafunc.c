/*
 * rafunc.c - ReAction windows of ConfigOpus: the function editor (buttons, menus, hotkeys, file types), the editor for
 * file classes, and the lists of commands. The logic is the one of main3.c and main5.c. GPL, see ../ra/ra.h.
 */

#include "config.h"
#include <ctype.h>
#include "cfgra.h"

#define LINELEN 150

/* ---------------------------------------------------------------- lists to choose from */

/* "Name     -     description" as "Name<tab>description". */
static void tidy(char *out, char *in)
{
    char *p = strstr(in, " - ");

    if (!p) {
        strncpy(out, in, 99);
        out[99] = 0;
        return;
    }
    LStrnCpy(out, in, p - in);
    out[p - in] = 0;
    for (; *out && *out != ' '; out++);
    for (p += 3; *p == ' '; p++);
    *out++ = '\t';
    LStrnCpy(out, p, 70);
    out[70] = 0;
}

/* funcrequester(): choose something for BUF. Returns the number of the line + 1, or 1 for a file; 0 = cancelled. */
int ra_funcrequester(int type, char *buf, char *title)
{
    char **items, **show = NULL, *mem = NULL, *p;
    int a, num, item = -1;

    switch (type) {
        case FREQ_FILETYPE: items = classopslist; break;
        case FREQ_FILECLASS: items = fileclasslist; break;
        case FREQ_ARGREQ: items = arglist; break;
        case FT_INTERNAL: items = commandlist; break;
        case FREQ_PATHREQ: return (system_requester(buf, NULL, NULL, 1));
        case FREQ_GENERIC: return (system_requester(buf, NULL, NULL, 0));
        default:
            buf[0] = 0;
            if (type < 0 || type > 4 || !system_requester(buf, defdir[type], NULL, 0)) return (0);
            return (buf[0] != 0);
    }
    if (!items) return (0);
    for (num = 0; items[num]; num++);
    if (type != FREQ_FILECLASS && type != FREQ_ARGREQ && (show = AllocVec((num + 1) * sizeof(char *), MEMF_CLEAR)) &&
        (mem = AllocVec(num * 100 + 1, MEMF_CLEAR))) {
        for (a = 0; a < num; a++) {
            show[a] = mem + a * 100;
            tidy(show[a], items[a]);
        }
    }
    if (!num || !cra_list(cra_nodots(title), mem ? show : items, NULL, &item, 14)) item = -1;
    if (mem) FreeVec(mem);
    if (show) FreeVec(show);
    if (item >= 0 && buf) {
        strcpy(buf, items[item]);
        if ((p = strchr(buf, ' '))) *p = 0;
    }
    return (item + 1);
}

/* ---------------------------------------------------------------- function editor */

enum {
    FE_NAME = ID_USER, FE_KEY, FE_LIST, FE_FLAGS, FE_TYPE, FE_TEXT, FE_REQ, FE_ARG, FE_NEW, FE_DUP, FE_UP, FE_DOWN,
    FE_DELETE, FE_STACK, FE_PRI, FE_DELAY, FE_CUT, FE_COPY, FE_PASTE, FE_ERASE, FE_CLEARCLIPS, FE_EVENTS, FE_ACTION,
    FE_CLASS, FE_SAMPLE, FE_HEADING, FE_FG = 100, FE_BG = 120
};

struct FuncEd {
    struct RaGui *g;
    int type, first;         /* CFG_...; first type of an entry */
    struct dopusfunction func; /* the function that is edited */
    USHORT code, qual;       /* its key */
    char *funclist[MAXFUNCS + 1], functype[MAXFUNCS], *lines[MAXFUNCS + 1], line[MAXFUNCS][LINELEN];
    int num, sel;
    char flagsel[NUMFLAGS], *flaglines[NUMFLAGS + 1], flagline[NUMFLAGS][50];
    int flagmap[NUMFLAGS], numflags;
    char keytext[80], sample[80];
    struct CraColours fg, bg;
    Object *name, *key, *preview, *list, *flags, *typegad, *text, *req, *arg, *stack, *pri, *delay, *events, *action;
    Object *heading; /* the check box of a button, or NULL */
};

static void fe_lines(struct FuncEd *f)
{
    int a;

    for (a = 0; a < MAXFUNCS && f->funclist[a]; a++) {
        lsprintf(f->line[a], "%s\t", functypestr[(int)f->functype[a]]);
        StrConcat(f->line[a], f->funclist[a], LINELEN - 2);
        f->lines[a] = f->line[a];
    }
    f->lines[f->num = a] = NULL;
}

static void fe_flaglines(struct FuncEd *f)
{
    int a;

    for (a = 0; a < f->numflags; a++) {
        lsprintf(f->flagline[a], "%s%s", (f->flagsel[f->flagmap[a]] & LVARRAY_SELECTED) ? "[x] " : "[  ] ",
                 gadflaglist[f->flagmap[a]]);
        f->flaglines[a] = f->flagline[a];
    }
    f->flaglines[a] = NULL;
}

static void fe_keytext(struct FuncEd *f)
{
    int none = (f->type == CFG_HOTKEYS) ? (!f->code || f->code == (USHORT)~0) : (f->code == 0xff || !f->code);

    f->keytext[0] = 0;
    if (!none || f->qual) RawkeyToStr(f->code, f->qual, f->keytext, NULL, 79);
    if (!f->keytext[0]) strcpy(f->keytext, cfg_string[STR_RA_NOHOTKEY]);
}

static void fe_remove(struct FuncEd *f, int n)
{
    int a;

    freestring(f->funclist[n]);
    for (a = n; a < MAXFUNCS - 1; a++) {
        f->funclist[a] = f->funclist[a + 1];
        f->functype[a] = f->functype[a + 1];
    }
    f->funclist[MAXFUNCS - 1] = NULL;
    f->num--;
}

static int fe_insert(struct FuncEd *f, int n, char *text, int type)
{
    int a;
    char *new;

    if (f->num >= MAXFUNCS || !(new = getcopy(text, -1, NULL))) {
        DisplayBeep(NULL);
        return (0);
    }
    for (a = MAXFUNCS - 1; a > n; a--) {
        f->funclist[a] = f->funclist[a - 1];
        f->functype[a] = f->functype[a - 1];
    }
    f->funclist[n] = new;
    f->functype[n] = type;
    f->num++;
    return (1);
}

/* Take over the text and the type of the entry that is edited. An empty one is removed: then 1 is returned. */
static int fe_store(struct FuncEd *f)
{
    char buf[256], *new;

    if (f->sel < 0) return (0);
    ra_getstring(f->text, buf, 256);
    if (!buf[0]) {
        fe_remove(f, f->sel);
        f->sel = -1;
        return (1);
    }
    f->functype[f->sel] = ra_get(f->typegad, CHOOSER_Selected) + f->first;
    if (strcmp(buf, f->funclist[f->sel]) && (new = getcopy(buf, -1, NULL))) {
        freestring(f->funclist[f->sel]);
        f->funclist[f->sel] = new;
    }
    return (0);
}

/* Show the list, and entry SEL (or none: -1) for editing. */
static void fe_show(struct FuncEd *f, int sel)
{
    struct RaGui *g = f->g;
    int off;

    fe_lines(f);
    if (sel >= f->num) sel = f->num - 1;
    f->sel = sel;
    off = (sel < 0);
    ra_listset(g, f->list, f->lines, sel);
    ra_set(g, f->text, STRINGA_TextVal, (ULONG)(off ? "" : f->funclist[sel]), GA_Disabled, off, TAG_END);
    ra_choose(g, f->typegad, off ? 0 : f->functype[sel] - f->first);
    ra_set(g, f->typegad, GA_Disabled, off, TAG_END);
    ra_set(g, f->req, GA_Disabled, off, TAG_END);
    ra_set(g, f->arg, GA_Disabled, off, TAG_END);
}

/* The name, the numbers, the flags, the colours and the key as they are in F and in the edit_... buffers. */
static void fe_values(struct FuncEd *f)
{
    struct RaGui *g = f->g;

    ra_set(g, f->stack, STRINGA_TextVal, (ULONG)edit_stackbuf, TAG_END);
    ra_set(g, f->pri, STRINGA_TextVal, (ULONG)edit_prioritybuf, TAG_END);
    ra_set(g, f->delay, STRINGA_TextVal, (ULONG)edit_delaybuf, TAG_END);
    fe_flaglines(f);
    ra_listset(g, f->flags, f->flaglines, -1);
    if (f->action) ra_set(g, f->action, STRINGA_TextVal, (ULONG)edit_actionbuf, TAG_END);
    if (f->name) {
        ra_set(g, f->name, STRINGA_TextVal, (ULONG)edit_namebuf, TAG_END);
        fe_keytext(f);
        ra_set(g, f->key, GA_Text, (ULONG)f->keytext, TAG_END);
    }
    if (f->preview) {
        LStrnCpy(f->sample, edit_namebuf, 14);
        f->sample[14] = 0;
        cra_setcolour(g, &f->fg, f->func.fpen, NULL);
        cra_setcolour(g, &f->bg, f->func.bpen, NULL);
        ra_set(g, f->preview, GA_Text, (ULONG)f->sample, BUTTON_TextPen, cra_pen(f->func.fpen), BUTTON_BackgroundPen,
               cra_pen(f->func.bpen), TAG_END);
    }
}

/* What the gadgets show, into the edit_... buffers. */
static void fe_read(struct FuncEd *f)
{
    ra_getstring(f->stack, edit_stackbuf, sizeof(edit_stackbuf));
    ra_getstring(f->pri, edit_prioritybuf, sizeof(edit_prioritybuf));
    ra_getstring(f->delay, edit_delaybuf, sizeof(edit_delaybuf));
    if (f->name) ra_getstring(f->name, edit_namebuf, (f->type == CFG_HOTKEYS) ? 40 : 65);
    if (f->action) ra_getstring(f->action, edit_actionbuf, sizeof(edit_actionbuf));
}

/* The function of event EVENT into the edit_... buffers and the lists. */
static void fe_loadevent(struct FuncEd *f, struct dopusfiletype *ftype, int event)
{
    freefunclist(f->funclist);
    if (ftype) getfiletypefunc(&f->func, ftype, event);
    makefunclist(f->func.function, f->funclist, f->functype);
    makeselflags(f->func.which, f->flagsel);
    lsprintf(edit_stackbuf, "%ld", f->func.stack);
    lsprintf(edit_prioritybuf, "%ld", f->func.pri);
    lsprintf(edit_delaybuf, "%ld", f->func.delay);
}

/* The opposite. */
static void fe_saveevent(struct FuncEd *f, struct dopusfiletype *ftype, int event)
{
    fe_store(f);
    fe_read(f);
    freefunction(&f->func);
    f->func.function = compilefunclist(f->funclist, f->functype, NULL);
    f->func.which = getselflags(f->flagsel);
    if (f->heading && ra_get(f->heading, GA_Selected)) f->func.which |= FLAG_HEADING;
    f->func.stack = atoi(edit_stackbuf);
    if (f->func.stack < 4000) f->func.stack = 4000;
    if (atoi(edit_prioritybuf) < -127)
        f->func.pri = -127;
    else
        f->func.pri = (atoi(edit_prioritybuf) > 127) ? 127 : atoi(edit_prioritybuf);
    f->func.delay = atoi(edit_delaybuf);
    if (f->func.delay < -1) f->func.delay = -1;
    if (f->func.delay > 60) f->func.delay = 60;
    if (ftype) {
        makefiletypefunc(&f->func, ftype, event);
        fixfunctypelist(ftype);
    }
}

/* Files dropped on the icon or the window: programs to start. */
static void fe_dropped(struct FuncEd *f)
{
    char buf[256];
    int a, new = 0;

    while ((appmsg = (struct AppMessage *)GetMsg(appport))) {
        for (a = 0; appmsg->am_ID == MY_APPOBJECT && a < appmsg->am_NumArgs; a++) {
            if (!appmsg->am_ArgList[a].wa_Name[0]) continue;
            if (!new) fe_store(f);
            PathName(appmsg->am_ArgList[a].wa_Lock, buf, 256);
            TackOn(buf, appmsg->am_ArgList[a].wa_Name, 256);
            if (!fe_insert(f, f->num, buf, FT_WORKBENCH)) break;
            new = 1;
        }
        ReplyMsg((struct Message *)appmsg);
    }
    if (new) {
        fe_show(f, f->num - 1);
        if (Screen) ScreenToFront(Screen);
        ActivateWindow(Window);
    }
}

/* Ask for a command, a file or an argument and insert it where the cursor is. */
static void fe_request(struct FuncEd *f, int arg)
{
    char buf[600], text[256];
    int type = ra_get(f->typegad, CHOOSER_Selected) + f->first, pos;

    buf[0] = 0;
    if (!ra_funcrequester(arg ? FREQ_ARGREQ : type, buf, cfg_string[arg ? STR_ARGUMENT_CONTROL_SEQUENCES
                                                                         : STR_AVAILABLE_COMMANDS]))
        return;
    ra_getstring(f->text, text, 256);
    pos = ra_get(f->text, STRINGA_BufferPos);
    if (pos < 0 || pos > (int)strlen(text)) pos = strlen(text);
    buf[255] = 0;
    if (arg || type != FT_INTERNAL) strcat(buf, " ");
    if (strlen(text) + strlen(buf) > 255) {
        DisplayBeep(NULL);
        return;
    }
    strcat(buf, text + pos);
    strcpy(text + pos, buf);
    ra_set(f->g, f->text, STRINGA_TextVal, (ULONG)text, TAG_END);
}

static void clearclips(void)
{
    LFreeRemember(&clipkey);
    firstclip = NULL;
    clipcount = 0;
    DeleteFile("t:configopus.clip");
}

static Object *numgad(struct RaGui *g, int id, char *text, int size)
{
    return (ra_string(g, id, text, size, size));
}

/* CFG_GADGET with DATA != NULL: the function of the right mouse button, it cannot make the button a heading. */
int ra_editfunction(struct dopusfunction *func, int type, APTR data)
{
    struct dopusfiletype *ftype = (type == CFG_FILETYPE) ? data : NULL, *keep = NULL;
    struct dopushotkey *hotkey = (type == CFG_HOTKEYS) ? data : NULL;
    struct RaGui *g;
    struct FuncEd *f;
    struct CraTags t;
    struct fileclass fclass;
    Object *root, *row, *buttons;
    char *text[5], *title, *types[7];
    int tall = 0;
    int a, id, code, r = 0, event = 0, done = 0;

    if (!(g = cra_begin(RAF(RA_STRING) | RAF(RA_CHECKBOX) | RAF(RA_CHOOSER) | RAF(RA_LISTBROWSER)))) return (0);
    if (!(f = ra_alloc(g, sizeof(struct FuncEd))) || (ftype && !(keep = ra_alloc(g, sizeof(struct dopusfiletype))))) {
        cra_end(g);
        return (0);
    }
    f->g = g;
    f->type = type;
    f->first = hotkey ? 1 : 0;
    f->sel = -1;
    f->func = *func;
    f->func.function = NULL;
    edit_actionbuf[0] = 0;
    makehelpname(cfg_string[STR_EDIT]);
    for (a = 0; a < NUMFLAGS; a++)
        if (!hotkey || gadflagvals[a] == FF_OUTPUTWIN || gadflagvals[a] == FF_NOQUOTE ||
            gadflagvals[a] == FF_SHELLSTARTUP || gadflagvals[a] == FF_DOPUSSTARTUP)
            f->flagmap[f->numflags++] = a;
    if (ftype) {
        *keep = *ftype;
        event = fixfunctypelist(ftype);
        fe_loadevent(f, ftype, event);
        title = ra_alloc(g, 100);
        if (title) {
            lsprintf(title, "%s: %s", cfg_string[STR_FILETYPE_CLASS], ftype->type);
            if (ftype->typeid[0]) lsprintf(title + strlen(title), " (%s)", ftype->typeid);
        }
    }
    else {
        f->func.function = getcopy(func->function, -1, NULL);
        fe_loadevent(f, NULL, 0);
        edit_namebuf[0] = 0;
        if (hotkey) {
            strcpy(edit_namebuf, hotkey->name);
            f->code = hotkey->code;
            f->qual = hotkey->qualifier;
        }
        else {
            if (((struct newdopusfunction *)func)->name)
                LStrnCpy(edit_namebuf, ((struct newdopusfunction *)func)->name, 64);
            edit_namebuf[64] = 0;
            f->code = func->key;
            f->qual = func->qual;
        }
        title = cfg_string[hotkey ? STR_HOTKEY_EDIT_SCREEN
                                  : ((type == CFG_MENU) ? STR_MENU_ITEM_EDIT_SCREEN : STR_GADGET_EDIT_SCREEN)];
    }
    fe_lines(f);
    fe_flaglines(f);

    t.n = 0;
    cra_tag(&t, LAYOUT_Orientation, LAYOUT_ORIENT_VERT);
    if (ftype) {
        f->events = ra_listbrowser(g, FE_EVENTS, functypelist, event);
        f->action = ra_string(g, FE_ACTION, edit_actionbuf, 40, 20);
        row = ra_new(g, RA_LAYOUT, VGROUP, ADD(ra_new(g, RA_LAYOUT, VGROUP, ADD(f->action), CHILD_Label,
                                                      (ULONG)ra_label(g, cfg_string[STR_EDIT_ACTION]), TAG_END)),
                     CHILD_WeightedHeight, 0, ADD(ra_button(g, FE_CLASS, cfg_string[STR_EDIT_CLASS])),
                     CHILD_WeightedHeight, 0, ADD(cra_filler(g)), TAG_END);
        cra_tag(&t, LAYOUT_AddChild,
                (ULONG)ra_new(g, RA_LAYOUT, HGROUP, ADD(f->events), CHILD_MinHeight,
                              5 * (g->dri->dri_Font->tf_YSize + 1) + 4, CHILD_MinWidth, 30 * g->dri->dri_Font->tf_XSize + 34,
                              ADD(row), CHILD_WeightedWidth, 45, TAG_END));
        cra_tag(&t, CHILD_WeightedHeight, 40);
    }
    else {
        f->name = ra_string(g, FE_NAME, edit_namebuf, hotkey ? 40 : 65, 20);
        fe_keytext(f);
        g->keymode = RA_NOKEY;
        f->key = ra_button(g, FE_KEY, f->keytext);
        g->keymode = RA_AUTOKEY;
        ra_set(g, f->key, GA_Underscore, 0, TAG_END);
        if (!hotkey)
            f->preview = ra_new(g, RA_BUTTON, GA_ID, FE_SAMPLE, GA_ReadOnly, TRUE, GA_Underscore, 0, GA_Text,
                                (ULONG)((screen_depth > 3) ? "MMMMM" : "MMMMMMMMMMMM"), TAG_END);
        /* 16 colours: a line for each and one for the sample, or on a low screen the sample next to the name */
        tall = (screen_depth > 3 && !g->compact);
        a = (screen_depth > 3 && g->compact && f->preview);
        row = ra_new(g, RA_LAYOUT, HGROUP, ADD(f->name), CHILD_Label, (ULONG)ra_label(g, cfg_string[STR_EDIT_NAME]),
                     ADD(f->key), CHILD_Label,
                     (ULONG)ra_label(g, cfg_string[hotkey ? STR_HOTKEY_USCORE : STR_SHORTCUT_KEY]),
                     a ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)f->preview, a ? CHILD_WeightedWidth : TAG_IGNORE, 0,
                     TAG_END);
        cra_tag(&t, LAYOUT_AddChild, (ULONG)row);
        cra_tag(&t, CHILD_WeightedHeight, 0);
        if (!hotkey) {
            a = (screen_depth > 3);
            row = ra_new(g, RA_LAYOUT, LAYOUT_Orientation, tall ? LAYOUT_ORIENT_VERT : LAYOUT_ORIENT_HORIZ,
                         ADD(cra_colours(g, &f->fg, FE_FG, f->func.fpen)), CHILD_Label,
                         (ULONG)ra_label(g, cfg_string[STR_RA_TEXTCOLOUR]),
                         ADD(cra_colours(g, &f->bg, FE_BG, f->func.bpen)), CHILD_Label,
                         (ULONG)ra_label(g, cfg_string[STR_RA_BACKCOLOUR]), a ? TAG_IGNORE : LAYOUT_AddChild,
                         (ULONG)f->preview, a ? TAG_IGNORE : CHILD_WeightedWidth, 0, TAG_END);
            cra_tag(&t, LAYOUT_AddChild, (ULONG)row);
            cra_tag(&t, CHILD_WeightedHeight, 0);
            if (type == CFG_GADGET && !data)
                f->heading = ra_check(g, FE_HEADING, cfg_string[STR_RA_HEADING], func->which & FLAG_HEADING);
            if (tall && f->heading) {
                cra_tag(&t, LAYOUT_AddChild,
                        (ULONG)ra_new(g, RA_LAYOUT, HGROUP, ADD(f->preview), ADD(f->heading), CHILD_WeightedWidth, 0, TAG_END));
                cra_tag(&t, CHILD_WeightedHeight, 0);
            }
            else if (tall || f->heading) {
                cra_tag(&t, LAYOUT_AddChild, (ULONG)(tall ? f->preview : f->heading));
                cra_tag(&t, CHILD_WeightedHeight, 0);
            }
        }
    }

    f->list = ra_listcolumns(g, FE_LIST, f->lines, -1, 28);
    for (a = f->first; functypestr[a]; a++) types[a - f->first] = functypestr[a];
    types[a - f->first] = NULL;
    f->typegad = ra_chooser(g, FE_TYPE, types, 0);
    f->text = ra_string(g, FE_TEXT, "", 256, 20);
    f->req = ra_button(g, FE_REQ, "...");
    f->arg = ra_button(g, FE_ARG, "{ }");
    row = ra_new(g, RA_LAYOUT, HGROUP, ADD(f->typegad), CHILD_WeightedWidth, 0, ADD(f->text), ADD(f->req),
                 CHILD_WeightedWidth, 0, ADD(f->arg), CHILD_WeightedWidth, 0, TAG_END);
    text[0] = cfg_string[STR_EDIT_NEWENTRY];
    text[1] = cfg_string[STR_EDIT_DUPLICATE];
    text[2] = cfg_string[STR_FCOL_UP];
    text[3] = cfg_string[STR_RA_DOWN];
    text[4] = cfg_string[STR_OPERATION_DELETE];
    buttons = ra_buttonrow(g, FE_NEW, text, 5);

    f->flags = ra_listbrowser(g, FE_FLAGS, f->flaglines, -1);
    for (a = id = 0; a < f->numflags; a++)
        if ((code = cra_width(g, f->flagline[a])) > id) id = code;
    cra_tag(&t, LAYOUT_AddChild,
            (ULONG)ra_new(g, RA_LAYOUT, HGROUP, ADD(f->list), ADD(f->flags), CHILD_MinWidth, id + 34,
                          CHILD_WeightedWidth, 0, TAG_END));
    cra_tag(&t, CHILD_MinHeight, ftype ? 50 : 66);
    cra_tag(&t, LAYOUT_AddChild, (ULONG)row);
    cra_tag(&t, CHILD_WeightedHeight, 0);
    cra_tag(&t, LAYOUT_AddChild, (ULONG)buttons);
    cra_tag(&t, CHILD_WeightedHeight, 0);
    f->stack = numgad(g, FE_STACK, edit_stackbuf, 7);
    f->pri = numgad(g, FE_PRI, edit_prioritybuf, 5);
    f->delay = numgad(g, FE_DELAY, edit_delaybuf, 3);
    row = ra_new(g, RA_LAYOUT, HGROUP, ADD(f->stack), CHILD_Label, (ULONG)ra_label(g, cfg_string[STR_EDIT_STACKSIZE]),
                 ADD(f->pri), CHILD_Label, (ULONG)ra_label(g, cfg_string[STR_EDIT_PRIORITY]), ADD(f->delay),
                 CHILD_Label, (ULONG)ra_label(g, cfg_string[STR_EDIT_CLOSEDELAY]), TAG_END);
    cra_tag(&t, LAYOUT_AddChild, (ULONG)row);
    cra_tag(&t, CHILD_WeightedHeight, 0);

    text[0] = cfg_string[STR_MENU_CUT];
    text[1] = cfg_string[STR_MENU_COPY];
    text[2] = cfg_string[STR_MENU_PASTE];
    text[3] = cfg_string[STR_MENU_ERASE];
    text[4] = cfg_string[STR_MENU_CLEARCLIPS];
    cra_tag(&t, LAYOUT_AddChild, (ULONG)ra_new(g, RA_LAYOUT, HGROUP, ADD(ra_buttonrow(g, FE_CUT, text, 5)), CHILD_Label,
                                               (ULONG)ra_label(g, cfg_string[STR_RA_CLIPBOARD]), TAG_END));
    cra_tag(&t, CHILD_WeightedHeight, 0);

    g->freeheight = 1;
    if (appport) g->extrasig = 1L << appport->mp_SigBit;
    root = cra_root(g, cra_layout(g, &t), 0);
    if (cra_open(g, title, root)) {
        fe_values(f);
        fe_show(f, -1);
        if (appport) add_appobject(1);
        while (!done) {
            id = 0;
            switch (cra_event(g, &id, &code)) {
                case EV_OTHER:
                    if (appobject) fe_dropped(f);
                    break;
                case EV_CANCEL: done = 1; break;
                case EV_OKAY:
                    if (!id) break; /* Return: too easy to leave by mistake */
                    done = r = 1;
                    break;
                case EV_GADGET:
                    if (f->preview && (cra_colourevent(g, &f->fg, id, NULL) || cra_colourevent(g, &f->bg, id, NULL))) {
                        f->func.fpen = f->fg.sel;
                        f->func.bpen = f->bg.sel;
                        ra_set(g, f->preview, BUTTON_TextPen, cra_pen(f->func.fpen), BUTTON_BackgroundPen,
                               cra_pen(f->func.bpen), TAG_END);
                        break;
                    }
                    switch (id) {
                        case FE_NAME:
                            if (!f->preview) break;
                            ra_getstring(f->name, f->sample, 15);
                            ra_set(g, f->preview, GA_Text, (ULONG)f->sample, TAG_END);
                            break;
                        case FE_KEY:
                            a = cra_capturekey(cfg_string[STR_KEYS_PRESS], &f->code, &f->qual);
                            if (!a) break;
                            if (a == 2) {
                                f->code = hotkey ? 0 : 0xff;
                                f->qual = 0;
                            }
                            fe_keytext(f);
                            ra_set(g, f->key, GA_Text, (ULONG)f->keytext, TAG_END);
                            break;
                        case FE_LIST:
                            a = (LONG)ra_get(f->list, LISTBROWSER_Selected);
                            if (a < 0 || a >= f->num || a == f->sel) break;
                            id = f->sel;
                            if (fe_store(f) && id < a) a--;
                            fe_show(f, a);
                            break;
                        case FE_FLAGS:
                            a = (LONG)ra_get(f->flags, LISTBROWSER_Selected);
                            if (a < 0 || a >= f->numflags) break;
                            f->flagsel[f->flagmap[a]] ^= LVARRAY_SELECTED;
                            checkmutflags(f->flagsel, f->flagmap[a]);
                            fe_flaglines(f);
                            ra_listset(g, f->flags, f->flaglines, a);
                            break;
                        case FE_TYPE:
                        case FE_TEXT:
                            a = f->sel;
                            if (a < 0) break;
                            if (id == FE_TYPE) { /* a new entry is still empty */
                                f->functype[a] = ra_get(f->typegad, CHOOSER_Selected) + f->first;
                                fe_lines(f);
                                ra_listset(g, f->list, f->lines, a);
                                break;
                            }
                            fe_show(f, fe_store(f) ? -1 : a);
                            break;
                        case FE_REQ:
                        case FE_ARG:
                            if (f->sel < 0) break;
                            fe_request(f, id == FE_ARG);
                            a = f->sel;
                            ra_getstring(f->text, f->sample + 20, 2);
                            if (f->sample[20]) fe_store(f);
                            fe_show(f, a);
                            break;
                        case FE_NEW:
                            a = f->sel;
                            if (!fe_store(f)) a++;
                            if (a <= 0 && f->sel < 0) a = f->num;
                            fe_show(f, fe_insert(f, a, "", f->first) ? a : -1);
                            ra_activate(g, root, f->text);
                            break;
                        case FE_DUP:
                            if (f->sel < 0 || fe_store(f)) {
                                fe_show(f, -1);
                                break;
                            }
                            a = f->sel;
                            if (fe_insert(f, a + 1, f->funclist[a], f->functype[a])) a++;
                            fe_show(f, a);
                            break;
                        case FE_UP:
                        case FE_DOWN:
                            if (f->sel < 0) break;
                            if (fe_store(f)) {
                                fe_show(f, -1);
                                break;
                            }
                            a = f->sel + ((id == FE_UP) ? -1 : 1);
                            if (a >= 0 && a < f->num) {
                                char *s = f->funclist[a], ty = f->functype[a];

                                f->funclist[a] = f->funclist[f->sel];
                                f->functype[a] = f->functype[f->sel];
                                f->funclist[f->sel] = s;
                                f->functype[f->sel] = ty;
                                f->sel = a;
                            }
                            fe_show(f, f->sel);
                            break;
                        case FE_DELETE:
                            if (f->sel < 0) break;
                            fe_remove(f, f->sel);
                            fe_show(f, -1);
                            break;
                        case FE_CUT:
                        case FE_COPY:
                        case FE_PASTE:
                        case FE_ERASE:
                            a = f->sel;
                            if (fe_store(f)) a = -1;
                            fe_read(f);
                            if (ftype) {
                                LStrnCpy(edit_namebuf, ftype->type, 22);
                                edit_namebuf[22] = 0;
                                lsprintf(edit_namebuf + strlen(edit_namebuf), " (%ld)", event + 1);
                            }
                            f->func.key = 0xff;
                            for (code = 0; code < MAXFUNCS; code++) f->lines[code] = f->line[code];
                            if (id == FE_CUT || id == FE_COPY) copytoclip(&f->func, f->funclist, f->functype, f->flagsel);
                            if (id == FE_PASTE) {
                                if (!pasteclip(&f->func, f->funclist, f->functype, f->lines, f->flagsel)) {
                                    fe_show(f, a);
                                    break;
                                }
                            }
                            else if (id != FE_COPY)
                                erasefunction(&f->func, f->funclist, f->lines, f->flagsel);
                            if (id != FE_COPY) {
                                a = -1;
                                if (f->func.key != 0xff && !hotkey) { /* the key is not kept either */
                                    f->code = 0xff;
                                    f->qual = 0;
                                }
                                edit_namebuf[hotkey ? 39 : 64] = 0;
                                fe_values(f);
                            }
                            fe_show(f, a);
                            break;
                        case FE_CLEARCLIPS:
                            if (request(cfg_string[STR_REALLY_CLEAR_CLIPS])) clearclips();
                            break;
                        case FE_EVENTS:
                            a = (LONG)ra_get(f->events, LISTBROWSER_Selected);
                            if (a == event || a < 0 || a >= FILETYPE_FUNCNUM || !functypelist[a]) break;
                            fe_saveevent(f, ftype, event);
                            fe_loadevent(f, ftype, event = a);
                            ra_listset(g, f->events, functypelist, event);
                            fe_values(f);
                            fe_show(f, -1);
                            break;
                        case FE_CLASS:
                            memset(&fclass, 0, sizeof(fclass));
                            strcpy(fclass.type, ftype->type);
                            strcpy(fclass.typeid, ftype->typeid);
                            if (!(fclass.recognition = getcopy(ftype->recognition ? (char *)ftype->recognition : "", -1,
                                                               NULL)))
                                break;
                            fe_store(f);
                            fe_read(f); /* the class editor uses the same buffers */
                            strcpy(f->sample, edit_actionbuf);
                            if (ra_editfileclass(&fclass, 0)) {
                                ftype->recognition = getcopy(fclass.recognition, -1, &typekey);
                                strcpy(ftype->type, fclass.type);
                                strcpy(ftype->typeid, fclass.typeid);
                            }
                            freestring(fclass.recognition);
                            fe_show(f, f->sel);
                            break;
                    }
                    break;
            }
        }
        if (appobject) rem_appobject(1);
        if (r) {
            fe_saveevent(f, ftype, event);
            if (!ftype) {
                freefunction(func);
                func->function = f->func.function;
                f->func.function = NULL;
                func->which = f->func.which;
                func->stack = f->func.stack;
                func->pri = f->func.pri;
                func->delay = f->func.delay;
                if (hotkey) {
                    strcpy(hotkey->name, edit_namebuf);
                    hotkey->code = f->code;
                    hotkey->qualifier = f->qual;
                }
                else {
                    func->fpen = f->func.fpen;
                    func->bpen = f->func.bpen;
                    func->key = f->code;
                    func->qual = f->qual;
                    freestring(((struct newdopusfunction *)func)->name);
                    ((struct newdopusfunction *)func)->name = getcopy(edit_namebuf, -1, NULL);
                }
            }
        }
        else if (ftype) { /* the functions belong to the caller, everything else is restored here */
            for (a = 0; a < FILETYPE_FUNCNUM; a++) keep->function[a] = ftype->function[a];
            keep->next = ftype->next;
            *ftype = *keep;
        }
    }
    freefunclist(f->funclist);
    freefunction(&f->func);
    cra_end(g);
    makehelpname((char *)-1);
    return (r);
}

/* ---------------------------------------------------------------- file viewer */

/* Topaz 8: hexadecimal lines need a font with characters of the same width. */
static struct TextAttr topaz = { (STRPTR)"topaz.font", 8, 0, 0 };

enum { FV_LIST = ID_USER, FV_NAME, FV_REQ, FV_MARK, FV_BYTE = 60 };

/* Look at the first 4096 bytes of a file: position and offset are needed for the commands of a class. */
static void ra_fileviewer(void)
{
    static char pos_text[40], off_text[40];
    struct RaGui *g;
    struct CraTags t;
    Object *root, *name, *list, *byte[16], *postext, *offtext, *row, *font;
    char **lines, *mem, (*hex)[4], *p;
    UBYTE *buf;
    int a, b, id, code, done = 0, num = 0, size = 0, line = -1, pos = -1, mark = 0, load = 0;
    BPTR file;

    if (!(g = cra_begin(RAF(RA_STRING) | RAF(RA_LISTBROWSER)))) return;
    buf = ra_alloc(g, 4096);
    lines = ra_alloc(g, 257 * sizeof(char *));
    mem = ra_alloc(g, 256 * 66);
    hex = ra_alloc(g, 16 * 4);
    if (!buf || !lines || !mem || !hex) {
        cra_end(g);
        return;
    }
    name = ra_string(g, FV_NAME, edit_pathbuf, 256, 30);
    row = ra_new(g, RA_LAYOUT, HGROUP, ADD(name), CHILD_Label,
                 (ULONG)ra_label(g, cfg_string[STR_EDITCLASS_FILEVIEWER]), ADD(ra_button(g, FV_REQ, "...")),
                 CHILD_WeightedWidth, 0, TAG_END);
    list = ra_listbrowser(g, FV_LIST, lines, -1);
    ra_set(g, list, GA_TextAttr, (ULONG)&topaz, TAG_END);
    t.n = 0;
    cra_tag(&t, LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ);
    cra_tag(&t, LAYOUT_EvenSize, TRUE);
    cra_tag(&t, LAYOUT_InnerSpacing, 0);
    g->keymode = RA_NOKEY;
    for (a = 0; a < 16; a++) {
        strcpy(hex[a], "--");
        byte[a] = ra_button(g, FV_BYTE + a, hex[a]);
        cra_tag(&t, LAYOUT_AddChild, (ULONG)byte[a]);
    }
    g->keymode = RA_AUTOKEY;
    postext = ra_infobox(g);
    offtext = ra_infobox(g);
    font = ra_new(g, RA_LAYOUT, HGROUP, ADD(postext), CHILD_Label, (ULONG)ra_label(g, cfg_string[STR_POSITION]),
                  ADD(offtext), CHILD_Label, (ULONG)ra_label(g, cfg_string[STR_OFFSET]),
                  ADD(ra_button(g, FV_MARK, cfg_string[STR_RA_COUNTFROM])), CHILD_WeightedWidth, 0, TAG_END);
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(row), CHILD_WeightedHeight, 0, ADD(list), CHILD_MinWidth, 62 * 8 + 30,
                  CHILD_MinHeight, 90, ADD(cra_layout(g, &t)), CHILD_WeightedHeight, 0, ADD(font),
                  CHILD_WeightedHeight, 0, ADD(cra_first(g, ID_OKAY, STR_OKAY)), CHILD_WeightedHeight, 0,
                  TAG_END);
    g->freeheight = 1;
    if (cra_open(g, cfg_string[STR_FILE_CLASS_EDIT_SCREEN], root)) {
        load = (edit_pathbuf[0] != 0);
        if (!load) ra_activate(g, root, name);
        while (!done) {
            if (load) {
                load = 0;
                ra_getstring(name, edit_pathbuf, 256);
                num = 0;
                line = pos = -1;
                mark = 0;
                if ((file = Open(edit_pathbuf, MODE_OLDFILE))) {
                    memset(buf, 0, 4096);
                    size = Read(file, buf, 4096);
                    Close(file);
                    if (size < 0) size = 0;
                    for (; num * 16 < size; num++) {
                        lines[num] = p = mem + num * 66;
                        lsprintf(p, "%08lx: ", num * 16);
                        for (b = 0; b < 4; b++)
                            lsprintf(p + strlen(p), "%08lx ", *(ULONG *)(buf + num * 16 + b * 4));
                        for (b = 0; b < 16; b++)
                            p[46 + b] = isprint(buf[num * 16 + b]) ? buf[num * 16 + b] : '.';
                        p[62] = 0;
                    }
                }
                else if (edit_pathbuf[0])
                    do_request(cfg_string[STR_FILE_NOT_FOUND], cfg_string[STR_OKAY], NULL);
                lines[num] = NULL;
                ra_listset(g, list, lines, -1);
                pos_text[0] = off_text[0] = 0;
                ra_set(g, postext, GA_Text, (ULONG)pos_text, TAG_END);
                ra_set(g, offtext, GA_Text, (ULONG)off_text, TAG_END);
            }
            id = 0;
            switch (cra_event(g, &id, &code)) {
                case EV_OKAY:
                    if (id) done = 1;
                    break;
                case EV_CANCEL: done = 1; break;
                case EV_GADGET:
                    if (id == FV_NAME) {
                        if (ra_stringevent(code) == EV_OKAY) load = 1;
                        break;
                    }
                    if (id == FV_REQ) {
                        load = cra_browse(g, NULL, name, NULL, 0, 256);
                        break;
                    }
                    if (id == FV_LIST) {
                        a = (LONG)ra_get(list, LISTBROWSER_Selected);
                        if (a < 0 || a >= num) break;
                        line = a;
                        for (b = 0; b < 16; b++) {
                            lsprintf(hex[b], "%02lx", buf[line * 16 + b]);
                            ra_set(g, byte[b], GA_Text, (ULONG)hex[b], TAG_END);
                        }
                        pos = line * 16;
                    }
                    else if (id >= FV_BYTE && id < FV_BYTE + 16) {
                        if (line < 0) break;
                        pos = line * 16 + id - FV_BYTE;
                    }
                    else if (id == FV_MARK) {
                        if (pos >= 0) mark = pos;
                    }
                    if (pos < 0) break;
                    lsprintf(pos_text, "%ld = $%lx", pos, pos);
                    if (pos < mark)
                        lsprintf(off_text, "-%ld = -$%lx", mark - pos, mark - pos);
                    else
                        lsprintf(off_text, "%ld = $%lx", pos - mark, pos - mark);
                    ra_set(g, postext, GA_Text, (ULONG)pos_text, TAG_END);
                    ra_set(g, offtext, GA_Text, (ULONG)off_text, TAG_END);
                    break;
            }
        }
        ra_getstring(name, edit_pathbuf, 256);
    }
    cra_end(g);
}

/* ---------------------------------------------------------------- file classes */

enum { FC_NAME = ID_USER, FC_ID, FC_LIST, FC_OP, FC_TEXT, FC_NEW, FC_DUP, FC_UP, FC_DOWN, FC_DELETE, FC_VIEW };

struct ClassEd {
    struct RaGui *g;
    char *classlist[MAXFUNCS + 1], classtype[MAXFUNCS + 1], *lines[MAXFUNCS + 1], line[MAXFUNCS][LINELEN];
    int num, sel;
    Object *list, *op, *text;
};

#define NUMOPS 12
#define HASTEXT(type) (classopvals[(type) - 1] < FTYC_COMMANDOK) /* not "and" and "or" */

static void ce_opname(char *buf, int type)
{
    char *p;

    strcpy(buf, classopslist[type - 1]);
    if ((p = strchr(buf, ' '))) *p = 0;
}

static void ce_lines(struct ClassEd *c)
{
    char op[80];
    int a;

    for (a = 0; a < MAXFUNCS && c->classlist[a]; a++) {
        ce_opname(op, c->classtype[a]);
        lsprintf(c->line[a], "%s\t", op);
        if (HASTEXT(c->classtype[a])) StrConcat(c->line[a], c->classlist[a], LINELEN - 2);
        c->lines[a] = c->line[a];
    }
    c->lines[c->num = a] = NULL;
}

static void ce_remove(struct ClassEd *c, int n)
{
    freestring(c->classlist[n]);
    for (; n < MAXFUNCS - 1; n++) {
        c->classlist[n] = c->classlist[n + 1];
        c->classtype[n] = c->classtype[n + 1];
    }
    c->classlist[MAXFUNCS - 1] = NULL;
    c->num--;
}

static int ce_insert(struct ClassEd *c, int n, char *text, int type)
{
    char *new;
    int a;

    if (c->num >= MAXFUNCS || !(new = getcopy(text, -1, NULL))) {
        DisplayBeep(NULL);
        return (0);
    }
    for (a = MAXFUNCS - 1; a > n; a--) {
        c->classlist[a] = c->classlist[a - 1];
        c->classtype[a] = c->classtype[a - 1];
    }
    c->classlist[n] = new;
    c->classtype[n] = type;
    c->num++;
    return (1);
}

/* 1 = the line was empty and is removed. */
static int ce_store(struct ClassEd *c)
{
    char buf[256], *new;
    int type;

    if (c->sel < 0) return (0);
    type = ra_get(c->op, CHOOSER_Selected) + 1;
    ra_getstring(c->text, buf, 256);
    if (!HASTEXT(type)) strcpy(buf, " ");
    if (!buf[0]) {
        ce_remove(c, c->sel);
        c->sel = -1;
        return (1);
    }
    c->classtype[c->sel] = type;
    if ((new = getcopy(buf, -1, NULL))) {
        freestring(c->classlist[c->sel]);
        c->classlist[c->sel] = new;
    }
    return (0);
}

static void ce_show(struct ClassEd *c, int sel)
{
    int off;

    ce_lines(c);
    if (sel >= c->num) sel = c->num - 1;
    c->sel = sel;
    off = (sel < 0);
    ra_listset(c->g, c->list, c->lines, sel);
    ra_choose(c->g, c->op, off ? 0 : c->classtype[sel] - 1);
    ra_set(c->g, c->op, GA_Disabled, off, TAG_END);
    ra_set(c->g, c->text, STRINGA_TextVal, (ULONG)((off || !HASTEXT(c->classtype[sel])) ? "" : c->classlist[sel]),
           GA_Disabled, off || !HASTEXT(c->classtype[sel]), TAG_END);
}

/* editfileclass(): change class CL (its strings are allocated with getcopy()). */
int ra_editfileclass(struct fileclass *cl, int new)
{
    struct RaGui *g;
    struct ClassEd *c;
    Object *root, *name, *idgad, *row, *row2;
    char *ops[NUMOPS + 1], (*opbuf)[80], *text[5];
    int a, id, code, r = 0, done = 0;

    if (!(g = cra_begin(RAF(RA_STRING) | RAF(RA_CHOOSER) | RAF(RA_LISTBROWSER)))) return (0);
    if (!(c = ra_alloc(g, sizeof(struct ClassEd))) || !(opbuf = ra_alloc(g, NUMOPS * 80))) {
        cra_end(g);
        return (0);
    }
    makehelpname(cfg_string[STR_EDIT_CLASS]);
    c->g = g;
    c->sel = -1;
    makeeditclasslist(cl, c->classlist, c->classtype);
    ce_lines(c);
    for (a = 0; a < NUMOPS; a++) { /* the whole line as help: "MoveTo - absolute location" */
        tidy(opbuf[a], classopslist[a]);
        for (id = 0; opbuf[a][id] && opbuf[a][id] != '\t'; id++);
        if (opbuf[a][id]) {
            opbuf[a][id] = 0;
        }
        ops[a] = opbuf[a];
    }
    ops[a] = NULL;
    name = ra_string(g, FC_NAME, cl->type, 32, 24);
    idgad = ra_string(g, FC_ID, cl->typeid, 8, 9);
    row = ra_new(g, RA_LAYOUT, HGROUP, ADD(name), CHILD_Label, (ULONG)ra_label(g, cfg_string[STR_EDITCLASS_FILECLASS]),
                 ADD(idgad), CHILD_WeightedWidth, 0, CHILD_Label,
                 (ULONG)ra_label(g, cfg_string[STR_EDITCLASS_CLASSID]), TAG_END);
    c->list = ra_listcolumns(g, FC_LIST, c->lines, -1, 30);
    c->op = ra_chooser(g, FC_OP, ops, 0);
    c->text = ra_string(g, FC_TEXT, "", 256, 30);
    row2 = ra_new(g, RA_LAYOUT, HGROUP, ADD(c->op), CHILD_WeightedWidth, 0, ADD(c->text), TAG_END);
    text[0] = cfg_string[STR_EDIT_NEWENTRY];
    text[1] = cfg_string[STR_EDIT_DUPLICATE];
    text[2] = cfg_string[STR_FCOL_UP];
    text[3] = cfg_string[STR_RA_DOWN];
    text[4] = cfg_string[STR_OPERATION_DELETE];
    root = cra_root(g, ra_new(g, RA_LAYOUT, VGROUP, ADD(row), CHILD_WeightedHeight, 0, ADD(c->list), CHILD_MinHeight, 80,
                              ADD(row2), CHILD_WeightedHeight, 0, ADD(ra_buttonrow(g, FC_NEW, text, 5)),
                              CHILD_WeightedHeight, 0, ADD(ra_button(g, FC_VIEW, cfg_string[STR_EDITCLASS_FILEVIEWER])),
                              CHILD_WeightedHeight, 0, TAG_END), 0);
    g->freeheight = 1;
    if (cra_open(g, cfg_string[STR_FILE_CLASS_EDIT_SCREEN], root)) {
        ce_show(c, -1);
        if (new) ra_activate(g, root, name);
        while (!done) {
            id = 0;
            switch (cra_event(g, &id, &code)) {
                case EV_CANCEL: done = 1; break;
                case EV_OKAY:
                    if (id) done = r = 1;
                    break;
                case EV_GADGET:
                    a = c->sel;
                    switch (id) {
                        case FC_ID: {
                            char buf[8];

                            ra_getstring(idgad, buf, 8);
                            StrToUpper(buf, buf);
                            ra_set(g, idgad, STRINGA_TextVal, (ULONG)buf, TAG_END);
                            break;
                        }
                        case FC_LIST:
                            a = (LONG)ra_get(c->list, LISTBROWSER_Selected);
                            if (a < 0 || a >= c->num || a == c->sel) break;
                            id = c->sel;
                            if (ce_store(c) && id < a) a--;
                            ce_show(c, a);
                            break;
                        case FC_OP:
                            if (a < 0) break;
                            c->classtype[a] = ra_get(c->op, CHOOSER_Selected) + 1;
                            if (!HASTEXT(c->classtype[a])) {
                                ce_store(c);
                                ce_show(c, a);
                            }
                            else {
                                ce_lines(c);
                                ra_listset(g, c->list, c->lines, a);
                                ra_set(g, c->text, GA_Disabled, FALSE, TAG_END);
                            }
                            break;
                        case FC_TEXT:
                            if (a >= 0) ce_show(c, ce_store(c) ? -1 : a);
                            break;
                        case FC_NEW:
                            if (!ce_store(c)) a++;
                            if (a <= 0 && c->sel < 0) a = c->num;
                            ce_show(c, ce_insert(c, a, "", 2) ? a : -1);
                            ra_activate(g, root, c->text);
                            break;
                        case FC_DUP:
                            if (a < 0) break;
                            if (ce_store(c))
                                a = -1;
                            else if (ce_insert(c, a + 1, c->classlist[a], c->classtype[a]))
                                a++;
                            ce_show(c, a);
                            break;
                        case FC_UP:
                        case FC_DOWN:
                            if (a < 0) break;
                            if (ce_store(c)) {
                                ce_show(c, -1);
                                break;
                            }
                            a += (id == FC_UP) ? -1 : 1;
                            if (a >= 0 && a < c->num) {
                                char *s = c->classlist[a], ty = c->classtype[a];

                                c->classlist[a] = c->classlist[c->sel];
                                c->classtype[a] = c->classtype[c->sel];
                                c->classlist[c->sel] = s;
                                c->classtype[c->sel] = ty;
                                ce_show(c, a);
                            }
                            else
                                ce_show(c, c->sel);
                            break;
                        case FC_DELETE:
                            if (a < 0) break;
                            ce_remove(c, a);
                            ce_show(c, -1);
                            break;
                        case FC_VIEW: ra_fileviewer(); break;
                    }
                    break;
            }
        }
        if (r) {
            ce_store(c);
            makeclassrecog(cl, c->classlist, c->classtype);
            ra_getstring(name, cl->type, 32);
            ra_getstring(idgad, cl->typeid, 8);
            StrToUpper(cl->typeid, cl->typeid);
        }
    }
    freefunclist(c->classlist);
    cra_end(g);
    return (r);
}
