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
 * main21.c - drawing the buttons (button bank, drive buttons) and building the menus
 *
 * Every visible button is an Intuition gadget (main_gadgets[], one per button), but DOpus draws the buttons'
 * contents itself (text, colours, 3D border) and also hit-tests positions on its own (gadgetfrompos()), e.g. for
 * files dropped on a button. Each button can have two functions (left and right mouse button); a button with a
 * right-button function shows a folded corner ("dog-ear", drawgadgetcorner()).
 */

#include "dopus.h"

/* Draw the drive buttons (the left column of the button bank: DF0:, DH0:...) for the current drive offset. */
void fixdrivegadgets()
{
    int i, b, l, len, ty;

    if (!scrdata_drive_width || !scr_gadget_rows) return;
    SetFont(main_rp, scr_font[FONT_GADGETS]);

    ty = scrdata_gadget_ypos + scr_font[FONT_GADGETS]->tf_Baseline +
         ((scrdata_gadget_height - 2 - scr_font[FONT_GADGETS]->tf_YSize) / 2);

    for (i = 0; i < scr_gadget_rows; i++) {
        b = i + data_drive_offset;
        SetAPen(main_rp, screen_pens[config->drive[b].bpen].pen);
        rectfill(main_rp, scrdata_gadget_offset + 2, (i * scrdata_gadget_height) + scrdata_gadget_ypos,
                 scrdata_drive_width - 4, scrdata_gadget_height - 2);
        SetAPen(main_rp, screen_pens[config->drive[b].fpen].pen);
        SetBPen(main_rp, screen_pens[config->drive[b].bpen].pen);
        if (config->drive[b].name && config->drive[b].name[0]) {
            len = 0;
            l = buttontext(main_rp, config->drive[b].name, &len, scrdata_drive_width - 4);
            Move(main_rp, scrdata_gadget_offset + ((scrdata_drive_width - l) / 2), (i * scrdata_gadget_height) + ty);
            Text(main_rp, config->drive[b].name, len);
        }
        drive_gadgets[i].Flags = isvaliddrive(b) ? ((drive_unsel_border) ? GFLG_GADGHIMAGE : GFLG_GADGHCOMP)
                                                 : GFLG_GADGHNONE;
    }
    SetFont(main_rp, scr_font[FONT_GENERAL]);
}

/* Show the next group of drive buttons (they scroll in groups of the visible rows). */
void nextdrives()
{
    int old, a, b;

    if (scrdata_drive_width && scr_gadget_rows) {
        old = data_drive_offset;
        FOREVER
        {
            if (data_drive_offset % scr_gadget_rows)
                data_drive_offset += scr_gadget_rows - (data_drive_offset % scr_gadget_rows);
            else
                data_drive_offset += scr_gadget_rows;
            if (data_drive_offset >= USEDRIVECOUNT || data_drive_offset < 0) data_drive_offset = 0;
            a = data_drive_offset + scr_gadget_rows;
            for (b = data_drive_offset; b < a; b++)
                if (config->drive[b].name[0] &&
                    ((config->drive[b].function && config->drive[b].function[0]) || config->drive[b].which & FLAG_HEADING))
                    break;
            if (b < a || data_drive_offset == old) break;
        }
        if (config->generalscreenflags & SCR_GENERAL_GADSLIDERS) {
            FixSliderPot(Window, &drive_propgad, data_drive_offset, USEDRIVECOUNT, scr_gadget_rows, !status_iconified);
        }
        if (!status_iconified) fixdrivegadgets();
    }
}

/* Has the user switched off the arrow SCRGAD (SCRGAD_MOVELEFT1...SCRGAD_BUFFERRIGHT2)? */
int arrow_hidden(int gad)
{
    if (gad <= SCRGAD_MOVERIGHT2) return (!HBARS_ON || config->arrowpos[1] == ARROWS_HIDDEN);
    return (gad >= SCRGAD_BUFFERLEFT1 && config->arrowpos[2] == ARROWS_HIDDEN);
}

