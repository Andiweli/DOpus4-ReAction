/*
 * rapages.c - the ReAction pages Operation and System of ConfigOpus. See cfgra.h. GPL, see ../ra/ra.h.
 */

#include "config.h"
#include "cfgra.h"

#define CLASSES (RAF(RA_STRING) | RAF(RA_CHECKBOX) | RAF(RA_CHOOSER) | RAF(RA_LISTBROWSER))

/* Undo what "Default" and "Open..." did, if the page is cancelled. R = result of the page. */
static int page_done(struct ConfigUndo *undo, int types, int r)
{
    if (r != 1) doundo(undo, types);
    doundo(undo, 0);
    return (r);
}

/* ---------------------------------------------------------------- Operation */

/* The list format page: which columns the lists have, and how each list is sorted. */
enum {
    LF_AVAIL = 800, LF_SHOWN, LF_REMOVE, LF_UP, LF_DOWN, LF_RESET, LF_CLEAR,
    LF_LENGTH, LF_WINDOW = LF_LENGTH + 5, LG_STYLE, LG_COLS, LG_ROWS, LG_STRIPES
};

struct ListFormat {
    signed char pos[FORMAT_MAXNUM];
    int num;
    char *names[FORMAT_MAXNUM + 1];
    Object *avail, *shown, *len[5], *sort[2], *sep[2], *reverse[2], *kmg[2];
};

static const char lenmap[5] = { DISPLAY_NAME, DISPLAY_COMMENT, DISPLAY_FILETYPE, DISPLAY_OWNER, DISPLAY_GROUP };

static void lf_names(struct ListFormat *f)
{
    int a;

    for (a = 0; a < f->num; a++) f->names[a] = formatnames[(int)f->pos[a]];
    f->names[a] = NULL;
}

/* The lengths of the columns that only exist with a network: a second line. */
static Object *lf_network(struct RaGui *g, struct ListFormat *f, Object *first)
{
    f->len[3] = ra_number(g, LF_LENGTH + 3, config->displaylength[0][DISPLAY_OWNER], MAX_DISPLAYLENGTH);
    f->len[4] = ra_number(g, LF_LENGTH + 4, config->displaylength[0][DISPLAY_GROUP], MAX_DISPLAYLENGTH);
    return (ra_new(g, RA_LAYOUT, VGROUP, ADD(first),
                   ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(f->len[3]), CHILD_Label,
                              (ULONG)ra_label(g, cfg_string[STR_FORMAT_OWNER]), ADD(f->len[4]), CHILD_Label,
                              (ULONG)ra_label(g, cfg_string[STR_FORMAT_GROUP]), TAG_END)),
                   TAG_END));
}

