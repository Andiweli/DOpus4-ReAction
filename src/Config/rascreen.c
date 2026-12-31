/*
 * rascreen.c - the ReAction page Screen of ConfigOpus: arrows and sliders, colours, fonts, palette and screen mode.
 * The logic is the one of screen.c and screen_*.c. GPL, see ../ra/ra.h.
 *
 * All changes go into "config" at once; Cancel brings back the copy made by makeundo().
 */

#include "config.h"
#include "cfgra.h"

#define CLASSES                                                                                                        \
    (RAF(RA_STRING) | RAF(RA_CHECKBOX) | RAF(RA_CHOOSER) | RAF(RA_LISTBROWSER) | RAF(RA_SLIDER))
#define NUMPAGES 6
#define NUMCOLS  (1 << ((screen_depth > 4) ? 4 : screen_depth))

enum {
    SC_LIST = ID_USER, SC_FG, SC_BG = SC_FG + 16, SF_PLACE = SC_BG + 16, SF_FONT, SF_SIZE, SF_NUMBER, SF_BOLD,
    SL_PEN, SL_SLIDER = SL_PEN + 16, SL_NUMBER = SL_SLIDER + 3, SL_PRESET = SL_NUMBER + 3,
    SM_LIST, SM_WIDTH, SM_HEIGHT, SM_DEFWIDTH, SM_DEFHEIGHT, SM_DEPTH, SM_HALF, SA_ANY,
    SG_TABLE = 200
};

struct ScrPage {
    struct RaGui *g;
    Object *page;
    int shown; /* bits of the pages that have been visible */
    /* arrows and sliders */
    Object *pos[3], *width[3], *height[3], *side[2], *noarrows; /* NULL = not shown */
    /* colours */
    Object *clist, *sample;
    struct CraColours fg, bg;
    int colour;
    char *cline[17], ctext[16][60];
    /* fonts */
    Object *place, *fonts, *sizes, *size, *bold, *demo;
    int font, fontsfilled, placeval[FONT_COUNT];
    char *placename[FONT_COUNT + 1];
    struct TextFont *demofont;
    struct TextAttr demoattr;
    char demoname[64];
    /* general */
    struct CraTable general;
    struct ConfigGadget gentab[16];
    /* palette */
    struct CraColours pens;
    Object *slider[3], *number[3], *presets;
    /* screen mode */
    Object *modes, *desc[4], *mwidth, *mheight, *mdefw, *mdefh, *depth, *half;
    char dtext[4][90], *mline[512];
    int nummodes;
};

static struct ScrPage *sp; /* only while the page is open */

/* The lists have the scroll bars of ReAction. Most settings for the bars of DirectoryOpus do nothing then, and are not
   shown (see Program/scrollers.c). */
static int own_bars(struct RaGui *g)
{
    return (g->aros || config->generalscreenflags & SCR_GENERAL_OLDBARS);
}

/* TEXT without the underscore of the shortcut and without dots. */
static char *plain(char *text)
{
    char *new = cra_plain(sp->g, text), *p;

    if ((p = strchr(new, '_')) && new != text) strcpy(p, p + 1);
    return (new);
}

static void setnumber(Object *gad, int value, int off)
{
    char buf[12];

    lsprintf(buf, "%ld", (long)value);
    ra_setinpage(sp->g, sp->page, gad, STRINGA_TextVal, (ULONG)buf, GA_Disabled, off, TAG_END);
}

static void pagechoose(Object *gad, int sel, int off)
{
    ra_setinpage(sp->g, sp->page, gad, CHOOSER_Selected, sel, GA_Disabled, off, TAG_END);
}

/* ---------------------------------------------------------------- arrows and sliders */

