/*

Directory Opus 4
Original GPL release version 4.12
Copyright 1993-2000 Jonathan Potter

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

All users of Directory Opus 4 (including versions distributed
under the GPL) are entitled to upgrade to the latest version of
Directory Opus version 5 at a reduced price. Please see
http://www.gpsoft.com.au for more information.

The release of Directory Opus 4 under the GPL in NO WAY affects
the existing commercial status of Directory Opus 5.
*/

/*
 * theme.c - ready-made themes in the presets list of the Palette page (4.22).
 *
 * The other presets change the palette only. A theme also sets which colour every part of the DOpus window uses, and
 * the colours (not the functions) of the buttons, because a dark background needs other combinations. Only colours
 * 0-7 are used, so a theme works on an 8 colour screen; the viewer's syntax highlighting uses the same ones.
 * "Reset" brings back the colours from before the first theme.
 */

#include "config.h"

struct theme {
    ULONG rgb[8];
    UBYTE pens[THEME_PENS];
};

/* Order of pens[]: see theme_fields() */
static const struct theme themes[THEME_COUNT] = {
    /* Dark neon */
    { { 0x0A0C1C, 0xD8F0FF, 0x7680B4, 0x00DCF0, 0xFF6A8C, 0xFFB347, 0xF07CFF, 0x5CF08C },
      { 2, 2, 3, 0, 1, 0, 0, 1, 3, 0, 0, 3, 7, 0, 1, 0, 2, 0, 0, 6, 3, 0, 3, 0, 3, 0, 1, 0, 0, 7 } },
    /* Christmas */
    { { 0x0B2A17, 0xFFF4DC, 0x6F9C7C, 0xFFD24A, 0xFF6B5E, 0xFFA64D, 0x9BE38A, 0xFFFFFF },
      { 2, 2, 3, 0, 1, 0, 0, 1, 3, 0, 0, 3, 4, 0, 1, 0, 6, 0, 0, 4, 3, 0, 3, 0, 3, 0, 1, 0, 0, 3 } }
};

/* The colours before the first theme, for "Reset". */
struct themebackup {
    ULONG palette[48];
    UBYTE pens[THEME_PENS];
    long buttons;
    UBYTE pairs[1]; /* fpen, bpen of every button, really 2 * buttons bytes */
};
static struct themebackup *backup;

/* Pointers to the colour settings in config, in the order of theme.pens[]. */
static void theme_fields(char **f)
{
    *f++ = (char *)&config->gadgettopcol;
    *f++ = (char *)&config->gadgetbotcol;
    *f++ = (char *)&config->statusfg;
    *f++ = (char *)&config->statusbg;
    *f++ = (char *)&config->filesfg;
    *f++ = (char *)&config->filesbg;
    *f++ = (char *)&config->filesselfg;
    *f++ = (char *)&config->filesselbg;
    *f++ = (char *)&config->dirsfg;
    *f++ = (char *)&config->dirsbg;
    *f++ = (char *)&config->dirsselfg;
    *f++ = (char *)&config->dirsselbg;
    *f++ = (char *)&config->clockfg;
    *f++ = (char *)&config->clockbg;
    *f++ = (char *)&config->requestfg;
    *f++ = (char *)&config->requestbg;
    *f++ = (char *)&config->disknamefg;
    *f++ = (char *)&config->disknamebg;
    *f++ = (char *)&config->disknameselfg;
    *f++ = (char *)&config->disknameselbg;
    *f++ = (char *)&config->slidercol;
    *f++ = (char *)&config->sliderbgcol;
    *f++ = (char *)&config->arrowfg;
    *f++ = (char *)&config->arrowbg;
    *f++ = (char *)&config->littlegadfg;
    *f++ = (char *)&config->littlegadbg;
    *f++ = (char *)&config->stringfgcol;
    *f++ = (char *)&config->stringbgcol;
    *f++ = (char *)&config->stringselfgcol;
    *f = (char *)&config->stringselbgcol;
}

/* Colours of button/drive number N (all banks, then the drives); 0 if there is no such button. */
static int button_pens(long n, UBYTE **fg, UBYTE **bg)
{
    struct dopusgadgetbanks *bank;

    for (bank = firstbank; bank; bank = bank->next) {
        if (n < GADCOUNT) {
            *fg = &bank->gadgets[n].fpen;
            *bg = &bank->gadgets[n].bpen;
            return (1);
        }
        n -= GADCOUNT;
    }
    if (n >= DRIVECOUNT) return (0);
    *fg = &config->drive[n].fpen;
    *bg = &config->drive[n].bpen;
    return (1);
}

/* Bring back the colours from before the first theme. Returns 0 if no theme was used. */
int theme_reset(void)
{
    char *f[THEME_PENS];
    UBYTE *fg, *bg;
    long n;

    if (!backup) return (0);
    theme_fields(f);
    for (n = 0; n < THEME_PENS; n++) *f[n] = backup->pens[n];
    for (n = 0; n < backup->buttons && button_pens(n, &fg, &bg); n++) {
        *fg = backup->pairs[n * 2];
        *bg = backup->pairs[n * 2 + 1];
    }
    CopyMem((char *)backup->palette, (char *)config->new_palette, sizeof(backup->palette));
    backup = NULL; /* the memory belongs to mainkey */
    return (1);
}

