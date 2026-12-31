/*
Directory Opus 4 - column headings of the listers (ReAction edition, not part of the original sources). GPL, like the
rest of the program.

A lister line is made of the columns config->displaypos[win][0..], each config->displaylength[win][id] pixels wide
(see builddisplaystring() in main2.c). This file draws a line of headings above each lister and lets the mouse
change the columns:

  left button on a border       drag = width
  left button on a heading      click = sort by it (again = reverse order), drag = move the column
  right button                  show / hide columns, default columns

Above the vertical slider of each lister, beside the headings, is a button that reads the lister again.

Both listers always have the same columns: a change in one of them is copied to the other. Only the sort order
belongs to one lister.

The columns are remembered in the variable DirectoryOpus_Columns (ENV: and ENVARC:), independent of the
configuration file. The headings can be switched off: lister.header = no in DirectoryOpus.opts.
*/

#include "dopus.h"
#include "radialogs.h"

#define COLS     (DISPLAY_NETPROT + 1)
#define COLMIN   16
#define COLMAX   2000
#define COLGRAB  4 /* so many pixels beside a border still belong to it */
#define COLVAR   "DirectoryOpus_Columns"
#define COLVARV  1 /* version of its contents */
#define COLRESET 100

int kb_opt_lister_header = 1; /* DirectoryOpus.opts: lister.header */
int colhead_height;           /* height of the heading line, 0 = none */
int colhead_ypos;

static int col_loaded;
static int col_auto[2][COLS]; /* user widths of the columns DOpus measures itself (size, protection, date); 0 = measured */
static char col_saved[256];

/* Columns whose width is measured again at every start (getprotdatelengths(), setsizedisplen()). */
static int col_is_auto(int id)
{
    return (id == DISPLAY_SIZE || id == DISPLAY_PROTECT || id == DISPLAY_DATE);
}

/* Pixels from column ID to the next one: builddisplaystring() puts a space after protection and date. */
static int col_width(int win, int id)
{
    return (config->displaylength[win][id] + ((id == DISPLAY_PROTECT || id == DISPLAY_DATE) ? scrdata_font_xsize : 0));
}

static char *col_title(int id)
{
    static const short str[COLS] = { STR_FILE_NAME, STR_FILE_SIZE, STR_PROTECTION_BITS, STR_CREATION_DATE,
                                     STR_FILE_COMMENT, STR_FILE_TYPE, STR_OWNER, STR_GROUP, STR_NET_PROTECTION_BITS };

    return (globstring[str[id]]);
}

/* Collect the columns of lister WIN; returns how many there are. */
static int col_list(int win, int *ids)
{
    int a, n = 0, id;

    for (a = 0; a <= DISPLAY_LAST; a++) {
        id = config->displaypos[win][a];
        if (id >= 0 && id < COLS) ids[n++] = id;
    }
    return (n);
}

/* Set the columns of lister WIN. The unused places at the end are -1, as ConfigOpus expects. */
static void col_store(int win, int *ids, int n)
{
    int a;

    for (a = 0; a < 16; a++) config->displaypos[win][a] = (a < n) ? ids[a] : -1;
}

/* The user's widths for the measured columns (called after DOpus has measured them). */
void col_fix_auto(void)
{
    int win, id;

    for (win = 0; win < 2; win++)
        for (id = 0; id < COLS; id++)
            if (col_auto[win][id]) config->displaylength[win][id] = col_auto[win][id];
}

/* The columns of lister WIN as text: number, columns, widths of all columns. */
static void col_wintext(int win, char *buf)
{
    int id, a, n, ids[16];

    n = col_list(win, ids);
    lsprintf(buf, " %ld", (long)n);
    for (a = 0; a < n; a++) lsprintf(buf + strlen(buf), " %ld", (long)ids[a]);
    for (id = 0; id < COLS; id++)
        lsprintf(buf + strlen(buf), " %ld",
                 (long)(col_is_auto(id) ? col_auto[win][id] : config->displaylength[win][id]));
}

/* The columns of both listers as text, with the version in front. */
static void col_text(char *buf)
{
    lsprintf(buf, "%ld", (long)COLVARV);
    col_wintext(0, buf + strlen(buf));
    col_wintext(1, buf + strlen(buf));
}

