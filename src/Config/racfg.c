/*
 * racfg.c - ReAction windows of ConfigOpus: framework and main window. See cfgra.h. GPL, see ../ra/ra.h.
 */

#include "config.h"
#include "cfgra.h"

int cfg_ra; /* 1 = the settings are ReAction windows */

/* ---------------------------------------------------------------- windows */

#define MAXLEVEL 10

static struct {
    struct RaGui *g;
    struct Window *below; /* what Window was before */
    struct Requester req; /* blocks this window */
    int busy;
} level[MAXLEVEL];
static int depth;

/* Can ReAction be used? Called before the first window. */
int cra_start(void)
{
    struct RaGui *g = ra_dialogon(NULL, Screen, RAF(RA_STRING) | RAF(RA_CHECKBOX) | RAF(RA_CHOOSER) |
                                                    RAF(RA_LISTBROWSER));

    if (!g) return (0);
    ra_enddialog(g);
    return (1);
}

struct RaGui *cra_begin(ULONG classes)
{
    struct RaGui *g;

    if (depth == MAXLEVEL || !(g = ra_dialog(Window, classes))) return (NULL);
    g->idcmp = IDCMP_RAWKEY; /* the Help key */
    g->compact = (g->screen->Height < 320);
    return (g);
}

/* Block (ON = 1) or release the window on top; calls can be nested. */
void cra_busy(int on)
{
    if (!depth) return;
    if (on) {
        if (level[depth - 1].busy++) return;
        memset(&level[depth - 1].req, 0, sizeof(struct Requester));
        InitRequester(&level[depth - 1].req);
        Request(&level[depth - 1].req, Window);
    }
    else {
        if (!level[depth - 1].busy || --level[depth - 1].busy) return;
        EndRequest(&level[depth - 1].req, Window);
    }
    ra_busy(level[depth - 1].g, on);
}

/* Open the window; it becomes "Window". */
int cra_open(struct RaGui *g, char *title, Object *root)
{
    if (!ra_open(g, title, depth ? Window : NULL, root)) return (0);
    cra_busy(1);
    level[depth].g = g;
    level[depth].below = Window;
    level[depth++].busy = 0;
    Window = g->win;
    return (1);
}

/* Close the window (if it was opened) and free everything. */
void cra_end(struct RaGui *g)
{
    int opened = (depth && level[depth - 1].g == g);

    if (opened) Window = level[--depth].below;
    ra_enddialog(g);
    if (opened && depth) {
        cra_busy(0);
        ActivateWindow(Window);
    }
}

/* ra_event(), with the Help key and all keys if g->rawkeys is set (EV_OTHER). */
int cra_event(struct RaGui *g, int *id, int *code)
{
    ULONG event = ra_wait(g, code);

    if (event == WMHI_IGNORE) return (EV_OTHER);
    switch (event & WMHI_CLASSMASK) {
        case WMHI_CLOSEWINDOW: return (EV_CANCEL);
        case WMHI_VANILLAKEY:
            if ((event & WMHI_KEYMASK) == 27) return (EV_CANCEL);
            if ((event & WMHI_KEYMASK) == 13) return (EV_OKAY);
            break;
        case WMHI_RAWKEY:
            if (g->rawkeys) return (EV_OTHER);
            if ((event & WMHI_KEYMASK) == 0x5f) doconfighelp();
            break;
        case WMHI_GADGETUP:
            *id = event & WMHI_GADGETMASK;
            if (*id == ID_OKAY) return (EV_OKAY);
            if (*id == ID_CANCEL) return (EV_CANCEL);
            return (EV_GADGET);
    }
    return (EV_NONE);
}

/* The help text that belongs to a page (see readhelp()). */
void cra_help(char *page, char *sub)
{
    strcpy(currenthelpname, page);
    if (sub) makehelpname(sub);
}

/* ---------------------------------------------------------------- layout */

void cra_tag(struct CraTags *t, ULONG tag, ULONG data)
{
    if (t->n < CRA_MAXTAGS) {
        t->t[t->n].ti_Tag = tag;
        t->t[t->n++].ti_Data = data;
    }
}

Object *cra_layout(struct RaGui *g, struct CraTags *t)
{
    if (t->n == CRA_MAXTAGS) g->failed = 1; /* a part of the window would be missing */
    t->t[t->n].ti_Tag = TAG_END;
    return (ra_newa(g, RA_LAYOUT, t->t));
}

