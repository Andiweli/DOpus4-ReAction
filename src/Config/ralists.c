/*
 * ralists.c - ReAction windows of ConfigOpus: file types with their classes, and the global hotkeys. The logic is the
 * one of main5.c and main8.c. GPL, see ../ra/ra.h.
 */

#include "config.h"
#include "cfgra.h"

enum { LP_LIST = ID_USER, LP_EDIT, LP_NEW, LP_DUP, LP_UP, LP_DOWN, LP_DELETE, LP_CLASSES, LP_SAVE, LP_SAVEAS, LP_ERASE };

/* The lines of a list: made anew after each change. */
struct Lines {
    char **line;
    int num;
};

static void lines_free(struct Lines *l)
{
    if (l->line) FreeVec(l->line);
    l->line = NULL;
}

/* Room for NUM lines of 100 characters. */
static int lines_new(struct Lines *l, int num)
{
    int a;

    if (!(l->line = AllocVec((num + 1) * sizeof(char *) + num * 100, MEMF_CLEAR))) {
        l->num = 0;
        return (0);
    }
    l->num = num;
    for (a = 0; a < num; a++) l->line[a] = (char *)(l->line + num + 1) + a * 100;
    return (1);
}

/* What is shown in the list. The old lines are freed when the list has the new ones. */
static void lines_show(struct RaGui *g, Object *list, struct Lines *l, void (*make)(struct Lines *), int sel)
{
    static char *none[1];
    struct Lines new;

    make(&new);
    if (sel >= new.num) sel = new.num - 1;
    ra_listset(g, list, new.line ? new.line : none, sel);
    lines_free(l);
    *l = new;
}

static int selected(Object *list, struct Lines *l)
{
    int sel = (LONG)ra_get(list, LISTBROWSER_Selected);

    return ((sel >= 0 && sel < l->num) ? sel : -1);
}

/* A window with a list, buttons below it, an info line and the usual last row. */
static Object *listwindow(struct RaGui *g, Object *list, Object *row1, Object *row2, Object *info, int flags, int height)
{
    Object *body;

    g->freeheight = 1;
    body = ra_new(g, RA_LAYOUT, VGROUP, ADD(list), CHILD_MinHeight, height, CHILD_MinWidth,
                  (g->screen->Width > 700) ? 560 : g->screen->Width - 80, ADD(row1), CHILD_WeightedHeight, 0,
                  row2 ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)row2, row2 ? CHILD_WeightedHeight : TAG_IGNORE, 0,
                  ADD(info), CHILD_WeightedHeight, 0, TAG_END);
    return (cra_root(g, body, flags));
}


/* ---------------------------------------------------------------- hotkeys */

static struct dopushotkey *hotkeyptr(int n)
{
    struct dopushotkey *h = firsthotkey;

    while (n-- > 0 && h) h = h->next;
    return ((n < -1) ? NULL : h);
}

static void hotkeylines(struct Lines *l)
{
    struct dopushotkey *h;
    int a = 0;

    for (h = firsthotkey; h; h = h->next) a++;
    if (!lines_new(l, a)) return;
    for (a = 0, h = firsthotkey; h; h = h->next, a++) {
        lsprintf(l->line[a], "%s\t", h->name);
        if (h->code || h->qualifier) RawkeyToStr(h->code, h->qualifier, l->line[a] + strlen(l->line[a]), NULL, 50);
    }
}

/* Edit a new hotkey that starts as FROM (or empty), and put it at the end. */
static int newhotkey(struct dopushotkey *from)
{
    struct dopushotkey *new, *h;

    if (!(new = AllocMem(sizeof(struct dopushotkey), MEMF_CLEAR))) return (0);
    if (from) {
        CopyMem((char *)from, (char *)new, sizeof(struct dopushotkey));
        new->func.function = getcopy(from->func.function, -1, NULL);
        new->next = NULL;
    }
    else {
        new->func.stack = 4000;
        new->func.type = 1;
        new->func.delay = 2;
    }
    if (!ra_editfunction(&new->func, CFG_HOTKEYS, new)) {
        freefunction(&new->func);
        FreeMem(new, sizeof(struct dopushotkey));
        return (0);
    }
    if (!firsthotkey)
        firsthotkey = new;
    else {
        for (h = firsthotkey; h->next; h = h->next);
        h->next = new;
    }
    return (1);
}