/* Give the other lister the columns of lister WIN. */
static void col_mirror(int win)
{
    CopyMem((char *)config->displaypos[win], (char *)config->displaypos[1 - win], sizeof(config->displaypos[0]));
    CopyMem((char *)config->displaylength[win], (char *)config->displaylength[1 - win],
            sizeof(config->displaylength[0]));
    CopyMem((char *)col_auto[win], (char *)col_auto[1 - win], sizeof(col_auto[0]));
}

static void col_save(void)
{
    char buf[256];

    col_text(buf);
    if (!strcmp(buf, col_saved)) return;
    strcpy(col_saved, buf);
    SetVar(COLVAR, buf, -1, GVF_GLOBAL_ONLY | GVF_SAVE_VAR);
}

/* The next number of the text *P, or -1. */
static int col_number(char **p)
{
    int v = 0;

    while (**p == ' ') ++*p;
    if (**p < '0' || **p > '9') return (-1);
    while (**p >= '0' && **p <= '9' && v < 100000) v = v * 10 + *(*p)++ - '0';
    return (v);
}

/* Use the remembered columns; a damaged text is ignored completely. */
static void col_load(void)
{
    char buf[256], *p = buf;
    int win, a, b, n[2], ids[2][16], width[2][COLS], name;

    if (GetVar(COLVAR, buf, sizeof(buf), GVF_GLOBAL_ONLY) <= 0) return;
    if (col_number(&p) != COLVARV) return;
    for (win = 0; win < 2; win++) {
        n[win] = col_number(&p);
        if (n[win] < 1 || n[win] > COLS) return;
        for (a = name = 0; a < n[win]; a++) {
            ids[win][a] = col_number(&p);
            if (ids[win][a] < 0 || ids[win][a] >= COLS) return;
            for (b = 0; b < a; b++)
                if (ids[win][b] == ids[win][a]) return;
            if (ids[win][a] == DISPLAY_NAME) name = 1;
        }
        if (!name) return;
        for (a = 0; a < COLS; a++) {
            width[win][a] = b = col_number(&p);
            if (b < 0 || b > MAX_DISPLAYLENGTH) return;
        }
    }
    for (win = 0; win < 2; win++) {
        col_store(win, ids[win], n[win]);
        for (a = 0; a < COLS; a++) {
            if (col_is_auto(a))
                col_auto[win][a] = width[win][a];
            else if (width[win][a] >= COLMIN)
                config->displaylength[win][a] = width[win][a];
        }
    }
}

/*
 * Called when the window is set up. The first time: use the remembered columns. Later the configuration may
 * have been changed (ConfigOpus, another file): then remember what it says.
 */
void col_setup(void)
{
    char left[128];
    int len;

    if (!col_loaded) {
        col_loaded = 1;
        col_load();
        col_mirror(0);
        col_text(col_saved);
    }
    else {
        /* Changed only on the right: that is the new setting for both. */
        col_wintext(0, left);
        len = strlen(left);
        col_mirror((!strncmp(col_saved + 1, left, len) && col_saved[1 + len] == ' ') ? 1 : 0);
        col_save();
    }
    col_fix_auto();
}

/* 1 = lister WIN shows files, so that the headings mean something (not a device or buffer list). */
static int col_active(int win)
{
    struct Directory *first = dopus_curwin[win]->firstentry;

    return (!first || (ENTRYTYPE(first->type) != ENTRY_CUSTOM && ENTRYTYPE(first->type) != ENTRY_DEVICE));
}

/* X position of the first column. */
static int col_left(int win)
{
    return (scrdata_dirwin_xpos[win] - dopus_curwin[win]->hoffset + 1);
}

/* The headings begin and end where the frame of the lister does (do3dbox() in drawscreen()). */
#define COL_MINX(win) (scrdata_dispwin_xpos[win])
#define COL_MAXX(win) (scrdata_dispwin_xpos[win] + scrdata_dispwin_width[win] + 3)