/* Add DOpus's own gadgets to the main window (path string gadgets, sliders, arrows, tiny buttons). */
void setupgadgets()
{
    int a, num = (config->generalscreenflags & SCR_GENERAL_TINYGADS) ? 12 : 6;
    struct Gadget *last = &screen_gadgets[(num == 12) ? SCRGAD_TINYQUIT : SCRGAD_TINYAREXX];

    AddGList(Window, &path_strgadget[0], -1, 2, NULL);
    if (!scrollers_on()) { /* those of ReAction have their own arrows */
        for (a = SCRGAD_MOVELEFT1; a <= SCRGAD_BUFFERRIGHT2; a++) {
            screen_gadgets[a].NextGadget = (a < SCRGAD_BUFFERRIGHT2) ? &screen_gadgets[a + 1] : NULL;
            if (arrow_hidden(a)) continue;
            last->NextGadget = &screen_gadgets[a];
            last = &screen_gadgets[a];
            num++;
        }
        AddGList(Window, &vert_propgad[0], -1, 2, NULL);
        if (HBARS_ON) AddGList(Window, &horiz_propgad[0], -1, 2, NULL);
    }
    last->NextGadget = NULL;
    AddGList(Window, screen_gadgets, -1, num, NULL);
    if (status_publicscreen) AddGList(Window, size_gadgets, -1, 2, NULL);
    RefreshGList(&path_strgadget[0], Window, NULL, 2);
    scrollers_add();
    for (a = 0; a < 2 && !scrollers_on(); a++) {
        ShowSlider(Window, &vert_propgad[a]);
        if (HBARS_ON) ShowSlider(Window, &horiz_propgad[a]);
    }
    if (config->generalscreenflags & SCR_GENERAL_GADSLIDERS && scr_gadget_rows) {
        if (scrdata_drive_width > 0) {
            AddGadgets(Window, &drive_propgad, NULL, 1, screen_pens[config->gadgettopcol].pen,
                       screen_pens[config->gadgetbotcol].pen, 1);
        }
        if (scr_gadget_bank_count > 1) {
            AddGadgets(Window, &gadget_propgad, NULL, 1, screen_pens[config->gadgettopcol].pen,
                       screen_pens[config->gadgetbotcol].pen, 1);
        }
    }
}

/*
 * Left edge of column COL of the button bank (7 = the right edge of the bank) and its width: scrdata_gadget_width, or one
 * pixel more, so that the seven columns fill the whole width.
 */
int gadget_x(int col)
{
    return (scrdata_gadget_xpos + col * scrdata_gadget_width + col * scrdata_gadget_extra / 7);
}

int gadget_w(int col)
{
    return (gadget_x(col + 1) - gadget_x(col));
}

/* The borders of a button that is W pixels wide; RMB = with a dog-ear. */
void gadget_borders(int w, int rmb, struct Border **sel, struct Border **unsel)
{
    if (w > scrdata_gadget_width) {
        *sel = gadget_wide_border[rmb ? 2 : 0];
        *unsel = gadget_wide_border[rmb ? 3 : 1];
    }
    else {
        *sel = rmb ? gadget_dog_sel_border : gadget_sel_border;
        *unsel = rmb ? gadget_dog_unsel_border : gadget_unsel_border;
    }
}