static Object *lf_make(struct RaGui *g, struct ListFormat *f)
{
    static const short lentext[3] = { STR_FORMAT_NAME, STR_FORMAT_COMMENT, STR_FORMAT_TYPE };
    struct CraTags t;
    char *sort[FORMAT_MAXNUM + 2], *sep[4];
    Object *lists, *buttons, *lengths, *win[2];
    char *title;
    int a, b, w, h, sel;

    for (a = 0, f->num = 0; a < 16 && f->num < FORMAT_MAXNUM; a++) {
        b = config->displaypos[0][a];
        if (b < 0) break;
        if (b < (network ? FORMAT_MAXNUM : FORMAT_MAXNUM - 3)) f->pos[f->num++] = b;
    }
    lf_names(f);

    f->avail = ra_listbrowser(g, LF_AVAIL, formatnames, -1);
    f->shown = ra_listbrowser(g, LF_SHOWN, f->names, -1);
    buttons = ra_new(g, RA_LAYOUT, HGROUP, ADD(ra_button(g, LF_REMOVE, cfg_string[STR_FCOL_REMOVE])),
                     ADD(ra_button(g, LF_UP, cfg_string[STR_FCOL_UP])),
                     ADD(ra_button(g, LF_DOWN, cfg_string[STR_RA_DOWN])),
                     ADD(ra_button(g, LF_CLEAR, cfg_string[STR_CLEAR])),
                     ADD(ra_button(g, LF_RESET, cfg_string[STR_LISTFORMAT_RESET])), TAG_END);
    for (a = w = 0; formatnames[a]; a++)
        if ((b = cra_width(g, formatnames[a])) > w) w = b;
    h = 5 * (g->dri->dri_Font->tf_YSize + 1) + 6;
    lists = ra_new(g, RA_LAYOUT, HGROUP, ADD(f->avail), CHILD_MinWidth, w + 34, CHILD_MinHeight, h, ADD(f->shown),
                   CHILD_MinWidth, w + 34, TAG_END);

    t.n = 0;
    for (a = 0; a < 3; a++) {
        f->len[a] = ra_number(g, LF_LENGTH + a, config->displaylength[0][(int)lenmap[a]], MAX_DISPLAYLENGTH);
        cra_tag(&t, LAYOUT_AddChild, (ULONG)f->len[a]);
        cra_tag(&t, CHILD_Label, (ULONG)ra_label(g, cfg_string[lentext[a]]));
    }
    lengths = cra_layout(g, &t);
    if (network) lengths = lf_network(g, f, lengths);

    sort[0] = cfg_string[STR_RA_UNSORTED];
    for (a = 0; formatnames[a]; a++) sort[a + 1] = formatnames[a];
    sort[a + 1] = NULL;
    for (b = 0; b < 3; b++) sep[b] = separatenames[b];
    sep[3] = NULL;
    for (b = 0; b < 2; b++) {
        if (!(title = ra_alloc(g, strlen(windownames[b]) + strlen(cfg_string[STR_RA_SORTBY]) + 3))) return (NULL);
        lsprintf(title, "%s: %s", windownames[b], cfg_string[STR_RA_SORTBY]);
        sel = config->sortmethod[b] + 1;
        if (sel < 0 || sel > a) sel = 0;
        f->sort[b] = ra_chooser(g, LF_WINDOW, sort, sel);
        f->sep[b] = ra_chooser(g, LF_WINDOW, sep, config->separatemethod[b]);
        f->reverse[b] = ra_check(g, LF_WINDOW, cfg_string[STR_LISTFORMAT_REVERSE], config->sortflags & (1 << b));
        f->kmg[b] = ra_check(g, LF_WINDOW, cfg_string[STR_SIZE_KMGMODE], config->listerdisplayflags[b] & SIZE_KMG);
        win[b] = ra_new(g, RA_LAYOUT, VGROUP, FRAME, LAYOUT_Label, (ULONG)title, ADD(f->sort[b]), ADD(f->sep[b]), ADD(f->reverse[b]), ADD(f->kmg[b]), TAG_END);
    }
    return (ra_new(g, RA_LAYOUT, VGROUP,
                   ADD(ra_new(g, RA_LAYOUT, VGROUP, FRAME, LAYOUT_Label, (ULONG)cra_plain(g, cfg_string[STR_RA_BOTHLISTS]),
                              ADD(lists), ADD(buttons), CHILD_WeightedHeight, 0, ADD(lengths), CHILD_WeightedHeight, 0, TAG_END)),
                   ADD(ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_EvenSize, TRUE, ADD(win[0]), ADD(win[1]), TAG_END)),
                   CHILD_WeightedHeight, 0, TAG_END));
}

/* ra_listset() for a list on a page. */
static void page_listset(struct RaGui *g, Object *root, Object *list, char **items, int sel)
{
    ra_listset(g, list, items, sel);
}

static void lf_event(struct RaGui *g, struct ListFormat *f, int id)
{
    int a, sel = (LONG)ra_get(f->shown, LISTBROWSER_Selected), to;

    if (sel >= f->num) sel = -1;
    switch (id) {
        case LF_AVAIL:
            to = (LONG)ra_get(f->avail, LISTBROWSER_Selected);
            if (to < 0 || f->num >= FORMAT_MAXNUM) return;
            for (a = 0; a < f->num; a++)
                if (f->pos[a] == to) return;
            sel = f->num++;
            f->pos[sel] = to;
            break;
        case LF_REMOVE:
            if (sel < 0) return;
            for (a = sel, f->num--; a < f->num; a++) f->pos[a] = f->pos[a + 1];
            if (sel >= f->num) sel = f->num - 1;
            break;
        case LF_UP:
        case LF_DOWN:
            to = sel + ((id == LF_UP) ? -1 : 1);
            if (sel < 0 || to < 0 || to >= f->num) return;
            a = f->pos[sel];
            f->pos[sel] = f->pos[to];
            f->pos[to] = a;
            sel = to;
            break;
        case LF_CLEAR:
            f->num = 0;
            sel = -1;
            break;
        case LF_RESET:
            for (a = 0; a < 5; a++) f->pos[a] = a;
            f->num = 5;
            sel = -1;
            break;
        default: return;
    }
    lf_names(f);
    page_listset(g, NULL, f->shown, f->names, sel);
}