/* Empty space that takes what is left. */
Object *cra_filler(struct RaGui *g)
{
    return (ra_new(g, RA_LAYOUT, LAYOUT_Orientation, LAYOUT_ORIENT_VERT, TAG_END));
}

Object *cra_group(struct RaGui *g, char *title, Object *body)
{
    return (ra_new(g, RA_LAYOUT, VGROUP, FRAME, title ? LAYOUT_Label : TAG_IGNORE, (ULONG)title, ADD(body), TAG_END));
}

/* A button that every window has: its first letter shall be its shortcut everywhere. */
Object *cra_first(struct RaGui *g, int id, int text)
{
    Object *gad;

    g->keymode = RA_FIRSTKEY;
    gad = ra_button(g, id, cfg_string[text]);
    g->keymode = RA_AUTOKEY;
    return (gad);
}

/* The whole window: BODY and the buttons below it. */
Object *cra_root(struct RaGui *g, Object *body, int flags)
{
    Object *row, *def, *open;

    if (flags & CRAF_LOAD) {
        def = ra_button(g, ID_DEFAULT, cfg_string[STR_MENU_DEFAULT]);
        open = ra_button(g, ID_LOAD, cfg_string[STR_MENU_OPEN]);
    }
    else
        def = open = NULL;
    row = ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_EvenSize, TRUE, ADD(cra_first(g, ID_OKAY, STR_OKAY)),
                 def ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)def, open ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)open,
                 ADD(cra_first(g, ID_CANCEL, STR_CANCEL)), TAG_END);
    return (ra_new(g, RA_LAYOUT, ROOT, ADD(body), (flags & CRAF_FIX) ? CHILD_WeightedHeight : TAG_IGNORE, 0, ADD(row),
                   CHILD_WeightedHeight, 0, TAG_END));
}

/* Width of TEXT in the font of the gadgets. */
int cra_width(struct RaGui *g, char *text)
{
    struct RastPort trp;

    InitRastPort(&trp);
    SetFont(&trp, g->dri->dri_Font);
    return (TextLength(&trp, text, strlen(text)));
}

/* A copy of TEXT without the dots at its end (titles of the classic pages). */
char *cra_plain(struct RaGui *g, char *text)
{
    char *new = ra_alloc(g, strlen(text) + 1), *p;

    if (!new) return (text);
    strcpy(new, text);
    for (p = new + strlen(new); p > new && (p[-1] == '.' || p[-1] == ' '); *--p = 0);
    return (new);
}

/* The same in a buffer of its own: for the title of a window that is opened at once. */
char *cra_nodots(char *text)
{
    static char buf[100];
    char *p;

    LStrnCpy(buf, text, 99);
    buf[99] = 0;
    for (p = buf + strlen(buf); p > buf && (p[-1] == '.' || p[-1] == ' '); *--p = 0);
    return (buf);
}

/* Text in a line made with ra_infobox(). */
void cra_info(struct RaGui *g, Object *box, char *text)
{
    ra_set(g, box, GA_Text, (ULONG)(text ? text : ""), TAG_END);
}

/* Change a string gadget that may be on a page. */
static void cra_settext(struct RaGui *g, Object *page, Object *gad, char *text)
{
    if (page)
        ra_setinpage(g, page, gad, STRINGA_TextVal, (ULONG)text, TAG_END);
    else
        ra_set(g, gad, STRINGA_TextVal, (ULONG)text, TAG_END);
}

/* File (DIR = 0) or directory requester for string gadget GAD, whose text has SIZE bytes. */
int cra_browse(struct RaGui *g, Object *page, Object *gad, char *defdir, int dir, int size)
{
    char buf[600];

    ra_getstring(gad, buf, 256);
    if (!system_requester(buf, defdir, NULL, dir)) return (0);
    buf[size - 1] = 0;
    cra_settext(g, page, gad, buf);
    return (1);
}

/* ---------------------------------------------------------------- tables of ConfigGadgets */

/*
 * One part of a page after the other is added to TARGET. Lines with a label (KIND 1) that follow each other are
 * collected in SEC, so that their labels form a column; the same is done for lines without (KIND 0).
 */
struct Section {
    struct CraTags target, sec;
    int kind;
};

/* END = 1: nothing follows. If there is only one part it needs no layout of its own: few levels save stack. */
static void sec_flush(struct RaGui *g, struct Section *s, int end)
{
    if (end && !s->target.n) {
        s->target = s->sec;
        return;
    }
    if (s->sec.n) {
        cra_tag(&s->sec, LAYOUT_Orientation, LAYOUT_ORIENT_VERT);
        cra_tag(&s->target, LAYOUT_AddChild, (ULONG)cra_layout(g, &s->sec));
        cra_tag(&s->target, CHILD_WeightedHeight, 0);
        s->sec.n = 0;
    }
}

