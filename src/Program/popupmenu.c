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
 * popupmenu.c - the lister pop-up menu (sort order, display options), made with popupmenu.library
 *
 * popupmenu.library (third party) shows menus anywhere on the screen. The menu is built once with its macros
 * (PMMenu, PMCheckItem, PM_Exclude = mutually exclusive items...) in initlistermenu() and opened by
 * handlelistermenu() when the user clicks the lister's title bar with the right mouse button. Without the
 * library this menu does not exist.
 */

#include "dopus.h"
#define NO_INLINE_STDARG
#define _NO_PPCINLINE
#define NO_PPCINLINE_STDARG
#include <proto/pm.h>

enum SortBy {
    sbName = DISPLAY_NAME + 1,
    sbSize,
    sbProt,
    sbDate,
    sbComment,
    sbType,
    sbOwner,
    sbGroup,
    sbNetprot,
    sbExt,
    sbKMG = 100,
    sbUTF8 = 101,
    sbJUMP = 102,
    sbMix = 0x00010000,
    sbDirF = 0x00020000,
    sbFileF = 0x00030000,
    sbSortA = 0x01000000,
    sbSortD = 0x02000000,
    sbSortH = 0x03000000,
    sbReverse = 0x40000000 // So we can put in the same LONG, as a flag...
};

/* based on code by Henrik Isaksson */

#ifdef __MORPHOS__
ULONG MenuHandlerFunc(void);

struct EmulLibEntry GATE_MenuHandlerFunc = { TRAP_LIB, 0, (void (*)(void))MenuHandlerFunc };

/*
 * Hook called by popupmenu.library for each item the user picked (register arguments: hook a0, menu a2). It
 * collects the new sort order and flags in the variable the hook's h_Data points to.
 */