static Object *arrows_make(void)
{
    static const short side[2] = { STR_LEFT_WINDOW, STR_RIGHT_WINDOW };
    struct RaGui *g = sp->g;
    struct CraTags t, r;
    Object *row;
    int a, w, h, own = own_bars(g);

    t.n = 0;
    sp->noarrows = NULL;
    cra_tag(&t, LAYOUT_Orientation, LAYOUT_ORIENT_VERT);
    for (a = 0; a < 3; a++) {
        w = a ? config->arrowsize[a] : config->sliderwidth;
        h = (a == 0) ? config->arrowsize[0] : ((a == 1) ? config->sliderheight : config->stringheight);
        sp->pos[a] = sp->width[a] = sp->height[a] = NULL;
        r.n = 0;
        cra_tag(&r, LAYOUT_Orientation, LAYOUT_ORIENT_HORIZ);
        if (own || a == 0) { /* (the arrows of ReAction are as wide as their row is high) */
            sp->width[a] = ra_number(g, SA_ANY, w, 999);
            cra_tag(&r, LAYOUT_AddChild, (ULONG)sp->width[a]);
            cra_tag(&r, CHILD_WeightedWidth, 0);
            cra_tag(&r, CHILD_Label, (ULONG)ra_label(g, plain(cfg_string[STR_SCREENMODE_WIDTH])));
        }
        if (own || a != 0) {
            sp->height[a] = ra_number(g, SA_ANY, h, 999);
            cra_tag(&r, LAYOUT_AddChild, (ULONG)sp->height[a]);
            cra_tag(&r, CHILD_WeightedWidth, 0);
            cra_tag(&r, CHILD_Label, (ULONG)ra_label(g, plain(cfg_string[STR_SCREENMODE_HEIGHT])));
        }
        if (!own && a == 1) { /* their place is fixed */
            sp->noarrows = ra_check(g, SA_ANY, cfg_string[STR_ARROWS_HIDDEN], config->arrowpos[1] == 3);
            cra_tag(&r, LAYOUT_AddChild, (ULONG)sp->noarrows);
        }
        cra_tag(&r, LAYOUT_AddChild, (ULONG)cra_filler(g));
        if (own || a == 2) {
            sp->pos[a] = ra_chooser(g, SA_ANY, a ? arrowhidetxt : arrowgadtxt, config->arrowpos[a]);
            cra_tag(&t, LAYOUT_AddChild, (ULONG)sp->pos[a]);
            cra_tag(&t, CHILD_Label, (ULONG)ra_label(g, arrowtypetxt[a]));
            cra_tag(&t, CHILD_WeightedHeight, 0);
        }
        cra_tag(&t, LAYOUT_AddChild, (ULONG)cra_layout(g, &r));
        cra_tag(&t, CHILD_Label, (ULONG)ra_label(g, sp->pos[a] ? " " : arrowtypetxt[a]));
        cra_tag(&t, CHILD_WeightedHeight, 0);
    }
    for (a = 0; a < 2; a++) sp->side[a] = ra_chooser(g, SA_ANY, left_right_cycle, (config->slider_pos >> a) & 1);
    row = ra_new(g, RA_LAYOUT, HGROUP, ADD(sp->side[0]), CHILD_Label, (ULONG)ra_label(g, cfg_string[side[0]]),
                 ADD(sp->side[1]), CHILD_Label, (ULONG)ra_label(g, cfg_string[side[1]]), TAG_END);
    return (ra_new(g, RA_LAYOUT, VGROUP, ADD(g->compact ? cra_layout(g, &t) : cra_group(g, cfg_string[STR_COLOR_ARROWS], cra_layout(g, &t))),
                   CHILD_WeightedHeight, 0, ADD(cra_group(g, cfg_string[STR_SCREEN_SLIDERS], row)),
                   CHILD_WeightedHeight, 0, ADD(cra_filler(g)), TAG_END));
}

static void arrows_read(void)
{
    int a;

    for (a = 0; a < 3; a++)
        if (sp->pos[a]) config->arrowpos[a] = ra_get(sp->pos[a], CHOOSER_Selected);
    if (sp->noarrows) { /* 3 = no arrows; else keep the place that the other scroll bars would have */
        if (ra_get(sp->noarrows, GA_Selected))
            config->arrowpos[1] = 3;
        else if (config->arrowpos[1] == 3)
            config->arrowpos[1] = 2;
    }
    config->sliderwidth = ra_getnumber(sp->width[0], 8, 108) & ~1;
    if (sp->height[0]) config->arrowsize[0] = ra_getnumber(sp->height[0], 8, 20);
    if (sp->width[1]) config->arrowsize[1] = ra_getnumber(sp->width[1], 8, 20);
    config->sliderheight = (ra_getnumber(sp->height[1], 5, 49) - 1) | 1;
    if (sp->width[2]) config->arrowsize[2] = ra_getnumber(sp->width[2], 8, 20);
    config->stringheight = (ra_getnumber(sp->height[2], 5, 49) - 1) | 1;
    config->slider_pos &= ~3;
    for (a = 0; a < 2; a++)
        if (ra_get(sp->side[a], CHOOSER_Selected) == 1) config->slider_pos |= 1 << a;
}

/* ---------------------------------------------------------------- colours */

/* The two colours of item N; the cursor has only one. */
static void colourptr(int n, UBYTE **fg, UBYTE **bg)
{
#define PAIR(a, b) *fg = (UBYTE *)&config->a, *bg = (UBYTE *)&config->b
    switch (n) {
        case COLBIT_STATUS: PAIR(statusfg, statusbg); break;
        case COLBIT_SELDISKNAME: PAIR(disknameselfg, disknameselbg); break;
        case COLBIT_DISKNAME: PAIR(disknamefg, disknamebg); break;
        case COLBIT_SELDIRECTORY: PAIR(dirsselfg, dirsselbg); break;
        case COLBIT_DIRECTORY: PAIR(dirsfg, dirsbg); break;
        case COLBIT_SELFILE: PAIR(filesselfg, filesselbg); break;
        case COLBIT_FILE: PAIR(filesfg, filesbg); break;
        case COLBIT_SLIDERS: PAIR(slidercol, sliderbgcol); break;
        case COLBIT_ARROWS: PAIR(arrowfg, arrowbg); break;
        case COLBIT_TINYGADS: PAIR(littlegadfg, littlegadbg); break;
        case COLBIT_CLOCK: PAIR(clockfg, clockbg); break;
        case COLBIT_REQUESTER: PAIR(requestfg, requestbg); break;
        case COLBIT_3DBOXES: PAIR(gadgettopcol, gadgetbotcol); break;
        case COLBIT_STRINGS: PAIR(stringfgcol, stringbgcol); break;
        case COLBIT_SELSTRINGS: PAIR(stringselfgcol, stringselbgcol); break;
        default: PAIR(cursorcol, cursorcol); break;
    }
}

/* The lines of the list: all items but the requesters, those of ReAction have the colours of the system. */
#define COLOURLINE(item) ((item) - ((item) > COLBIT_REQUESTER))