static void sec_add(struct RaGui *g, struct Section *s, char *label, Object *gad)
{
    int kind = (label != NULL);

    if (kind != s->kind) sec_flush(g, s, 0);
    s->kind = kind;
    cra_tag(&s->sec, LAYOUT_AddChild, (ULONG)gad);
    cra_tag(&s->sec, CHILD_WeightedHeight, 0);
    if (label) cra_tag(&s->sec, CHILD_Label, (ULONG)ra_label(g, label));
}

#define ISRADIO(t) ((t) == CTYPE_RAD || (t) == CTYPE_MRAD)
#define ISREAL(t)  (ISRADIO(t) || (t) == CTYPE_GAD || (t) == CTYPE_STR)

/* Is a radio button selected? */
static int tab_radio(struct ConfigGadget *c, int flags)
{
    return ((c->type == CTYPE_MRAD) ? !(flags & c->mutualex & ~c->bit)
                                    : (flags & (c->mutualex | c->bit)) == c->bit); /* BIT can be several bits */
}

/* The radio buttons with the flag word of line FIRST, up to line END, as a chooser. */
static Object *tab_chooser(struct RaGui *g, struct ConfigGadget *tab, int first, int end, int id, int flags)
{
    char *labels[12];
    int a, n = 0, sel = 0;

    for (a = first; a < end && n < 11; a++) {
        if (!ISRADIO(tab[a].type) || tab[a].value != tab[first].value) continue;
        if (tab_radio(&tab[a], flags)) sel = n;
        labels[n++] = cfg_string[tab[a].nameentry];
    }
    labels[n] = NULL;
    return (ra_chooser(g, id, labels, sel));
}

static char *tab_label(struct ConfigGadget *tab, int a)
{
    if (tab[a].bit & 4) a++; /* the button of the file requester has the text */
    return (cfg_string[tab[a].nameentry]);
}

