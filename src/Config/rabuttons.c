/*
 * rabuttons.c - ReAction windows of ConfigOpus: the pages with buttons (banks of buttons, drives) and menus. All three
 * are a grid of buttons in their own colours; what a click does is chosen below it. The logic is the one of main2.c
 * and main4.c. GPL, see ../ra/ra.h.
 */

#include "config.h"
#include "cfgra.h"

#define MAXGRID 42
#define NAMELEN 40

enum {
    BP_PREV = ID_USER, BP_NEXT, BP_NEW, BP_INSERT, BP_RIGHT, BP_BELOW, BP_ROWS, BP_MODE, BP_COPYBANK, BP_SWAPBANK,
    BP_DELBANK, BP_SORT, BP_GETDRIVES, BP_TITLE, BP_MENU = 40, BP_FG = 60, BP_BG = 80, BP_GRID = 100
};
enum { MODE_EDIT, MODE_COPY, MODE_SWAP, MODE_DELETE, MODE_PAINT, MODE_INSERT };

struct BtnPage {
    struct RaGui *g;
    int type;                  /* CFG_GADGET, CFG_MENU or CFG_DRIVE */
    int num, rows, cols, down; /* DOWN: the second one is below the first one */
    int cell;                  /* width of a button in pixels */
    Object *gad[MAXGRID], *menu[5], *info, *banktext, *mode;
    char text[MAXGRID][NAMELEN], menutext[5][20], bank_text[40];
    int bank, right;           /* number of the bank or menu; the buttons for the right mouse button are shown */
    struct newdopusfunction *first; /* the first one to copy or swap */
    struct CraColours fg, bg;
    struct TextFont *font;     /* of the buttons: the one DOpus shows them in */
    struct TextAttr attr;
};

/* ---------------------------------------------------------------- access */

static struct dopusgadgetbanks *bankptr(int n)
{
    struct dopusgadgetbanks *b = firstbank;

    while (n-- > 0 && b) b = b->next;
    return (b);
}

static int numbanks(void)
{
    struct dopusgadgetbanks *b;
    int n = 0;

    for (b = firstbank; b; b = b->next) n++;
    return (n);
}

/* Button A of the grid. All three structures have the same size and layout but for the name. */
static struct newdopusfunction *item(struct BtnPage *p, int a)
{
    struct dopusgadgetbanks *b;

    switch (p->type) {
        case CFG_MENU: return (&config->menu[p->bank * 20 + a]);
        case CFG_DRIVE: return ((struct newdopusfunction *)&config->drive[a]);
    }
    if (!(b = bankptr(p->bank))) return (NULL);
    return (&b->gadgets[a + (p->right ? GADCOUNT / 2 : 0)]);
}

static char *itemname(struct BtnPage *p, struct newdopusfunction *f)
{
    if (!f) return ("");
    if (p->type == CFG_DRIVE) return (((struct dopusfunction *)f)->name);
    return (f->name ? f->name : "");
}

static void item_free(struct BtnPage *p, struct newdopusfunction *f)
{
    if (p->type == CFG_DRIVE)
        freefunction((struct dopusfunction *)f);
    else
        freenewfunction(f);
}

/* The strings of F belong to another one too: copy them. */
static void item_dup(struct BtnPage *p, struct newdopusfunction *f)
{
    f->function = getcopy(f->function, -1, NULL);
    if (p->type != CFG_DRIVE) f->name = getcopy(f->name, -1, NULL);
}

static void item_clear(struct BtnPage *p, struct newdopusfunction *f)
{
    if (p->type == CFG_DRIVE) {
        deletedrive((struct dopusfunction *)f);
        return;
    }
    freenewfunction(f);
    clearmenu(f);
    if (p->type == CFG_GADGET) f->bpen = 0;
}

/* ---------------------------------------------------------------- display */

/* Width of TEXT on a button of the grid. */
static int name_width(struct BtnPage *p, char *text)
{
    struct RastPort trp;

    if (!p->font) return (cra_width(p->g, text));
    InitRastPort(&trp);
    SetFont(&trp, p->font);
    return (TextLength(&trp, text, strlen(text)));
}

/* The buttons get the font that DOpus uses for them. Without it they have the one of the screen. */
static void openfont(struct BtnPage *p)
{
    p->attr.ta_Name = (STRPTR)config->fontbufs[FONT_GADGETS];
    p->attr.ta_YSize = config->fontsizes[FONT_GADGETS];
    if (p->attr.ta_Name[0] && p->attr.ta_YSize && DiskfontBase) p->font = OpenDiskFont(&p->attr);
    if (p->font && FONTBOLD(config, FONT_GADGETS)) {
        p->font = bold_open(p->font);
        p->attr.ta_Name = (STRPTR)p->font->tf_Message.mn_Node.ln_Name;
        p->attr.ta_YSize = p->font->tf_YSize;
    }
}