int ra_hotkeys(void)
{
    struct RaGui *g;
    struct Lines l;
    struct ConfigUndo *undo;
    struct dopushotkey *h, *h2;
    Object *list, *info;
    char *text[6];
    int id, code, sel, r = RA_FAILED;

    if (!(g = cra_begin(RAF(RA_LISTBROWSER)))) return (RA_FAILED);
    undo = makeundo(UNDO_HOTKEYS);
    cra_help(cfg_string[STR_MAINMENU_HOTKEYS], NULL);
    hotkeylines(&l);
    list = ra_listcolumns(g, LP_LIST, l.line, -1, 55);
    text[0] = cfg_string[STR_MENU_EDIT];
    text[1] = cfg_string[STR_HOTKEYS_NEWHOTKEY];
    text[2] = cfg_string[STR_EDIT_DUPLICATE];
    text[3] = cfg_string[STR_FCOL_UP];
    text[4] = cfg_string[STR_RA_DOWN];
    text[5] = cfg_string[STR_OPERATION_DELETE];
    info = ra_infobox(g);
    if (cra_open(g, cra_nodots(cfg_string[STR_HOTKEYSLIST_TITLE]),
                 listwindow(g, list, ra_buttonrow(g, LP_EDIT, text, 6), NULL, info, CRAF_LOAD, 110))) {
        cra_info(g, info, cfg_string[STR_RA_CLICKITEM]);
        r = -1;
        while (r < 0) {
            id = 0;
            switch (cra_event(g, &id, &code)) {
                case EV_CANCEL: r = 0; break;
                case EV_OKAY:
                    if (id) r = 1;
                    break;
                case EV_GADGET:
                    sel = selected(list, &l);
                    h = (sel < 0) ? NULL : hotkeyptr(sel);
                    if (id == LP_LIST) {
                        if (ra_get(list, LISTBROWSER_RelEvent) != LBRE_DOUBLECLICK) break;
                        id = LP_EDIT;
                    }
                    if (id == ID_DEFAULT || id == ID_LOAD) {
                        if (doload(CFG_HOTKEYS, id == ID_LOAD)) {
                            lines_show(g, list, &l, hotkeylines, -1);
                            cra_info(g, info, cfg_string[(id == ID_LOAD) ? STR_NEW_HOTKEYS_MERGED
                                                                         : STR_DEFAULT_HOTKEYS_MERGED]);
                        }
                        break;
                    }
                    if (id == LP_NEW) {
                        if (newhotkey(NULL)) lines_show(g, list, &l, hotkeylines, l.num);
                        break;
                    }
                    if (!h) {
                        cra_info(g, info, cfg_string[STR_RA_SELECTFIRST]);
                        break;
                    }
                    cra_info(g, info, NULL);
                    switch (id) {
                        case LP_EDIT:
                            if (ra_editfunction(&h->func, CFG_HOTKEYS, h)) lines_show(g, list, &l, hotkeylines, sel);
                            break;
                        case LP_DUP:
                            if (newhotkey(h)) lines_show(g, list, &l, hotkeylines, l.num);
                            break;
                        case LP_UP:
                        case LP_DOWN:
                            if (!(h2 = hotkeyptr((id == LP_UP) ? sel - 1 : sel + 1))) break;
                            SwapMem((char *)&h->code, (char *)&h2->code,
                                    sizeof(struct dopushotkey) - sizeof(struct dopushotkey *));
                            lines_show(g, list, &l, hotkeylines, (id == LP_UP) ? sel - 1 : sel + 1);
                            break;
                        case LP_DELETE:
                            if (!request(cfg_string[STR_REALLY_DELETE_HOTKEY])) break;
                            if (sel)
                                hotkeyptr(sel - 1)->next = h->next;
                            else
                                firsthotkey = h->next;
                            freefunction(&h->func);
                            FreeMem(h, sizeof(struct dopushotkey));
                            lines_show(g, list, &l, hotkeylines, sel);
                            cra_info(g, info, cfg_string[STR_HOTKEY_DELETED]);
                            break;
                    }
                    break;
            }
        }
    }
    cra_end(g);
    lines_free(&l);
    if (r != 1) doundo(undo, UNDO_HOTKEYS);
    doundo(undo, 0);
    return (r);
}