static void lf_read(struct ListFormat *f)
{
    int a, b;

    for (b = 0; b < 2; b++) {
        for (a = 0; a < 16; a++) config->displaypos[b][a] = (a < f->num) ? f->pos[a] : -1;
        for (a = 0; a < (network ? 5 : 3); a++)
            config->displaylength[b][(int)lenmap[a]] = ra_getnumber(f->len[a], 20, MAX_DISPLAYLENGTH);
        config->sortmethod[b] = (int)ra_get(f->sort[b], CHOOSER_Selected) - 1;
        config->separatemethod[b] = ra_get(f->sep[b], CHOOSER_Selected);
        config->sortflags &= ~(1 << b);
        if (ra_get(f->reverse[b], GA_Selected)) config->sortflags |= 1 << b;
        config->listerdisplayflags[b] &= ~SIZE_KMG;
        if (ra_get(f->kmg[b], GA_Selected)) config->listerdisplayflags[b] |= SIZE_KMG;
    }
}

/* The grid of the file lists: how the lines look, where they are, and stripes with or without them. */
struct ListGrid {
    Object *style, *cols, *rows, *stripes;
};

static Object *lg_make(struct RaGui *g, struct ListGrid *l)
{
    char *labels[5];
    int a;

    for (a = 0; a < 4; a++) labels[a] = cfg_string[STR_RA_GRIDNONE + a];
    labels[4] = NULL;
    l->style = ra_chooser(g, LG_STYLE, labels, config->listgrid & LISTGRID_STYLE);
    l->cols = ra_check(g, LG_COLS, cfg_string[STR_RA_GRIDCOLS], !(config->listgrid & LISTGRID_NOCOLS));
    l->rows = ra_check(g, LG_ROWS, cfg_string[STR_RA_GRIDROWS], !(config->listgrid & LISTGRID_NOROWS));
    l->stripes = ra_check(g, LG_STRIPES, cfg_string[STR_RA_GRIDSTRIPES], !!(config->listgrid & LISTGRID_STRIPES));
    if (g->failed) return (NULL);
    if (!(config->listgrid & LISTGRID_STYLE)) {
        ra_set(g, l->cols, GA_Disabled, TRUE, TAG_END);
        ra_set(g, l->rows, GA_Disabled, TRUE, TAG_END);
    }
    return (ra_new(g, RA_LAYOUT, VGROUP,
                   ADD(ra_new(g, RA_LAYOUT, VGROUP, FRAME, LAYOUT_Label, (ULONG)cfg_string[STR_RA_GRIDTITLE],
                              ADD(ra_new(g, RA_LAYOUT, VGROUP, ADD(l->style), CHILD_Label,
                                         (ULONG)ra_label(g, cfg_string[STR_RA_GRIDSTYLE]), TAG_END)),
                              ADD(l->cols), ADD(l->rows), ADD(l->stripes), TAG_END)),
                   CHILD_WeightedHeight, 0, ADD(cra_filler(g)), TAG_END));
}

static void lg_read(struct ListGrid *l)
{
    config->listgrid = ra_get(l->style, CHOOSER_Selected) & LISTGRID_STYLE;
    if (!ra_get(l->cols, GA_Selected)) config->listgrid |= LISTGRID_NOCOLS;
    if (!ra_get(l->rows, GA_Selected)) config->listgrid |= LISTGRID_NOROWS;
    if (ra_get(l->stripes, GA_Selected)) config->listgrid |= LISTGRID_STRIPES;
}