/* One heading: a raised box with its text, for the sort column a small arrow. A box that does not fit ends at RIGHT. */
static void col_box(struct RastPort *rp, int win, int id, int x, int w, int right)
{
    int y = colhead_ypos, y1 = y + colhead_height - 2, x1 = x + w - 1, len, tw, a, ay, down, avail = w - 6;
    struct TextExtent te;
    char *title;

    if (x1 > right) {
        x1 = right;
        w = x1 - x + 1;
        avail = w - 6;
    }
    if (w < 3) return;
    SetAPen(rp, screen_pens[0].pen);
    RectFill(rp, x, y, x1, y1);
    SetAPen(rp, screen_pens[config->gadgettopcol].pen);
    Move(rp, x, y1);
    Draw(rp, x, y);
    Draw(rp, x1 - 1, y);
    SetAPen(rp, screen_pens[config->gadgetbotcol].pen);
    Move(rp, x1, y);
    Draw(rp, x1, y1);
    Draw(rp, x + 1, y1);
    if (id < 0) return;

    SetAPen(rp, screen_pens[1].pen);
    if (config->sortmethod[win] == id) avail -= 10;
    if (avail > 0) {
        title = col_title(id);
        len = TextFit(rp, title, strlen(title), &te, NULL, 1, avail, 0x7fff);
        tw = len ? TextLength(rp, title, len) : 0;
        Move(rp, (id == DISPLAY_SIZE) ? x + 3 + avail - tw : x + 3, y + 1 + rp->TxBaseline);
        if (len) Text(rp, title, len);
        if (config->sortmethod[win] == id) {
            down = config->sortflags & (win ? SORT_RREVERSE : SORT_LREVERSE);
            ay = y + (colhead_height - 4) / 2;
            for (a = 0; a < 4; a++) {
                Move(rp, x1 - 6 - (down ? 3 - a : a), ay + a);
                Draw(rp, x1 - 6 + (down ? 3 - a : a), ay + a);
            }
        }
    }
}

/* The button "read again" of lister WIN; it is as wide as the frame of the vertical slider below it. */
static void col_reloadbutton(int win, int pressed)
{
    static const UWORD small[7] = { 0x3c80, 0x4380, 0x8380, 0x8000, 0x8080, 0x4100, 0x3e00 };
    static const UWORD large[11] = { 0x0f88, 0x3068, 0x4018, 0x4078, 0x8000, 0x8000, 0x8008, 0x4010, 0x4010, 0x3060, 0x0f80 };
    const UWORD *icon = small;
    struct RastPort rp = dir_rp[win];
    int x = vert_propgad[win].LeftEdge - 4, x1 = x + config->sliderwidth + 7, y = colhead_ypos;
    int y1 = y + colhead_height - 2, w = 9, h = 7, a, b;

    if (x1 - x - 3 >= 13 && y1 - y - 1 >= 13) {
        icon = large;
        w = 13;
        h = 11;
    }
    SetDrMd(&rp, JAM1);
    SetAPen(&rp, screen_pens[0].pen);
    RectFill(&rp, x, y, x1, y1);
    SetAPen(&rp, screen_pens[pressed ? config->gadgetbotcol : config->gadgettopcol].pen);
    Move(&rp, x, y1);
    Draw(&rp, x, y);
    Draw(&rp, x1 - 1, y);
    SetAPen(&rp, screen_pens[pressed ? config->gadgettopcol : config->gadgetbotcol].pen);
    Move(&rp, x1, y);
    Draw(&rp, x1, y1);
    Draw(&rp, x + 1, y1);
    if (x1 - x - 1 < w || y1 - y - 1 < h) return; /* no room for the picture */

    SetAPen(&rp, screen_pens[1].pen);
    x += (x1 - x + 1 - w) / 2;
    y += (y1 - y + 1 - h) / 2;
    for (b = 0; b < h; b++)
        for (a = 0; a < w; a++)
            if (icon[b] & (0x8000 >> a)) WritePixel(&rp, x + a, y + b);
}

/* The lister whose button "read again" contains X,Y, or -1. */
int colhead_reloadhit(int x, int y)
{
    int win;

    if (!colhead_height || y < colhead_ypos || y >= colhead_ypos + colhead_height - 1) return (-1);
    for (win = 0; win < 2; win++)
        if (x >= vert_propgad[win].LeftEdge - 4 && x <= vert_propgad[win].LeftEdge + config->sliderwidth + 3) return (win);
    return (-1);
}