/* ---------------------------------------------------------------- classes */

static struct fileclass *classptr(int n)
{
    struct fileclass *c = firstclass;

    while (n-- > 0 && c) c = c->next;
    return (c);
}

static void classlines(struct Lines *l)
{
    struct fileclass *c;
    int a = 0;

    for (c = firstclass; c; c = c->next) a++;
    if (!lines_new(l, a)) return;
    for (a = 0, c = firstclass; c; c = c->next, a++) lsprintf(l->line[a], "%s\t%s", c->type, c->typeid);
}

/* Edit OLD (NULL: a new class; COPY: a new one that starts as OLD). The list of the classes stays sorted. */
static int changeclass(struct fileclass *old, int copy)
{
    struct fileclass buf;
    int r;

    memset(&buf, 0, sizeof(buf));
    if (old) {
        strcpy(buf.type, old->type);
        strcpy(buf.typeid, old->typeid);
    }
    if (!(buf.recognition = getcopy((old && old->recognition) ? (char *)old->recognition : "", -1, NULL))) return (0);
    if ((r = ra_editfileclass(&buf, !old || copy))) {
        if (old && !copy) removefileclass(old);
        addfileclass(buf.type, buf.typeid, buf.recognition ? (char *)buf.recognition : "");
    }
    freestring(buf.recognition);
    return (r);
}

static int saveclasses(int ask)
{
    char buf[600];
    int r;

    if (ask) {
        strcpy(buf, classname[0] ? classname : "PROGDIR:S/DirectoryOpus.CLA");
        makefilebuffer(buf);
        filereq.flags = 0;
        filereq.title = cfg_string[STR_ENTER_NAME_TO_SAVE_CLASSES];
        filereq.window = Window;
        busy();
        r = FileRequest(&filereq);
        unbusy();
        if (!r || !filebuf[0]) return (0);
        strcpy(classname, dirbuf);
        TackOn(classname, filebuf, 256);
    }
    busy();
    r = savefileclasses();
    unbusy();
    return (r);
}

/*
 * PICK = 0: change the list of the classes. PICK = 1: choose one of them. CHANGED is set if they have to be saved.
 */
static struct fileclass *classwindow(int pick, int *changed)
{
    struct RaGui *g;
    struct Lines l;
    struct fileclass *c, *r = NULL;
    Object *list, *info, *row1, *row2, *root;
    char *text[5], buf[200];
    int id, code, sel, done = 0;