static void colour_lines(void)
{
    UBYTE *fg, *bg;
    int a;

    for (a = 0; a < 16; a++) {
        if (a == COLBIT_REQUESTER) continue;
        colourptr(a, &fg, &bg);
        if (fg == bg)
            lsprintf(sp->ctext[a], "%.44s\t%ld", coloursgadgets[a], (long)*fg);
        else
            lsprintf(sp->ctext[a], "%.44s\t%ld / %ld", coloursgadgets[a], (long)*fg, (long)*bg);
        sp->cline[COLOURLINE(a)] = sp->ctext[a];
    }
    sp->cline[15] = NULL;
}

/* Show the colours of the selected item. */
static void colour_show(void)
{
    UBYTE *fg, *bg;
    int one, text;

    colourptr(sp->colour, &fg, &bg);
    one = (fg == bg);
    cra_setcolour(sp->g, &sp->fg, *fg, sp->page);
    cra_setcolour(sp->g, &sp->bg, one ? -1 : *bg, sp->page);
    text = cra_pen(*fg);
    ra_setinpage(sp->g, sp->page, sp->sample, BUTTON_TextPen, text, BUTTON_BackgroundPen,
                 cra_pen(one ? config->filesbg : *bg), GA_Text, (ULONG)cfg_string[STR_EXAMPLE], TAG_END);
}

static Object *colours_make(void)
{
    struct RaGui *g = sp->g;
    Object *rows;

    if (config->stringfgcol == config->stringbgcol) ++config->stringfgcol;
    colour_lines();
    sp->clist = ra_listcolumns(g, SC_LIST, sp->cline, COLOURLINE(sp->colour), 72);
    sp->sample = ra_new(g, RA_BUTTON, GA_ReadOnly, TRUE, GA_Underscore, 0, BUTTON_BevelStyle, BVS_FIELD, GA_Text,
                        (ULONG)cfg_string[STR_EXAMPLE], TAG_END);
    rows = ra_new(g, RA_LAYOUT, VGROUP, ADD(cra_colours(g, &sp->fg, SC_FG, -1)), CHILD_Label,
                  (ULONG)ra_label(g, cfg_string[STR_RA_TEXTCOLOUR]), ADD(cra_colours(g, &sp->bg, SC_BG, -1)), CHILD_Label,
                  (ULONG)ra_label(g, cfg_string[STR_RA_BACKCOLOUR]), TAG_END);
    return (ra_new(g, RA_LAYOUT, VGROUP, ADD(sp->clist), CHILD_MinHeight, 70, ADD(rows), CHILD_WeightedHeight, 0,
                   ADD(sp->sample), CHILD_WeightedHeight, 0, TAG_END));
}

static void colour_event(int id)
{
    UBYTE *fg, *bg;
    int sel;

    if (id == SC_LIST) {
        sel = (LONG)ra_get(sp->clist, LISTBROWSER_Selected);
        if (sel >= 0 && sel < 15) sp->colour = sel + (sel >= COLBIT_REQUESTER);
    }
    else {
        colourptr(sp->colour, &fg, &bg);
        if (id < SC_BG)
            *fg = id - SC_FG;
        else
            *bg = id - SC_BG; /* the cursor: the same byte */
        colour_lines();
        ra_listset(sp->g, sp->clist, sp->cline, COLOURLINE(sp->colour));
    }
    colour_show();
}

/* ---------------------------------------------------------------- fonts */

static Object *fonts_make(void)
{
    struct RaGui *g = sp->g;
    static char *none[1];
    int a, n;

    sp->fontsfilled = 0;
    for (a = n = 0; fontplacenames[a]; a++) {
        if (fontplacevals[a] == FONT_REQUEST) continue; /* the windows of ReAction have the font of the screen */
        sp->placename[n] = fontplacenames[a];
        sp->placeval[n++] = fontplacevals[a];
    }
    sp->placename[n] = NULL;
    for (a = 0; a < n && sp->placeval[a] != sp->font; a++);
    if (a == n) a = 0;
    sp->font = sp->placeval[a];
    sp->place = ra_chooser(g, SF_PLACE, sp->placename, a);
    sp->fonts = ra_listbrowser(g, SF_FONT, none, -1);
    sp->sizes = ra_listbrowser(g, SF_SIZE, none, -1);
    sp->size = ra_number(g, SF_NUMBER, config->fontsizes[sp->font], 99);
    sp->bold = ra_check(g, SF_BOLD, cfg_string[STR_FONT_BOLD], FONTBOLD(config, sp->font));
    sp->demo = ra_infobox(g);
    return (ra_new(g, RA_LAYOUT, VGROUP, ADD(sp->place), CHILD_WeightedHeight, 0,
                   ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(sp->fonts), CHILD_WeightedWidth, 70, CHILD_MinHeight, 70,
                              ADD(ra_new(g, RA_LAYOUT, VGROUP, ADD(sp->sizes), ADD(sp->size), CHILD_WeightedHeight, 0,
                                         ADD(sp->bold), CHILD_WeightedHeight, 0, TAG_END)),
                              CHILD_WeightedWidth, 30, TAG_END)),
                   ADD(sp->demo), CHILD_WeightedHeight, 0, CHILD_MinHeight, g->compact ? 26 : 40, TAG_END));
}

/* The lists of names and sizes that are allowed for the current item. */
static char **font_names(void)
{
    int flags = fontplaceflags[sp->font];

    return ((flags == FFLAG_8ONLY) ? only8list : (flags == FFLAG_NOPROP) ? noproplist : fontlist);
}