/* Make the gadgets of the groups in TAB. FLAG and FLAG2 = the flag words, STRINGS = texts of the string gadgets. */
Object *cra_table(struct RaGui *g, struct CraTable *t, struct ConfigGadget *tab, int idbase, int flag, int flag2,
                  char **strings)
{
    static struct Section page, group; /* large, and never used twice at the same time */
    struct CraTags row;
    Object *gad;
    int a, b, n, start, end, radios, others, two, avail, w, flags, str = 0; /* w = widest text */
    char *title, *label;

    for (n = 0; tab[n].type; n++);
    t->tab = tab;
    t->idbase = idbase;
    t->strings = strings;
    if (!(t->gad = ra_alloc(g, sizeof(Object *) * (n + 1)))) return (NULL);
    avail = g->screen->Width - 215;
    if (avail > 560) avail = 560;
    memset(&page, 0, sizeof(page));

    for (start = 0; tab[start].type; start = end) {
        title = NULL;
        if (tab[start].type == CTYPE_TEXT) {
            if (tab[start].nameentry >= 0) title = cra_plain(g, cfg_string[tab[start].nameentry]);
            start++;
        }
        for (end = start, radios = others = w = 0; tab[end].type && tab[end].type != CTYPE_TEXT; end++) {
            if (ISRADIO(tab[end].type))
                radios++;
            else if (ISREAL(tab[end].type))
                others++;
            if (ISREAL(tab[end].type) && tab[end].nameentry >= 0 && (tab[end].type != CTYPE_STR) && (b = cra_width(g, cfg_string[tab[end].nameentry])) > w) w = b;
        }
        if (!radios && !others) continue;
        if (!others) { /* a choice and nothing else: one line */
            for (a = start; !ISRADIO(tab[a].type); a++);
            t->gad[a] = tab_chooser(g, tab, a, end, idbase + a, tab[a].value ? flag2 : flag);
            if (title && cra_width(g, title) + w + 60 > avail) /* too long for one line */
                sec_add(g, &page, NULL, cra_group(g, title, t->gad[a]));
            else
                sec_add(g, &page, title ? title : "", t->gad[a]);
            continue;
        }

        two = (w * 2 + 80 < avail); /* two check boxes in a line */
        memset(&group, 0, sizeof(group));
        for (a = start, radios = 0, label = NULL; a < end; a++) {
            flags = tab[a].value ? flag2 : flag;
            row.n = 0;
            switch (tab[a].type) {
                case CTYPE_SKIP: /* VALUE 2: the label of the choice that follows (not in the classic windows) */
                    if (tab[a].value == 2) label = cfg_string[tab[a].nameentry];
                    break;
                case CTYPE_RAD:
                case CTYPE_MRAD:
                    if (radios & (1 << tab[a].value)) break;
                    radios |= 1 << tab[a].value;
                    sec_add(g, &group, label, t->gad[a] = tab_chooser(g, tab, a, end, idbase + a, flags));
                    label = NULL;
                    break;
                case CTYPE_GAD:
                    cra_tag(&row, LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ);
                    cra_tag(&row, LAYOUT_EvenSize, TRUE);
                    for (n = 0; n <= two; n++) {
                        gad = ra_check(g, idbase + a, cfg_string[tab[a].nameentry], flags & tab[a].bit);
                        t->gad[a] = gad;
                        cra_tag(&row, LAYOUT_AddChild, (ULONG)gad);
                        for (b = a + 1; b < end && !ISREAL(tab[b].type); b++);
                        if (n == two || b == end || tab[b].type != CTYPE_GAD) break;
                        a = b;
                        flags = tab[a].value ? flag2 : flag;
                    }
                    if (n < two) cra_tag(&row, LAYOUT_AddChild, (ULONG)cra_filler(g));
                    sec_add(g, &group, NULL, two ? cra_layout(g, &row) : gad);
                    break;
                case CTYPE_STR:
                    title = title ? title : "";
                    cra_tag(&row, LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ);
                    b = a;
                    w = 0;
                    for (;;) { /* short number gadgets share a line */
                        gad = ra_string(g, idbase + a, strings[str++], tab[a].mutualex,
                                        (tab[a].mutualex > 9) ? 16 : tab[a].mutualex);
                        t->gad[a] = gad;
                        cra_tag(&row, LAYOUT_AddChild, (ULONG)gad);
                        if (tab[a].mutualex > 9) break;
                        cra_tag(&row, CHILD_WeightedWidth, 0);
                        if (a != b) cra_tag(&row, CHILD_Label, (ULONG)ra_label(g, tab_label(tab, a)));
                        w += cra_width(g, tab_label(tab, a)) + (tab[a].mutualex + 3) * g->dri->dri_Font->tf_XSize;
                        for (n = a + 1; n < end && !ISREAL(tab[n].type); n++);
                        if (n == end || tab[n].type != CTYPE_STR || tab[n].mutualex > 9 ||
                            w + cra_width(g, tab_label(tab, n)) + 90 > avail)
                            break;
                        a = n;
                    }
                    if (tab[a].bit & 4) { /* with a button for the file requester */
                        cra_tag(&row, LAYOUT_AddChild, (ULONG)ra_button(g, idbase + a + 1, "..."));
                        cra_tag(&row, CHILD_WeightedWidth, 0);
                    }
                    else if (tab[a].mutualex <= 9)
                        cra_tag(&row, LAYOUT_AddChild, (ULONG)cra_filler(g));
                    sec_add(g, &group, tab_label(tab, b), cra_layout(g, &row));
                    break;
            }
        }
        sec_flush(g, &group, 1);
        cra_tag(&group.target, LAYOUT_Orientation, LAYOUT_ORIENT_VERT);
        if (title && *title) {
            cra_tag(&group.target, LAYOUT_BevelStyle, BVS_GROUP);
            cra_tag(&group.target, LAYOUT_SpaceOuter, TRUE);
            cra_tag(&group.target, LAYOUT_Label, (ULONG)title);
        }
        sec_add(g, &page, NULL, cra_layout(g, &group.target));
    }
    sec_flush(g, &page, 1);
    cra_tag(&page.target, LAYOUT_AddChild, (ULONG)cra_filler(g));
    cra_tag(&page.target, LAYOUT_Orientation, LAYOUT_ORIENT_VERT);
    return (cra_layout(g, &page.target));
}