ULONG MenuHandlerFunc(void)
{
    struct Hook *hook = (struct Hook *)REG_A0;
    struct PopupMenu *pm = (struct PopupMenu *)REG_A2;
#else
__saveds ULONG MenuHandlerFunc(register struct Hook *hook __asm("a0"),
                               register struct PopupMenu *pm __asm("a2"),
                               register APTR msg __asm("a1"))
{
#endif
    ULONG id;
    BOOL on;

    PM_GetItemAttrs(pm, PM_ID, &id, PM_Checked, &on, TAG_END);
    if (id == sbReverse) {
        if (on) {
            *((ULONG *)hook->h_Data) |= sbReverse; // Set flag
        }
        else {
            *((ULONG *)hook->h_Data) &= ~sbReverse; // Clear flag
        }
    }
    else if (id >= sbName && id < sbKMG) {
        if (on) {
            *((ULONG *)hook->h_Data) &= 0xFFFF0000; // We don't need all bits so we
            *((ULONG *)hook->h_Data) |= id;         // preserve the high ones for flags.
        }
    }
    else if (((id >> 16) & 0xF) > 0) {
        if (on) {
            *((ULONG *)hook->h_Data) &= 0xFFF0FFFF;
            *((ULONG *)hook->h_Data) |= id;
        }
    }
    else if (((id >> 24) & 0xF) > 0) {
        if (on) {
            *((ULONG *)hook->h_Data) &= 0xF0FFFFFF;
            *((ULONG *)hook->h_Data) |= id;
        }
    }
    return 0;
}

/* end of code */

/*
 * Open the pop-up menu for lister A, then apply the chosen sort order / display options and re-sort or redraw.
 */
void handlelistermenu(int a)
{
    struct Hook MenuHandler;
    ULONG sortorder; // Holds the current sort order
    long r;
    BOOL changed = FALSE;
    char oldsort, newsort, sortbit;

    if (!sortmenu || !dopus_curwin[a]->firstentry || (ENTRYTYPE(dopus_curwin[a]->firstentry->type) == ENTRY_CUSTOM) ||
        (ENTRYTYPE(dopus_curwin[a]->firstentry->type) == ENTRY_DEVICE))
        return;

    sortbit = a ? SORT_RREVERSE : SORT_LREVERSE;
    oldsort = config->sortflags & sortbit;
#ifdef __MORPHOS__
    MenuHandler.h_Entry = (HOOKFUNC)&GATE_MenuHandlerFunc;
#else
    MenuHandler.h_Entry = (HOOKFUNC)MenuHandlerFunc;
#endif
    MenuHandler.h_Data = &sortorder;

    for (r = DISPLAY_NAME; r <= DISPLAY_LAST; r++)
        PM_SetItemAttrs(PM_FindItem(sortmenu, 1 + r), PM_Checked, config->sortmethod[a] == r, TAG_END);

    PM_SetItemAttrs(PM_FindItem(sortmenu, sbReverse), PM_Checked, oldsort, TAG_END);

    for (r = 0; r < 3; r++)
        PM_SetItemAttrs(PM_FindItem(sortmenu, (r + 1) * 0x00010000), PM_Checked, config->separatemethod[a] == r,
                        TAG_END);

    for (r = 0; r < 3; r++)
        PM_SetItemAttrs(PM_FindItem(sortmenu, (r + 1) * 0x01000000), PM_Checked, SORT_NAMEMODE(config->sortflags) == r,
                        TAG_END);

    PM_SetItemAttrs(PM_FindItem(sortmenu, sbKMG), PM_Checked, (config->listerdisplayflags[a] & SIZE_KMG) == SIZE_KMG,
                    TAG_END); // HUX
    PM_SetItemAttrs(PM_FindItem(sortmenu, sbUTF8), PM_Checked,
                    (config->listerdisplayflags[a] & LISTER_UTF8) == LISTER_UTF8, TAG_END);
    PM_SetItemAttrs(PM_FindItem(sortmenu, sbJUMP), PM_Checked,
                    (config->listerdisplayflags[a] & LISTER_JUMPFILES) == LISTER_JUMPFILES, TAG_END);

    sortorder = (config->sortmethod[a] + 1) + (oldsort ? sbReverse : 0) + (config->separatemethod[a] + 1) * 0x00010000 +
                (SORT_NAMEMODE(config->sortflags) + 1) * 0x01000000;

    PM_OpenPopupMenu(Window, PM_Menu, sortmenu, PM_MenuHandler, &MenuHandler, PM_ForceFont, scr_font[FONT_MENUS],
                     TAG_END);
    D(bug("sortorder=%lx\n", sortorder));
    r = (sortorder & 0xFFFF) - 1;
    if (config->sortmethod[a] != r) {
        config->sortmethod[a] = r;
        changed = TRUE;
    }
    r = ((sortorder >> 16) & 0xF) - 1;
    if (config->separatemethod[a] != r) {
        config->separatemethod[a] = r;
        changed = TRUE;
    }
    r = ((sortorder >> 24) & 0xF) - 1;
    if (SORT_NAMEMODE(config->sortflags) != r) {
        config->sortflags &= ~SORT_NAMEMASK;
        config->sortflags |= r << SORT_BITPOS;
        changed = TRUE;
    }
    r = (sortorder & sbReverse) ? ~0 : 0;
    newsort = r & sortbit;
    if (oldsort != newsort) {
        if (newsort)
            config->sortflags |= sortbit;
        else
            config->sortflags &= ~sortbit;
        changed = TRUE;
    }
    // HUX: begin
    r = PM_ItemChecked(sortmenu, sbKMG) ? SIZE_KMG : 0;
    if ((config->listerdisplayflags[a] & SIZE_KMG) != r) {
        if (r & SIZE_KMG)
            config->listerdisplayflags[a] |= SIZE_KMG;
        else
            config->listerdisplayflags[a] &= ~SIZE_KMG;
        // HUX: end
        setsizedisplen(&dir_rp[a]);
        doselinfo(a);
        fixhlen(a);
        if (!changed) refreshwindow(a, 1);
    }
    r = PM_ItemChecked(sortmenu, sbJUMP) ? LISTER_JUMPFILES : 0;
    if ((config->listerdisplayflags[a] & LISTER_JUMPFILES) != r) {
        if (r)
            config->listerdisplayflags[a] |= LISTER_JUMPFILES;
        else
            config->listerdisplayflags[a] &= ~LISTER_JUMPFILES;
    }
    r = PM_ItemChecked(sortmenu, sbUTF8) ? LISTER_UTF8 : 0;
    if ((config->listerdisplayflags[a] & LISTER_UTF8) != r) {
        if (r)
            config->listerdisplayflags[a] |= LISTER_UTF8;
        else
            config->listerdisplayflags[a] &= ~LISTER_UTF8;
        fixhlen(a);
        refreshwindow(a, 1);
    }

    if (changed) {
        sortdir(dopus_curwin[a], a);
        refreshwindow(a, 0);
    }
}

/*
 * Build the pop-up menu (only if popupmenu.library is available). Owner/group items only with a multi-user
 * system. The sort columns, the directory mode and the name sort mode are sub-menus (4.21): as one flat list the
 * menu was about 250 pixels high and did not fit a 256-line screen. The items are still found by their IDs
 * (PM_FindItem / PM_ItemChecked search the sub-menus too), so handlelistermenu() did not change.
 */
void initlistermenu(void)
{
    if (PopupMenuBase) {
        BOOL userinfo = AccountsBase || muBase;
        struct PopupMenu *sortby, *dirs, *names;

        sortby = PM_MakeMenu(
            PMCheckItem(globstring[STR_FILE_NAME], sbName), PM_Exclude,
            PM_ExLst(sbSize, sbProt, sbDate, sbComment, sbType, sbOwner, sbGroup, sbNetprot, sbExt, 0), End,
            PMCheckItem(globstring[STR_FILE_EXTENSION], sbExt), PM_Exclude,
            PM_ExLst(sbName, sbSize, sbProt, sbDate, sbComment, sbType, sbOwner, sbGroup, sbNetprot, 0), End,
            PMCheckItem(globstring[STR_FILE_SIZE], sbSize), PM_Exclude,
            PM_ExLst(sbName, sbProt, sbDate, sbComment, sbType, sbOwner, sbGroup, sbNetprot, sbExt, 0), End,
            PMCheckItem(globstring[STR_PROTECTION_BITS], sbProt), PM_Exclude,
            PM_ExLst(sbName, sbSize, sbDate, sbComment, sbType, sbOwner, sbGroup, sbNetprot, sbExt, 0), End,
            PMCheckItem(globstring[STR_CREATION_DATE], sbDate), PM_Exclude,
            PM_ExLst(sbName, sbSize, sbProt, sbComment, sbType, sbOwner, sbGroup, sbNetprot, sbExt, 0), End,
            PMCheckItem(globstring[STR_FILE_COMMENT], sbComment), PM_Exclude,
            PM_ExLst(sbName, sbSize, sbProt, sbDate, sbType, sbOwner, sbGroup, sbNetprot, sbExt, 0), End,
            PMCheckItem(globstring[STR_FILE_TYPE], sbType), PM_Exclude,
            PM_ExLst(sbName, sbSize, sbProt, sbDate, sbComment, sbOwner, sbGroup, sbNetprot, sbExt, 0), End,
            PMCheckItem(globstring[STR_OWNER], sbOwner), PM_Exclude,
            PM_ExLst(sbName, sbSize, sbProt, sbDate, sbComment, sbType, sbGroup, sbNetprot, sbExt, 0), PM_Hidden,
            !userinfo, End,
            PMCheckItem(globstring[STR_GROUP], sbGroup), PM_Exclude,
            PM_ExLst(sbName, sbSize, sbProt, sbDate, sbComment, sbType, sbOwner, sbNetprot, sbExt, 0), PM_Hidden,
            !userinfo, End,
            PMCheckItem(globstring[STR_NET_PROTECTION_BITS], sbNetprot), PM_Exclude,
            PM_ExLst(sbName, sbSize, sbProt, sbDate, sbComment, sbType, sbOwner, sbGroup, sbExt, 0), PM_Hidden,
            !userinfo, End,
            TAG_DONE);

        dirs = PM_MakeMenu(
            PMCheckItem(globstring[STR_MIXDIRSFILES], sbMix), PM_Exclude, PM_ExLst(sbDirF, sbFileF, 0), End,
            PMCheckItem(globstring[STR_DIRSFIRST], sbDirF), PM_Exclude, PM_ExLst(sbMix, sbFileF, 0), End,
            PMCheckItem(globstring[STR_FILESFIRST], sbFileF), PM_Exclude, PM_ExLst(sbMix, sbDirF, 0), End,
            TAG_DONE);

        names = PM_MakeMenu(
            PMCheckItem(globstring[STR_SORTALPHA], sbSortA), PM_Exclude, PM_ExLst(sbSortD, sbSortH, 0), End,
            PMCheckItem(globstring[STR_SORTDEC], sbSortD), PM_Exclude, PM_ExLst(sbSortA, sbSortH, 0), End,
            PMCheckItem(globstring[STR_SORTHEX], sbSortH), PM_Exclude, PM_ExLst(sbSortA, sbSortD, 0), End,
            TAG_DONE);

        sortmenu = PMMenu(globstring[STR_LISTER_MENU]),
            PMItem(globstring[STR_SORTBY]), PM_Sub, sortby, End,
            PMCheckItem(globstring[STR_REVERSE_ORDER], sbReverse), End,
            PMItem(globstring[STR_DIRS_MENU]), PM_Sub, dirs, End,
            PMItem(globstring[STR_NAMESORT_MENU]), PM_Sub, names, End,
            PMBar, End,
            PMCheckItem(globstring[STR_SIZE_AS_KMG], sbKMG), End,
            PMCheckItem(globstring[STR_UTF8_NAMES], sbUTF8), End,
            PMCheckItem(globstring[STR_JUMP_FILES_ONLY], sbJUMP), End,
            End;
    }
}
