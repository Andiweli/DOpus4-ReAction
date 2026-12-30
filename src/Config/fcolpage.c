/*

Directory Opus 4 - ConfigOpus "File colours" page  (added in 4.22, not part of the original sources)

Edits the [colours] section of DirectoryOpus.opts (see Program/keys.c): file names in a colour of their own.

    *.lha     = 6            pattern = colour 1-15 of the palette
    @pictures = #9BE38A      a ready-made group of file types = a colour of its own

The first line that matches a name counts, so the order can be changed. "Add groups" adds the ready-made groups with
colours that can be read on the configured background. Okay writes the section back: its comments, lines DirectoryOpus
does not understand and everything else in the file stay. DirectoryOpus reads the file again when ConfigOpus ends.

*/

#include "config.h"

extern char opts_path[256];
extern int onworkbench; /* main.c: 1 = on a screen that is not our own */
void find_opts_file(void);
char *read_file(char *path, int *len);

/* the rules (also part of cfg_hash()) */
struct fcol_rule fcol_rules[MAXFCOL];
int fcol_n;
static struct fcol_rule fcol_orig[MAXFCOL];
static int fcol_orig_n;

static char fcol_items[MAXFCOL][60];
static char *fcol_ptrs[MAXFCOL + 1];
static struct DOpusRemember *fcol_key = NULL;
static long fcol_pen = -1; /* the sample's own pen */

/* every line shows its colour in a box, the palette below the list is clicked to choose one */
static UBYTE fcol_boxpen[MAXFCOL]; /* pen of each line's box */
static char fcol_boxown[MAXFCOL];  /* 1 = obtained, to be released */
static int fcol_boxes;
#define BOX_COL 32 /* text column of the box, 4 wide */
#define PAL_X   (x_off + 148)
#define PAL_Y   (y_off + 157)
#define PAL_W   22
#define PAL_H   14
#define PAL_NUM (1 << ((screen_depth > 4) ? 4 : screen_depth))

/* the groups of Program/keys.c, with a colour for a dark and one for a light background */
static const struct {
    const char *name, *dark, *light;
} fcol_groups[] = { { "@archives", "#FF6A8C", "#A00030" }, { "@pictures", "#9BE38A", "#005A00" },
                    { "@sounds", "#C9A0FF", "#5A0096" },   { "@videos", "#FF9A3C", "#7A3800" },
                    { "@sources", "#FFE14D", "#504000" },  { "@texts", "#7FC8FF", "#003C96" },
                    { "@icons", "#8090A0", "#404850" },    { NULL, NULL, NULL } };

/* Skip leading spaces and cut trailing ones (in place). */
static char *trimmed(s)
char *s;
{
    char *e;
    while (*s == ' ' || *s == '\t' || *s == '\r') s++;
    e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
    return (s);
}

/* Is VAL a colour (1-15 or #RRGGBB)? RGB gets the value of the second kind, -1 for a palette colour. */
static int valid_colour(val, rgb)
char *val;
long *rgb;
{
    long v = 0;
    int i, d;

    *rgb = -1;
    if (*val != '#') {
        for (i = 0; val[i]; i++)
            if (val[i] < '0' || val[i] > '9') return (0);
        return (i > 0 && i < 3 && atoi(val) >= 1 && atoi(val) <= 15);
    }
    for (i = 1; i < 7; i++) {
        d = ToLower(val[i]);
        if (d >= '0' && d <= '9')
            d -= '0';
        else if (d >= 'a' && d <= 'f')
            d -= 'a' - 10;
        else
            return (0);
        v = v << 4 | d;
    }
    if (val[7]) return (0);
    *rgb = v;
    return (1);
}

/* Can PAT stand on the left side of a line (and, if it starts with "@", is it a known group)? */
static int valid_pattern(pat)
char *pat;
{
    int i;

    if (!*pat || strlen(pat) > 31 || *pat == '#' || *pat == '[' || strchr(pat, '=') || strchr(pat, ';')) return (0);
    if (*pat != '@') return (1);
    for (i = 0; fcol_groups[i].name; i++)
        if (!stricmp(fcol_groups[i].name, pat)) return (1);
    return (0);
}

/* Take the line LINE (it is changed) apart into RULE. 0 if DirectoryOpus would not take it as a colour rule. */
static int parse_rule(line, rule)
char *line;
struct fcol_rule *rule;
{
    char *eq, *c, *pat, *val;
    long rgb;