/* Width of the widest name, so that the page is not wider than it has to be. */
static int cellwidth(struct BtnPage *p)
{
    struct dopusgadgetbanks *b;
    int a, w, max = name_width(p, "MMMMMM");

    if (p->type == CFG_DRIVE) {
        for (a = 0; a < USEDRIVECOUNT; a++)
            if ((w = name_width(p, config->drive[a].name)) > max) max = w;
    }
    else {
        for (b = firstbank; b; b = b->next)
            for (a = 0; a < GADCOUNT; a++)
                if (b->gadgets[a].name && (w = name_width(p, b->gadgets[a].name)) > max) max = w;
    }
    return (max + 14);
}

/* The name as it fits into its button. */
static void cutname(struct BtnPage *p, int a, char *name, int mark)
{
    char *t = p->text[a];
    int n, w = p->cell;

    if (p->g->win && ((struct Gadget *)p->gad[a])->Width > w) w = ((struct Gadget *)p->gad[a])->Width;
    t[0] = 0;
    if (mark) strcpy(t, "> ");
    LStrnCpy(t + strlen(t), name, NAMELEN - 4);
    t[NAMELEN - 1] = 0;
    for (n = strlen(t); n && name_width(p, t) > w - 10; t[--n] = 0);
}

static void showitem(struct BtnPage *p, int a)
{
    struct newdopusfunction *f = item(p, a);

    cutname(p, a, itemname(p, f), f && f == p->first);
    ra_set(p->g, p->gad[a], GA_Text, (ULONG)p->text[a], BUTTON_TextPen, cra_pen(f ? f->fpen : 1),
           BUTTON_BackgroundPen, cra_pen(f ? f->bpen : 0), GA_Disabled, f == NULL, TAG_END);
}

static void showall(struct BtnPage *p)
{
    int a;

    for (a = 0; a < p->num; a++) showitem(p, a);
    if (p->type == CFG_GADGET) {
        if (firstbank)
            lsprintf(p->bank_text, cfg_string[STR_RA_BANK], p->bank + 1, numbanks());
        else
            p->bank_text[0] = 0;
        ra_set(p->g, p->banktext, GA_Text, (ULONG)p->bank_text, TAG_END);
        if (!firstbank) cra_info(p->g, p->info, cfg_string[STR_NO_GADGET_BANKS_CONFIGURED]);
    }
    if (p->type == CFG_MENU) {
        for (a = 0; a < 5; a++) {
            lsprintf(p->menutext[a], (a == p->bank) ? "> %s <" : "%s", config->menutit[a]);
            if (!p->menutext[a][0]) strcpy(p->menutext[a], "---");
            ra_set(p->g, p->menu[a], GA_Text, (ULONG)p->menutext[a], TAG_END);
        }
    }
}

/* What the next click will do. */
static void showmode(struct BtnPage *p)
{
    static const short texts[3][6][2] = { /* before and after the first one has been chosen */
        { { STR_RA_CLICKEDIT, 0 }, { STR_SELECT_A_GADGET_TO_COPY, STR_SELECT_GADGET_TO_COPY },
          { STR_SELECT_FIRST_GADGET_TO_SWAP, STR_SELECT_GADGET_TO_SWAP }, { STR_SELECT_GADGET_TO_DELETE, 0 },
          { STR_RA_CLICKCOLOUR, 0 }, { 0, 0 } },
        { { STR_RA_CLICKEDIT, 0 }, { STR_SELECT_MENU_ITEM_TO_COPY, STR_SELECT_ITEM_TO_COPY },
          { STR_SELECT_MENU_ITEM_TO_SWAP, STR_SELECT_ITEM_TO_SWAP }, { STR_SELECT_MENU_ITEM_TO_DELETE, 0 },
          { STR_RA_CLICKCOLOUR, 0 }, { STR_SELECT_ITEM_TO_INSERT_BEFORE, 0 } },
        { { STR_RA_CLICKEDIT, 0 }, { STR_SELECT_DRIVE_GADGET_TO_COPY, STR_SELECT_DRIVE_TO_COPY_TO },
          { STR_SELECT_DRIVE_GADGET_TO_SWAP, STR_SELECT_DRIVE_TO_SWAP_WITH_FIRST },
          { STR_SELECT_DRIVE_GADGET_TO_DELETE, 0 }, { STR_RA_CLICKCOLOUR, 0 }, { 0, 0 } }
    };
    int t = texts[(p->type == CFG_MENU) ? 1 : ((p->type == CFG_DRIVE) ? 2 : 0)]
                 [ra_get(p->mode, CHOOSER_Selected) % 6][p->first ? 1 : 0];

    cra_info(p->g, p->info, t ? cfg_string[t] : "");
}

/* ---------------------------------------------------------------- one drive */

enum { DE_NAME = ID_USER, DE_PATH, DE_REQ, DE_KEY, DE_HEADING, DE_FG = 40, DE_BG = 60 };