/* Flag word VALUE as the gadgets show it; bits of OLD that have no gadget are kept. */
int cra_readflags(struct CraTable *t, int value, int old)
{
    struct ConfigGadget *tab = t->tab;
    int a, sel = 0, n = 0, on, set = 0;

again: /* first clear, then set: radio buttons can have bits in common */
    for (a = 0; tab[a].type; a++) {
        if (tab[a].type == CTYPE_TEXT) sel = -1;
        if (tab[a].value != value) continue;
        if (ISRADIO(tab[a].type)) {
            if (t->gad[a]) {
                sel = ra_get(t->gad[a], CHOOSER_Selected);
                n = 0;
            }
            on = (sel == n++ && tab[a].type == CTYPE_RAD);
        }
        else if (tab[a].type == CTYPE_GAD)
            on = (ra_get(t->gad[a], GA_Selected) != 0);
        else
            continue;
        if (on && set)
            old |= tab[a].bit;
        else if (!on && !set)
            old &= ~tab[a].bit;
    }
    if (!set++) goto again;
    return (old);
}

/* Take over everything that the gadgets show. */
void cra_tableread(struct CraTable *t, char *flag, char *flag2)
{
    int a, str = 0;

    if (flag) *flag = cra_readflags(t, 0, (UBYTE)*flag);
    if (flag2) *flag2 = cra_readflags(t, 1, (UBYTE)*flag2);
    for (a = 0; t->tab[a].type; a++)
        if (t->tab[a].type == CTYPE_STR) ra_getstring(t->gad[a], t->strings[str++], t->tab[a].mutualex);
}

/* If ID is the button of a file requester in this table: use it. */
int cra_tablereq(struct RaGui *g, struct CraTable *t, int id, Object *page)
{
    int a = id - t->idbase, n;

    for (n = 0; t->tab[n].type; n++);
    if (a < 1 || a >= n || t->tab[a].type != CTYPE_REQ) return (0);
    cra_browse(g, page, t->gad[a - 1], t->tab[a].buffer, t->tab[a].bit, t->tab[a - 1].mutualex);
    return (1);
}

/*
 * A list of NAMES on the left, their PAGES on the right. ORDER = the page of each line of the list (NULL = as they are);
 * NAMES is sorted like this, too, so that CURRENT, the line of the list, is also its index in NAMES afterwards.
 */
Object *cra_subpages(struct RaGui *g, char **names, Object **pages, const char *order, int num, int current,
                     Object **list, Object **page)
{
    struct CraTags t;
    char *oldnames[16];
    Object *oldpages[16];
    int a, w = 0, b;

    if (order) {
        CopyMem(names, oldnames, num * sizeof(char *));
        CopyMem(pages, oldpages, num * sizeof(Object *));
        for (a = 0; a < num; a++) {
            names[a] = oldnames[(int)order[a]];
            pages[a] = oldpages[(int)order[a]];
        }
    }
    t.n = 0;
    for (a = 0; a < num; a++) {
        cra_tag(&t, PAGE_Add, (ULONG)pages[a]);
        if ((b = cra_width(g, names[a])) > w) w = b;
    }
    cra_tag(&t, PAGE_Current, current);
    t.t[t.n].ti_Tag = TAG_END;
    ra_keypages(g, pages, num, current);
    *page = ra_newa(g, RA_PAGE, t.t);
    *list = ra_listbrowser(g, ID_LISTGAD, names, current);
    return (ra_new(g, RA_LAYOUT, HGROUP, ADD(*list), CHILD_MinWidth, w + (g->compact ? 28 : 36), CHILD_WeightedWidth, 0, ADD(*page), TAG_END));
}

/* ---------------------------------------------------------------- colours */

int cra_pen(int colour)
{
    return (screen_pens[colour & 15].pen);
}

/* Black or white, whichever can be read on COLOUR. */
static int cra_contrast(int colour)
{
    int a, l, best = 0, dist = -1, num = 1 << (screen_depth > 4 ? 4 : screen_depth), lum[16];
    ULONG *c = config->new_palette;

    for (a = 0; a < num; a++, c += 3) lum[a] = (3 * (c[0] >> 24) + 6 * (c[1] >> 24) + (c[2] >> 24)) / 10;
    for (a = 0; a < num; a++) {
        l = abs(lum[a] - lum[colour]);
        if (l > dist) {
            dist = l;
            best = a;
        }
    }
    return (best);
}