/* Use theme NUM: palette, interface colours and button colours. NUMCOLS = colours of the DOpus screen. */
void theme_apply(int num, int numcols)
{
    const struct theme *t = &themes[num];
    char *f[THEME_PENS];
    UBYTE *fg, *bg;
    long n, c;

    theme_fields(f);
    if (!backup) {
        for (n = 0; button_pens(n, &fg, &bg); n++);
        if ((backup = LAllocRemember(&mainkey, sizeof(struct themebackup) + n * 2, MEMF_CLEAR))) {
            backup->buttons = n;
            CopyMem((char *)config->new_palette, (char *)backup->palette, sizeof(backup->palette));
            for (n = 0; n < THEME_PENS; n++) backup->pens[n] = *f[n];
            for (n = 0; n < backup->buttons && button_pens(n, &fg, &bg); n++) {
                backup->pairs[n * 2] = *fg;
                backup->pairs[n * 2 + 1] = *bg;
            }
        }
    }
    for (n = 0; n < 8; n++)
        for (c = 0; c < 3; c++) config->new_palette[n * 3 + c] = ((t->rgb[n] >> (16 - c * 8)) & 0xff) * 0x01010101;
    for (n = 0; n < THEME_PENS; n++) *f[n] = (t->pens[n] < numcols) ? t->pens[n] : 3;
    /* Buttons: the former background colour becomes the text colour on the dark background, so that groups of
       buttons stay recognizable. */
    for (n = 0; button_pens(n, &fg, &bg); n++) {
        if (*fg == *bg) /* empty button (or a text that is meant to be invisible) */
            *fg = 0;
        else if (*bg >= 3)
            *fg = (*bg < 8) ? *bg : 3;
        else if (*bg || !*fg || *fg >= 8)
            *fg = 1;
        if (*fg >= numcols) *fg = 3;
        *bg = 0;
    }
}

/*
 * Another palette preset was chosen: if the configuration uses a theme, go back to the colours before it. If those are
 * not known (the theme was saved earlier), use the standard interface colours and turn the button colours round again.
 * Returns 1 if anything was changed.
 */
int theme_leave(void)
{
    static const UBYTE standard[THEME_PENS] = { 2, 1, 1, 0, 1, 0, 2, 1, 3, 0, 2, 3, 1, 0, 1,
                                                0, 1, 0, 2, 7, 1, 0, 1, 0, 1, 0, 1, 0, 1, 4 };
    char *f[THEME_PENS];
    UBYTE *fg, *bg;
    long n, t;

    if (theme_reset()) return (1);
    theme_fields(f);
    for (t = 0; t < THEME_COUNT; t++) {
        for (n = 0; n < THEME_PENS && *f[n] == themes[t].pens[n]; n++);
        if (n == THEME_PENS) break;
    }
    if (t == THEME_COUNT) return (0);
    for (n = 0; n < THEME_PENS; n++) *f[n] = standard[n];
    for (n = 0; button_pens(n, &fg, &bg); n++)
        if (*bg == 0 && *fg >= 3) {
            *bg = *fg;
            *fg = (*bg == 4 || *bg == 6) ? 1 : 2; /* orange and yellow are the light ones of the standard palette */
        }
    return (1);
}

/*
 * The Screen page's Cancel/Discard puts back struct Config (UNDO_MAIN), but the button colours are kept elsewhere:
 * theme_page(0) remembers them when the page opens, theme_page(1) brings them back and returns 1 if the title bar
 * needs another text colour, that is, if the screen has to be opened again.
 */
int theme_page(int cancel)
{
    static UBYTE *pairs;
    static long size, count;
    static struct themebackup *oldbackup;
    UBYTE *fg, *bg;
    long n;

    if (cancel) {
        for (n = 0; n < count && button_pens(n, &fg, &bg); n++) {
            *fg = pairs[n * 2];
            *bg = pairs[n * 2 + 1];
        }
        backup = oldbackup;
        n = drawinfo[FILLTEXTPEN];
        theme_fit_title();
        return (n != drawinfo[FILLTEXTPEN]);
    }
    for (count = 0; button_pens(count, &fg, &bg); count++);
    if (count > size) {
        size = 0;
        if ((pairs = LAllocRemember(&mainkey, count * 2, MEMF_ANY))) size = count;
    }
    if (count > size) count = 0;
    for (n = 0; n < count && button_pens(n, &fg, &bg); n++) {
        pairs[n * 2] = *fg;
        pairs[n * 2 + 1] = *bg;
    }
    oldbackup = backup;
    return (0);
}

/* Title bar text of ConfigOpus's own screen: dark on the bright bar of a dark theme, as in DirectoryOpus. */
void theme_fit_title(void)
{
    ULONG *c = config->new_palette;
    long l[4], a;

    for (a = 0; a < 4; a++, c += 3)
        l[a] = (299 * (long)(c[0] >> 24) + 587 * (long)(c[1] >> 24) + 114 * (long)(c[2] >> 24)) / 1000;
    drawinfo[FILLTEXTPEN] = (l[1] > l[0] && abs(l[0] - l[3]) > abs(l[1] - l[3])) ? 0 : 1;
}