/* Create the 3D border structures for all buttons (normal and pressed look) in one go. */
void allocate_borders()
{
    int a, b;

    LFreeRemember(&border_key);

    CreateGadgetBorders(&border_key, scrdata_gadget_width, scrdata_gadget_height, &gadget_sel_border,
                        &gadget_unsel_border, 0, screen_pens[config->gadgettopcol].pen,
                        screen_pens[config->gadgetbotcol].pen);

    for (a = 0; a < 4; a += 2) {
        gadget_wide_border[a] = gadget_wide_border[a + 1] = NULL;
        if (!scrdata_gadget_extra || (a && !(config->generalscreenflags & SCR_GENERAL_INDICATERMB))) continue;
        CreateGadgetBorders(&border_key, scrdata_gadget_width + 1, scrdata_gadget_height, &gadget_wide_border[a],
                            &gadget_wide_border[a + 1], a / 2, screen_pens[config->gadgettopcol].pen,
                            screen_pens[config->gadgetbotcol].pen);
    }

    if (config->generalscreenflags & SCR_GENERAL_INDICATERMB)
        CreateGadgetBorders(&border_key, scrdata_gadget_width, scrdata_gadget_height, &gadget_dog_sel_border,
                            &gadget_dog_unsel_border, 1, screen_pens[config->gadgettopcol].pen,
                            screen_pens[config->gadgetbotcol].pen);

    if (scrdata_drive_width && scr_gadget_rows) {
        CreateGadgetBorders(&border_key, scrdata_drive_width, scrdata_gadget_height, &drive_sel_border,
                            &drive_unsel_border, 0, screen_pens[config->gadgettopcol].pen,
                            screen_pens[config->gadgetbotcol].pen);

        if ((drive_bank_sel_border = LAllocRemember(&border_key, sizeof(struct Border) * 2 * scr_gadget_rows, 0)) &&
            (drive_bank_unsel_border = LAllocRemember(&border_key, sizeof(struct Border) * 2 * scr_gadget_rows, 0))) {
            for (a = 0; a < scr_gadget_rows; a++) {
                b = a * 2;
                CopyMem((char *)drive_sel_border, (char *)&drive_bank_sel_border[b], sizeof(struct Border) * 2);
                CopyMem((char *)drive_unsel_border, (char *)&drive_bank_unsel_border[b], sizeof(struct Border) * 2);
                drive_bank_sel_border[b].NextBorder = &drive_bank_sel_border[b + 1];
                drive_bank_sel_border[b + 1].NextBorder =
                    (a < scr_gadget_rows - 1) ? &drive_bank_sel_border[b + 2] : NULL;
                drive_bank_unsel_border[b].NextBorder = &drive_bank_unsel_border[b + 1];
                drive_bank_unsel_border[b + 1].NextBorder =
                    (a < scr_gadget_rows - 1) ? &drive_bank_unsel_border[b + 2] : NULL;
                drive_bank_sel_border[b].TopEdge = a * scrdata_gadget_height;
                drive_bank_sel_border[b + 1].TopEdge = a * scrdata_gadget_height;
                drive_bank_unsel_border[b].TopEdge = a * scrdata_gadget_height;
                drive_bank_unsel_border[b + 1].TopEdge = a * scrdata_gadget_height;
            }
        }
    }
    else {
        drive_sel_border = NULL;
        drive_unsel_border = NULL;
        drive_bank_sel_border = NULL;
        drive_bank_unsel_border = NULL;
    }

    AddGadgetBorders(&border_key, &screen_gadgets[SCRGAD_TINYBUFFERLIST], 2, screen_pens[config->gadgettopcol].pen,
                     screen_pens[config->gadgetbotcol].pen);

    AddGadgetBorders(&border_key, &screen_gadgets[SCRGAD_TINYSELECT], 2, screen_pens[config->gadgettopcol].pen,
                     screen_pens[config->gadgetbotcol].pen);

    if (config->generalscreenflags & SCR_GENERAL_TINYGADS)
        AddGadgetBorders(&border_key, &screen_gadgets[SCRGAD_TINYHELP], 6, screen_pens[config->gadgettopcol].pen,
                         screen_pens[config->gadgetbotcol].pen);

    AddGadgetBorders(&border_key, &screen_gadgets[SCRGAD_MOVELEFT1], 4, screen_pens[config->gadgettopcol].pen,
                     screen_pens[config->gadgetbotcol].pen);

    AddGadgetBorders(&border_key, &screen_gadgets[SCRGAD_MOVEUP1], 4, screen_pens[config->gadgettopcol].pen,
                     screen_pens[config->gadgetbotcol].pen);

    AddGadgetBorders(&border_key, &screen_gadgets[SCRGAD_BUFFERLEFT1], 4, screen_pens[config->gadgettopcol].pen,
                     screen_pens[config->gadgetbotcol].pen);
}