/* A row of buttons, one for each colour; they have the IDs ID, ID + 1... */
Object *cra_colours(struct RaGui *g, struct CraColours *c, int id, int sel)
{
    struct CraTags t;
    int a;

    c->num = 1 << (screen_depth > 4 ? 4 : screen_depth);
    c->id = id;
    c->sel = sel;
    t.n = 0;
    for (a = 0; a < c->num; a++) {
        c->gad[a] = ra_new(g, RA_BUTTON, GA_ID, id + a, GA_RelVerify, TRUE, GA_Text, (ULONG)((a == sel) ? "X" : " "),
                           BUTTON_BackgroundPen, cra_pen(a), BUTTON_TextPen, cra_pen(cra_contrast(a)), TAG_END);
        cra_tag(&t, LAYOUT_AddChild, (ULONG)c->gad[a]);
        cra_tag(&t, CHILD_MinWidth, cra_width(g, "X") + ((c->num > 8) ? 5 : 10));
    }
    cra_tag(&t, LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ);
    cra_tag(&t, LAYOUT_EvenSize, TRUE);
    cra_tag(&t, LAYOUT_InnerSpacing, 0);
    return (cra_layout(g, &t));
}

void cra_setcolour(struct RaGui *g, struct CraColours *c, int sel, Object *page)
{
    int a, i;

    for (i = 0; i < 2; i++) {
        a = i ? sel : c->sel;
        if (a < 0 || a >= c->num) continue;
        if (page)
            ra_setinpage(g, page, c->gad[a], GA_Text, (ULONG)(i ? "X" : " "), TAG_END);
        else
            ra_set(g, c->gad[a], GA_Text, (ULONG)(i ? "X" : " "), TAG_END);
    }
    c->sel = sel;
}

/* 1 = ID was one of the colour buttons; it is selected now. */
int cra_colourevent(struct RaGui *g, struct CraColours *c, int id, Object *page)
{
    if (id < c->id || id >= c->id + c->num) return (0);
    cra_setcolour(g, c, id - c->id, page);
    return (1);
}

/* ---------------------------------------------------------------- small windows */

/* Wait for a key. Returns 1 = CODE and QUAL are set, 2 = "no key", 0 = cancelled. */
int cra_capturekey(char *text, USHORT *code, USHORT *qual)
{
    struct RaGui *g;
    int id, c, r = -1;
    Object *body, *row;

    if (!(g = cra_begin(0))) return (0);
    g->rawkeys = 1;
    body = ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_HorizAlignment, LALIGN_CENTER, LAYOUT_SpaceOuter, TRUE, LAYOUT_AddImage,
                  (ULONG)ra_text(g, text, 1), TAG_END);
    row = ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_EvenSize, TRUE, ADD(ra_button(g, ID_USER, cfg_string[STR_RA_NOHOTKEY])),
                 ADD(ra_button(g, ID_CANCEL, cfg_string[STR_CANCEL])), TAG_END);
    if (cra_open(g, "ConfigOpus", ra_new(g, RA_LAYOUT, ROOT, ADD(body), ADD(row), CHILD_WeightedHeight, 0, TAG_END))) {
        while (r < 0) {
            switch (cra_event(g, &id, &c)) {
                case EV_CANCEL: r = 0; break;
                case EV_GADGET: r = 2; break;
                case EV_OTHER:
                    if (g->rawcode & 0x80 || (g->rawcode >= 0x60 && g->rawcode <= 0x67)) break;
                    *qual = g->rawqual & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND | IEQUALIFIER_CONTROL |
                                          IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT | IEQUALIFIER_LALT | IEQUALIFIER_RALT);
                    *code = g->rawcode;
                    r = (*code == 0x45 && !*qual) ? 0 : 1; /* Esc */
                    break;
            }
        }
    }
    cra_end(g);
    return (r > 0 ? r : 0);
}

/*
 * A list to look at (MARKS and ITEM = NULL), to choose from (ITEM = the line) or to mark lines in (MARKS: 0 or 1 for
 * each line). LINES = how many shall be visible.
 */