/* Left button on "read again" of lister WIN: wait until it is released, then read the directory or the device list. */
void colhead_reload(int win)
{
    int done = 0, in = 1, now;
    ULONG class;
    USHORT code;
    struct Directory *first;

    col_reloadbutton(win, 1);
    Window->Flags |= WFLG_REPORTMOUSE;
    while (!done) {
        Wait(1 << Window->UserPort->mp_SigBit);
        while (!done && getintuimsg()) {
            class = IMsg->Class;
            code = IMsg->Code;
            now = (colhead_reloadhit(IMsg->MouseX, IMsg->MouseY) == win);
            ReplyMsg((struct Message *)IMsg);
            if (class == IDCMP_MOUSEBUTTONS && code == SELECTUP)
                done = 1;
            else if ((class == IDCMP_MOUSEBUTTONS && code == MENUDOWN) || class == IDCMP_INACTIVEWINDOW)
                done = -1;
            if (now != in) col_reloadbutton(win, in = now);
        }
    }
    Window->Flags &= ~WFLG_REPORTMOUSE;
    col_reloadbutton(win, 0);
    if (done < 0 || !in) return;

    first = dopus_curwin[win]->firstentry;
    if (first && ENTRYTYPE(first->type) == ENTRY_CUSTOM) return; /* the list of buffers or of an ARexx script */
    if (!(first && ENTRYTYPE(first->type) == ENTRY_DEVICE) && !str_pathbuffer[win][0]) return; /* nothing is shown yet */
    busy();
    status_justabort = 0;
    if (first && ENTRYTYPE(first->type) == ENTRY_DEVICE)
        dodevicelist(win);
    else
        rereadlister(win, 0);
    unbusy();
}

/* Draw the headings of lister WIN. */
void colhead_draw(int win)
{
    struct RastPort rp;
    struct Region *newreg, *oldreg;
    struct Rectangle rect;
    int ids[16], a, b, n, x;

    if (!colhead_height || win < 0 || status_iconified || !Window) return;
    col_reloadbutton(win, 0);

    rect.MinX = COL_MINX(win);
    rect.MinY = colhead_ypos;
    rect.MaxX = COL_MAXX(win);
    rect.MaxY = colhead_ypos + colhead_height - 2;
    if (!(newreg = NewRegion())) return;
    if (!OrRectRegion(newreg, &rect)) {
        DisposeRegion(newreg);
        return;
    }
    rp = dir_rp[win]; /* a copy: the lister's own RastPort keeps its pens and its font */
    SetFont(&rp, scr_font[FONT_HEADING]);
    SetDrMd(&rp, JAM1);
    SetSoftStyle(&rp, FS_NORMAL, 0xff);
    oldreg = InstallClipRegion(Window->WLayer, newreg);

    x = rect.MinX;
    if (col_active(win)) {
        n = col_list(win, ids);
        for (a = 0, x = col_left(win); a < n; a++) {
            b = a ? 0 : col_left(win) + dopus_curwin[win]->hoffset - rect.MinX; /* the first one has the frame's pixels too */
            col_box(&rp, win, ids[a], x - b, col_width(win, ids[a]) + b, rect.MaxX);
            x += col_width(win, ids[a]);
        }
    }
    if (x <= rect.MaxX) col_box(&rp, win, -1, x, rect.MaxX - x + 1, rect.MaxX);

    InstallClipRegion(Window->WLayer, oldreg);
    DisposeRegion(newreg);
}

/* The lister whose heading line contains X,Y, or -1. */
int colhead_hit(int x, int y)
{
    int win;

    if (!colhead_height || y < colhead_ypos || y >= colhead_ypos + colhead_height - 1) return (-1);
    for (win = 0; win < 2; win++)
        if (x >= COL_MINX(win) && x <= COL_MAXX(win))
            return (win);
    return (-1);
}

/* ------------------------------------------------------------------ grid */

int grid_pen, grid_alloc;    /* its colour, see get_grid_pen(); alloc = 1: to be released */
int grid_top, grid_bottom;   /* so many lines a row is higher than its font, above and below the text */

/* How much room the lines need between the files, on a screen of HEIGHT lines. */
void grid_setup(int height)
{
    int rows = ((config->listgrid & LISTGRID_STYLE) && !(config->listgrid & LISTGRID_NOROWS));

    grid_bottom = rows;
    grid_top = ((rows || (config->listgrid & LISTGRID_STRIPES)) && height >= 320); /* few lines: rather one more file */
}

