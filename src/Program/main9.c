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

/* main9.c - "Byte" (sizes of directories and free space), colour pens, 3D boxes. */

#include "dopus.h"

#ifdef __SASC__
/*
 * Free space of the volume holding NAME (Info()): returns the free bytes, TOTAL gets the size, BLOCK the block
 * size.
 */
bigint bytes(name, total, block)
char *name;
bigint *total;
int *block;
#else
long long bytes(name, total, block)
char *name;
long long *total;
int *block;
#endif
{
    struct InfoData __aligned infodata;
    BPTR mylock, testlock;
#ifdef __SASC__
    bigint free, temp1, ret;

    free = i64_atoi("-1");
#else
    long long free = -1;
#endif

    if (!(mylock = Lock(name, ACCESS_READ))) {
#ifdef __SASC__
        *total = i64_atoi("0");
        *block = 0;
        ret = i64_atoi("0");

        return ret;
#else
        *total = 0;
        *block = 0;
        return (0);
#endif
    }
    Info(mylock, &infodata);
    if (ramdisk_lock) {
        testlock = DupLock(mylock);
        testlock = getrootlock(testlock);
        if (CompareLock(testlock, ramdisk_lock) == LOCK_SAME)
#ifdef __SASC__
            free = i64_uset(AvailMem(0));
#else
            free = AvailMem(0);
#endif
        UnLock(testlock);
#ifdef __SASC__
        temp1 = i64_atoi("-1");

        if (i64_cmp(free, temp1) == I64_GREATER) {
            bigint quot, rema;

            *total = free;

            temp1 = i64_set(infodata.id_BytesPerBlock);

            i64_udiv(free, temp1, &quot, &rema);

            *block = quot.lo;

            UnLock(mylock);

            return free;
        }
    }

    *total = i64_uumul(infodata.id_NumBlocks, infodata.id_BytesPerBlock);

    temp1 = i64_uumul(infodata.id_NumBlocksUsed, infodata.id_BytesPerBlock);

    free = i64_sub(*total, temp1);

#else
        if (free > -1) {
            *total = free;
            *block = free / infodata.id_BytesPerBlock;
            UnLock(mylock);
            return (free);
        }
    }
    *total = ((long long)infodata.id_BytesPerBlock) * infodata.id_NumBlocks;
    free = *total - (infodata.id_BytesPerBlock * ((long long)infodata.id_NumBlocksUsed));
#endif
    *block = infodata.id_NumBlocks - infodata.id_NumBlocksUsed;
    UnLock(mylock);
    return (free);
}

/* Brightness (0-255) of pen PEN of colour map CM. */
static int real_brightness(cm, pen)
struct ColorMap *cm;
int pen;
{
    ULONG c[3];

    GetRGB32(cm, pen, 1, c);
    return ((299 * (int)(c[0] >> 24) + 587 * (int)(c[1] >> 24) + 114 * (int)(c[2] >> 24)) / 1000);
}

/*
 * Pens for the #RRGGBB colours of the [colours] rules (keys.c): logical colours 16 and up. With free colours on the
 * screen (32 colours or more, graphics card) they are exact; otherwise the closest existing colour is taken. If that
 * cannot be read on the background of the file list, the file gets the normal text colour.
 */
static void get_rule_pens(cm)
struct ColorMap *cm;
{
    int a, pen;
    long rgb;
    ULONG r, g, b;

    for (a = 16; a < 16 + MAXCOLRULES; a++) {
        screen_pens[a].alloc = 0;
        screen_pens[a].pen = screen_pens[config->filesfg].pen;
        if ((rgb = kb_rule_rgb(a)) < 0) continue;
        r = ((rgb >> 16) & 0xff) * 0x01010101;
        g = ((rgb >> 8) & 0xff) * 0x01010101;
        b = (rgb & 0xff) * 0x01010101;
        if ((pen = ObtainBestPen(cm, r, g, b, OBP_Precision, PRECISION_IMAGE, TAG_END)) != -1)
            screen_pens[a].alloc = 1;
        else
            pen = FindColor(cm, r, g, b, -1);
        if (abs(real_brightness(cm, pen) - real_brightness(cm, screen_pens[config->filesbg].pen)) < 40) {
            if (screen_pens[a].alloc) ReleasePen(cm, pen);
            screen_pens[a].alloc = 0;
        }
        else
            screen_pens[a].pen = pen;
    }
}