    rule->note[0] = 0;
    if ((c = strchr(line, ';'))) {
        strncpy(rule->note, c, sizeof(rule->note) - 1);
        rule->note[sizeof(rule->note) - 1] = 0;
        *c = 0;
    }
    line = trimmed(line);
    if (*line == '#' || !(eq = strchr(line, '='))) return (0);
    *eq = 0;
    pat = trimmed(line);
    val = trimmed(eq + 1);
    if (!valid_pattern(pat) || !valid_colour(val, &rgb)) return (0);
    strcpy(rule->pat, pat);
    strcpy(rule->col, val);
    return (1);
}

/* Is the (trimmed) line P the head of the colours section? */
static int is_colour_section(p)
char *p;
{
    return (!strnicmp(p, "[colours]", 9) || !strnicmp(p, "[colors]", 8));
}

/* Copy the line at P into BUF (max. SIZE); returns its length in the file, *NEXT = the line after it. */
static int get_line(p, next, buf, size)
char *p, **next, *buf;
int size;
{
    char *e = strchr(p, '\n');
    int ln = e ? (int)(e - p) : (int)strlen(p), n = (ln >= size) ? size - 1 : ln;

    *next = e ? e + 1 : p + ln;
    strncpy(buf, p, n);
    buf[n] = 0;
    return (ln);
}

/* Read the rules from DirectoryOpus.opts. */
static void fcol_load()
{
    char *buf, *p, *next, line[256], *t;
    int len, section = 0;

    memset(fcol_rules, 0, sizeof(fcol_rules));
    fcol_n = 0;
    find_opts_file();
    if (!(buf = read_file(opts_path, &len))) return;
    for (p = buf; *p; p = next) {
        get_line(p, &next, line, sizeof(line));
        t = trimmed(line);
        if (*t == '[')
            section = is_colour_section(t);
        else if (section && fcol_n < MAXFCOL && parse_rule(t, &fcol_rules[fcol_n])) {
            fcol_rules[fcol_n].line = fcol_n + 1;
            fcol_n++;
        }
    }
    FreeVec(buf);
}

/* Append rules FROM..TO-1 to OUT at *POS. */
static void emit_rules(out, pos, from, to)
char *out;
int *pos, from, to;
{
    for (; from < to; from++) {
        lsprintf(out + *pos, "%s = %s", fcol_rules[from].pat, fcol_rules[from].col);
        if (fcol_rules[from].note[0]) {
            strcat(out + *pos, "   ");
            strcat(out + *pos, fcol_rules[from].note);
        }
        strcat(out + *pos, "\n");
        *pos += strlen(out + *pos);
    }
}

/*
 * Write the rules back. An old rule line is replaced by all rules up to the one that came from it (new or moved ones
 * included), or dropped if its rule is gone; the rest follows at the end of the section. Returns 1 on success.
 */
static int fcol_save()
{
    char *old, *out, *p, *next, line[256], *t;
    struct fcol_rule dummy;
    int len, ln, section = 0, seen = 0, count = 0, done = 0, pos = 0, blank, i, ok = 0;
    BPTR fh;

    if (fcol_n == fcol_orig_n && !memcmp(fcol_rules, fcol_orig, fcol_n * sizeof(struct fcol_rule)))
        return (1); /* nothing changed: leave the file alone */
    old = read_file(opts_path, &len);
    if (!old && (fh = Open(opts_path, MODE_OLDFILE))) { /* it is there but could not be read: do not overwrite it */
        Close(fh);
        return (0);
    }
    if (!(out = AllocVec((old ? len : 0) + 64 + MAXFCOL * (sizeof(struct fcol_rule) + 8), MEMF_ANY))) {
        if (old) FreeVec(old);
        return (0);
    }
    out[0] = 0;
    for (p = old ? old : ""; *p || section; p = next) {
        next = p;
        ln = *p ? get_line(p, &next, line, sizeof(line)) : 0;
        t = trimmed(line);
        if (!*p || *t == '[') {
            if (section) { /* the section ends: the rest of the rules, before its trailing blank lines */
                for (blank = 0; pos >= 2 && out[pos - 1] == '\n' && out[pos - 2] == '\n'; blank++) pos--;
                emit_rules(out, &pos, done, fcol_n);
                done = fcol_n;
                while (blank-- > 0) out[pos++] = '\n';
                out[pos] = 0;
            }
            if (!*p) break;
            if ((section = is_colour_section(t))) seen = 1;
        }
        else if (section && count < fcol_orig_n && parse_rule(t, &dummy)) {
            count++;
            for (i = done; i < fcol_n && fcol_rules[i].line != count; i++);
            if (i < fcol_n) {
                emit_rules(out, &pos, done, i + 1);
                done = i + 1;
            }
            continue;
        }
        strncpy(out + pos, p, ln);
        pos += ln;
        out[pos++] = '\n';
        out[pos] = 0;
    }
    if (!seen) {
        strcpy(out + pos, pos ? "\n[colours]\n" : "[colours]\n");
        pos += strlen(out + pos);
        emit_rules(out, &pos, 0, fcol_n);
    }
    if ((fh = Open(opts_path, MODE_NEWFILE))) {
        ok = (Write(fh, out, pos) == pos);
        Close(fh);
    }
    FreeVec(out);
    if (old) FreeVec(old);
    return (ok);
}