    if (!(g = cra_begin(RAF(RA_LISTBROWSER)))) return (NULL);
    classlines(&l);
    list = ra_listcolumns(g, LP_LIST, l.line, -1, 70);
    info = ra_infobox(g);
    text[0] = cfg_string[STR_MENU_EDIT];
    text[1] = cfg_string[STR_NEW];
    text[2] = cfg_string[STR_EDIT_DUPLICATE];
    row1 = ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_EvenSize, TRUE, ADD(ra_buttonrow(g, LP_EDIT, text, 3)),
                  ADD(ra_button(g, LP_DELETE, cfg_string[STR_OPERATION_DELETE])), CHILD_WeightedWidth, 33, TAG_END);
    row2 = ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_EvenSize, TRUE,
                  ADD(ra_button(g, ID_LOAD, cfg_string[STR_RA_OPENCLASSES])),
                  ADD(ra_button(g, LP_SAVE, cfg_string[STR_MENU_SAVE])),
                  ADD(ra_button(g, LP_SAVEAS, cfg_string[STR_RA_SAVECLASSES])),
                  ADD(ra_button(g, LP_ERASE, cfg_string[STR_RA_ERASEALL])), TAG_END);
    g->freeheight = 1;
    root = ra_new(g, RA_LAYOUT, ROOT, ADD(list), CHILD_MinHeight, 96, CHILD_MinWidth, 420, ADD(row1),
                  CHILD_WeightedHeight, 0, ADD(row2), CHILD_WeightedHeight, 0, ADD(info), CHILD_WeightedHeight, 0,
                  ADD(ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_EvenSize, TRUE,
                             ADD(ra_button(g, ID_OKAY, cfg_string[STR_OKAY])), pick ? LAYOUT_AddChild : TAG_IGNORE,
                             pick ? (ULONG)ra_button(g, ID_CANCEL, cfg_string[STR_CANCEL]) : 0, TAG_END)),
                  CHILD_WeightedHeight, 0, TAG_END);
    if (cra_open(g, cra_nodots(cfg_string[pick ? STR_FILECLASS_DEFINE : STR_MENUNAME_CLASSES]), root)) {
        while (!done) {
            id = 0;
            switch (cra_event(g, &id, &code)) {
                case EV_CANCEL: done = 1; break;
                case EV_OKAY:
                    if (!pick) {
                        done = 1;
                        break;
                    }
                    if ((sel = selected(list, &l)) < 0)
                        cra_info(g, info, cfg_string[STR_RA_SELECTFIRST]);
                    else {
                        r = classptr(sel);
                        done = 1;
                    }
                    break;
                case EV_GADGET:
                    sel = selected(list, &l);
                    c = (sel < 0) ? NULL : classptr(sel);
                    if (id == LP_LIST) {
                        if (ra_get(list, LISTBROWSER_RelEvent) != LBRE_DOUBLECLICK) break;
                        if (pick && c) {
                            r = c;
                            done = 1;
                            break;
                        }
                        id = LP_EDIT;
                    }
                    cra_info(g, info, NULL);
                    switch (id) {
                        case LP_NEW:
                            if (!changeclass(NULL, 0)) break;
                            *changed = 1;
                            lines_show(g, list, &l, classlines, -1);
                            break;
                        case ID_LOAD:
                            if (importfileclasses()) *changed = 1;
                            lines_show(g, list, &l, classlines, -1);
                            break;
                        case LP_SAVE:
                        case LP_SAVEAS:
                            if (saveclasses(id == LP_SAVEAS)) *changed = 0;
                            break;
                        case LP_ERASE:
                            if (!firstclass || !request(cfg_string[STR_ERASE_ALL_CLASSES])) break;
                            freefileclasses();
                            *changed = 0;
                            lines_show(g, list, &l, classlines, -1);
                            break;
                        default:
                            if (!c) {
                                cra_info(g, info, cfg_string[STR_RA_SELECTFIRST]);
                                break;
                            }
                            if (id == LP_DELETE) {
                                lsprintf(buf, "\"%s\"\n%s", c->type, cfg_string[STR_REALLY_DELETE_THIS_CLASS]);
                                if (!request(buf)) break;
                                removefileclass(c);
                                cra_info(g, info, cfg_string[STR_FILE_CLASS_DELETED]);
                            }
                            else if (!changeclass(c, id == LP_DUP))
                                break;
                            *changed = 1;
                            lines_show(g, list, &l, classlines, sel);
                            break;
                    }
                    break;
            }
        }
    }
    cra_end(g);
    lines_free(&l);
    return (r);
}

/* ---------------------------------------------------------------- file types */

static struct dopusfiletype *typeptr(int n)
{
    struct dopusfiletype *t = firsttype;

    if (n < 0) return (NULL);
    while (n-- > 0 && t) t = t->next;
    return (t);
}

static void typelines(struct Lines *l)
{
    struct dopusfiletype *t;
    int a = 0;

    for (t = firsttype; t; t = t->next) a++;
    if (!lines_new(l, a)) return;
    for (a = 0, t = firsttype; t; t = t->next, a++) lsprintf(l->line[a], "%s\t%s", t->type, t->typeid);
}