/* Draw the button bank. ADDGADS: 1 = also (re)create the gadgets; BANKOFFSET = which bank to show. */
void drawgadgets(addgads, bankoffset)
int addgads, bankoffset;
{
    int x, y, yoff, a, b, len, l, ty, num, uspos, x1, y1;
    char buf[256];

    if (addgads) allocate_borders();

    if (!scr_gadget_rows) return;
    if (status_iconified > 0)
        yoff = Window->BorderTop + 1;
    else {
        yoff = scrdata_gadget_ypos;
        SetFont(main_rp, scr_font[FONT_GADGETS]);
    }

    if (addgads != -1) {
        if (scrdata_drive_width) {
            for (y = 0; y < scr_gadget_rows; y++)
                do3dbox(main_rp, scrdata_gadget_offset + 2, (y * scrdata_gadget_height) + yoff, scrdata_drive_width - 4,
                        scrdata_gadget_height - 2);
        }

        for (x = 0; x < 7; x++) {
            for (y = 0; y < scr_gadget_rows; y++) {
                do3dbox(main_rp, gadget_x(x) + 2, (y * scrdata_gadget_height) + yoff, gadget_w(x) - 4,
                        scrdata_gadget_height - 2);
            }
        }
    }

    if (status_iconified > 0)
        ty = Window->BorderTop + main_rp->Font->tf_Baseline + 1;
    else
        ty = yoff + scr_font[FONT_GADGETS]->tf_Baseline +
             ((scrdata_gadget_height - 2 - scr_font[FONT_GADGETS]->tf_YSize) / 2);

    num = 0;
    if (addgads != -1) {
        for (y = 0; y < scr_gadget_rows; y++) {
            a = ((data_gadgetrow_offset + y) * 7) + bankoffset;
            for (x = 0; x < 7; x++, a++) {
                main_gadgets[num].Flags = GFLG_GADGHNONE;
                if (dopus_curgadbank) {
                    SetAPen(main_rp, screen_pens[dopus_curgadbank->gadgets[a].bpen].pen);
                    rectfill(main_rp, (x1 = gadget_x(x) + 2), (y1 = ((y * scrdata_gadget_height) + yoff)),
                             gadget_w(x) - 4, scrdata_gadget_height - 2);
                    if (dopus_curgadbank->gadgets[a].name && dopus_curgadbank->gadgets[a].name[0]) {
                        SetAPen(main_rp, screen_pens[dopus_curgadbank->gadgets[a].fpen].pen);
                        SetBPen(main_rp, screen_pens[dopus_curgadbank->gadgets[a].bpen].pen);
                        len = makeusstring(dopus_curgadbank->gadgets[a].name, buf, &uspos);
                        l = buttontext(main_rp, buf, &len, gadget_w(x) - 4);
                        buf[len] = 0;
                        UScoreText(main_rp, buf, gadget_x(x) + ((gadget_w(x) - l) / 2), (y * scrdata_gadget_height) + ty,
                                   uspos);
                    }
                    main_gadgets[num].Activation &= ~GACT_BOOLEXTEND;
                    main_gadgets[num].SpecialInfo = NULL;
                    if (config->generalscreenflags & SCR_GENERAL_INDICATERMB && !bankoffset &&
                        isvalidrmb(a + (GADCOUNT / 2))) {
                        drawgadgetcorner(main_rp, x1, y1, gadget_w(x));
                        fix_gadget_highlight(&dopus_curgadbank->gadgets[a], &main_gadgets[num], 1);
                    }
                    else
                        fix_gadget_highlight(&dopus_curgadbank->gadgets[a], &main_gadgets[num], 0);
                }
                ++num;
            }
        }
    }

    if (addgads) {
        num = 0;
        for (y = 0; y < scr_gadget_rows; y++) {
            b = ((data_gadgetrow_offset + y) * 7) + bankoffset;
            for (x = 0; x < 7; x++, b++, num++) {
                main_gadgets[num].Activation |= GACT_RELVERIFY;
                main_gadgets[num].LeftEdge = gadget_x(x);
                main_gadgets[num].TopEdge = (y * scrdata_gadget_height) + scrdata_gadget_ypos - 1;
                main_gadgets[num].Width = gadget_w(x);
                main_gadgets[num].Height = scrdata_gadget_height;
                main_gadgets[num].GadgetType = GTYP_BOOLGADGET;
                main_gadgets[num].GadgetID = MAIN_GAD_BASE + b;
                main_gadgets[num].NextGadget = (b < 41) ? &main_gadgets[num + 1] : NULL;

                if (dopus_curgadbank) {
                    if (config->generalscreenflags & SCR_GENERAL_INDICATERMB && !bankoffset &&
                        isvalidrmb(b + (GADCOUNT / 2))) {
                        fix_gadget_highlight(&dopus_curgadbank->gadgets[b], &main_gadgets[num], 1);
                    }
                    else
                        fix_gadget_highlight(&dopus_curgadbank->gadgets[b], &main_gadgets[num], 0);
                }
                else
                    main_gadgets[num].Flags = GFLG_GADGHNONE;
            }
        }
        AddGList(Window, main_gadgets, -1, num, NULL);
        if (scrdata_drive_width) {
            for (y = 0; y < scr_gadget_rows; y++) {
                drive_gadgets[y].Flags = isvaliddrive(y + data_drive_offset)
                                             ? ((drive_unsel_border) ? GFLG_GADGHIMAGE : GFLG_GADGHCOMP)
                                             : GFLG_GADGHNONE;
                drive_gadgets[y].LeftEdge = scrdata_gadget_offset;
                drive_gadgets[y].Width = scrdata_drive_width;
                drive_gadgets[y].TopEdge = (y * scrdata_gadget_height) + scrdata_gadget_ypos - 1;
                drive_gadgets[y].Height = scrdata_gadget_height;
                drive_gadgets[y].Activation = GACT_RELVERIFY;
                drive_gadgets[y].GadgetType = GTYP_BOOLGADGET;
                drive_gadgets[y].GadgetRender = drive_unsel_border;
                drive_gadgets[y].SelectRender = drive_sel_border;
                drive_gadgets[y].GadgetID = 200 + y;
                drive_gadgets[y].NextGadget = (y < scr_gadget_rows - 1) ? &drive_gadgets[y + 1] : NULL;
            }
            AddGList(Window, drive_gadgets, -1, scr_gadget_rows, NULL);
        }
    }
    if (status_iconified < 1) SetFont(main_rp, scr_font[FONT_GENERAL]);
}