/* The flag words of an operation page. */
static char *op_flags(int page, int second)
{
    switch (page) {
        case OP_COPY: return (second ? (char *)&config->existflags : (char *)&config->copyflags);
        case OP_DATEFORMAT: return (second ? NULL : (char *)&config->dateformat);
        case OP_DELETE: return (second ? NULL : (char *)&config->deleteflags);
        case OP_ERRORCHECK: return (second ? NULL : (char *)&config->errorflags);
        case OP_GENERAL: return (second ? NULL : (char *)&config->generalflags);
        case OP_ICONS: return (second ? NULL : (char *)&config->iconflags);
        case OP_UPDATE: return (second ? NULL : (char *)&config->dynamicflags);
    }
    return (NULL);
}

#define OP_NUM  9
#define OP_GRID 8   /* only here, not in the classic windows */
#define OP_BASE 100 /* IDs of the tables: OP_BASE + 40 * page */

int ra_operation(void)
{
    static const char order[OP_NUM] = { OP_GENERAL, OP_ICONS,  OP_DATEFORMAT, OP_FORMAT,     OP_GRID,
                                        OP_UPDATE,  OP_COPY,   OP_DELETE,     OP_ERRORCHECK }; /* of the lines in the list */
    static int current;
    struct RaGui *g;
    struct CraTable tab[OP_NUM];
    struct ListFormat format;
    struct ListGrid grid;
    struct ConfigUndo *undo = makeundo(UNDO_MAIN);
    Object *pages[OP_NUM], *list, *page, *body, *root, *prot = NULL, *arc = NULL;
    char *names[OP_NUM + 1], *f1, *f2;
    int a, id, code, r, again, arcoff = 0;

    do {
        r = RA_FAILED;
        again = 0;
        if (!(g = cra_begin(CLASSES))) break;
        for (a = 0; a < OP_NUM; a++) {
            if (a == OP_GRID) {
                names[a] = cfg_string[STR_OPERATION_LISTGRID];
                pages[a] = lg_make(g, &grid);
                continue;
            }
            names[a] = operationgads[a];
            if (a == OP_FORMAT) {
                pages[a] = lf_make(g, &format);
                continue;
            }
            f1 = op_flags(a, 0);
            f2 = op_flags(a, 1);
            pages[a] = cra_table(g, &tab[a], operationgadgets[a], OP_BASE + 40 * a, (UBYTE)*f1, f2 ? (UBYTE)*f2 : 0, NULL);
        }
        names[OP_NUM] = NULL;
        if (!g->failed) { /* "archive bit" belongs to "protection bits" */
            for (a = 0; op_flags(OP_COPY, 0) && tab[OP_COPY].tab[a].type; a++) {
                if (tab[OP_COPY].tab[a].type != CTYPE_GAD || tab[OP_COPY].tab[a].value) continue;
                if (tab[OP_COPY].tab[a].bit == COPY_PROT) prot = tab[OP_COPY].gad[a];
                if (tab[OP_COPY].tab[a].bit == COPY_COPYARC) arc = tab[OP_COPY].gad[a];
            }
            arcoff = !(config->copyflags & COPY_PROT);
            if (arc && arcoff) ra_set(g, arc, GA_Disabled, TRUE, TAG_END);
        }
        body = cra_subpages(g, names, pages, order, OP_NUM, current, &list, &page);
        root = cra_root(g, body, CRAF_LOAD);
        cra_help(cfg_string[STR_MAINMENU_OPERATION], names[current]);
        if (cra_open(g, cfg_string[STR_OPERATION_SCREEN], root)) {
            for (r = -1; r < 0 && !again;) {
                switch (cra_event(g, &id, &code)) {
                    case EV_OKAY:
                        for (a = 0; a < OP_NUM; a++)
                            if (a != OP_FORMAT && a != OP_GRID) cra_tableread(&tab[a], op_flags(a, 0), op_flags(a, 1));
                        lf_read(&format);
                        lg_read(&grid);
                        r = 1;
                        break;
                    case EV_CANCEL: r = 0; break;
                    case EV_GADGET:
                        if (id == ID_LISTGAD) {
                            a = (LONG)ra_get(list, LISTBROWSER_Selected);
                            if (a < 0 || a >= OP_NUM || a == current) break;
                            ra_setpage(g, root, page, current = a);
                            cra_help(cfg_string[STR_MAINMENU_OPERATION], names[a]);
                        }
                        else if (id == ID_DEFAULT || id == ID_LOAD)
                            again = doload(CFG_OPERATION, id == ID_LOAD);
                        else if (id == LG_STYLE) {
                            a = !ra_get(grid.style, CHOOSER_Selected);
                            ra_setinpage(g, page, grid.cols, GA_Disabled, a, TAG_END);
                            ra_setinpage(g, page, grid.rows, GA_Disabled, a, TAG_END);
                        }
                        else if (id >= LF_AVAIL && id < LF_LENGTH)
                            lf_event(g, &format, id);
                        else if (id >= OP_BASE && id < OP_BASE + 40 && prot && arc) {
                            a = !ra_get(prot, GA_Selected);
                            if (a != arcoff) ra_setinpage(g, page, arc, GA_Disabled, arcoff = a, TAG_END);
                        }
                        break;
                }
            }
        }
        cra_end(g);
    } while (again);
    return (page_done(undo, UNDO_MAIN, r));
}