/*
 * The colour of the grid in the file lists (columns.c): between their background and their text, near the background. If
 * the screen has nothing like it, the dark side of the buttons.
 */
static void get_grid_pen(cm)
struct ColorMap *cm;
{
    int a, bg = screen_pens[config->filesbg].pen, part = ((config->listgrid & LISTGRID_STYLE) == LISTGRID_LINES) ? 5 : 8;
    ULONG c[3], t[3];

    if (grid_alloc) ReleasePen(cm, grid_pen);
    grid_alloc = 0;
    grid_pen = screen_pens[config->gadgetbotcol].pen;
    if (!(config->listgrid & LISTGRID_STYLE)) return;
    GetRGB32(cm, bg, 1, c);
    GetRGB32(cm, screen_pens[config->filesfg].pen, 1, t);
    for (a = 0; a < 3; a++) c[a] = (((c[a] >> 24) * (16 - part) + (t[a] >> 24) * part) / 16) * 0x01010101;
    a = ObtainBestPen(cm, c[0], c[1], c[2], OBP_Precision, PRECISION_IMAGE, TAG_END);
    if (a == -1) return;
    GetRGB32(cm, a, 1, t);
    if (abs(real_brightness(cm, a) - real_brightness(cm, bg)) < 16 || abs((int)(t[0] >> 24) - (int)(c[0] >> 24)) > 48 ||
        abs((int)(t[1] >> 24) - (int)(c[1] >> 24)) > 48 || abs((int)(t[2] >> 24) - (int)(c[2] >> 24)) > 48) {
        ReleasePen(cm, a);
        return;
    }
    grid_pen = a;
    grid_alloc = 1;
}

static void free_stripe_pens(cm)
struct ColorMap *cm;
{
    int a;

    for (a = 0; a < 2; a++) {
        if (stripe_pens[a].alloc) ReleasePen(cm, stripe_pens[a].pen);
        stripe_pens[a].alloc = 0;
    }
}

/*
 * The darker background of every second row (LISTGRID_STRIPES), for files and for directories: a tenth darker than the
 * normal one, or lighter if that is nearly black. If the screen has no such colour, dots in the dark colour of the buttons
 * (or in the colour of the text) stand for it.
 */
static void get_stripe_pens(cm)
struct ColorMap *cm;
{
    int a, b, i, pen, bg, v, d;
    ULONG c[3], t[3];

    free_stripe_pens(cm);
    if (!(config->listgrid & LISTGRID_STRIPES)) return;
    for (i = 0; i < 2; i++) {
        bg = screen_pens[i ? config->dirsbg : config->filesbg].pen;
        if (i && config->dirsbg == config->filesbg) {
            stripe_pens[1] = stripe_pens[0];
            stripe_pens[1].alloc = 0;
            break;
        }
        b = real_brightness(cm, bg);
        GetRGB32(cm, bg, 1, c);
        for (a = 0; a < 3; a++) {
            v = c[a] >> 24;
            v += (b < 48) ? 32 : (v < 160) ? -16 : -v / 10;
            if (v < 0) v = 0;
            c[a] = v * 0x01010101;
        }
        pen = ObtainBestPen(cm, c[0], c[1], c[2], OBP_Precision, PRECISION_EXACT, TAG_END);
        if (pen != -1) {
            GetRGB32(cm, pen, 1, t);
            for (a = v = 0; a < 3; a++) {
                d = abs((int)(t[a] >> 24) - (int)(c[a] >> 24));
                if (d > v) v = d;
            }
            d = real_brightness(cm, pen) - b;
            if (b >= 48) d = -d;
            if (v <= 24 && d >= 6) {
                stripe_pens[i].pen = pen;
                stripe_pens[i].dots = 0;
                stripe_pens[i].alloc = 1;
                continue;
            }
            ReleasePen(cm, pen);
        }
        pen = screen_pens[config->gadgetbotcol].pen;
        if (real_brightness(cm, pen) > b - 32) pen = screen_pens[i ? config->dirsfg : config->filesfg].pen;
        stripe_pens[i].pen = pen;
        stripe_pens[i].dots = 1;
    }
}