/*
 * Set the highlight look of button GAD: inverted, or the pressed-border look (RMB = for the right-button
 * function).
 */
void fix_gadget_highlight(func, gad, rmb)
struct newdopusfunction *func;
struct Gadget *gad;
int rmb;
{
    struct Border *selborder, *unselborder;

    gadget_borders(gad->Width, rmb, &selborder, &unselborder);

    gad->GadgetRender = NULL;
    gad->SelectRender = NULL;

    if (isvalidgad(func)) {
        if (unselborder) {
            gad->Flags = GFLG_GADGHIMAGE;
            gad->GadgetRender = unselborder;
            gad->SelectRender = selborder;
        }
        else
            gad->Flags = GFLG_GADGHCOMP;
    }
    else
        gad->Flags = GFLG_GADGHNONE;
}

/* Prepare the menu structures (5 menus, 20 items each, from the configuration). */
void init_menus()
{
    int a;

    for (a = 0; a < 5; a++) {
        menu_menus[a].MenuName = config->menutit[a];
        menu_menus[a].TopEdge = 0;
        menu_menus[a].Flags = MENUENABLED;
    }
    for (a = 0; a < MENUCOUNT; a++) {
        menu_intuitext[a * 2].DrawMode = JAM2;
        menu_intuitext[a * 2].ITextFont = &menu_attr;
        menu_intuitext[a * 2].IText = (UBYTE *)menu_spaceitemnames[a / 20];
        menu_intuitext[a * 2].NextText = &menu_intuitext[(a * 2) + 1];
        menu_intuitext[(a * 2) + 1].DrawMode = JAM2;
        menu_intuitext[(a * 2) + 1].ITextFont = &menu_attr;
        menu_intuitext[(a * 2) + 1].IText = (UBYTE *)&menu_itemnames[a * MAXMENULENGTH];
        menu_menuitem[a].Flags = ITEMTEXT | ITEMENABLED | HIGHCOMP;
        menu_menuitem[a].ItemFill = (APTR)&menu_intuitext[a * 2];
    }
}

/*
 * Calculate the menu layout: widths from the item texts and the menu font, separator bars, key shortcuts; then
 * attach the menus to the window (SetMenuStrip).
 */