struct StripePen stripe_pens[2]; /* the darker background of every second row: of files, of directories; see get_stripe_pens() */

/* Has row number IDX of a list (0 = the first entry, not the first one visible) the darker background? ENTRY can be NULL. */
int stripe_row(struct Directory *entry, int idx)
{
    if (!(config->listgrid & LISTGRID_STRIPES) || !(idx & 1)) return (0);
    if (!entry || !entry->selected) return (1);
    return ((ENTRYTYPE(entry->type) == ENTRY_FILE) ? config->filesselbg == config->filesbg : config->dirsselbg == config->dirsbg);
}

/* Fill an area with background BG and dots of PEN. The pattern is aligned to the window, so areas side by side fit. */
void stripe_dots(struct RastPort *rp, int x0, int y0, int x1, int y1, int pen, int bg)
{
    static UWORD __chip dots[4] = { 0x8888, 0, 0x2222, 0 };

    SetABPenDrMd(rp, pen, bg, JAM2);
    SetAfPt(rp, dots, 2);
    RectFill(rp, x0, y0, x1, y1);
    SetAfPt(rp, NULL, 0);
}

/* The lines of one row of lister WIN: below it and at the right of each column. LEFT, TOP = where the row begins. */
void grid_draw(int win, struct Directory *entry, int left, int top)
{
    static const UWORD patterns[4] = { 0, 0x8888, 0xf0f0, 0xffff };
    struct RastPort *rp = &dir_rp[win];
    int style = config->listgrid & LISTGRID_STYLE, x0 = scrdata_dirwin_xpos[win] + 1, x1 = x0 + scrdata_dispwin_width[win] - 3;
    int y, y1 = top + scrdata_font_ysize - 1, a, n, ids[16];

    SetAPen(rp, grid_pen);
    SetDrMd(rp, JAM1);
    if (!(config->listgrid & LISTGRID_NOROWS)) {
        SetDrPt(rp, patterns[style]);
        Move(rp, x0, y1);
        Draw(rp, x1, y1);
        SetDrPt(rp, 0xffff);
        --y1;
    }
    if (!(config->listgrid & LISTGRID_NOCOLS) && col_active(win) &&
        (!entry || (ENTRYTYPE(entry->type) != ENTRY_CUSTOM && ENTRYTYPE(entry->type) != ENTRY_DEVICE))) {
        n = col_list(win, ids);
        for (a = 0, left--; a < n; a++) {
            left += col_width(win, ids[a]);
            if (left < x0) continue;
            if (left > x1) break;
            if (style == LISTGRID_DOTS) { /* the same dots in every row, as the rows are moved when the list scrolls */
                for (y = top + 1; y <= y1; y += (status_flags & STATUS_SQUAREPIXEL) ? 3 : 2) WritePixel(rp, left, y);
                continue;
            }
            y = (style == LISTGRID_DASHES) ? scrdata_font_ysize / 4 : 0;
            Move(rp, left, top + y);
            Draw(rp, left, y1 - y);
        }
    }
    SetDrMd(rp, JAM2);
}

/* Draw the line that follows the mouse (COMPLEMENT: a second time removes it). X < 0 = no line. */
static void col_line(int win, int x)
{
    int x0 = scrdata_dispwin_xpos[win] + 2, x1 = x0 + scrdata_dispwin_width[win] - 1;

    if (x < 0) return;
    if (x < x0) x = x0;
    if (x > x1 - 1) x = x1 - 1;
    SetDrMd(main_rp, COMPLEMENT);
    rectfill(main_rp, x, colhead_ypos, 2, scrdata_dispwin_ypos + scrdata_dispwin_height - colhead_ypos);
    SetDrMd(main_rp, JAM2);
}

/* Show the changed columns and remember them. */
static void col_changed(int win)
{
    col_mirror(win);
    col_save();
    refreshwindow(win, 1);
    refreshwindow(1 - win, 1);
}