/* ---------------------------------------------------------------- System */

#define SYSP_NUM  10
#define SYS_OPTS  9   /* the page of DirectoryOpus.opts, see options.c */
#define SYSP_BASE 100 /* IDs of the tables: SYSP_BASE + 40 * page */
enum { SY_SETKEY = 800, SY_MMB, SY_ICONLIST, SY_ICONSTR, SY_ICONREQ, SY_TOOLSTR, SY_TOOLREQ, SY_MODULE };

struct IconPage {
    int num, sel;
    char **items;             /* lines of the list */
    char (*path)[80];         /* icon of each line */
    struct dopusfiletype **type;
    Object *list, *str, *tool;
};

static void icon_line(struct IconPage *p, int a)
{
    char *name = (a < 3) ? icontypes[a] : p->type[a]->type;

    while (*name == ' ' || (a < 3 && *name == '*')) name++;
    strcpy(p->items[a], p->path[a][0] ? "* " : "   ");
    strcat(p->items[a], name);
}

static Object *icon_make(struct RaGui *g, struct IconPage *p)
{
    struct dopusfiletype *type;
    char *buf;
    int a, n;

    for (n = 3, type = firsttype; type; type = type->next) n++;
    p->items = ra_alloc(g, (n + 1) * sizeof(char *));
    p->path = ra_alloc(g, n * 80);
    p->type = ra_alloc(g, n * sizeof(struct dopusfiletype *));
    buf = ra_alloc(g, n * 44);
    if (g->failed) return (NULL);
    for (a = 0; a < n; a++) p->items[a] = buf + a * 44;
    strcpy(p->path[0], config->drawericon);
    strcpy(p->path[1], config->toolicon);
    strcpy(p->path[2], config->projecticon);
    for (n = 3, type = firsttype; type; type = type->next) {
        if (!LStrCmpI(type->type, "Default")) continue;
        p->type[n] = type;
        if (type->iconpath) LStrnCpy(p->path[n], type->iconpath, 79);
        n++;
    }
    for (a = 0; a < n; a++) icon_line(p, a);
    p->items[n] = NULL;
    p->num = n;
    p->sel = 0;

    p->list = ra_listbrowser(g, SY_ICONLIST, p->items, 0);
    p->str = ra_string(g, SY_ICONSTR, p->path[0], 80, 20);
    p->tool = ra_string(g, SY_TOOLSTR, config->defaulttool, 80, 20);
    return (ra_new(
        g, RA_LAYOUT, VGROUP, FRAME, LAYOUT_Label, (ULONG)cra_plain(g, cfg_string[STR_ICONLIST_TITLE]), ADD(p->list),
        CHILD_MinHeight, 6 * (g->dri->dri_Font->tf_YSize + 1),
        ADD(ra_new(g, RA_LAYOUT, VGROUP,
                   ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(p->str), ADD(ra_button(g, SY_ICONREQ, "...")),
                              CHILD_WeightedWidth, 0, TAG_END)),
                   CHILD_Label, (ULONG)ra_label(g, cfg_string[STR_RA_SHOWICON]),
                   ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(p->tool), ADD(ra_button(g, SY_TOOLREQ, "...")),
                              CHILD_WeightedWidth, 0, TAG_END)),
                   CHILD_Label, (ULONG)ra_label(g, cra_plain(g, cfg_string[STR_PROJECTS_DEFAULT_TOOL])), TAG_END)),
        CHILD_WeightedHeight, 0, TAG_END));
}