/* Give the sample's pen back. */
static void fcol_freepen()
{
    if (fcol_pen >= 0) ReleasePen(Window->WScreen->ViewPort.ColorMap, fcol_pen);
    fcol_pen = -1;
}

/* Brightness (0-255) of pen PEN as it is on the screen. */
static int pen_bright(cm, pen)
struct ColorMap *cm;
long pen;
{
    ULONG c[3];

    GetRGB32(cm, pen, 1, c);
    return ((int)(((c[0] >> 24) * 3 + (c[1] >> 24) * 6 + (c[2] >> 24)) / 10));
}

/* The pen for a colour of its own in the sample: exact if there is a free one, else the closest; -1 = not readable on
   the lister background (DirectoryOpus uses the normal text colour then). */
static long fcol_getpen(rgb)
long rgb;
{
    struct ColorMap *cm = Window->WScreen->ViewPort.ColorMap;
    long pen, d;
    ULONG r = ((rgb >> 16) & 255) * 0x01010101, g = ((rgb >> 8) & 255) * 0x01010101, b = (rgb & 255) * 0x01010101;

    if (!onworkbench && GetBitMapAttr(rp->BitMap, BMA_DEPTH) > 4) {
        /* ConfigOpus's own screen: all its pens are taken, but only 0-15 (and 17-19, the pointer) are used */
        SetRGB32(&Window->WScreen->ViewPort, 20, r, g, b);
        pen = 20;
    }
    else {
        fcol_pen = ObtainBestPen(cm, r, g, b, OBP_Precision, PRECISION_IMAGE, OBP_FailIfBad, TRUE, TAG_DONE);
        pen = (fcol_pen >= 0) ? fcol_pen : FindColor(cm, r, g, b, -1);
    }
    d = pen_bright(cm, pen) - pen_bright(cm, screen_pens[config->filesbg].pen);
    return ((d > -40 && d < 40) ? -1 : pen);
}

/* Below the buttons: the pattern of line SEL in its colour on the lister background (empty for -1). */
static void fcol_sample(sel)
int sel;
{
    int x = x_off + 470, y = y_off + 128, w = 112, h = 16, n;
    struct TextExtent te;
    long rgb, pen;

    fcol_freepen();
    SetDrMd(rp, JAM1);
    SetAPen(rp, screen_pens[sel < 0 ? 0 : config->filesbg].pen);
    RectFill(rp, x, y, x + w - 1, y + h - 1);
    if (sel >= 0) {
        if (valid_colour(fcol_rules[sel].col, &rgb) && rgb >= 0)
            pen = fcol_getpen(rgb);
        else
            pen = screen_pens[atoi(fcol_rules[sel].col)].pen;
        if (pen < 0) pen = screen_pens[config->filesfg].pen;
        n = TextFit(rp, fcol_rules[sel].pat, strlen(fcol_rules[sel].pat), &te, NULL, 1, w - 8, h);
        SetAPen(rp, pen);
        Move(rp, x + 4, y + (h - rp->TxHeight) / 2 + rp->TxBaseline);
        Text(rp, fcol_rules[sel].pat, n);
    }
    SetDrMd(rp, JAM2);
    SetAPen(rp, screen_pens[1].pen);
    SetBPen(rp, screen_pens[0].pen);
}

/* Give the pens of the boxes back. */
static void free_boxpens()
{
    while (fcol_boxes > 0)
        if (fcol_boxown[--fcol_boxes]) ReleasePen(Window->WScreen->ViewPort.ColorMap, fcol_boxpen[fcol_boxes]);
}