static char **font_sizes(int n)
{
    static char *none[1];
    int flags = fontplaceflags[sp->font];
    char **list;

    if (n < 0) return (none);
    list = (flags == FFLAG_8ONLY) ? only8sizelist : (flags == FFLAG_NOPROP) ? nopropsizelist[n] : fontsizelist[n];
    return (list ? list : none);
}

/* The number of the current font in its list, -1 = it is not there. */
static int font_index(void)
{
    char **names = font_names(), name[44], *ptr;
    int a;

    strcpy(name, config->fontbufs[sp->font]);
    if ((ptr = strstri(name, ".font"))) *ptr = 0;
    for (a = 0; names[a]; a++)
        if (!stricmp(name, names[a])) return (a);
    return (-1);
}

/* A line of text in the font. */
static void font_demo(void)
{
    static char buf[110], sample[] = " AaBbCcDdEeFfGgHh 0123456789";
    struct TextFont *old = sp->demofont;
    char name[44];
    int size = config->fontsizes[sp->font], room;

    strcpy(name, config->fontbufs[sp->font]);
    strcpy(sp->demoname, name);
    lsprintf(buf, "%s %ld", name, (long)size);
    ra_setinpage(sp->g, sp->page, sp->demo, GA_Text, (ULONG)cfg_string[STR_LOADING_FONT], TAG_END);
    cra_busy(1);
    sp->demofont = getfont(name, &size, 0);
    if (FONTBOLD(config, sp->font)) sp->demofont = bold_open(sp->demofont);
    cra_busy(0);
    if (!sp->demofont || stricmp(name, config->fontbufs[sp->font])) {
        strcpy(buf, cfg_string[STR_FONT_COULD_NOT_BE_LOADED]);
        if (sp->demofont) CloseFont(sp->demofont);
        sp->demofont = NULL;
    }
    else {
        strcpy(strchr(buf, '.') ? strchr(buf, '.') : buf, "");
        lsprintf(buf + strlen(buf), " %ld:%s", (long)config->fontsizes[sp->font], sample);
    }
    if (sp->demofont && FONTBOLD(config, sp->font))
        strncpy(sp->demoname, sp->demofont->tf_Message.mn_Node.ln_Name, sizeof(sp->demoname) - 1);
    room = ((struct Gadget *)sp->demo)->Height - 4;
    sp->demoattr.ta_Name = sp->demoname;
    sp->demoattr.ta_YSize = sp->demofont ? sp->demofont->tf_YSize : 8;
    if (!sp->demofont || sp->demofont->tf_YSize > room)
        sp->demoattr = *sp->g->screen->Font; /* too high for the line */
    ra_setinpage(sp->g, sp->page, sp->demo, GA_TextAttr, (ULONG)&sp->demoattr, GA_Text, (ULONG)buf, TAG_END);
    if (old) CloseFont(old);
    bold_purge();
}

/* Show the font of the current item. NAMES = 1: fill the list of names, too. */
static void font_show(int names)
{
    char **sizes;
    int n, a;

    if (sp->font == FONT_HEADING) heading_font(0);
    n = font_index();
    if (names) ra_listset(sp->g, sp->fonts, font_names(), n);
    sizes = font_sizes(n);
    for (a = 0; sizes[a] && atoi(sizes[a]) != config->fontsizes[sp->font]; a++);
    ra_listset(sp->g, sp->sizes, sizes, sizes[a] ? a : -1);
    setnumber(sp->size, config->fontsizes[sp->font], fontplaceflags[sp->font] == FFLAG_8ONLY);
    ra_setinpage(sp->g, sp->page, sp->bold, GA_Selected, FONTBOLD(config, sp->font) ? TRUE : FALSE, TAG_END);
    font_demo();
}

/* The page is visible for the first time: now the fonts are needed. */
static void fonts_fill(void)
{
    if (sp->fontsfilled) return;
    if (buildfontlist()) {
        sp->fontsfilled = 1;
        font_show(1);
    }
}

static void fonts_read(void)
{
    if (sp->fontsfilled && fontplaceflags[sp->font] != FFLAG_8ONLY)
        config->fontsizes[sp->font] = ra_getnumber(sp->size, 5, 99);
    if (sp->fontsfilled && sp->font == FONT_HEADING) heading_font(1);
}

static void font_event(int id)
{
    char **list;
    int sel, a, best, dist;

    if (!sp->fontsfilled) return;
    switch (id) {
        case SF_PLACE:
            fonts_read();
            sel = ra_get(sp->place, CHOOSER_Selected);
            if (sel < 0 || sel >= FONT_COUNT - 1) return;
            sp->font = sp->placeval[sel];
            font_show(1);
            return;
        case SF_FONT:
            sel = (LONG)ra_get(sp->fonts, LISTBROWSER_Selected);
            list = font_names();
            for (a = 0; list[a] && a != sel; a++);
            if (sel < 0 || !list[a] || strlen(list[a]) > 34) return;
            strcpy(config->fontbufs[sp->font], list[a]);
            strcat(config->fontbufs[sp->font], ".font");
            /* the size that is nearest to the old one */
            list = font_sizes(a);
            for (a = best = 0, dist = 1000; list[a]; a++) {
                sel = abs(atoi(list[a]) - config->fontsizes[sp->font]);
                if (sel < dist) {
                    dist = sel;
                    best = atoi(list[a]);
                }
            }
            if (best) config->fontsizes[sp->font] = best;
            break;
        case SF_SIZE:
            sel = (LONG)ra_get(sp->sizes, LISTBROWSER_Selected);
            list = font_sizes(font_index());
            for (a = 0; list[a] && a != sel; a++);
            if (sel < 0 || !list[a]) return;
            config->fontsizes[sp->font] = atoi(list[a]);
            break;
        case SF_NUMBER: fonts_read(); break;
        case SF_BOLD: fontbold_set(sp->font, ra_get(sp->bold, GA_Selected)); break;
    }
    if (sp->font == FONT_HEADING) heading_font(1);
    font_show(0);
}