void layout_menus()
{
    int a, b, c, d, e, w, f, x = 0, l, rn = 0, iwid[20], spacew, numspace, snum, barflag, t, top;
    struct Menu *firstmenu = NULL, *lastmenu = NULL;
    struct TextFont *title_font;
    struct DrawInfo *drinfo = NULL;
    struct Image *barimage;
    UBYTE fpen, bpen, menu_fpen, menu_bpen;
    char *name;
    int spacewidth;

    if (Window->MenuStrip) ClearMenuStrip(Window);
    LFreeRemember(&menu_key);

    title_font = Window->WScreen->RastPort.Font;
    if (/*system_version2>=OSVER_39 &&*/ !MainScreen) drinfo = GetScreenDrawInfo(Window->WScreen);

    spacew = gettextlength(scr_font[FONT_MENUS], " ", NULL, 0);

    if (drinfo) {
        menu_fpen = drinfo->dri_Pens[BARDETAILPEN];
        menu_bpen = drinfo->dri_Pens[BARBLOCKPEN];
    }
    else {
        menu_fpen = screen_pens[1].pen;
        menu_bpen = screen_pens[2].pen;
    }

    for (a = 0; a < MENUCOUNT; a++) {
        //        if (/*system_version2>=OSVER_39 &&*/
        //            Window->Flags&WFLG_NEWLOOKMENUS /*&&
        //            config->menu[a].fpen==0 && config->menu[a].bpen==1*/) {
        //            fpen=menu_fpen;
        //            bpen=menu_bpen;
        //        }
        //        else {
        fpen = screen_pens[config->menu[a].fpen].pen;
        bpen = screen_pens[config->menu[a].bpen].pen;

        menu_intuitext[a * 2].BackPen = (UBYTE)bpen;
        menu_intuitext[(a * 2) + 1].FrontPen = (UBYTE)fpen;
        menu_intuitext[(a * 2) + 1].BackPen = (UBYTE)bpen;
    }

    for (a = 0; a < 5; a++) {
        c = 0;
        d = a * 20;
        l = 0;

        menu_menus[a].Width = gettextlength(title_font, config->menutit[a], &l, 0) + title_font->tf_XSize;
        menu_menus[a].LeftEdge = x;

        for (b = 19; b >= 0; b--) {
            if (config->menu[d + b].name && config->menu[d + b].name[0]) {
                c = 1;
                break;
            }
        }

        if (c) {
            menu_real_number[rn++] = a;
            x += menu_menus[a].Width + (title_font->tf_XSize - 1);
            f = a * 20;
            w = menu_menus[a].Width;
            for (e = 0; e < 20; e++) {
                menu_menuitem[f].NextItem = NULL;
                if (config->menu[f].name)
                    iwid[e] = gettextlength(scr_font[FONT_MENUS], config->menu[f].name, NULL, 0);
                else
                    iwid[e] = 0;
                if (iwid[e] > w) w = iwid[e];
                ++f;
            }

            f = a * 20;

            numspace = w / spacew;
            CopyMem(str_space_string, menu_spaceitemnames[a], numspace);
            menu_spaceitemnames[a][numspace] = 0;
            snum = (numspace > 15) ? 15 : numspace;
            spacewidth = gettextlength(scr_font[FONT_MENUS], menu_spaceitemnames[a], NULL, 0);

            top = 0;
            barimage = NULL;

            for (e = 0; e < 20; e++) {
                menu_menuitem[f].TopEdge = top;
                menu_menuitem[f].Width = w;
                menu_menuitem[f].Height = scr_font[FONT_MENUS]->tf_YSize;

                menu_menuitem[f].Flags =
                    ITEMTEXT | ITEMENABLED | ((isvalidgad(&config->menu[f])) ? HIGHCOMP : HIGHNONE);

                menu_intuitext[f * 2].LeftEdge = (menu_menuitem[f].LeftEdge + w) - spacewidth;

                name = &menu_itemnames[f * MAXMENULENGTH];
                barflag = 0;
                if (config->menu[f].name && config->menu[f].name[0]) {
                    LStrnCpy(name, config->menu[f].name, MAXMENULENGTH - 1);
                    if (name[(t = (strlen(name) - 1))] == '~') {
                        barflag = 1;
                        name[t] = 0;
                    }
                }
                else {
                    CopyMem(str_space_string, name, snum);
                    name[snum] = 0;
                }
                top += scr_font[FONT_MENUS]->tf_YSize;
                if (barflag) {
                    top += 6;
                    menu_menuitem[f].MutualExclude = 1;
                    if (!barimage) barimage = get_bar_image(menu_fpen, menu_bpen, w - 1);
                }
                ++f;
            }
            menu_menus[a].Flags = MENUENABLED;
            menu_menus[a].FirstItem = &menu_menuitem[d];
            for (c = 0, t = d; c < b; c++, t++) get_bar_item(&menu_menuitem[t], &menu_menuitem[t + 1], barimage);
            menu_menuitem[t].MutualExclude = 1;
            get_bar_item(&menu_menuitem[t], NULL, NULL);
            if (firstmenu)
                lastmenu->NextMenu = &menu_menus[a];
            else
                firstmenu = &menu_menus[a];
            lastmenu = &menu_menus[a];
            lastmenu->NextMenu = NULL;
        }
    }
    if (firstmenu) {
        SetMenuStrip(Window, firstmenu);
    }
    if (drinfo) FreeScreenDrawInfo(Window->WScreen, drinfo);
}