int cra_list(char *title, char **items, char *marks, int *item, int lines)
{
    struct RaGui *g;
    Object *list, *row, *all;
    char **show = items, *p;
    int a, num, id, code, sel, w = 0, b, r = -1, allon = 1, h;

    if (!(g = cra_begin(RAF(RA_LISTBROWSER)))) return (0);
    for (num = b = 0; items[num]; num++) {
        b += strlen(items[num]) + 5;
        if ((a = cra_width(g, items[num])) > w) w = a;
    }
    if (marks && (show = ra_alloc(g, (num + 1) * sizeof(char *))) && (p = ra_alloc(g, b + 1))) {
        for (a = 0; a < num; a++) {
            show[a] = p;
            strcpy(p, marks[a] ? "[x] " : "[  ] ");
            strcat(p, items[a]);
            p += strlen(items[a]) + 6;
        }
        w += cra_width(g, "[  ] ");
    }
    if (g->failed || !show) {
        cra_end(g);
        return (0);
    }
    if ((w += 40) > g->screen->Width - 40) w = g->screen->Width - 40;
    h = lines * (g->dri->dri_Font->tf_YSize + 1) + 6;
    if (h > g->screen->Height - 80) h = g->screen->Height - 80;
    list = (!marks && num && strchr(items[0], '\t')) ? ra_listcolumns(g, ID_LISTGAD, show, -1, 35)
                                                       : ra_listbrowser(g, ID_LISTGAD, show, -1);
    all = marks ? ra_button(g, ID_USER, cfg_string[STR_ALL]) : NULL;
    row = ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_EvenSize, TRUE, ADD(cra_first(g, ID_OKAY, STR_OKAY)),
                 all ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)all, (marks || item) ? LAYOUT_AddChild : TAG_IGNORE,
                 (ULONG)((marks || item) ? cra_first(g, ID_CANCEL, STR_CANCEL) : NULL), TAG_END);
    g->freeheight = 1;
    if (cra_open(g, title, ra_new(g, RA_LAYOUT, ROOT, ADD(list), CHILD_MinWidth, w, CHILD_MinHeight, h, ADD(row),
                                  CHILD_WeightedHeight, 0, TAG_END))) {
        while (r < 0) {
            switch (cra_event(g, &id, &code)) {
                case EV_CANCEL: r = 0; break;
                case EV_OKAY: r = 1; break;
                case EV_GADGET:
                    if (id == ID_LISTGAD) {
                        sel = (LONG)ra_get(list, LISTBROWSER_Selected);
                        if (sel < 0 || sel >= num) break;
                        if (marks) {
                            marks[sel] = !marks[sel];
                            strcpy(show[sel], marks[sel] ? "[x] " : "[  ] ");
                            strcat(show[sel], items[sel]);
                            ra_listset(g, list, show, sel);
                        }
                        else if (ra_get(list, LISTBROWSER_RelEvent) == LBRE_DOUBLECLICK)
                            r = 1;
                    }
                    else if (id == ID_USER) { /* all or none */
                        for (a = 0; a < num; a++) {
                            marks[a] = allon;
                            strcpy(show[a], allon ? "[x] " : "[  ] ");
                            strcat(show[a], items[a]);
                        }
                        ra_listset(g, list, show, -1);
                        allon = !allon;
                    }
                    break;
            }
        }
        if (r && item) {
            *item = (LONG)ra_get(list, LISTBROWSER_Selected);
            if (*item < 0 || *item >= num) r = 0;
        }
    }
    cra_end(g);
    return (r > 0);
}

/* ---------------------------------------------------------------- main window */

static const struct {
    short page, text;
    int (*func)(void);
} mainpage[] = {
    { CFG_DRIVE, STR_MAINMENU_DRIVES, ra_drives },          { CFG_GADGET, STR_MAINMENU_GADGETS, ra_buttons },
    { CFG_MENU, STR_MAINMENU_MENUS, ra_menus },             { CFG_OPERATION, STR_MAINMENU_OPERATION, ra_operation },
    { CFG_HOTKEYS, STR_MAINMENU_HOTKEYS, ra_hotkeys },      { CFG_KEYS, STR_KEYS_PAGE, ra_keys },
    { CFG_FILETYPE, STR_MAINMENU_FILETYPES, ra_filetypes }, { CFG_SYSTEM, STR_MAINMENU_SYSTEM, ra_system },
    { CFG_SCREEN, STR_MAINMENU_SCREEN, ra_screen },
};
#define NUMPAGES (sizeof(mainpage) / sizeof(mainpage[0]))

enum { MID_DEFAULT = ID_USER + 20, MID_OPEN, MID_SAVEAS, MID_OPENTEXT, MID_SAVETEXT, MID_SAVE };