/* ---------------------------------------------------------------- palette */

/* Bits for each of red, green and blue on this screen. */
static void palette_bits(void)
{
    static struct DisplayInfo info;
    DisplayInfoHandle handle;

    bpg = 4;
    if ((handle = FindDisplayInfo(GetVPModeID(vp))) && GetDisplayInfoData(handle, (UBYTE *)&info, sizeof(info), DTAG_DISP, 0))
        bpg = (info.RedBits + info.GreenBits + info.BlueBits) / 3;
    if (bpg < 1 || bpg > 8) bpg = 8;
}

static Object *palette_make(void)
{
    struct RaGui *g = sp->g;
    struct CraTags t;
    Object *row;
    int a;

    palette_bits();
    t.n = 0;
    cra_tag(&t, LAYOUT_Orientation, LAYOUT_ORIENT_VERT);
    for (a = 0; a < 3; a++) {
        sp->slider[a] = ra_new(g, RA_SLIDER, GA_ID, SL_SLIDER + a, GA_RelVerify, TRUE, SLIDER_Min, 0, SLIDER_Max,
                               (1 << bpg) - 1, SLIDER_Level, 0, SLIDER_Orientation, SORIENT_HORIZ, TAG_END);
        sp->number[a] = ra_number(g, SL_NUMBER + a, 0, 999);
        cra_tag(&t, LAYOUT_AddChild,
                (ULONG)ra_new(g, RA_LAYOUT, HGROUP, ADD(sp->slider[a]), CHILD_MinHeight,
                              g->dri->dri_Font->tf_YSize + 4, ADD(sp->number[a]), CHILD_WeightedWidth, 0, TAG_END));
        cra_tag(&t, CHILD_Label, (ULONG)ra_label(g, plain(cfg_string[STR_PALETTE_RED + a])));
        cra_tag(&t, CHILD_WeightedHeight, 0);
    }
    sp->presets = ra_listbrowser(g, SL_PRESET, palettenames, -1);
    row = cra_layout(g, &t);
    return (ra_new(g, RA_LAYOUT, VGROUP, ADD(cra_colours(g, &sp->pens, SL_PEN, 1)), CHILD_WeightedHeight, 0,
                   CHILD_MinHeight, g->dri->dri_Font->tf_YSize + 6, ADD(row), CHILD_WeightedHeight, 0,
                   ADD(cra_group(g, plain(cfg_string[STR_PALETTE_PRESETS]), sp->presets)), CHILD_MinHeight, 60, TAG_END));
}

/* Show the colour that is selected. */
static void palette_show(void)
{
    ULONG rgb[3];
    int a;

    GetRGB32(vp->ColorMap, cra_pen(sp->pens.sel), 1, rgb);
    for (a = 0; a < 3; a++) {
        scalecol(&rgb[a]);
        ra_setinpage(sp->g, sp->page, sp->slider[a], SLIDER_Level, rgb[a], TAG_END);
        setnumber(sp->number[a], rgb[a], 0);
    }
}

/* Take the colour from the sliders (NUMBERS = 0) or from the number gadgets. */
static void palette_set(int numbers)
{
    ULONG rgb[3];
    int a;

    for (a = 0; a < 3; a++) {
        rgb[a] = numbers ? ra_getnumber(sp->number[a], 0, (1 << bpg) - 1) : (ra_get(sp->slider[a], SLIDER_Level) & 255);
        scalecolup(&rgb[a]);
    }
    SetRGB32(vp, cra_pen(sp->pens.sel), rgb[0], rgb[1], rgb[2]);
    get_palette(Screen, config->new_palette, NUMCOLS);
    palette_show();
}

/* The colours of the Workbench: the first four, and its last four as the last ones here. */
static void palette_workbench(void)
{
    struct Screen scrbuf;
    ULONG *wb, new[48];
    int num, size;

    GetWBScreen(&scrbuf);
    num = 1 << scrbuf.RastPort.BitMap->Depth;
    if (num > 256) num = 256;
    size = num * 3 * sizeof(ULONG);
    if (!(wb = AllocMem(size, MEMF_CLEAR))) return;
    get_palette(&scrbuf, wb, num);
    CopyMem((char *)config->new_palette, (char *)new, sizeof(new));
    CopyMem((char *)wb, (char *)new, ((num < 4) ? num : 4) * 3 * sizeof(ULONG));
    if (num > 4 && NUMCOLS > 4)
        CopyMem((char *)&wb[(num - 4) * 3], (char *)&new[(NUMCOLS - 4) * 3], 4 * 3 * sizeof(ULONG));
    load_palette(Screen, new, NUMCOLS);
    FreeMem(wb, size);
}