static int editdrive(struct dopusfunction *d)
{
    struct RaGui *g;
    struct CraColours fg, bg;
    Object *name, *path, *key, *body, *heading;
    USHORT code = d->key, qual = d->qual;
    char keytext[80], buf[260];
    int a, id, c, r = 0, done = 0, nokey;

    if (!(g = cra_begin(RAF(RA_STRING) | RAF(RA_CHECKBOX)))) return (0);
    makehelpname(cfg_string[STR_EDIT]);
    name = ra_string(g, DE_NAME, d->name, 16, 24);
    path = ra_string(g, DE_PATH, d->function ? d->function : "", 256, 32);
    nokey = (code == 0xff || !code) && !qual;
    keytext[0] = 0;
    if (!nokey) RawkeyToStr(code, qual, keytext, NULL, 79);
    if (!keytext[0]) strcpy(keytext, cfg_string[STR_RA_NOHOTKEY]);
    g->keymode = RA_NOKEY;
    key = ra_button(g, DE_KEY, keytext);
    g->keymode = RA_AUTOKEY;
    body = ra_new(g, RA_LAYOUT, VGROUP, ADD(name), CHILD_Label, (ULONG)ra_label(g, cfg_string[STR_EDIT_NAME]),
                  ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(path), ADD(ra_button(g, DE_REQ, "...")), CHILD_WeightedWidth, 0,
                             TAG_END)),
                  CHILD_Label, (ULONG)ra_label(g, cfg_string[STR_PATH]), ADD(key), CHILD_Label,
                  (ULONG)ra_label(g, cfg_string[STR_SHORTCUT_KEY]), ADD(cra_colours(g, &fg, DE_FG, d->fpen)),
                  CHILD_Label, (ULONG)ra_label(g, cfg_string[STR_RA_TEXTCOLOUR]),
                  ADD(cra_colours(g, &bg, DE_BG, d->bpen)), CHILD_Label,
                  (ULONG)ra_label(g, cfg_string[STR_RA_BACKCOLOUR]), TAG_END);
    heading = ra_check(g, DE_HEADING, cfg_string[STR_RA_HEADING], d->which & FLAG_HEADING);
    body = ra_new(g, RA_LAYOUT, VGROUP, ADD(body), ADD(heading), CHILD_WeightedHeight, 0, TAG_END);
    if (cra_open(g, cfg_string[STR_DRIVE_SCREEN], cra_root(g, body, CRAF_FIX))) {
        while (!done) {
            id = 0;
            switch (cra_event(g, &id, &c)) {
                case EV_CANCEL: done = 1; break;
                case EV_OKAY: done = r = 1; break;
                case EV_GADGET:
                    if (cra_colourevent(g, &fg, id, NULL) || cra_colourevent(g, &bg, id, NULL)) break;
                    if (id == DE_REQ) {
                        cra_browse(g, NULL, path, NULL, 1, 256);
                        break;
                    }
                    if (id != DE_KEY || !(a = cra_capturekey(cfg_string[STR_KEYS_PRESS], &code, &qual))) break;
                    if (a == 2) {
                        code = 0xff;
                        qual = 0;
                    }
                    keytext[0] = 0;
                    if (a != 2) RawkeyToStr(code, qual, keytext, NULL, 79);
                    if (!keytext[0]) strcpy(keytext, cfg_string[STR_RA_NOHOTKEY]);
                    ra_set(g, key, GA_Text, (ULONG)keytext, TAG_END);
                    break;
            }
        }
        if (r) {
            ra_getstring(name, d->name, 16);
            ra_getstring(path, buf, 256);
            freefunction(d);
            d->function = getcopy(buf, -1, NULL);
            d->key = code;
            d->qual = qual;
            d->fpen = fg.sel;
            d->bpen = bg.sel;
            d->which &= ~FLAG_HEADING;
            if (ra_get(heading, GA_Selected)) d->which |= FLAG_HEADING;
        }
    }
    cra_end(g);
    makehelpname((char *)-1);
    return (r);
}

/* ---------------------------------------------------------------- what a click does */

static void menu_insert(int pos)
{
    int last = pos / 20 * 20 + 19, b;

    freenewfunction(&config->menu[last]);
    for (b = last - 1; b >= pos; b--)
        CopyMem((char *)&config->menu[b], (char *)&config->menu[b + 1], sizeof(struct newdopusfunction));
    config->menu[pos].name = NULL;
    config->menu[pos].function = NULL;
    clearmenu(&config->menu[pos]);
}

static void menu_delete(int pos)
{
    int last = pos / 20 * 20 + 19;

    freenewfunction(&config->menu[pos]);
    for (; pos < last; pos++)
        CopyMem((char *)&config->menu[pos + 1], (char *)&config->menu[pos], sizeof(struct newdopusfunction));
    config->menu[last].name = NULL;
    config->menu[last].function = NULL;
    clearmenu(&config->menu[last]);
}