/* Find a pen for the box of each line: the exact colour where the screen has a free one, else the closest. */
static void get_boxpens()
{
    struct ColorMap *cm = Window->WScreen->ViewPort.ColorMap;
    int depth = GetBitMapAttr(rp->BitMap, BMA_DEPTH), next = 21, pens = 1 << ((depth > 8) ? 8 : depth);
    long rgb, pen;
    ULONG r, g, b;

    free_boxpens();
    for (; fcol_boxes < fcol_n; fcol_boxes++) {
        fcol_boxown[fcol_boxes] = 0;
        if (!valid_colour(fcol_rules[fcol_boxes].col, &rgb) || rgb < 0) {
            fcol_boxpen[fcol_boxes] = screen_pens[atoi(fcol_rules[fcol_boxes].col) & 15].pen;
            continue;
        }
        r = ((rgb >> 16) & 255) * 0x01010101;
        g = ((rgb >> 8) & 255) * 0x01010101;
        b = (rgb & 255) * 0x01010101;
        if (!onworkbench && next < pens) { /* our own screen, see fcol_getpen() (the sample has pen 20) */
            SetRGB32(&Window->WScreen->ViewPort, next, r, g, b);
            fcol_boxpen[fcol_boxes] = next++;
        }
        else if (onworkbench && (pen = ObtainBestPen(cm, r, g, b, OBP_Precision, PRECISION_IMAGE, TAG_DONE)) >= 0) {
            fcol_boxpen[fcol_boxes] = pen;
            fcol_boxown[fcol_boxes] = 1;
        }
        else
            fcol_boxpen[fcol_boxes] = FindColor(cm, r, g, b, -1);
    }
}

/* A filled box with a frame (pen numbers of the screen). */
static void colour_box(x, y, w, h, pen, frame)
int x, y, w, h, pen, frame;
{
    SetDrMd(rp, JAM1);
    SetAPen(rp, frame);
    RectFill(rp, x, y, x + w - 1, y + h - 1);
    SetAPen(rp, pen);
    RectFill(rp, x + 1, y + 1, x + w - 2, y + h - 2);
    SetDrMd(rp, JAM2);
    SetAPen(rp, screen_pens[1].pen);
    SetBPen(rp, screen_pens[0].pen);
}

/* Draw the boxes of the visible lines (again: the list view knows nothing of them and draws over them). */
static void draw_boxes()
{
    int i, n;

    for (i = 0; i < fcollist.lines && (n = fcollist.topitem + i) < fcol_boxes; i++)
        colour_box(fcollist.xo + BOX_COL * 8, fcollist.yo + i * fcollist.fh, 26, fcollist.fh, fcol_boxpen[n],
                   fcollist.itemfg);
}

/* Draw the palette; the colour of line SEL is framed. */
static void draw_palette(sel)
int sel;
{
    int i, cur = -1;

    if (sel >= 0 && fcol_rules[sel].col[0] != '#') cur = atoi(fcol_rules[sel].col);
    for (i = 1; i < PAL_NUM; i++) {
        int x = PAL_X + (i - 1) * PAL_W;

        colour_box(x, PAL_Y, PAL_W, PAL_H, screen_pens[0].pen, screen_pens[(i == cur) ? 1 : 0].pen);
        colour_box(x + 2, PAL_Y + 2, PAL_W - 4, PAL_H - 4, screen_pens[i].pen, screen_pens[1].pen);
    }
}

/* Which colour of the palette is at X, Y? 0 = none. */
static int palette_hit(x, y)
int x, y;
{
    if (x < PAL_X || y < PAL_Y || y >= PAL_Y + PAL_H) return (0);
    x = (x - PAL_X) / PAL_W + 1;
    return ((x < PAL_NUM) ? x : 0);
}

/* The next colour of the palette after PREV (round and round) that can be read and is not the normal text colour. */
static int next_colour(prev)
int prev;
{
    struct ColorMap *cm = Window->WScreen->ViewPort.ColorMap;
    int i, n, d;

    for (n = 1; n < PAL_NUM; n++) {
        i = (prev + n - 1) % (PAL_NUM - 1) + 1;
        d = pen_bright(cm, screen_pens[i].pen) - pen_bright(cm, screen_pens[config->filesbg].pen);
        if (i != config->filesfg && (d >= 40 || d <= -40)) return (i);
    }
    return (1);
}

/* Build the list texts. */
static void fcol_fill()
{
    int i;

    for (i = 0; i < fcol_n; i++) {
        lsprintf(fcol_items[i], "%-36s%s", fcol_rules[i].pat, fcol_rules[i].col); /* room for the box */
        fcol_ptrs[i] = fcol_items[i];
    }
    fcol_ptrs[fcol_n] = NULL;
    get_boxpens();
}