/* A preset was chosen. Returns 1 if the screen has to be opened again. */
static int palette_preset(int sel)
{
    int theme = (sel >= 13 && sel < 13 + THEME_COUNT), again;

    if (sel < 0 || sel >= 13 + THEME_COUNT) return (0);
    again = (theme || (sel == 0 && theme_reset()) || (sel > 0 && !theme && theme_leave()));
    if (theme) {
        theme_apply(sel - 13, NUMCOLS);
        return (1);
    }
    switch (sel) {
        case 0: load_palette(Screen, palette_backup, NUMCOLS); break;
        case 1: loadrgb4(Screen, def_dopus_palette, NUMCOLS); break;
        case 3: palette_workbench(); break;
        default: loadrgb4(Screen, defpalettes[sel - 2], 4); break;
    }
    get_palette(Screen, config->new_palette, NUMCOLS);
    if (!again) palette_show();
    return (again);
}

/* ---------------------------------------------------------------- screen mode */

static struct ScreenMode *mode_selected(void)
{
    int sel = (LONG)ra_get(sp->modes, LISTBROWSER_Selected);

    return ((sel < 0 || sel >= sp->nummodes) ? NULL : getscreenmode(sel));
}

static Object *mode_make(void)
{
    static char *colours[8] = { "4", "8", "16", "32", "64", "128", "256", NULL };
    struct RaGui *g = sp->g;
    struct ScreenMode *mode;
    Object *rows;
    char buf[120], *def = cfg_string[STR_SCREENMODE_DEFAULT];
    int a, sel = -1, clone = 0, num;

    if (config->scrdepth < 2) config->scrdepth += 2;
    screenkey = NULL;
    firstmode = NULL;
    cra_busy(1);
    num = initscreenmodes();
    cra_busy(0);
    for (a = 0, mode = firstmode; mode && a < num && a < 511; a++, mode = mode->next) {
        sp->mline[a] = mode->name;
        if (mode->mode == MODE_WORKBENCHCLONE) clone = a;
        if (mode->mode != config->screenmode) continue;
        if (mode->mode == MODE_PUBLICSCREENUSE) {
            lsprintf(buf, "%s:%s", config->pubscreen_name, cfg_string[STR_SCREEN_MODE_USE]);
            if (LStrCmpI(buf, mode->name)) continue;
        }
        sel = a;
    }
    sp->mline[sp->nummodes = a] = NULL;
    sp->modes = ra_listbrowser(g, SM_LIST, sp->mline, (sel < 0) ? clone : sel);
    for (a = 0; a < 4; a++) sp->desc[a] = ra_infobox(g);
    sp->mwidth = ra_number(g, SM_WIDTH, config->scrw, 99999);
    sp->mheight = ra_number(g, SM_HEIGHT, config->scrh, 99999);
    sp->mdefw = ra_check(g, SM_DEFWIDTH, def, config->screenflags & SCRFLAGS_DEFWIDTH);
    sp->mdefh = ra_check(g, SM_DEFHEIGHT, def, config->screenflags & SCRFLAGS_DEFHEIGHT);
    sp->depth = ra_chooser(g, SM_DEPTH, colours, config->scrdepth - 2);
    sp->half = ra_check(g, SM_HALF, cfg_string[STR_SCREENMODE_HALFHEIGHT], config->screenflags & SCRFLAGS_HALFHEIGHT);
    rows = ra_new(
        g, RA_LAYOUT, VGROUP, ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(sp->mwidth), ADD(sp->mdefw), TAG_END)), CHILD_Label,
        (ULONG)ra_label(g, plain(cfg_string[STR_SCREENMODE_WIDTH])),
        ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(sp->mheight), ADD(sp->mdefh), TAG_END)), CHILD_Label,
        (ULONG)ra_label(g, plain(cfg_string[STR_SCREENMODE_HEIGHT])),
        ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(sp->depth), ADD(sp->half), TAG_END)), CHILD_Label,
        (ULONG)ra_label(g, plain(cfg_string[STR_SCREENMODE_COLORS])), TAG_END);
    return (ra_new(
        g, RA_LAYOUT, VGROUP, ADD(sp->modes), CHILD_MinHeight, 70,
        ADD(ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_EvenSize, TRUE, ADD(sp->desc[0]), ADD(sp->desc[1]), TAG_END)),
        CHILD_WeightedHeight, 0,
        ADD(ra_new(g, RA_LAYOUT, HGROUP, LAYOUT_EvenSize, TRUE, ADD(sp->desc[2]), ADD(sp->desc[3]), TAG_END)),
        CHILD_WeightedHeight, 0, ADD(rows), CHILD_WeightedHeight, 0, TAG_END));
}