static void click(struct BtnPage *p, int a)
{
    struct newdopusfunction *f = item(p, a), *first = p->first;
    int mode = ra_get(p->mode, CHOOSER_Selected), all = 0;
    char *info = NULL;

    if (!f) return;
    switch (mode) {
        case MODE_EDIT:
            if (p->type == CFG_DRIVE)
                editdrive((struct dopusfunction *)f);
            else
                ra_editfunction((struct dopusfunction *)f, p->type, (p->type == CFG_GADGET && p->right) ? p : NULL);
            break;
        case MODE_COPY:
        case MODE_SWAP:
            if (!first) {
                p->first = f;
                break;
            }
            p->first = NULL;
            all = 1;
            if (first == f) break;
            if (mode == MODE_SWAP)
                SwapMem((char *)first, (char *)f, sizeof(struct newdopusfunction));
            else {
                item_free(p, f);
                CopyMem((char *)first, (char *)f, sizeof(struct newdopusfunction));
                item_dup(p, f);
            }
            break;
        case MODE_DELETE:
            if (p->type == CFG_MENU) {
                menu_delete(p->bank * 20 + a);
                all = 1;
                info = cfg_string[STR_MENU_ITEM_DELETED];
            }
            else {
                item_clear(p, f);
                info = cfg_string[(p->type == CFG_DRIVE) ? STR_DRIVE_GADGET_DELETED : STR_GADGET_DELETED];
            }
            break;
        case MODE_PAINT:
            f->fpen = p->fg.sel;
            f->bpen = p->bg.sel;
            break;
        case MODE_INSERT:
            menu_insert(p->bank * 20 + a);
            all = 1;
            info = cfg_string[STR_MENU_ITEM_INSERTED];
            break;
    }
    if (all)
        showall(p);
    else
        showitem(p, a);
    if (info)
        cra_info(p->g, p->info, info);
    else
        showmode(p);
}

/* ---------------------------------------------------------------- banks */

/* Choose a bank or a menu; WITHNEW = also a new one. Returns its number or -1. */
static int pickbank(struct BtnPage *p, int withnew, char *title)
{
    char *items[102], *mem;
    int a, num = (p->type == CFG_GADGET) ? numbanks() : 5, sel = -1;

    if (num > 100) num = 100;
    if (!(mem = AllocVec(num * 80 + 1, MEMF_CLEAR))) return (-1);
    for (a = 0; a < num; a++) {
        items[a] = mem + a * 80;
        if (p->type == CFG_MENU)
            lsprintf(items[a], "%ld: %s", a + 1, config->menutit[a]);
        else
            lsprintf(items[a], cfg_string[STR_RA_BANK], a + 1, num);
    }
    if (withnew) items[a++] = cfg_string[STR_NEW_BANK];
    items[a] = NULL;
    if (!cra_list(title, items, NULL, &sel, 8)) sel = -1;
    FreeVec(mem);
    return (sel);
}

static struct dopusgadgetbanks *newbank(struct BtnPage *p, int insert)
{
    struct dopusgadgetbanks *bank, *b;
    int a;

    if (!(bank = AllocMem(sizeof(struct dopusgadgetbanks), MEMF_CLEAR))) {
        cra_info(p->g, p->info, cfg_string[STR_NO_MEMORY_FOR_NEW_BANK]);
        return (NULL);
    }
    for (a = 0; a < GADCOUNT; a++) {
        bank->gadgets[a].stack = 4000;
        bank->gadgets[a].delay = 2;
        bank->gadgets[a].fpen = 1;
    }
    if (!insert) p->bank = numbanks();
    if (!firstbank || !p->bank) {
        bank->next = firstbank;
        firstbank = bank;
    }
    else {
        b = bankptr(p->bank - 1);
        bank->next = b->next;
        b->next = bank;
    }
    return (bank);
}

/* Buttons of all banks, menus: the functions A .. A + NUM - 1. */
static void copyrange(struct BtnPage *p, struct newdopusfunction *from, struct newdopusfunction *to, int num)
{
    int a;

    for (a = 0; a < num; a++) {
        item_free(p, to + a);
        CopyMem((char *)(from + a), (char *)(to + a), sizeof(struct newdopusfunction));
        item_dup(p, to + a);
    }
}