/* The width in pixels of the widest of the NUM texts GADS in FONT. */
int maxgadwidth(font, gads, num)
struct TextFont *font;
char **gads;
int num;
{
    int a, mw = 0, w, len;

    for (a = 0; a < num; a++) {
        len = 0;
        if ((w = gettextlength(font, gads[a], &len, -1)) > mw) mw = w;
    }
    return (mw);
}

/*
 * Width of TEXT in FONT, cut so that it fits WIDTH pixels (LEN is updated to the number of characters that
 * fit).
 */
int gettextlength(font, text, len, width)
struct TextFont *font;
char *text;
int *len, width;
{
    struct RastPort testrast;

    InitRastPort(&testrast);
    if (font) SetFont(&testrast, font);
    return (dotextlength(&testrast, text, len, width));
}

/* The same as gettextlength() for a given RastPort. */
int dotextlength(r, text, len, width)
struct RastPort *r;
char *text;
int *len, width;
{
    int l, x = 0;
    struct TextExtent ext;

    if (!len || !(l = *len)) l = strlen(text);
    if (l) {
        if (/*system_version2 &&*/ width > 0) {
            l = TextFit(r, text, l, &ext, NULL, 1, width, r->Font->tf_YSize + 1);
            x = ext.te_Width;
        }
        else {
            while ((x = TextLength(r, text, l)) > width && width > 0) {
                if (!(--l)) break;
            }
        }
    }
    if (len) *len = l;
    return (x);
}

/*
 * dotextlength() for the text of a button: a text that does not fit completely is cut so that a blank stays free on both
 * sides; one that just fits is kept whole.
 */
int buttontext(r, text, len, width)
struct RastPort *r;
char *text;
int *len, width;
{
    int all, l, x;

    all = *len ? *len : strlen(text);
    *len = all;
    x = dotextlength(r, text, len, width);
    if ((l = *len) < all) {
        *len = all;
        x = dotextlength(r, text, len, width - 2 * TextLength(r, " ", 1));
        if (*len < 1) { /* (a very narrow button) */
            *len = l;
            x = dotextlength(r, text, len, width);
        }
    }
    return (x);
}

/* The user moved the drive buttons' slider: show the matching drive buttons. */
void doposdriveprop()
{
    int off, old;

    if (scr_gadget_rows) {
        ShowSlider(Window, &drive_propgad);
        old = data_drive_offset;
        off = GetSliderPos(&drive_propgad, USEDRIVECOUNT, scr_gadget_rows);
        if (old != off) {
            data_drive_offset = off;
            fixdrivegadgets();
        }
    }
}

/* The number of button banks in the configuration. */
int getgadbankcount(void)
{
    struct dopusgadgetbanks *bank = dopus_firstgadbank;
    int bankcount = 0;

    for (;; bankcount++) {
        if (!bank) break;
        bank = bank->next;
    }
    return bankcount;
}

/* The user moved the button bank slider: show the matching bank/rows. REF = redraw. */
void doposgadgetprop(ref)
int ref;
{
    if (scr_gadget_rows) {
        struct dopusgadgetbanks *oldbank = dopus_curgadbank;
        int a, bankcount = getgadbankcount(), bankstep, oldoff = data_gadgetrow_offset, num;

        ShowSlider(Window, &gadget_propgad);
        bankstep = 6 / scr_gadget_rows;
        data_gadgetrow_offset = GetSliderPos(&gadget_propgad, (bankcount * 6) / scr_gadget_rows, 1);
        a = data_gadgetrow_offset / bankstep;
        data_gadgetrow_offset %= bankstep;
        data_gadgetrow_offset *= scr_gadget_rows;
        dopus_curgadbank = dopus_firstgadbank;
        num = a;
        while ((num--) && dopus_curgadbank->next) dopus_curgadbank = dopus_curgadbank->next;
        if (dopus_curgadbank != oldbank || data_gadgetrow_offset != oldoff) drawgadgets(0, 0);
        if (ref) {
            FixSliderPot(Window, &gadget_propgad, (a * bankstep) + (data_gadgetrow_offset / scr_gadget_rows),
                         (bankcount * 6) / scr_gadget_rows, 1, 1);
        }
    }
}