/* The icon in the string gadget belongs to the selected line. */
static void icon_keep(struct RaGui *g, struct IconPage *p)
{
    ra_getstring(p->str, p->path[p->sel], 80);
    icon_line(p, p->sel);
}

static void icon_store(struct IconPage *p)
{
    struct dopusfiletype *type;
    char *new;
    int a;

    strcpy(config->drawericon, p->path[0]);
    strcpy(config->toolicon, p->path[1]);
    strcpy(config->projecticon, p->path[2]);
    for (a = 3; a < p->num; a++) {
        type = p->type[a];
        if (!p->path[a][0])
            type->iconpath = NULL;
        else if ((!type->iconpath || strcmp(type->iconpath, p->path[a])) &&
                 (new = LAllocRemember(&typekey, strlen(p->path[a]) + 1, 0))) {
            strcpy(new, p->path[a]);
            type->iconpath = new;
        }
    }
    ra_getstring(p->tool, config->defaulttool, 80);
}

static void hotkey_text(char *buf, int code, int qual)
{
    buf[0] = 0;
    if ((USHORT)code != (USHORT)~0) RawkeyToStr(code, qual, buf, NULL, 80);
}

static char *sysp_name(int page)
{
    return ((page == SYS_OPTS) ? cra_nodots(cfg_string[STR_OPTIONS_PAGE]) : systemgads[page]);
}