/* Buttons and menus: copy, swap or delete the bank that is shown. */
static void bankevent(struct BtnPage *p, int id)
{
    struct dopusgadgetbanks *b = NULL, *b2;
    int a, n, menu = (p->type == CFG_MENU);
    char *info = NULL, buf[120];

    if (!menu && !(b = bankptr(p->bank)) && id != BP_NEW && id != BP_INSERT) return;
    p->first = NULL;
    switch (id) {
        case BP_NEW:
        case BP_INSERT:
            if (newbank(p, id == BP_INSERT)) info = cfg_string[STR_NEW_BANK_CREATED];
            break;
        case BP_COPYBANK:
            n = pickbank(p, !menu, cfg_string[menu ? STR_MENU_COPYMENU : STR_GADGET_COPYBANK]);
            if (n < 0 || n == p->bank) break;
            if (menu) {
                copyrange(p, &config->menu[p->bank * 20], &config->menu[n * 20], 20);
                strcpy(config->menutit[n], config->menutit[p->bank]);
                p->bank = n;
                break;
            }
            if ((b2 = bankptr(n))) {
                if (!request(cfg_string[STR_BANK_ALREADY_EXISTS])) break;
                p->bank = n;
            }
            else if (!(b2 = newbank(p, 0)))
                break;
            copyrange(p, b->gadgets, b2->gadgets, GADCOUNT);
            info = cfg_string[STR_GADGET_BANK_COPIED];
            break;
        case BP_SWAPBANK:
            n = pickbank(p, 0, cfg_string[menu ? STR_MENU_SWAPMENU : STR_GADGET_SWAPBANK]);
            if (n < 0 || n == p->bank) break;
            if (menu) {
                SwapMem((char *)&config->menu[p->bank * 20], (char *)&config->menu[n * 20],
                        sizeof(struct newdopusfunction) * 20);
                SwapMem(config->menutit[p->bank], config->menutit[n], 16);
                break;
            }
            if (!(b2 = bankptr(n))) break;
            SwapMem((char *)b, (char *)b2, sizeof(struct newdopusfunction) * GADCOUNT);
            info = cfg_string[STR_BANKS_SWAPPED];
            break;
        case BP_DELBANK:
            if (menu) {
                lsprintf(buf, "%s\n%s", config->menutit[p->bank], cfg_string[STR_REALLY_DELETE_THIS_MENU]);
                if (!request(buf)) break;
                for (a = 0; a < 20; a++) item_clear(p, &config->menu[p->bank * 20 + a]);
                config->menutit[p->bank][0] = 0;
                info = cfg_string[STR_MENU_DELETED];
                break;
            }
            if (!request(cfg_string[numbanks() == 1 ? STR_ONLY_BANK_CONFIGURED : STR_REALLY_DELETE_BANK])) break;
            if (p->bank)
                bankptr(p->bank - 1)->next = b->next;
            else
                firstbank = b->next;
            freegadgetbank(b, 1);
            if (p->bank && p->bank >= numbanks()) p->bank--;
            info = cfg_string[STR_BANK_DELETED];
            break;
        case BP_SORT:
            sortmenustrip(p->bank);
            info = cfg_string[STR_MENU_SORTED];
            break;
    }
    showall(p);
    showmode(p);
    if (info) cra_info(p->g, p->info, info);
}

/* Drives: the banks are the columns; ask which one(s). */
static void drivebank(struct BtnPage *p, int id)
{
    static const short titles[] = { STR_GADGET_COPYBANK, STR_GADGET_SWAPBANK, STR_GADGET_DELETEBANK,
                                    STR_DRIVES_SORTBANK };
    struct newdopusfunction *drives = (struct newdopusfunction *)config->drive;
    int a, n, m = 0;

    p->first = NULL;
    n = pickbank(p, 0, cfg_string[titles[id - BP_COPYBANK]]);
    if (n < 0) return;
    if (id == BP_COPYBANK || id == BP_SWAPBANK) {
        m = pickbank(p, 0, cfg_string[(id == BP_COPYBANK) ? STR_SELECT_DRIVE_BANK_TO_COPY_TO
                                                          : STR_SELECT_DRIVE_BANK_TO_SWAP_WITH_FIRST]);
        if (m < 0 || m == n) return;
    }
    n *= 6;
    m *= 6;
    switch (id) {
        case BP_COPYBANK: copyrange(p, drives + n, drives + m, 6); break;
        case BP_SWAPBANK:
            SwapMem((char *)(drives + n), (char *)(drives + m), sizeof(struct newdopusfunction) * 6);
            break;
        case BP_DELBANK:
            if (!request(cfg_string[STR_REALLY_DELETE_DRIVE_BANK])) return;
            for (a = 0; a < 6; a++) deletedrive(&config->drive[n + a]);
            break;
        case BP_SORT: sortdrivebank(n / 6); break;
    }
    showall(p);
}

/* The list of the devices, as DOpus makes it; the buttons keep their colours. */
static void getdrives(struct BtnPage *p)
{
    char fg[USEDRIVECOUNT], bg[USEDRIVECOUNT];
    int a;

    for (a = 0; a < USEDRIVECOUNT; a++) {
        fg[a] = config->drive[a].fpen;
        bg[a] = config->drive[a].bpen;
    }
    fixcstuff(&cstuff);
    GetDevices(&cstuff);
    for (a = 0; a < USEDRIVECOUNT; a++) {
        config->drive[a].fpen = fg[a];
        config->drive[a].bpen = bg[a];
    }
    showall(p);
    cra_info(p->g, p->info, cfg_string[STR_SYSTEM_DEVICES_LISTED]);
}

/* ---------------------------------------------------------------- the page */