/* Sort lister WIN by column ID, or reverse the order if it is sorted by it already. */
static void col_sort(int win, int id)
{
    int bit = win ? SORT_RREVERSE : SORT_LREVERSE;

    if (config->sortmethod[win] == id)
        config->sortflags ^= bit;
    else {
        config->sortmethod[win] = id;
        config->sortflags &= ~bit;
    }
    if (dopus_curwin[win]->firstentry) {
        busy();
        sortdir(dopus_curwin[win], win);
        unbusy();
    }
    refreshwindow(win, 1);
}

/* Left button on the headings of lister WIN at X. */
void colhead_select(int win, int x)
{
    int ids[16], left[17], n, a, col = -1, edge = -1, mx = x, line = -1, newline, to = -1, moved = 0, done = 0, w, id;
    ULONG class;
    USHORT code;

    if (!col_active(win)) return;
    n = col_list(win, ids);
    for (a = 0, left[0] = col_left(win); a < n; a++) left[a + 1] = left[a] + col_width(win, ids[a]);

    /* The border nearest to the mouse, from the right: a narrow column can be made wider again. */
    for (a = n; a > 0; a--) {
        if (x >= left[a] - COLGRAB && x < left[a] + COLGRAB) {
            edge = a - 1;
            break;
        }
    }
    if (edge < 0) {
        for (a = 0; a < n; a++)
            if ((x >= left[a] || !a) && x < left[a + 1]) col = a;
        if (col < 0) return;
    }

    Window->Flags |= WFLG_REPORTMOUSE;
    if (edge >= 0) col_line(win, line = left[edge + 1] - 1);
    while (!done) {
        Wait(1 << Window->UserPort->mp_SigBit);
        while (!done && getintuimsg()) {
            class = IMsg->Class;
            code = IMsg->Code;
            mx = IMsg->MouseX;
            ReplyMsg((struct Message *)IMsg);
            if (class == IDCMP_MOUSEBUTTONS && code == SELECTUP)
                done = 1;
            else if ((class == IDCMP_MOUSEBUTTONS && code == MENUDOWN) || class == IDCMP_INACTIVEWINDOW ||
                     (class == IDCMP_RAWKEY && code == 0x45))
                done = -1; /* cancelled */
            else if (class != IDCMP_MOUSEMOVE)
                continue;

            newline = line;
            if (edge >= 0) {
                newline = left[edge + 1] - 1 + mx - x;
                if (newline < left[edge] + COLMIN - 1) newline = left[edge] + COLMIN - 1;
            }
            else {
                if (mx > x + 6 || mx < x - 6) moved = 1;
                if (moved) {
                    for (to = 0; to < n && mx >= (left[to] + left[to + 1]) / 2; to++);
                    newline = left[to] - 1;
                    if (newline < 0) newline = 0;
                }
            }
            if (newline != line) {
                col_line(win, line);
                col_line(win, line = newline);
            }
        }
    }
    col_line(win, line);
    Window->Flags &= ~WFLG_REPORTMOUSE;
    if (done < 0) return;

    if (edge >= 0) {
        id = ids[edge];
        w = line + 1 - left[edge] - (col_width(win, id) - config->displaylength[win][id]);
        if (mx == x) return;
        if (w < COLMIN) w = COLMIN;
        if (w > COLMAX) w = COLMAX;
        config->displaylength[win][id] = w;
        if (col_is_auto(id)) col_auto[win][id] = w;
        col_changed(win);
    }
    else if (!moved)
        col_sort(win, ids[col]);
    else if (to != col && to != col + 1) {
        id = ids[col];
        if (to > col) {
            for (a = col; a < to - 1; a++) ids[a] = ids[a + 1];
            ids[to - 1] = id;
        }
        else {
            for (a = col; a > to; a--) ids[a] = ids[a - 1];
            ids[to] = id;
        }
        col_store(win, ids, n);
        col_changed(win);
    }
}

/* Back to the columns of a new configuration. */
static void col_reset(int win)
{
    static int ids[5] = { DISPLAY_NAME, DISPLAY_SIZE, DISPLAY_PROTECT, DISPLAY_DATE, DISPLAY_COMMENT };

    col_store(win, ids, 5);
    memset(col_auto[win], 0, sizeof(col_auto[win]));
    config->displaylength[win][DISPLAY_NAME] = 232; /* as DoDefaultConfig() in dopus.library */
    config->displaylength[win][DISPLAY_COMMENT] = 40 * 8;
    config->displaylength[win][DISPLAY_FILETYPE] = 16 * 8;
    config->displaylength[win][DISPLAY_OWNER] = 16 * 8;
    config->displaylength[win][DISPLAY_GROUP] = 16 * 8;
    getprotdatelengths(&dir_rp[win]);
    col_changed(win);
}