/* editfiletype(): the functions are edited as copies, the final ones belong to the pool "typekey". */
static int changetype(struct dopusfiletype *type)
{
    char *old[FILETYPE_FUNCNUM], *new;
    struct dopusfunction buf;
    int a, r;

    memset(&buf, 0, sizeof(buf));
    for (a = 0; a < FILETYPE_FUNCNUM; a++) {
        old[a] = type->function[a];
        type->function[a] = getcopy(old[a], -1, NULL);
    }
    r = ra_editfunction(&buf, CFG_FILETYPE, type);
    for (a = 0; a < FILETYPE_FUNCNUM; a++) {
        new = r ? getcopy(type->function[a], -1, &typekey) : old[a];
        freestring(type->function[a]);
        type->function[a] = new;
    }
    return (r);
}

/* A new action: first its class is chosen. Returns its number in the list or -1. */
static int newtype(int *changed)
{
    struct dopusfiletype *type, *t;
    struct fileclass *c = classwindow(1, changed);
    int a;

    if (!c) return (-1);
    for (t = firsttype; t && strcmp(t->type, c->type); t = t->next);
    if (t && !request(cfg_string[STR_REDEFINE_EXISTING_CLASS_ACTION])) return (-1);
    if (!(type = LAllocRemember(&typekey, sizeof(struct dopusfiletype), MEMF_CLEAR))) return (-1);
    strcpy(type->type, c->type);
    strcpy(type->typeid, c->typeid);
    type->recognition = getcopy(c->recognition, -1, &typekey);
    for (a = 0; a < FILETYPE_FUNCNUM; a++) {
        type->stack[a] = 4000;
        type->delay[a] = 2;
    }
    if (!changetype(type)) return (-1); /* the memory is freed with the pool */
    addfiletype(type);
    for (a = 0, t = firsttype; t && t != type; t = t->next) a++;
    return (a);
}