/* Show the selected mode. Its limits apply to the values in CONFIG. */
static void mode_show(void)
{
    struct ScreenMode *m = mode_selected();
    char *by = cfg_string[STR_BY];
    int clone, a;

    if (!m) return;
    clone = (m->mode == MODE_WORKBENCHCLONE || m->mode == MODE_PUBLICSCREENCLONE);
    if (clone) config->screenflags |= SCRFLAGS_DEFWIDTH | SCRFLAGS_DEFHEIGHT;
    lsprintf(sp->dtext[0], "%s: %ld %s %ld", cfg_string[STR_MINIMUM_SIZE], (long)m->minw, by, (long)m->minh);
    lsprintf(sp->dtext[1], "%s: %ld %s %ld", cfg_string[STR_MAXIMUM_SIZE], (long)m->maxw, by, (long)m->maxh);
    lsprintf(sp->dtext[2], "%s: %ld %s %ld", cfg_string[STR_DEFAULT_SIZE], (long)m->defw, by, (long)m->defh);
    lsprintf(sp->dtext[3], "%s: %ld", cfg_string[STR_MAXIMUM_COLORS], (long)(1 << m->maxdepth));
    for (a = 0; a < 4; a++)
        ra_setinpage(sp->g, sp->page, sp->desc[a], GA_Text, (ULONG)sp->dtext[a], TAG_END);
    if (config->scrdepth > m->maxdepth) config->scrdepth = m->maxdepth;
    if (config->scrdepth < 2) config->scrdepth = 2;
    a = (config->screenflags & SCRFLAGS_DEFWIDTH) != 0;
    setnumber(sp->mwidth, a ? m->defw : config->scrw, a);
    a = (config->screenflags & SCRFLAGS_DEFHEIGHT) != 0;
    setnumber(sp->mheight, a ? m->defh : config->scrh, a);
    ra_setinpage(sp->g, sp->page, sp->mdefw, GA_Selected, (config->screenflags & SCRFLAGS_DEFWIDTH) != 0, GA_Disabled,
                 clone, TAG_END);
    ra_setinpage(sp->g, sp->page, sp->mdefh, GA_Selected, (config->screenflags & SCRFLAGS_DEFHEIGHT) != 0, GA_Disabled,
                 clone, TAG_END);
    pagechoose(sp->depth, config->scrdepth - 2, m->maxdepth <= 2);
}

/* Take over what the gadgets show. */
static void mode_read(void)
{
    struct ScreenMode *m = mode_selected();
    int w, h;

    if (!m) return;
    config->screenflags &= ~(SCRFLAGS_DEFWIDTH | SCRFLAGS_DEFHEIGHT | SCRFLAGS_HALFHEIGHT);
    if (ra_get(sp->mdefw, GA_Selected)) config->screenflags |= SCRFLAGS_DEFWIDTH;
    if (ra_get(sp->mdefh, GA_Selected)) config->screenflags |= SCRFLAGS_DEFHEIGHT;
    if (ra_get(sp->half, GA_Selected)) config->screenflags |= SCRFLAGS_HALFHEIGHT;
    if (!(config->screenflags & SCRFLAGS_DEFWIDTH)) {
        w = (ra_getnumber(sp->mwidth, 0, 32766) + 1) & ~1;
        if (w > m->maxw) w = m->maxw;
        if (w < m->minw) w = m->minw;
        config->scr_winw = config->scrw = w;
    }
    if (!(config->screenflags & SCRFLAGS_DEFHEIGHT)) {
        h = ra_getnumber(sp->mheight, 0, 32766);
        if (h > m->maxh) h = m->maxh;
        if (h < m->minh) h = m->minh;
        config->scr_winh = config->scrh = h;
    }
    config->scrdepth = ra_get(sp->depth, CHOOSER_Selected) + 2;
    if (config->scrdepth > m->maxdepth) config->scrdepth = m->maxdepth;
    if (config->scrdepth < 2) config->scrdepth = 2;
}

static void mode_event(int id)
{
    struct ScreenMode *m = mode_selected();
    char *use = cfg_string[STR_SCREEN_MODE_USE];
    int len;

    if (!m) return;
    mode_read();
    if (id == SM_LIST) {
        config->screenmode = m->mode;
        config->pubscreen_name[0] = 0;
        len = strlen(m->name) - strlen(use) - 1; /* NAME:Use */
        if (m->mode == MODE_PUBLICSCREENUSE && len > 0 && len < (int)sizeof(config->pubscreen_name)) {
            strncpy(config->pubscreen_name, m->name, len);
            config->pubscreen_name[len] = 0;
        }
        if (m->mode == MODE_WORKBENCHCLONE || m->mode == MODE_PUBLICSCREENCLONE)
            config->screenflags |= SCRFLAGS_DEFWIDTH | SCRFLAGS_DEFHEIGHT;
    }
    if ((id == SM_LIST || id == SM_DEFWIDTH) && (config->screenflags & SCRFLAGS_DEFWIDTH))
        config->scr_winw = config->scrw = m->defw;
    if ((id == SM_LIST || id == SM_DEFHEIGHT) && (config->screenflags & SCRFLAGS_DEFHEIGHT))
        config->scr_winh = config->scrh = m->defh;
    mode_show();
}

/* ---------------------------------------------------------------- general */

static Object *general_make(void)
{
    struct ConfigGadget *from = scr_generalgadgets, *to = sp->gentab;

    for (; from->type; from++) {
        if (from->value == 0 && (from->bit == SCR_GENERAL_REQDRAG || /* all windows of ReAction can be moved */
                                 (from->bit == SCR_GENERAL_NEWLOOKPROP && !own_bars(sp->g))))
            continue;
        *to++ = *from;
    }
    *to = *from;
    return (cra_table(sp->g, &sp->general, sp->gentab, SG_TABLE, (UBYTE)config->generalscreenflags, config->lookflags,
                      NULL));
}

/* Was the gadget ID the check box for the kind of the scroll bars? Then other settings are needed. */
static int general_bars(int id)
{
    return (id >= SG_TABLE && id < SG_TABLE + 16 && !sp->g->aros && sp->gentab[id - SG_TABLE].type &&
            sp->gentab[id - SG_TABLE].value == 0 && sp->gentab[id - SG_TABLE].bit == SCR_GENERAL_OLDBARS);
}

/* ---------------------------------------------------------------- the page */

/* The page PAGE is on top now. What depends on its data is shown the first time: not every version of layout.gadget
   takes care that the gadgets of the other pages stay invisible when they are changed. */