int ra_system(void)
{
    static const char order[SYSP_NUM] = { SYS_STARTUP, SYS_DIRECTORIES, SYS_ICONS,   SYS_VIEWPLAY, SYS_AMIGADOS,
                                          SYS_OPTS,    SYS_SHOWPATTERN, SYS_MODULES, SYS_HOTKEYS,  SYS_CLOCK };
    static int current;
    struct RaGui *g;
    struct CraTable tab[SYSP_NUM];
    struct IconPage icon;
    struct ConfigUndo *undo = makeundo(UNDO_MAIN | UNDO_FILETYPE);
    Object *pages[SYSP_NUM], *list, *page, *body, *root, *hotbox, *mmb, *module[NUM_MODULES];
    struct CraTags t;
    char *names[SYSP_NUM + 1], pri[8], bufs[8], delay[8], fade[8], tabs[8], tx[8], ty[8], tw[8], th[8], hottext[90], path[84];
    char *sdos[4] = { config->outputcmd, config->output, config->shellstartup, pri }, *sdir[1] = { bufs };
    char *spat[2] = { config->showpat, config->hidepat };
    char *sstart[5] = { config->autodirs[0], config->autodirs[1], config->startupscript, config->uniconscript,
                        config->configreturnscript };
    char *sview[7] = { delay, fade, tabs, tx, ty, tw, th };
    char *text;
    USHORT hotcode, hotqual, oldcode = config->hotkeycode, oldqual = config->hotkeyqual;
    int a, id, code, r, again;

    do {
        r = RA_FAILED;
        again = 0;
        if (!(g = cra_begin(CLASSES))) break;
        for (a = 0; a < SYSP_NUM; a++) names[a] = sysp_name(a);
        names[a] = NULL;
        lsprintf(pri, "%ld", (long)config->priority);
        lsprintf(bufs, "%ld", (long)config->bufcount);
        lsprintf(delay, "%ld", (long)config->showdelay);
        lsprintf(fade, "%ld", (long)config->fadetime);
        lsprintf(tabs, "%ld", (long)config->tabsize);
        lsprintf(tx, "%ld", (long)config->viewtext_topleftx);
        lsprintf(ty, "%ld", (long)config->viewtext_toplefty);
        lsprintf(tw, "%ld", (long)config->viewtext_width);
        lsprintf(th, "%ld", (long)config->viewtext_height);

#define TAB(n, f, f2, s) pages[n] = cra_table(g, &tab[n], systemgadgets[n], SYSP_BASE + 40 * n, f, f2, s)
        TAB(SYS_AMIGADOS, 0, 0, sdos);
        TAB(SYS_CLOCK, (UBYTE)config->scrclktype, (UBYTE)config->icontype, NULL);
        TAB(SYS_DIRECTORIES, (UBYTE)config->dirflags, (UBYTE)config->showfree, sdir);
        TAB(SYS_SHOWPATTERN, (UBYTE)config->hiddenbit, 0, spat);
        TAB(SYS_STARTUP, 0, 0, sstart);
        TAB(SYS_VIEWPLAY, (UBYTE)config->viewbits, 0, sview);
        pages[SYS_OPTS] = opts_page(g, &tab[SYS_OPTS], SYSP_BASE + 40 * SYS_OPTS);
#undef TAB
        hotcode = config->hotkeycode;
        hotqual = config->hotkeyqual;
        hotkey_text(hottext, hotcode, hotqual);
        hotbox = ra_infobox(g);
        ra_set(g, hotbox, GA_Text, (ULONG)hottext, TAG_END);
        mmb = ra_check(g, SY_MMB, cfg_string[STR_USE_MMB], config->hotkeyflags & 1);
        pages[SYS_HOTKEYS] = ra_new(
            g, RA_LAYOUT, VGROUP,
            ADD(ra_new(g, RA_LAYOUT, VGROUP, FRAME, LAYOUT_Label, (ULONG)cfg_string[STR_UNICONIFY_HOTKEY], ADD(hotbox),
                       ADD(ra_button(g, SY_SETKEY, cfg_string[STR_RA_SETHOTKEY])), ADD(mmb), TAG_END)),
            CHILD_WeightedHeight, 0, ADD(cra_filler(g)), TAG_END);
        pages[SYS_ICONS] = icon_make(g, &icon);

        t.n = 0;
        for (a = 0; a < NUM_MODULES; a++) {
            text = external_module_list[a];
            if (!FindSystemFile(external_module_name[a], path, 80, SYSFILE_MODULE)) {
                if ((text = ra_alloc(g, strlen(text) + strlen(cfg_string[STR_RA_NOTFOUND]) + 4)))
                    lsprintf(text, "%s (%s)", external_module_list[a], cfg_string[STR_RA_NOTFOUND]);
            }
            module[a] = ra_check(g, SY_MODULE, text, config->loadexternal & external_module_map[a]);
            cra_tag(&t, LAYOUT_AddChild, (ULONG)module[a]);
        }
        cra_tag(&t, LAYOUT_Orientation, LAYOUT_ORIENT_VERT);
        cra_tag(&t, LAYOUT_BevelStyle, BVS_GROUP);
        cra_tag(&t, LAYOUT_SpaceOuter, TRUE);
        cra_tag(&t, LAYOUT_Label, (ULONG)cra_plain(g, cfg_string[STR_MODULE_LIST_TITLE]));
        text = cra_plain(g, cfg_string[STR_MODULE_LIST_CHECK_STRING]); /* "(  Check indicates a module to be pre-loaded)" */
        while (*text == '(' || *text == ' ') text++;
        if (*text && text[strlen(text) - 1] == ')') text[strlen(text) - 1] = 0;
        pages[SYS_MODULES] = ra_new(g, RA_LAYOUT, VGROUP, ADD(cra_layout(g, &t)), CHILD_WeightedHeight, 0,
                                    LAYOUT_AddImage, (ULONG)ra_text(g, text, 0), CHILD_WeightedHeight, 0,
                                    ADD(cra_filler(g)), TAG_END);

        body = cra_subpages(g, names, pages, order, SYSP_NUM, current, &list, &page);
        root = cra_root(g, body, CRAF_LOAD);
        cra_help(cfg_string[STR_MAINMENU_SYSTEM], names[current]);
        if (cra_open(g, cfg_string[STR_SYSTEM_SCREEN], root)) {
            for (r = -1; r < 0 && !again;) {
                switch (cra_event(g, &id, &code)) {
                    case EV_OKAY:
                        cra_tableread(&tab[SYS_AMIGADOS], NULL, NULL);
                        cra_tableread(&tab[SYS_CLOCK], (char *)&config->scrclktype, (char *)&config->icontype);
                        cra_tableread(&tab[SYS_DIRECTORIES], (char *)&config->dirflags, (char *)&config->showfree);
                        cra_tableread(&tab[SYS_SHOWPATTERN], (char *)&config->hiddenbit, NULL);
                        cra_tableread(&tab[SYS_STARTUP], NULL, NULL);
                        cra_tableread(&tab[SYS_VIEWPLAY], (char *)&config->viewbits, NULL);
                        config->priority = atoi(pri);
                        a = atoi(bufs);
                        config->bufcount = (a < 1) ? 1 : (a > 255) ? 255 : a;
                        config->showdelay = atoi(delay);
                        config->fadetime = atoi(fade);
                        config->tabsize = atoi(tabs);
                        config->viewtext_topleftx = atoi(tx);
                        config->viewtext_toplefty = atoi(ty);
                        config->viewtext_width = atoi(tw);
                        config->viewtext_height = atoi(th);
                        LParsePatternI(config->showpat, config->showpatparsed);
                        LParsePatternI(config->hidepat, config->hidepatparsed);
                        config->hotkeycode = hotcode;
                        config->hotkeyqual = hotqual;
                        config->hotkeyflags &= ~1;
                        if (ra_get(mmb, GA_Selected)) config->hotkeyflags |= 1;
                        icon_keep(g, &icon);
                        icon_store(&icon);
                        for (a = 0; a < NUM_MODULES; a++) {
                            config->loadexternal &= ~external_module_map[a];
                            if (ra_get(module[a], GA_Selected)) config->loadexternal |= external_module_map[a];
                        }
                        configmsg(CONFIG_NEW_HOTKEY);
                        cra_busy(1);
                        readhelp();
                        cra_busy(0);
                        if (opts_take(&tab[SYS_OPTS])) r = 1;
                        break;
                    case EV_CANCEL: r = 0; break;
                    case EV_GADGET:
                        switch (id) {
                            case ID_LISTGAD:
                                a = (LONG)ra_get(list, LISTBROWSER_Selected);
                                if (a < 0 || a >= SYSP_NUM || a == current) break;
                                ra_setpage(g, root, page, current = a);
                                cra_help(cfg_string[STR_MAINMENU_SYSTEM], names[a]);
                                break;
                            case ID_DEFAULT:
                            case ID_LOAD: again = doload(CFG_SYSTEM, id == ID_LOAD); break;
                            case SY_SETKEY:
                                /* the present hotkey must not work while the new one is pressed */
                                config->hotkeycode = config->hotkeyqual = (USHORT)~0;
                                configmsg(CONFIG_NEW_HOTKEY);
                                a = cra_capturekey(cfg_string[STR_KEYS_PRESS], &hotcode, &hotqual);
                                if (a == 2) {
                                    hotcode = (USHORT)~0;
                                    hotqual = 0;
                                }
                                config->hotkeycode = oldcode;
                                config->hotkeyqual = oldqual;
                                configmsg(CONFIG_NEW_HOTKEY);
                                if (a) {
                                    hotkey_text(hottext, hotcode, hotqual);
                                    ra_setinpage(g, page, hotbox, GA_Text, (ULONG)hottext, TAG_END);
                                }
                                break;
                            case SY_ICONSTR:
                                icon_keep(g, &icon);
                                page_listset(g, root, icon.list, icon.items, icon.sel);
                                break;
                            case SY_ICONREQ:
                                if (cra_browse(g, page, icon.str, NULL, 0, 80)) {
                                    icon_keep(g, &icon);
                                    page_listset(g, root, icon.list, icon.items, icon.sel);
                                }
                                break;
                            case SY_ICONLIST:
                                a = (LONG)ra_get(icon.list, LISTBROWSER_Selected);
                                if (a < 0 || a >= icon.num || a == icon.sel) break;
                                icon_keep(g, &icon);
                                icon.sel = a;
                                page_listset(g, root, icon.list, icon.items, a);
                                ra_setinpage(g, page, icon.str, STRINGA_TextVal, (ULONG)icon.path[a], TAG_END);
                                break;
                            case SY_TOOLREQ: cra_browse(g, page, icon.tool, NULL, 0, 80); break;
                            default:
                                a = (id - SYSP_BASE) / 40;
                                if (id >= SYSP_BASE && a < SYS_OPTS && systemgadgets[a] && a != SYS_MODULES)
                                    cra_tablereq(g, &tab[a], id, page);
                                break;
                        }
                        break;
                }
            }
        }
        cra_end(g);
    } while (again);
    if (r != 1) opts_undo();
    return (page_done(undo, UNDO_MAIN | UNDO_FILETYPE, r));
}