static Object *makegrid(struct BtnPage *p)
{
    struct RaGui *g = p->g;
    struct CraTags grid, line;
    int r, c, a;

    grid.n = 0;
    cra_tag(&grid, LAYOUT_Orientation, LAYOUT_ORIENT_VERT);
    cra_tag(&grid, LAYOUT_InnerSpacing, 0);
    cra_tag(&grid, LAYOUT_EvenSize, TRUE);
    for (r = 0; r < p->rows; r++) {
        line.n = 0;
        cra_tag(&line, LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ);
        cra_tag(&line, LAYOUT_InnerSpacing, 0);
        cra_tag(&line, LAYOUT_EvenSize, TRUE);
        for (c = 0; c < p->cols; c++) {
            a = p->down ? c * p->rows + r : r * p->cols + c;
            if (a >= p->num) {
                cra_tag(&line, LAYOUT_AddChild, (ULONG)cra_filler(g));
                continue;
            }
            p->gad[a] = ra_new(g, RA_BUTTON, GA_ID, BP_GRID + a, GA_RelVerify, TRUE, GA_Underscore, 0, GA_Text,
                               (ULONG)p->text[a], p->font ? GA_TextAttr : TAG_IGNORE, (ULONG)&p->attr, TAG_END);
            cra_tag(&line, LAYOUT_AddChild, (ULONG)p->gad[a]);
            cra_tag(&line, CHILD_MinWidth, p->cell);
        }
        cra_tag(&grid, LAYOUT_AddChild, (ULONG)cra_layout(g, &line));
    }
    return (cra_layout(g, &grid));
}