int ra_filetypes(void)
{
    struct RaGui *g;
    struct Lines l;
    struct ConfigUndo *undo;
    struct dopusfiletype *t, *t2;
    Object *list, *info, *pages[2], *page, *pagelist, *root;
    char *text[6], *names[3];
    static int current;
    int id, code, sel, a, changed = 0, r = RA_FAILED;

    if (!(g = cra_begin(RAF(RA_LISTBROWSER) | RAF(RA_STRING)))) return (RA_FAILED);
    undo = makeundo(UNDO_FILETYPE | UNDO_MAIN);
    names[0] = cra_plain(g, cfg_string[STR_MAINMENU_FILETYPES]);
    names[1] = cra_plain(g, cfg_string[STR_FCOL_PAGE]);
    names[2] = NULL;
    cra_help(cfg_string[STR_MAINMENU_FILETYPES], current ? names[1] : NULL);
    firstclass = NULL;
    readfileclasses();
    typelines(&l);
    list = ra_listcolumns(g, LP_LIST, l.line, -1, 70);
    text[0] = cfg_string[STR_MENU_EDIT];
    text[1] = cfg_string[STR_MENU_NEW];
    text[2] = cfg_string[STR_FCOL_UP];
    text[3] = cfg_string[STR_RA_DOWN];
    text[4] = cfg_string[STR_OPERATION_DELETE];
    text[5] = cfg_string[STR_RA_CLASSES];
    info = ra_infobox(g);
    pages[0] = ra_new(
        g, RA_LAYOUT, VGROUP, ADD(list), CHILD_MinHeight, g->compact ? 60 : 110, CHILD_MinWidth,
        (g->screen->Width > 700) ? 460 : 340,
        ADD(ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_EvenSize, TRUE, ADD(ra_button(g, LP_EDIT, text[0])),
                   ADD(ra_button(g, LP_NEW, text[1])), ADD(ra_button(g, LP_DELETE, text[4])), TAG_END)),
        CHILD_WeightedHeight, 0,
        ADD(ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_EvenSize, TRUE, ADD(ra_button(g, LP_UP, text[2])),
                   ADD(ra_button(g, LP_DOWN, text[3])), ADD(ra_button(g, LP_CLASSES, text[5])), TAG_END)),
        CHILD_WeightedHeight, 0,
        ADD(ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_EvenSize, TRUE,
                   ADD(ra_button(g, ID_DEFAULT, cfg_string[STR_MENU_DEFAULT])),
                   ADD(ra_button(g, ID_LOAD, cfg_string[STR_MENU_OPEN])), TAG_END)),
        CHILD_WeightedHeight, 0, ADD(info), CHILD_WeightedHeight, 0, TAG_END);
    pages[1] = fcol_page(g);
    g->freeheight = 1;
    root = cra_root(g, cra_subpages(g, names, pages, 2, current, &pagelist, &page), 0);
    if (cra_open(g, cra_nodots(cfg_string[STR_MAINMENU_FILETYPES]), root)) {
        if (current) fcol_shown(page);
        cra_info(g, info, cfg_string[STR_RA_CLICKITEM]);
        r = -1;
        while (r < 0) {
            id = 0;
            switch ((a = cra_event(g, &id, &code))) {
                case EV_CANCEL:
                case EV_OKAY:
                    if (a == EV_OKAY && !id) break;
                    if (changed && !request(cfg_string[STR_EXIT_WITHOUT_SAVING_CLASSES])) break;
                    r = (a == EV_OKAY);
                    if (r) fcol_okay();
                    break;
                case EV_GADGET:
                    if (id == ID_LISTGAD) {
                        a = (LONG)ra_get(pagelist, LISTBROWSER_Selected);
                        if (a < 0 || a > 1 || a == current) break;
                        ra_setpage(g, root, page, current = a);
                        if (a) fcol_shown(page);
                        cra_help(cfg_string[STR_MAINMENU_FILETYPES], a ? names[1] : NULL);
                        break;
                    }
                    if (fcol_event(id)) break;
                    sel = selected(list, &l);
                    t = typeptr(sel);
                    if (id == LP_LIST) {
                        if (ra_get(list, LISTBROWSER_RelEvent) != LBRE_DOUBLECLICK) break;
                        id = LP_EDIT;
                    }
                    if (id == ID_DEFAULT || id == ID_LOAD) {
                        if (doload(CFG_FILETYPE, id == ID_LOAD)) {
                            lines_show(g, list, &l, typelines, -1);
                            cra_info(g, info, cfg_string[(id == ID_LOAD) ? STR_NEW_FILETYPES_MERGED
                                                                         : STR_DEFAULT_FILETYPES_MERGED]);
                        }
                        break;
                    }
                    if (id == LP_CLASSES) {
                        classwindow(0, &changed);
                        break;
                    }
                    if (id == LP_NEW) {
                        if ((a = newtype(&changed)) >= 0) lines_show(g, list, &l, typelines, a);
                        break;
                    }
                    if (!t) {
                        cra_info(g, info, cfg_string[STR_RA_SELECTFIRST]);
                        break;
                    }
                    cra_info(g, info, NULL);
                    switch (id) {
                        case LP_EDIT:
                            if (changetype(t)) lines_show(g, list, &l, typelines, sel);
                            break;
                        case LP_UP:
                        case LP_DOWN:
                            a = (id == LP_UP) ? sel - 1 : sel + 1;
                            if (!(t2 = typeptr(a))) break;
                            if (!strcmp(t->type, "Default") || !strcmp(t2->type, "Default")) {
                                cra_info(g, info, cfg_string[STR_DEFAULT_ACTION_CAN_NOT_BE_MOVED]);
                                break;
                            }
                            SwapMem((char *)t->type, (char *)t2->type, sizeof(struct dopusfiletype) - 4);
                            lines_show(g, list, &l, typelines, a);
                            break;
                        case LP_DELETE:
                            if (!request(cfg_string[STR_REALLY_DELETE_THIS_ACTION])) break;
                            if (sel)
                                typeptr(sel - 1)->next = t->next;
                            else
                                firsttype = t->next;
                            lines_show(g, list, &l, typelines, sel);
                            cra_info(g, info, cfg_string[STR_ACTION_DELETED]);
                            break;
                    }
                    break;
            }
        }
    }
    cra_end(g);
    lines_free(&l);
    fcol_closed(r == 1);
    if (r != 1) doundo(undo, UNDO_FILETYPE | UNDO_MAIN);
    doundo(undo, 0);
    freefileclasses();
    return (r);
}