/* Set the button bank slider to the current bank. */
void fixgadgetprop()
{
    struct dopusgadgetbanks *bank;
    int a, bankcount, num;

    if (scr_gadget_rows && ((status_iconified && status_flags & STATUS_ISINBUTTONS) ||
                            (scr_gadget_bank_count > 1 && config->generalscreenflags & SCR_GENERAL_GADSLIDERS))) {
        bank = dopus_firstgadbank;
        num = bankcount = 0;
        a = 1;
        while (bank) {
            if (bank == dopus_curgadbank)
                a = 0;
            else if (a)
                ++num;
            ++bankcount;
            bank = bank->next;
        }
        if (!a) {
            FixSliderPot(Window,
                         (status_iconified && status_flags & STATUS_ISINBUTTONS) ? &iconbutpropgad : &gadget_propgad,
                         (num * (6 / scr_gadget_rows)) + (data_gadgetrow_offset / scr_gadget_rows),
                         (bankcount * 6) / scr_gadget_rows, 1, 1);
        }
    }
}

/*
 * Remove the '_' that marks the keyboard shortcut letter from a button text; USPOS gets the position of that
 * letter (it is drawn underlined).
 */
int makeusstring(from, to, uspos)
char *from, *to;
int *uspos;
{
    int len, c;

    *uspos = -1;
    for (c = 0, len = 0;; c++) {
        if (!from[c])
            break;
        else if (from[c] == '_' && *uspos == -1)
            *uspos = len;
        else
            to[len++] = from[c];
    }
    to[len] = 0;
    return (len);
}

/* Draw the folded corner ("dog-ear") at the top right of a button (W pixels wide) that has a right-mouse-button function. */
void drawgadgetcorner(r, x1, y1, w)
struct RastPort *r;
int x1, y1, w;
{
    x1 += w - 2;
    drawcornerimage(r, x1, y1, screen_pens[0].pen, screen_pens[config->gadgetbotcol].pen,
                    screen_pens[config->gadgettopcol].pen);
}

/* Draw the dog-ear image itself: a small filled triangle in the background colour with a 3D edge. */
void drawcornerimage(r, x1, y1, bg, bc, tc)
struct RastPort *r;
int x1, y1, bg, bc, tc;
{
    SetAPen(r, bg);
    rectfill(r, x1 - 5, y1 - 1, 5, 4);
    SetDrMd(r, JAM1);
    SetAPen(r, bc);
    BltTemplate((char *)pageflip_data1, 0, 2, r, x1 - 6, y1 - 1, 6, 5);
    SetAPen(r, tc);
    BltTemplate((char *)pageflip_data2, 0, 2, r, x1 - 6, y1, 6, 3);
    SetDrMd(r, JAM2);
}

/*
 * Create the separator bar menu item that follows ITEM (a menu item is marked as "bar follows" in the
 * configuration).
 */
void get_bar_item(item, nextitem, image)
struct MenuItem *item, *nextitem;
struct Image *image;
{
    struct MenuItem *baritem;

    if (item->MutualExclude == 1 && (baritem = LAllocRemember(&menu_key, sizeof(struct MenuItem), MEMF_CLEAR))) {
        if (nextitem) {
            baritem->NextItem = nextitem;
            baritem->TopEdge = item->TopEdge + item->Height + 2;
            baritem->Width = item->Width;
            baritem->Height = 2;
            baritem->Flags = HIGHNONE;
            baritem->ItemFill = image;
        }
        else {
            baritem->TopEdge = item->TopEdge + item->Height;
            baritem->Width = item->Width + 1;
            baritem->Height = 0;
            baritem->Flags = HIGHNONE;
        }
        item->NextItem = baritem;
    }
    else
        item->NextItem = nextitem;
    item->MutualExclude = 0;
}

/* Create the image of a separator bar (a thin 3D line WIDTH pixels wide). */
struct Image *get_bar_image(fg, bg, width)
int fg, bg, width;
{
    struct Image *image;

    if (!(image = LAllocRemember(&menu_key, sizeof(struct Image), MEMF_CLEAR))) return (NULL);

    image->Width = width;
    image->Height = 2;
    image->PlaneOnOff = fg;
    return (image);
}