static int btnpage(int type)
{
    static const short modes[3][6] = {
        { STR_MENU_EDIT, STR_GADGET_COPYGADGET, STR_GADGET_SWAPGADGET, STR_GADGET_DELETEGADGET, STR_RA_PAINT, 0 },
        { STR_MENU_EDIT, STR_MENU_COPYITEM, STR_MENU_SWAPITEM, STR_MENU_DELETEITEM, STR_RA_PAINT, STR_MENU_INSERTITEM },
        { STR_MENU_EDIT, STR_DRIVES_COPYDRIVE, STR_DRIVES_SWAPDRIVE, STR_DRIVES_DELETEDRIVE, STR_RA_PAINT, 0 }
    };
    static const short names[3] = { STR_MAINMENU_GADGETS, STR_MAINMENU_MENUS, STR_MAINMENU_DRIVES };
    int kind = (type == CFG_MENU) ? 1 : ((type == CFG_DRIVE) ? 2 : 0);
    int undotype = (type == CFG_MENU) ? UNDO_MENU : ((type == CFG_DRIVE) ? UNDO_DRIVE : UNDO_GADGET);
    struct RaGui *g;
    struct BtnPage *p;
    struct ConfigUndo *undo;
    struct CraTags t;
    Object *top, *right = NULL, *below = NULL, *rows = NULL, *row, *colours, *body;
    char *labels[7], *text[5], *rowtext[6];
    struct TextFont *font;
    int a, b, id, code, r = RA_FAILED, narrow;
    UBYTE look = config->lookflags;

    if (!(g = cra_begin(RAF(RA_CHOOSER) | RAF(RA_CHECKBOX)))) return (RA_FAILED);
    if (!(p = ra_alloc(g, sizeof(struct BtnPage)))) {
        cra_end(g);
        return (RA_FAILED);
    }
    undo = makeundo(undotype);
    cra_help(cfg_string[names[kind]], NULL);
    p->g = g;
    p->type = type;
    p->rows = (type == CFG_MENU) ? 7 : 6;
    p->cols = (type == CFG_MENU) ? 3 : ((type == CFG_DRIVE) ? 5 : 7);
    p->down = (type != CFG_GADGET);
    p->num = p->rows * p->cols;
    if (p->num > 20 && type == CFG_MENU) p->num = 20;
    p->cell = (g->screen->Width - 50) / p->cols;
    a = 16 * g->dri->dri_Font->tf_XSize + 12;
    if (p->cell > a) p->cell = a;
    if (type != CFG_MENU) {
        openfont(p);
        if (p->cell > (a = cellwidth(p))) p->cell = a;
    }
    narrow = (type != CFG_MENU && !g->compact); /* there is room for more lines, so that the window gets narrow */
    p->info = ra_infobox(g);

    if (type == CFG_GADGET) {
        p->banktext = ra_infobox(g);
        text[0] = cfg_string[STR_NEW_BANK];
        text[1] = cfg_string[STR_INSERT_BANK];
        top = ra_new(g, RA_LAYOUT, HGROUP, ADD(ra_button(g, BP_PREV, cfg_string[STR_RA_PREV])), CHILD_WeightedWidth, 0,
                     ADD(p->banktext), CHILD_MinWidth, cra_width(g, "Bank 100 of 100") + 20,
                     ADD(ra_button(g, BP_NEXT, cfg_string[STR_RA_NEXT])), CHILD_WeightedWidth, 0,
                     ADD(narrow ? (right = ra_check(g, BP_RIGHT, cfg_string[STR_RA_SHOWRIGHT], 0))
                                : ra_buttonrow(g, BP_NEW, text, 2)),
                     CHILD_WeightedWidth, 0, TAG_END);
    }
    else if (type == CFG_MENU) {
        t.n = 0;
        cra_tag(&t, LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ);
        cra_tag(&t, LAYOUT_EvenSize, TRUE);
        for (a = 0; a < 5; a++) {
            p->menu[a] = ra_new(g, RA_BUTTON, GA_ID, BP_MENU + a, GA_RelVerify, TRUE, GA_Underscore, 0, GA_Text,
                                (ULONG)(g->compact ? "> MMMMMMMM <" : "> MMMMMMMMMM <"), TAG_END);
            cra_tag(&t, LAYOUT_AddChild, (ULONG)p->menu[a]);
        }
        top = cra_layout(g, &t);
    }
    else
        top = below = ra_check(g, BP_BELOW, cfg_string[STR_RA_DRIVESBELOW], look & LOOK_DRIVESBELOW);

    for (a = 0; a < 6 && modes[kind][a]; a++) labels[a] = cfg_string[modes[kind][a]];
    labels[a] = NULL;
    p->mode = ra_chooser(g, BP_MODE, labels, 0);
    if (type == CFG_GADGET) {
        for (a = b = 0; a < 5; a++) {
            rowtext[a] = cfg_string[STR_GADGETROWS_NONE + a];
            if (config->gadgetrows == rowtrans[a]) b = a;
        }
        rowtext[a] = NULL;
        rows = ra_chooser(g, BP_ROWS, rowtext, b);
        if (!right) right = ra_check(g, BP_RIGHT, cfg_string[STR_RA_SHOWRIGHT], 0);
    }
    colours = ra_new(g, RA_LAYOUT, LAYOUT_Orientation,
                     (narrow && screen_depth > 3) ? LAYOUT_ORIENT_VERT : LAYOUT_ORIENT_HORIZ, ADD(cra_colours(g, &p->fg, BP_FG, 1)), CHILD_Label,
                     (ULONG)ra_label(g, cfg_string[STR_RA_TEXTCOLOUR]),
                     ADD(cra_colours(g, &p->bg, BP_BG, (type == CFG_MENU) ? 2 : 0)), CHILD_Label,
                     (ULONG)ra_label(g, cfg_string[STR_RA_BACKCOLOUR]), TAG_END);
    row = ra_new(g, RA_LAYOUT, HGROUP, ADD(p->mode), CHILD_WeightedWidth, 0, CHILD_Label,
                 (ULONG)ra_label(g, cfg_string[STR_RA_CLICKMODE]), ADD(narrow ? cra_filler(g) : (right ? right : p->info)),
                 rows ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)rows, rows ? CHILD_WeightedWidth : TAG_IGNORE, 0, TAG_END);
    t.n = 0;
    cra_tag(&t, LAYOUT_Orientation, LAYOUT_ORIENT_VERT);
    if (top) {
        cra_tag(&t, LAYOUT_AddChild, (ULONG)top);
        cra_tag(&t, CHILD_WeightedHeight, 0);
    }
    cra_tag(&t, LAYOUT_AddChild, (ULONG)makegrid(p));
    if (type == CFG_GADGET || narrow) {
        cra_tag(&t, LAYOUT_AddChild, (ULONG)p->info);
        cra_tag(&t, CHILD_WeightedHeight, 0);
    }
    cra_tag(&t, LAYOUT_AddChild, (ULONG)row);
    cra_tag(&t, CHILD_WeightedHeight, 0);
    cra_tag(&t, LAYOUT_AddChild, (ULONG)colours);
    cra_tag(&t, CHILD_WeightedHeight, 0);
    text[0] = cfg_string[(type == CFG_MENU) ? STR_MENU_COPYMENU : STR_GADGET_COPYBANK];
    text[1] = cfg_string[(type == CFG_MENU) ? STR_MENU_SWAPMENU : STR_GADGET_SWAPBANK];
    text[2] = cfg_string[(type == CFG_MENU) ? STR_MENU_DELETEMENU : STR_GADGET_DELETEBANK];
    text[3] = cfg_string[(type == CFG_MENU) ? STR_MENU_SORTMENU : STR_DRIVES_SORTBANK];
    text[4] = cfg_string[STR_DRIVES_GETDRIVES];
    if (type == CFG_MENU)
        body = ra_new(g, RA_LAYOUT, HGROUP, ADD(ra_buttonrow(g, BP_COPYBANK, text, 4)),
                      ADD(ra_button(g, BP_TITLE, cfg_string[STR_RA_RENAME])), CHILD_WeightedWidth, 0, TAG_END);
    else
        body = ra_buttonrow(g, BP_COPYBANK, text, (type == CFG_DRIVE && !narrow) ? 5 : 3);
    if (narrow) { /* the others in a line of their own */
        cra_tag(&t, LAYOUT_AddChild, (ULONG)body);
        cra_tag(&t, CHILD_WeightedHeight, 0);
        if (type == CFG_DRIVE)
            body = ra_buttonrow(g, BP_SORT, text + 3, 2);
        else {
            text[0] = cfg_string[STR_NEW_BANK];
            text[1] = cfg_string[STR_INSERT_BANK];
            body = ra_buttonrow(g, BP_NEW, text, 2);
        }
    }
    cra_tag(&t, LAYOUT_AddChild, (ULONG)body);
    cra_tag(&t, CHILD_WeightedHeight, 0);

    if (cra_open(g, cra_nodots(cfg_string[names[kind]]), cra_root(g, cra_layout(g, &t), CRAF_LOAD))) {
        showmode(p);
        showall(p);
        r = -1;
        while (r < 0) {
            id = 0;
            switch (cra_event(g, &id, &code)) {
                case EV_CANCEL: r = 0; break;
                case EV_OKAY:
                    if (id) r = 1;
                    break;
                case EV_GADGET:
                    if (id >= BP_GRID && id < BP_GRID + p->num) {
                        click(p, id - BP_GRID);
                        break;
                    }
                    if (id >= BP_MENU && id < BP_MENU + 5) {
                        p->bank = id - BP_MENU;
                        showall(p);
                        break;
                    }
                    if (cra_colourevent(g, &p->fg, id, NULL) || cra_colourevent(g, &p->bg, id, NULL)) {
                        ra_choose(g, p->mode, MODE_PAINT); /* that is what the colours are for */
                        p->first = NULL;
                        showall(p);
                        showmode(p);
                        break;
                    }
                    switch (id) {
                        case BP_MODE:
                            p->first = NULL;
                            showall(p);
                            showmode(p);
                            break;
                        case BP_PREV:
                        case BP_NEXT:
                            if (!(a = numbanks())) break;
                            p->bank = (p->bank + ((id == BP_NEXT) ? 1 : a - 1)) % a;
                            showall(p);
                            break;
                        case BP_RIGHT:
                            p->right = (ra_get(right, GA_Selected) != 0);
                            showall(p);
                            break;
                        case BP_TITLE:
                            if (getstring(cfg_string[STR_ENTER_MENU_TITLE], config->menutit[p->bank], 14, SRF_CENTJUST))
                                showall(p);
                            break;
                        case BP_GETDRIVES:
                            p->first = NULL;
                            getdrives(p);
                            break;
                        case BP_NEW:
                        case BP_INSERT:
                        case BP_COPYBANK:
                        case BP_SWAPBANK:
                        case BP_DELBANK:
                        case BP_SORT:
                            if (type == CFG_DRIVE)
                                drivebank(p, id);
                            else
                                bankevent(p, id);
                            break;
                        case ID_DEFAULT:
                        case ID_LOAD:
                            p->first = NULL;
                            a = (id == ID_LOAD);
                            if (!(b = doload(type, a))) break;
                            if (type == CFG_GADGET) p->bank = numbanks() - 1; /* they are appended */
                            showall(p);
                            if (below)
                                ra_set(g, below, GA_Selected, (config->lookflags & LOOK_DRIVESBELOW) != 0, TAG_END);
                            if (type == CFG_GADGET)
                                b = a ? STR_NEW_GADGET_BANKS_APPENDED : STR_DEFAULT_GADGET_BANKS_APPENDED;
                            else if (type == CFG_DRIVE)
                                b = a ? STR_NEW_DRIVE_BANKS_LOADED : STR_DEFAULT_DRIVE_BANKS_RESET;
                            else
                                b = (b != 1) ? STR_MENU_MAX_REACHED : (a ? STR_NEW_MENUS_LOADED : STR_DEFAULT_MENUS_LOADED);
                            cra_info(g, p->info, cfg_string[b]);
                            break;
                    }
                    break;
            }
        }
        if (r && rows) config->gadgetrows = rowtrans[ra_get(rows, CHOOSER_Selected) % 5];
        if (below) {
            if (r && ra_get(below, GA_Selected))
                look |= LOOK_DRIVESBELOW;
            else if (r)
                look &= ~LOOK_DRIVESBELOW;
            config->lookflags = look; /* (loading a file has changed it, too) */
        }
    }
    font = p->font; /* P is gone after cra_end() */
    cra_end(g);
    if (font) CloseFont(font);
    bold_purge();
    if (r != 1) doundo(undo, undotype);
    doundo(undo, 0);
    return (r);
}

int ra_buttons(void)
{
    return (btnpage(CFG_GADGET));
}

int ra_menus(void)
{
    return (btnpage(CFG_MENU));
}

int ra_drives(void)
{
    return (btnpage(CFG_DRIVE));
}