/* Rebuild and redraw list and sample; SEL = the line to select, -1 none. */
static void fcol_show(sel)
int sel;
{
    fcol_fill();
    fcollist.items = fcol_ptrs;
    fcollist.itemselected = sel;
    if (sel >= 0) {
        if (sel < fcollist.topitem) fcollist.topitem = sel;
        if (fcollist.lines > 0 && sel >= fcollist.topitem + fcollist.lines) fcollist.topitem = sel - fcollist.lines + 1;
    }
    RefreshListView(&fcollist, 1);
    draw_boxes();
    draw_palette(sel);
    fcol_sample(sel);
}

/* Ask for the pattern of rule R until it is one that works. 0 = cancelled. */
static int ask_pattern(r)
struct fcol_rule *r;
{
    char buf[32];

    strcpy(buf, r->pat);
    FOREVER
    {
        if (!getstring(cfg_string[STR_FCOL_ENTERPAT], buf, 31, 0) || !buf[0]) return (0);
        if (valid_pattern(trimmed(buf))) break;
        DisplayBeep(NULL);
    }
    strcpy(r->pat, trimmed(buf));
    return (1);
}

/* Ask for the colour of rule R until it is one that works. 0 = cancelled. */
static int ask_colour(r)
struct fcol_rule *r;
{
    char buf[12];
    long rgb;

    strcpy(buf, r->col);
    FOREVER
    {
        if (!getstring(cfg_string[STR_FCOL_ENTERCOL], buf, 10, 0) || !buf[0]) return (0);
        if (valid_colour(trimmed(buf), &rgb)) break;
        DisplayBeep(NULL);
    }
    strcpy(r->col, trimmed(buf));
    return (1);
}

/* Add the ready-made groups that are not in the list yet. Returns the number of lines added. */
static int add_groups()
{
    ULONG *c = &config->new_palette[config->filesbg * 3];
    int i, j, n = 0, dark, few = GetBitMapAttr(rp->BitMap, BMA_DEPTH) <= 4, pal = 0;

    dark = ((c[0] >> 24) * 3 + (c[1] >> 24) * 6 + (c[2] >> 24)) / 10 < 110;
    for (i = 0; fcol_groups[i].name && fcol_n < MAXFCOL; i++) {
        for (j = 0; j < fcol_n && stricmp(fcol_rules[j].pat, fcol_groups[i].name); j++);
        if (j < fcol_n) continue;
        memset(&fcol_rules[fcol_n], 0, sizeof(struct fcol_rule));
        strcpy(fcol_rules[fcol_n].pat, fcol_groups[i].name);
        if (few) /* no colours of their own here: the closest one would often be that of the normal text */
            lsprintf(fcol_rules[fcol_n].col, "%ld", (long)(pal = next_colour(pal)));
        else
            strcpy(fcol_rules[fcol_n].col, dark ? fcol_groups[i].dark : fcol_groups[i].light);
        fcol_n++;
        n++;
    }
    return (n);
}

/* Leave the page: free what it allocated. */
static void fcol_leave()
{
    fcol_freepen();
    free_boxpens();
    RemoveListView(&fcollist, 1);
    LFreeRemember(&fcol_key);
}