/* Show the main window until something is chosen: the ID of the button, or RA_FAILED. */
static int cra_mainmenu(void)
{
    struct RaGui *g;
    struct CraTags t;
    char *pages[3], *files[5];
    Object *body, *filerow, *endrow;
    int a, b, id, code, r = RA_FAILED, was;

    if (!(g = cra_begin(0))) return (RA_FAILED);
    cra_help(cfg_string[STR_MAIN_MENU], NULL);
    t.n = 0;
    cra_tag(&t, LAYOUT_Orientation, LAYOUT_ORIENT_VERT);
    cra_tag(&t, LAYOUT_BevelStyle, BVS_GROUP);
    cra_tag(&t, LAYOUT_SpaceOuter, TRUE);
    cra_tag(&t, LAYOUT_Label, (ULONG)cfg_string[STR_RA_PAGES]);
    for (a = 0; a < (int)NUMPAGES; a += 3) {
        for (b = 0; b < 3 && a + b < (int)NUMPAGES; b++) pages[b] = cfg_string[mainpage[a + b].text];
        if (b < 3) {
            body = ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_EvenSize, TRUE, ADD(ra_button(g, ID_USER + a, pages[0])),
                          ADD((b > 1) ? ra_button(g, ID_USER + a + 1, pages[1]) : cra_filler(g)), ADD(cra_filler(g)),
                          TAG_END);
        }
        else
            body = ra_buttonrow(g, ID_USER + a, pages, 3);
        cra_tag(&t, LAYOUT_AddChild, (ULONG)body);
    }
    body = cra_layout(g, &t);
    for (a = 0; a < 3; a++) files[a] = cfg_string[STR_MENU_DEFAULT + (a == 1) + (a == 2) * 3];
    files[3] = cfg_string[STR_MENU_OPENTEXT];
    files[4] = cfg_string[STR_MENU_SAVETEXT];
    filerow = ra_new(g, RA_LAYOUT, VGROUP, FRAME, LAYOUT_Label, (ULONG)cfg_string[STR_RA_FILES],
                     ADD(ra_buttonrow(g, MID_DEFAULT, files, 3)),
                     ADD(ra_buttonrow(g, MID_OPENTEXT, files + 3, 2)), TAG_END);
    endrow = ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_EvenSize, TRUE, ADD(cra_first(g, MID_SAVE, STR_MENU_SAVE)),
                    ADD(cra_first(g, ID_OKAY, STR_USE)), ADD(cra_first(g, ID_CANCEL, STR_CANCEL)),
                    TAG_END);
    if (cra_open(g, cfg_string[STR_CONFIGURATION_MAIN_SCREEN],
                 ra_new(g, RA_LAYOUT, ROOT, ADD(body), ADD(filerow), ADD(endrow), CHILD_WeightedHeight, 0, TAG_END))) {
        for (r = 0; !r;) {
            id = 0;
            switch ((a = cra_event(g, &id, &code))) {
                case EV_OKAY:
                case EV_CANCEL:
                    if (a == EV_OKAY && !id) break; /* the Return key: too easy to leave by mistake */
                    r = (a == EV_OKAY) ? ID_OKAY : ID_CANCEL;
                    if ((r == ID_CANCEL || !cmdport) && cfg_unsaved() &&
                        !do_request(cfg_string[STR_EXIT_WITHOUT_SAVING], cfg_string[STR_OKAY_TO_QUIT],
                                    cfg_string[STR_CANCEL]))
                        r = 0;
                    break;
                case EV_GADGET:
                    switch (id) {
                        case MID_DEFAULT:
                        case MID_OPEN:
                            if (!lchanged || request(cfg_string[STR_REALLY_DISCARD_CONFIG])) r = id;
                            break;
                        case MID_SAVEAS:
                            was = (lchanged || changed);
                            dosave(1);
                            if (was && !lchanged && !changed) lchanged = 2; /* DOpus has to be told */
                            break;
                        case MID_SAVETEXT: do_save_text(); break;
                        default: r = id; break;
                    }
                    break;
            }
        }
    }
    cra_end(g);
    return (r);
}

/* Returns only if ReAction failed: then the classic windows are used. */
int cra_mainloop(void)
{
    int r, page;

    for (;;) {
        r = cra_mainmenu();
        switch (r) {
            case RA_FAILED: return (0);
            case MID_DEFAULT:
            case MID_OPEN:
                if (doload(CFG_MAINMENU, r == MID_OPEN)) {
                    readhelp();
                    close_screen();
                    open_screen();
                    configmsg(CONFIG_NEW_HOTKEY);
                }
                break;
            case MID_OPENTEXT: do_open_text(); break;
            case MID_SAVE:
                dosave(0);
                lchanged = 2;
                return (ID_OKAY);
            case ID_OKAY:
            case ID_CANCEL: return (r);
            default:
                page = r - ID_USER;
                if (page < 0 || page >= (int)NUMPAGES) break;
                curoperation = mainpage[page].page;
                r = mainpage[page].func();
                curoperation = -1;
                if (r == RA_FAILED) return (0);
                if (r) lchanged = 1;
                break;
        }
    }
}