static void page_show(int page)
{
    if (sp->shown & (1 << page)) return;
    sp->shown |= 1 << page;
    switch (page) {
        case SCREEN_COLOURS: colour_show(); break;
        case SCREEN_FONTS: fonts_fill(); break;
        case SCREEN_PALETTE: palette_show(); break;
        case SCREEN_SCREENMODE:
            ra_setinpage(sp->g, sp->page, sp->modes, LISTBROWSER_MakeVisible, ra_get(sp->modes, LISTBROWSER_Selected),
                         TAG_END);
            mode_show();
            break;
    }
}

/* The gadgets that are only read when the window is closed. */
static void read_all(void)
{
    arrows_read();
    fonts_read();
    config->generalscreenflags = cra_readflags(&sp->general, 0, (UBYTE)config->generalscreenflags);
    config->lookflags = cra_readflags(&sp->general, 1, config->lookflags);
    if (sp->shown & (1 << SCREEN_SCREENMODE)) mode_read();
}

int ra_screen(void)
{
    static const char order[NUMPAGES] = { SCREEN_SCREENMODE, SCREEN_PALETTE, SCREEN_GENERAL,
                                          SCREEN_FONTS,      SCREEN_COLOURS, SCREEN_ARROWS };
    static int current;
    struct RaGui *g;
    struct ConfigUndo *undo;
    Object *pages[NUMPAGES], *list, *body, *root;
    char *names[NUMPAGES + 1], font[40];
    int a, id, code, r = RA_FAILED, again, reopen;

    if (!(sp = AllocVec(sizeof(struct ScrPage), MEMF_CLEAR))) return (RA_FAILED);
    undo = makeundo(UNDO_MAIN);
    theme_page(0);
    get_palette(Screen, palette_backup, NUMCOLS);
    sp->font = fontplacevals[0];
    do {
        again = reopen = 0;
        r = RA_FAILED;
        if (!(g = cra_begin(CLASSES))) break;
        sp->g = g;
        sp->shown = 0;
        strcpy(font, config->fontbufs[0]);
        for (a = 0; a < NUMPAGES; a++) names[a] = screengadgets[a];
        names[NUMPAGES] = NULL;
        pages[SCREEN_ARROWS] = arrows_make();
        pages[SCREEN_COLOURS] = colours_make();
        pages[SCREEN_FONTS] = fonts_make();
        pages[SCREEN_GENERAL] = general_make();
        pages[SCREEN_PALETTE] = palette_make();
        pages[SCREEN_SCREENMODE] = mode_make();
        body = cra_subpages(g, names, pages, order, NUMPAGES, current, &list, &sp->page);
        root = cra_root(g, body, CRAF_LOAD);
        cra_help(cfg_string[STR_MAINMENU_SCREEN], names[current]);
        if (cra_open(g, cfg_string[STR_SCREEN_SCREEN], root)) {
            page_show(order[current]);
            for (r = -1; r < 0 && !again;) {
                id = 0;
                switch (cra_event(g, &id, &code)) {
                    case EV_CANCEL: r = 0; break;
                    case EV_OKAY:
                        if (!id) break;
                        read_all();
                        r = 1;
                        break;
                    case EV_GADGET:
                        if (id == ID_LISTGAD) {
                            a = (LONG)ra_get(list, LISTBROWSER_Selected);
                            if (a < 0 || a >= NUMPAGES || a == current) break;
                            ra_setpage(g, root, sp->page, current = a);
                            cra_help(cfg_string[STR_MAINMENU_SCREEN], names[a]);
                            page_show(order[a]);
                        }
                        else if (id == ID_DEFAULT || id == ID_LOAD) {
                            if (doload(CFG_SCREEN, id == ID_LOAD)) again = reopen = 1;
                        }
                        else if (id >= SC_LIST && id < SC_BG + 16)
                            colour_event(id);
                        else if (id >= SF_PLACE && id <= SF_BOLD)
                            font_event(id);
                        else if (id >= SL_PEN && id < SL_PEN + 16) {
                            cra_colourevent(g, &sp->pens, id, sp->page);
                            palette_show();
                        }
                        else if (id >= SL_SLIDER && id < SL_PRESET)
                            palette_set(id >= SL_NUMBER);
                        else if (id == SL_PRESET) {
                            if (palette_preset((LONG)ra_get(sp->presets, LISTBROWSER_Selected))) {
                                read_all();
                                again = reopen = 1; /* a theme: other colours everywhere */
                            }
                        }
                        else if (id >= SM_LIST && id <= SM_HALF)
                            mode_event(id);
                        else if (general_bars(id)) {
                            read_all();
                            again = 1;
                        }
                        break;
                }
            }
        }
        cra_end(g);
        if (sp->demofont) CloseFont(sp->demofont);
        sp->demofont = NULL;
        bold_purge();
        LFreeRemember(&screenkey); /* the list of screen modes */
        firstmode = NULL;
        if (r == RA_FAILED) break;
        if (r != 0 && (reopen || config->scrdepth != screen_depth || LStrCmpI(config->fontbufs[0], font))) {
            close_screen();
            open_screen();
        }
    } while (again);
    FreeVec(sp);
    sp = NULL;
    if (r != 1) {
        doundo(undo, UNDO_MAIN);
        if (theme_page(1) || config->scrdepth != screen_depth) close_screen();
        open_screen();
    }
    doundo(undo, 0);
    return (r);
}