/* The [colours] rules were read again: get their pens anew. */
void refresh_rule_pens()
{
    int a;
    struct ColorMap *cm;

    if (!Window) return;
    cm = Window->WScreen->ViewPort.ColorMap;
    for (a = 16; a < 16 + MAXCOLRULES; a++)
        if (screen_pens[a].alloc) ReleasePen(cm, screen_pens[a].pen);
    get_rule_pens(cm);
}

struct TagItem obtain_tags[] = { { OBP_Precision, PRECISION_EXACT }, { OBP_FailIfBad, TRUE }, { TAG_DONE, 0 } };

/*
 * Get real pens for DOpus's 16 logical colours (screen_pens[]). Each configured colour is requested with
 * ObtainBestPen() (on DOpus's own screen with tags asking for an exclusive, exact pen); if no pen can be had,
 * FindColor() picks the closest colour the screen already has. On a shared screen (Workbench) this keeps DOpus
 * from changing other programs' colours.
 */
void get_colour_table()
{
    int a, pen;
    int num;
    struct ColorMap *cm;

    for (a = 0; a < 16; a++) {
        screen_pens[a].red = config->new_palette[(a * 3)];
        screen_pens[a].green = config->new_palette[(a * 3) + 1];
        screen_pens[a].blue = config->new_palette[(a * 3) + 2];
        screen_pens[a].alloc = 0;
    }

    num = 1 << ((config->scrdepth > 4) ? 4 : config->scrdepth);
    cm = Window->WScreen->ViewPort.ColorMap;

    for (a = 0; a < num; a++) {
        pen = ObtainBestPenA(cm, screen_pens[a].red, screen_pens[a].green, screen_pens[a].blue,
                             (MainScreen) ? obtain_tags : NULL);
        if (pen == -1)
            screen_pens[a].pen = FindColor(cm, screen_pens[a].red, screen_pens[a].green, screen_pens[a].blue, -1);
        else {
            screen_pens[a].pen = pen;
            screen_pens[a].alloc = 1;
        }
    }
    get_rule_pens(cm);
    get_grid_pen(cm);
    get_stripe_pens(cm);
}

/* Give back the pens obtained by get_colour_table() (ReleasePen()). */
void free_colour_table()
{
    /*    if (system_version2>=OSVER_39)*/ {
        int a;
        struct ColorMap *cm;

        cm = Window->WScreen->ViewPort.ColorMap;

        for (a = 0; a < 16 + MAXCOLRULES; a++) {
            if (screen_pens[a].alloc) {
                ReleasePen(cm, screen_pens[a].pen);
                screen_pens[a].alloc = 0;
            }
        }
        if (grid_alloc) ReleasePen(cm, grid_pen);
        grid_alloc = 0;
        free_stripe_pens(cm);
    }
}

/* Set foreground pen, background pen and draw mode of a RastPort in one call (logical DOpus colours FG/BG). */
void SetDrawModes(r, fg, bg, mode)
struct RastPort *r;
UBYTE fg, bg, mode;
{
    SetABPenDrMd(r, screen_pens[fg].pen, screen_pens[bg].pen, mode);
}

/* Draw a 3D bevel (light top/left, dark bottom/right) around a rectangle with the configured colours. */
void do3dbox(r, x, y, w, h)
struct RastPort *r;
int x, y, w, h;
{
    Do3DBox(r, x, y, w, h, screen_pens[config->gadgettopcol].pen, screen_pens[config->gadgetbotcol].pen);
}