/* Show the columns with a bit in SHOWN, hide the others (the name is always shown). */
static void col_set(int win, ULONG shown)
{
    int ids[16], n, m, a, b, id, reread = 0;

    n = col_list(win, ids);
    for (a = m = 0; a < n; a++)
        if (ids[a] == DISPLAY_NAME || (shown & (1 << ids[a]))) ids[m++] = ids[a];
    n = m;
    for (id = 0; id < COLS; id++) {
        if (!(shown & (1 << id))) continue;
        for (a = 0; a < n && ids[a] != id; a++);
        if (a < n) continue;
        for (a = 0; a < n && ids[a] < id; a++); /* before the first column that normally follows it */
        for (b = n; b > a; b--) ids[b] = ids[b - 1];
        ids[a] = id;
        ++n;
        if (config->displaylength[win][id] < COLMIN) config->displaylength[win][id] = 16 * 8;
        /* These are only looked up while a directory is read, and only if their column is shown. */
        if (id == DISPLAY_FILETYPE || id == DISPLAY_OWNER || id == DISPLAY_GROUP) reread = 1;
    }
    col_store(win, ids, n);
    col_changed(win);
    if (reread)
        for (win = 0; win < 2; win++)
            if (dopus_curwin[win]->firstentry && col_active(win)) rereadlister(win, 0);
}

/* Show column ID in lister WIN if it is hidden, hide it if it is shown. */
static void col_toggle(int win, int id)
{
    ULONG shown = 0;
    int ids[16], n, a;

    n = col_list(win, ids);
    for (a = 0; a < n; a++) shown |= 1 << ids[a];
    col_set(win, shown ^ (1 << id));
}

/* The menu's lines: column numbers, then COLRESET. */
static void col_menuline(struct RastPort *rp, int win, int id, int y, int w, int h, int high)
{
    int ids[16], n, a, x = 6, ty = y + 2 + rp->TxBaseline;
    char *text = (id == COLRESET) ? globstring[STR_DEFAULT_COLUMNS] : col_title(id);

    SetAPen(rp, screen_pens[high ? 1 : 0].pen);
    RectFill(rp, 2, y, w - 3, y + h - 1);
    SetAPen(rp, screen_pens[high ? 0 : 1].pen);
    if (id != COLRESET) {
        n = col_list(win, ids);
        for (a = 0; a < n && ids[a] != id; a++);
        if (a < n) { /* check mark */
            for (a = 0; a < 2; a++) {
                Move(rp, x + a, y + h / 2);
                Draw(rp, x + 3 + a, y + h - 4);
                Draw(rp, x + 9 + a, y + 2);
            }
        }
    }
    Move(rp, x + 16, ty);
    Text(rp, text, strlen(text));
}

/* The same with a ReAction window. Returns 0 if there is no ReAction. */
static int col_window(int win)
{
    char *names[COLS];
    int col[COLS], ids[16], num = 0, n, a, b, ret;
    ULONG shown = 0, set = 0;

    n = col_list(win, ids);
    for (a = 0; a < COLS; a++) {
        if (a == DISPLAY_NAME || (a >= DISPLAY_OWNER && !(AccountsBase || muBase))) continue;
        for (b = 0; b < n; b++)
            if (ids[b] == a) shown |= 1 << num;
        names[num] = col_title(a);
        col[num++] = a;
    }
    n = shown;
    if ((ret = ra_columns(names, num, &shown)) == RA_FAILED) return (0);
    if (ret == 2)
        col_reset(win);
    else if (ret && n != shown) {
        for (a = 0; a < num; a++)
            if (shown & (1 << a)) set |= 1 << col[a];
        for (b = 0, n = col_list(win, ids); b < n; b++) { /* columns that were not in the window stay */
            for (a = 0; a < num && col[a] != ids[b]; a++);
            if (a == num) set |= 1 << ids[b];
        }
        col_set(win, set);
    }
    return (1);
}