/* The File colours page loop. Returns 1 = Okay, 0 = Cancel. */
int dofcolconfig()
{
    ULONG class;
    USHORT gadgetid;
    struct ConfigUndo *undo;
    struct Gadget *gad;
    struct DOpusListView *view;
    struct fcol_rule r;
    USHORT code;
    int sel = -1, i, x, y;

    showconfigscreen(CFG_FCOL);
    undo = makeundo(UNDO_MAIN);
    fcol_load();
    memcpy(fcol_orig, fcol_rules, sizeof(fcol_rules));
    fcol_orig_n = fcol_n;
    fcol_fill();
    fcollist.items = fcol_ptrs;
    fcollist.itemselected = -1;
    fcollist.topitem = 0;
    setuplist(&fcollist, 20, 18);
    if (!AddListView(&fcollist, 1)) {
        free_boxpens();
        doundo(undo, 0);
        return (0);
    }
    AddGadgetBorders(&fcol_key, fcolgadgets, 6, screen_pens[config->gadgettopcol].pen,
                     screen_pens[config->gadgetbotcol].pen);
    SetAPen(rp, screen_pens[1].pen);
    SetBPen(rp, screen_pens[0].pen);
    SetDrMd(rp, JAM2); /* the list view leaves its own pens set */
    AddGadgets(Window, fcolgadgets, fcolgadtxt, 6, screen_pens[config->gadgettopcol].pen,
               screen_pens[config->gadgetbotcol].pen, 1);
    draw_boxes();
    draw_palette(-1);
    Move(rp, PAL_X + 2, y_off + 147 + rp->TxBaseline);
    Text(rp, cfg_string[STR_FCOL_PICK], strlen(cfg_string[STR_FCOL_PICK]));

    FOREVER
    {
        Wait(1 << Window->UserPort->mp_SigBit);
        while (IMsg = getintuimsg()) {
            view = ListViewIDCMP(&fcollist, IMsg);
            if (view != (struct DOpusListView *)-1) {
                if (view && view->itemselected != sel) {
                    sel = view->itemselected;
                    draw_palette(sel);
                    fcol_sample(sel);
                }
                draw_boxes(); /* it may have scrolled */
                continue;
            }
            class = IMsg->Class;
            code = IMsg->Code;
            x = IMsg->MouseX;
            y = IMsg->MouseY;
            gadgetid = 0;
            if (class == IDCMP_GADGETUP || class == IDCMP_GADGETDOWN) {
                gad = (struct Gadget *)IMsg->IAddress;
                gadgetid = gad->GadgetID;
            }
            ReplyMsg((struct Message *)IMsg);
            if (sel >= fcol_n) sel = -1;
            if (class == IDCMP_MOUSEBUTTONS && code == SELECTDOWN && (i = palette_hit(x, y))) {
                if (sel < 0)
                    DisplayBeep(NULL);
                else {
                    lsprintf(fcol_rules[sel].col, "%ld", (long)i);
                    fcol_show(sel);
                }
            }
            if (class != IDCMP_GADGETUP) continue;
            if (sel < 0 && gadgetid >= FCOL_PATTERN && gadgetid <= FCOL_UP) {
                DisplayBeep(NULL);
                continue;
            }
            switch (gadgetid) {
                case FCOL_NEW:
                    if (fcol_n >= MAXFCOL) {
                        DisplayBeep(NULL);
                        break;
                    }
                    memset(&r, 0, sizeof(r));
                    strcpy(r.pat, "*.");
                    if (!ask_pattern(&r)) break;
                    lsprintf(r.col, "%ld", (long)next_colour(0)); /* another one is only a click away */
                    /* a pattern goes above the groups: behind a group that has the type as well it would never count */
                    for (sel = 0; sel < fcol_n && (*r.pat == '@' || *fcol_rules[sel].pat != '@'); sel++);
                    for (i = fcol_n++; i > sel; i--) fcol_rules[i] = fcol_rules[i - 1];
                    fcol_rules[sel] = r;
                    fcol_show(sel);
                    break;
                case FCOL_PATTERN:
                    if (ask_pattern(&fcol_rules[sel])) fcol_show(sel);
                    break;
                case FCOL_COLOUR:
                    if (ask_colour(&fcol_rules[sel])) fcol_show(sel);
                    break;
                case FCOL_REMOVE:
                    for (i = sel; i < fcol_n - 1; i++) fcol_rules[i] = fcol_rules[i + 1];
                    memset(&fcol_rules[--fcol_n], 0, sizeof(struct fcol_rule));
                    if (sel >= fcol_n) sel = fcol_n - 1;
                    fcol_show(sel);
                    break;
                case FCOL_UP:
                    if (sel == 0) break;
                    r = fcol_rules[sel];
                    fcol_rules[sel] = fcol_rules[sel - 1];
                    fcol_rules[--sel] = r;
                    fcol_show(sel);
                    break;
                case FCOL_GROUPS:
                    if (add_groups())
                        fcol_show(sel);
                    else
                        DisplayBeep(NULL);
                    break;
                case OPT_CANCEL:
                    memcpy(fcol_rules, fcol_orig, sizeof(fcol_rules));
                    fcol_n = fcol_orig_n;
                    fcol_leave();
                    doundo(undo, UNDO_MAIN);
                    doundo(undo, 0);
                    return (0);
                case OPT_OKAY:
                    if (!fcol_save()) {
                        char ebuf[80];
                        lsprintf(ebuf, cfg_string[STR_SAVE_FAILED], IoErr());
                        request(ebuf);
                    }
                    fcol_leave();
                    doundo(undo, 0);
                    return (1);
            }
        }
    }
}
