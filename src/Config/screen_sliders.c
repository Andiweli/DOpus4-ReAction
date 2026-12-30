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
 * screen_sliders.c - the slider placement previews (scroll bar on the left or right of each lister): a sub-page
 * of its own in the classic layout, part of the Arrows page in the menu layout.
 */

#include "config.h"

/* Where the two slider previews are: classic = the Sliders page (167 x 124 boxes), menu layout = right of the arrow radio buttons
   (124 x 58 boxes, cycle gadget above each).  W = box width; the whole preview is W+20 wide (16 px bar + 4 px gap). */
static void slider_preview_pos(num, x, y, h, w)
int num, *x, *y, *h, *w;
{
    if (sys_merged) {
        *x = 322 + (num * 156);
        *y = 116;
        *h = 58;
        *w = 124;
    }
    else {
        *x = 182 + (num * 191);
        *y = 32;
        *h = 124;
        *w = 167;
    }
}

void redraw_slider_setup(num)
int num;
{
    int x, y, h, w;

    slider_preview_pos(num, &x, &y, &h, &w);
    show_slider_setup_box(x, y, num, h, w);
}

/* the two cycle gadgets (slider on the right / left): centred above their preview boxes */
void place_slider_cycles()
{
    int a, x, y, h, w;

    for (a = 0; a < 2; a++) {
        slider_preview_pos(a, &x, &y, &h, &w);
        screen_sliders_gadgets[a].LeftEdge =
            sys_merged ? (x_off + x + (w + 20 - 97) / 2) : (a ? 420 : 229); /* classic: the original fixed places */
        screen_sliders_gadgets[a].TopEdge = sys_merged ? (y_off + y - 18) : 11;
    }
}

/* Classic-size preview (kept for the old callers). */
void show_slider_setup(x, y, num)
int x, y, num;
{
    show_slider_setup_box(x, y, num, 124, 167);
}

/* Preview of height H with the classic width. */
void show_slider_setup_sized(x, y, num, h)
int x, y, num, h;
{
    show_slider_setup_box(x, y, num, h, 167);
}

/* H = height, W = width of the preview box: 124 x 167 = classic, smaller = compact (menu layout) */
void show_slider_setup_box(x, y, num, h, w)
int x, y, num, h, w;
{
    int pos, sx, bx, barh, a1y, a2y, ah;

    x += x_off;
    y += y_off;

    if (h >= 100) {
        barh = 94;
        ah = 13;
        a1y = y + 96;
        a2y = y + 111;
    } /* the original proportions */
    else {
        barh = h - 24;
        ah = 10;
        a1y = y + h - 22;
        a2y = y + h - 11;
    }

    if (config->slider_pos & (1 << num)) {
        pos = 1;
        bx = x;
        sx = x + w + 4;
    }
    else {
        pos = 0;
        bx = x + 20;
        sx = x;
    }

    SetAPen(rp, screen_pens[0].pen); /* clear the old picture (box and bar swap sides) */
    RectFill(rp, x - 2, y - 1, x + w + 21, y + h);

    SetAPen(rp, screen_pens[1].pen);
    SetBPen(rp, screen_pens[0].pen);

    DoCycleGadget(&screen_sliders_gadgets[num], Window, left_right_cycle, pos);

    Do3DBox(rp, sx, y, 16, barh, screen_pens[config->gadgettopcol].pen, screen_pens[config->gadgetbotcol].pen);

    Do3DBox(rp, sx, a1y, 16, ah, screen_pens[config->gadgettopcol].pen, screen_pens[config->gadgetbotcol].pen);

    Do3DBox(rp, sx, a2y, 16, ah, screen_pens[config->gadgettopcol].pen, screen_pens[config->gadgetbotcol].pen);

    SetAPen(rp, screen_pens[config->sliderbgcol].pen);
    RectFill(rp, sx, y, sx + 15, y + barh - 1);

    SetAPen(rp, screen_pens[config->slidercol].pen);
    RectFill(rp, sx + 2, y + 1, sx + 13, y + barh - 2);

    DoArrow(rp, sx, a1y, 16, ah, screen_pens[config->arrowfg].pen, screen_pens[config->arrowbg].pen, 0);

    DoArrow(rp, sx, a2y, 16, ah, screen_pens[config->arrowfg].pen, screen_pens[config->arrowbg].pen, 1);

    Do3DBox(rp, bx, y, w, h, screen_pens[config->gadgettopcol].pen, screen_pens[config->gadgetbotcol].pen);

    SetAPen(rp, screen_pens[config->filesbg].pen);
    RectFill(rp, bx, y, bx + w - 1, y + h - 1);
}