/*
 * Right button on the headings of lister WIN: choose the columns. Without ReAction in a small menu at X,Y (no
 * popupmenu.library needed).
 */
void colhead_menu(int win, int x, int y)
{
    int ids[COLS + 1], num = 0, a, w = 0, h, cur = -1, new, wx, wy, ww, wh, done = 0, chosen = -1, opened = 1;
    int users = (AccountsBase || muBase);
    struct Screen *scr = Window->WScreen;
    struct TextFont *font = scr_font[FONT_MENUS];
    struct Window *mw;
    struct IntuiMessage *msg;
    struct RastPort *rp, testrp;
    ULONG class;
    USHORT code;
    char *text;

    if (!col_active(win) || col_window(win)) return;
    InitRastPort(&testrp);
    SetFont(&testrp, font);
    for (a = 0; a < COLS; a++)
        if (a < DISPLAY_OWNER || users) ids[num++] = a;
    ids[num++] = COLRESET;
    for (a = 0; a < num; a++) {
        text = (ids[a] == COLRESET) ? globstring[STR_DEFAULT_COLUMNS] : col_title(ids[a]);
        if ((new = TextLength(&testrp, text, strlen(text))) > w) w = new;
    }
    h = font->tf_YSize + 3;
    ww = w + 30;
    wh = num * h + 4;
    wx = Window->LeftEdge + x - 4;
    wy = Window->TopEdge + y + 3; /* below the mouse: only opening the menu must not choose anything */
    if (wx + ww > scr->Width) wx = scr->Width - ww;
    if (wy + wh > scr->Height) wy = scr->Height - wh;
    if (wx < 0) wx = 0;
    if (wy < 0) wy = 0;

    if (!(mw = OpenWindowTags(NULL, WA_Left, wx, WA_Top, wy, WA_Width, ww, WA_Height, wh, WA_CustomScreen, (ULONG)scr,
                              WA_Borderless, TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE, WA_ReportMouse, TRUE,
                              WA_SmartRefresh, TRUE, WA_NoCareRefresh, TRUE, WA_IDCMP,
                              IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_RAWKEY | IDCMP_INACTIVEWINDOW, TAG_END)))
        return;
    rp = mw->RPort;
    SetFont(rp, font);
    SetDrMd(rp, JAM1);
    SetAPen(rp, screen_pens[0].pen);
    RectFill(rp, 0, 0, ww - 1, wh - 1);
    do3dbox(rp, 2, 1, ww - 4, wh - 2);
    for (a = 0; a < num; a++) col_menuline(rp, win, ids[a], 2 + a * h, ww, h, 0);

    while (!done) {
        Wait(1 << mw->UserPort->mp_SigBit);
        while ((msg = (struct IntuiMessage *)GetMsg(mw->UserPort))) {
            class = msg->Class;
            code = msg->Code;
            x = msg->MouseX;
            y = msg->MouseY;
            ReplyMsg((struct Message *)msg);
            if (done) continue;
            new = (x >= 0 && x < ww && y >= 2 && y < 2 + num * h) ? (y - 2) / h : -1;
            if (new != cur && class != IDCMP_INACTIVEWINDOW) {
                if (cur >= 0) col_menuline(rp, win, ids[cur], 2 + cur * h, ww, h, 0);
                if ((cur = new) >= 0) col_menuline(rp, win, ids[cur], 2 + cur * h, ww, h, 1);
            }
            switch (class) {
                case IDCMP_MOUSEBUTTONS:
                    if (code == MENUUP || code == SELECTUP) {
                        if (cur >= 0) {
                            chosen = ids[cur];
                            done = 1;
                        }
                        else if (!opened)
                            done = 1;
                        opened = 0; /* the button that opened the menu: a short click leaves it open */
                    }
                    else if (cur < 0)
                        done = 1;
                    break;
                case IDCMP_RAWKEY:
                    if (code == 0x45) done = 1;
                    break;
                case IDCMP_INACTIVEWINDOW: done = 1; break;
            }
        }
    }
    CloseWindow(mw);
    ActivateWindow(Window);

    if (chosen == COLRESET)
        col_reset(win);
    else if (chosen > DISPLAY_NAME) /* the name is always shown */
        col_toggle(win, chosen);
}
