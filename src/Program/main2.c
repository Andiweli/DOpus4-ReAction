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
 * main2.c - reading a directory into a lister, and drawing the lister
 *
 * Data model: each lister (0 = left, 1 = right) shows a "struct DirectoryWindow" (a directory buffer, see
 * buffers.c) whose entries are a doubly linked list of "struct Directory" (one per file/drawer/device, fields
 * name, size, protection, date, comment, type, selected...). dopus_curwin[win] is the buffer a lister currently
 * shows.
 *
 * Reading (getdir): Lock the directory, Examine() it, then read the entries either with ExAll() (OS 3.1+, many
 * entries per call, faster on hard disks) or with ExNext() (one per call). Each entry is added in sorted order
 * by addfile() (main3.c). If the path is not a directory but an archive, xadmaster.library is tried
 * (archive.c).
 *
 * Drawing (displaydir / display_entry): the lister shows scrdata_dispwin_lines rows starting at entry number
 * "offset". When the offset changes by only a few lines, the existing rows are moved with the blitter
 * (ClipBlit) and only the new rows are drawn - much faster than redrawing everything. Each row is built as a
 * "display string" (builddisplaystring): the text of the visible columns (name, size, protection, date,
 * comment, type) mixed with embedded "TextCode" control codes for colours and positions, which drawentry()
 * interprets.
 *
 * Clipping: drawing is limited to the lister rectangle with a clip region
 * (NewRegion/OrRectRegion/InstallClipRegion on the window's layer), so long names cannot spill into the slider
 * next to it.
 *
 * Sliders: FixSliderBody/FixSliderPot (dopus.library) set the size and position of the proportional gadgets
 * from "total entries" and "visible lines"; GetSliderPos reads the position back after the user dragged it.
 */

#include "dopus.h"

#define max(a, b) ((a) > (b) ? (a) : (b))

#ifdef DISPTRACE
/* debug aid: one text line per event, appended to OUT:dopus_disp.log (file opened/closed each time) */
/*
 * Debug helper (only compiled with -DDISPTRACE, see build-bisect.sh): appends a line to OUT:dopus_disp.log.
 * Opening, seeking to the end, writing and closing for every line is slow but survives a crash - that was the
 * point.
 */
static void disptrace(const char *tag, const char *name, int a, int b, int c)
{
    BPTR fh = Open("OUT:dopus_disp.log", MODE_READWRITE);
    if (fh) {
        char line[200];
        sprintf(line, "%s name=\"%.60s\" len=%d a=%d b=%d c=%d\n", tag, name ? name : "(null)",
                name ? (int)strlen(name) : -1, a, b, c);
        Seek(fh, 0, OFFSET_END);
        Write(fh, line, strlen(line));
        Close(fh);
    }
}
#define DT(tag, name, a, b, c) disptrace(tag, name, a, b, c)
#else
#define DT(tag, name, a, b, c)
#endif
#include <proto/locale.h>

#define EXALL_NUM     2
#define EXALL_BUFSIZE ((sizeof(struct ExAllData) + 160) * EXALL_NUM)

/*
 * Free all entries of a directory buffer (and its archive data). WIN = the lister it is shown in, -1 if none.
 */
void freedir(dir, win)
struct DirectoryWindow *dir;
int win;
{
    struct Directory *free, *work;

    if (dir) {
        D(bug("freedir: %lx (directory: %s\tflags: %lx)\n", dir, dir->directory ? dir->directory : "<NULL>",
              dir->flags));
        if (dir->firstentry && dir->total > 0) {
            if (dir->firstentry) {
                free = dir->firstentry;
                while (free) {
                    if (free->next)
                        work = free->next;
                    else
                        work = NULL;
                    free->next = NULL;
                    free->last = NULL;

                    free_file_memory(free);
                    free = work;
                }
            }
        }
        dir->firstentry = dir->firstfile = dir->firstdir = dir->cursor = NULL;

        dir->offset = dir->total = dir->filesel = dir->dirsel = dir->dirtot = dir->filetot = dir->hoffset =
            dir->bytessel = dir->bytestot = dir->custhandler[0] = dir->realdevice[0] = dir->volumename[0] = 0;

        dir->oldoff = dir->oldhoff = -1;

        if ((!(dir->flags & DWF_ARCHIVE)) || (win == -1)) {
            dir->flags = 0;
            freearchive(dir);
        }
        if (Window && win > -1) {
            fixhorizprop(win);
            last_selected_entry = NULL;
        }
    }
}

/*
 * 4.22: while lister_hold[win] is set, the list and the sliders of lister WIN are not redrawn. The old contents stay
 * visible while a directory is read (getdir) and while position and selection are restored after a re-read
 * (rereadlister in buffers.c); then everything is drawn once. Before, the list was drawn empty, then full, then
 * full again, and after a re-read a fourth time at the old position.
 */
char lister_hold[2];

/* Reading takes longer than this many ticks (1/50 s): show the empty list after all, so that it does not look stuck. */
#define GETDIR_BLANK_TICKS 15

static long ticks_since(start)
struct DateStamp *start;
{
    struct DateStamp now;

    DateStamp(&now);
    return ((now.ds_Days - start->ds_Days) * 24 * 60 + now.ds_Minute - start->ds_Minute) * 60 * 50 + now.ds_Tick -
           start->ds_Tick;
}

/* Show lister WIN and its disk name bar empty while its directory is still being read into DIR; ends the hold. */
static void blank_lister(dir, win)
struct DirectoryWindow *dir;
int win;
{
    struct Directory *first = dir->firstentry;
    int total = dir->total;

    lister_hold[win] = 0;
    dir->firstentry = NULL; /* not the half-read list: it would also use up the remembered cursor position */
    dir->total = 0;
    refreshwindow(win, 1);
    dir->firstentry = first;
    dir->total = total;
    SetAPen(main_rp, screen_pens[(win == data_active_window) ? config->disknameselbg : config->disknamebg].pen);
    rectfill(main_rp, scrdata_diskname_xpos[win] + 2, scrdata_diskname_ypos, scrdata_diskname_width[win],
             scrdata_diskname_height - 2);
    SetAPen(main_rp, screen_pens[1].pen);
}

static int getdir_read(struct DirectoryWindow *, int, int);

/*
 * Read the directory dir->directory into the buffer DIR shown in lister WIN (see the file header). INCMESS = 1:
 * the read was caused by a change notification ("Reading changed directory"). Returns 1 on success, 0 on error
 * (the error is shown in the status bar). Draws the list, but not the disk name bar (the caller calls seename()).
 */
int getdir(dir, win, incmess)
struct DirectoryWindow *dir;
int win, incmess;
{
    char hold = lister_hold[win];
    int ret;

    lister_hold[win] = 1;
    ret = getdir_read(dir, win, incmess);
    lister_hold[win] = hold;
    if (Window) refreshwindow(win, 1);
    return (ret);
}

/* The reading itself, see getdir(). */
static int getdir_read(dir, win, incmess)
struct DirectoryWindow *dir;
int win, incmess;
{
    long long bigsz;
    struct FileInfoBlock __aligned fileinfo;
    int tot = 1, a, use_exall = 0, exall_entry, exall_continue, /*exall_bufsize,*/ subtype, exall_type = ED_OWNER;
    BPTR mylock;
    char buf[256];
    struct ExAllControl *exall_control;
    struct ExAllData *exall_buffer, *exall_current;
    struct MsgPort *deviceport;
    struct DateStamp started;

    DateStamp(&started);
    endnotify(win);
    notify_pending &= ~(1 << win); /* it is read now */
    D(bug("dir: %lx\tDWF_ARCHIVE flag: %ld\n", dir, dir->flags & DWF_ARCHIVE));
    freedir(dir, win);

    vert_propinfo[win].VertPot = 0;
    if (Window && !status_iconified) cursor_validate(win); /* the entries are gone: drop the cursor pointer */

    /*
     * No lock = the path does not exist as a file or directory. It may be a path INSIDE an archive (e.g.
     * "Work:foo.lha/docs"), so xadmaster is tried before reporting the error.
     */
    if (!(mylock = Lock(dir->directory, ACCESS_READ))) {
        if (LoadXADlib())
            if (readarchive(dir, win)) {
                unbusy();
                startnotify(win);
                return (1);
            }
        if (Window) doerror(-1);
        for (a = 0; a < 30; a++) {
            if (str_pathbuffer[win][a] == ':' || str_pathbuffer[win][a] == 0) break;
        }
        if (str_pathbuffer[win][a] == ':') LStrnCpy(dir->realdevice, str_pathbuffer[win], a + 1);
        return (0);
    }

    strcpy(buf, str_pathbuffer[win]);
    if (getroot(buf, NULL)) {
        strcpy(dir->volumename, buf);
        strcat(buf, ":");
        /*
         * DeviceProc() returns the message port of the file system process that handles this volume; from it
         * the device name (DH0:, DF0:...) is found for the disk name bar.
         */
        if ((deviceport = (struct MsgPort *)DeviceProc(buf))) get_device_task(mylock, dir->realdevice, deviceport);
    }

    if (config->dirflags & DIRFLAGS_EXPANDPATHS) {
        PathName(mylock, buf, 256);
        strcpy(str_pathbuffer[win], buf);
        checkdir(str_pathbuffer[win], Window ? &path_strgadget[win] : NULL);
        strcpy(dir->directory, str_pathbuffer[win]);
    }

    /*
     * Examine() fills the FileInfoBlock with information about the locked object itself. fib_DirEntryType > 0
     * means directory, < 0 means file. "fileinfo" is declared __aligned: DOS structures must start on a 4-byte
     * boundary.
     */
    Examine(mylock, &fileinfo);
    if (fileinfo.fib_DirEntryType < 0) {
        UnLock(mylock);
        if (LoadXADlib())
            if (readarchive(dir, win)) {
                unbusy();
                startnotify(win);
                return (1);
            }
        if (Window) doerror(ERROR_OBJECT_WRONG_TYPE);
        return (0);
    }
    dir->flags = 0;
    dir->firstentry = NULL;
    freearchive(dir);

    if (Window) {
        if (incmess)
            dostatustext(globstring[STR_READING_CHANGED_DIRECTORY]);
        else
            dostatustext(globstring[STR_READING_DIRECTORY]);
        busy();
    }
    copy_datestamp(&fileinfo.fib_Date, &dir->dirstamp);

    /*
     * ExAll() needs a control structure (AllocDosObject, never allocate it yourself) and a buffer; it returns
     * as many entries as fit in the buffer and is called again while it returns TRUE. ED_OWNER asks for
     * everything including the owner fields; file systems that do not support that fail with ERROR_BAD_NUMBER,
     * then ED_COMMENT is used.
     */
    if (config->dirflags & DIRFLAGS_EXALL && system_version2 >= OSVER_40) {
        if ((exall_control = AllocDosObject(DOS_EXALLCONTROL, NULL))) {
            if ((exall_buffer = (struct ExAllData *)AllocMem(EXALL_BUFSIZE, MEMF_CLEAR))) {
                use_exall = 1;
                exall_entry = 0;
                exall_continue = 1;
                exall_control->eac_Entries = 0;
                exall_control->eac_LastKey = 0;
                exall_control->eac_MatchString = NULL;
                exall_control->eac_MatchFunc = NULL;
                exall_current = NULL;
            }
            else {
                FreeDosObject(DOS_EXALLCONTROL, exall_control);
                exall_control = NULL;
            }
        }
    }

    FOREVER
    {
        if (use_exall) {
            if (exall_entry >= exall_control->eac_Entries || !exall_current) {
                if (!exall_continue) break;
                exall_continue = ExAll(mylock, exall_buffer, EXALL_BUFSIZE, exall_type, exall_control);
                if (!exall_continue) {
                    if (IoErr() == ERROR_BAD_NUMBER)
                        exall_continue =
                            ExAll(mylock, exall_buffer, EXALL_BUFSIZE, exall_type = ED_COMMENT, exall_control);
                }
                exall_entry = 0;
                exall_current = exall_buffer;
                continue;
            }
            if (exall_current
                    ->ed_Name) { /* the file system may return a name longer than the 108 byte FIB field: never overrun it */
                strncpy(fileinfo.fib_FileName, exall_current->ed_Name, sizeof(fileinfo.fib_FileName) - 1);
                fileinfo.fib_FileName[sizeof(fileinfo.fib_FileName) - 1] = 0;
            }
            else
                fileinfo.fib_FileName[0] = 0;

            fileinfo.fib_DirEntryType = exall_current->ed_Type;
            fileinfo.fib_Size = exall_current->ed_Size;
            fileinfo.fib_Protection = exall_current->ed_Prot;
            fileinfo.fib_Date.ds_Days = exall_current->ed_Days;
            fileinfo.fib_Date.ds_Minute = exall_current->ed_Mins;
            fileinfo.fib_Date.ds_Tick = exall_current->ed_Ticks;
            fileinfo.fib_OwnerUID = (exall_type == ED_OWNER) ? exall_current->ed_OwnerUID : 0;
            fileinfo.fib_OwnerGID = (exall_type == ED_OWNER) ? exall_current->ed_OwnerGID : 0;
            if (exall_current->ed_Comment)
            {
                strncpy(fileinfo.fib_Comment, exall_current->ed_Comment, sizeof(fileinfo.fib_Comment) - 1);
                fileinfo.fib_Comment[sizeof(fileinfo.fib_Comment) - 1] = 0;
            }
            else
                fileinfo.fib_Comment[0] = 0;
            ++exall_entry;
            exall_current = exall_current->ed_Next;
        }
        else {
            /*
             * Old method: ExNext() returns the next entry after the one in fileinfo; FALSE + IoErr() ==
             * ERROR_NO_MORE_ENTRIES at the end.
             */
            if (!(ExNext(mylock, &fileinfo))) break;
        }

        subtype = fileinfo.fib_DirEntryType;
        if (subtype == ST_SOFTLINK) {
            struct FileInfoBlock __aligned fib = fileinfo;
            struct DevProc *dp;
            BPTR ld, lf;
            char linkbuf[512];

            NameFromLock(mylock, linkbuf, 512);
            do {
                D(bug("SoftLink! path: %s/%s\n", linkbuf, fib.fib_FileName));
                ld = Lock(linkbuf, ACCESS_READ);
                if ((dp = GetDeviceProc(linkbuf, NULL))) {
                    if (ReadLink(dp->dvp_Port, ld, fib.fib_FileName, buf, 256)) {
                        AddPart(linkbuf, buf, 512);
                        D(bug("Resolved: %s\n", linkbuf));
                        if ((lf = Lock(linkbuf, ACCESS_READ))) {
                            if (Examine(lf, &fib)) {
                                switch (fib.fib_DirEntryType) {
                                    case ST_ROOT:
                                    case ST_USERDIR:
                                    case ST_LINKDIR: fileinfo.fib_DirEntryType = ENTRY_DIRECTORY; break;
                                    case ST_SOFTLINK:
                                        NameFromLock(lf, linkbuf, 512);
                                        *PathPart(linkbuf) = 0;
                                        break;
                                    default:
                                        fileinfo.fib_DirEntryType = ENTRY_FILE;
                                        break;
                                }
                            }
                            UnLock(lf);
                        }
                        else {
                            fileinfo.fib_DirEntryType = fib.fib_DirEntryType = ENTRY_FILE;
                            fileinfo.fib_Size = 0;
                        }
                    }
                    FreeDeviceProc(dp);
                    UnLock(ld);
                }
            } while (fib.fib_DirEntryType == ST_SOFTLINK);
        }
        if (status_haveaborted && Window) {
            myabort();
            dir->flags |= DWF_ABORTED;
            tot = -1;
            break;
        }
        { /* 32 bit size 0xFFFFFFFF = "4 GB or more": ask the file system for the real 64 bit size (bigsize.c) */
            bigsz = (long long)(ULONG)fileinfo.fib_Size;
            if (fileinfo.fib_DirEntryType <= 0 && fileinfo.fib_Size == (LONG)0xFFFFFFFF &&
                !(dir->flags & DWF_ARCHIVE)) {
                char bigpath[300];
                long long big;
                StrCombine(bigpath, dir->directory, fileinfo.fib_FileName, 300);
                if ((big = bigfilesize(bigpath)) >= 0) bigsz = big;
            }
        }
        if (!(addfile(
                dir, win, fileinfo.fib_FileName,
                (fileinfo.fib_DirEntryType > 0) ? -1 : bigsz, /* fib_Size is a signed LONG: 2 GB+ files were NEGATIVE */
                fileinfo.fib_DirEntryType, &fileinfo.fib_Date, fileinfo.fib_Comment, fileinfo.fib_Protection, subtype,
                FALSE, NULL, NULL, fileinfo.fib_OwnerUID, fileinfo.fib_OwnerGID))) {
            if (Window) doerror(-1);
            tot = 0;
            break;
        }
        if (lister_hold[win] && Window && !status_iconified && ticks_since(&started) > GETDIR_BLANK_TICKS)
            blank_lister(dir, win);
        /* Code deleted by Pavel Cizek, 28. 3. 2000:
 *   This code was disable to speed-up directory reading.
 *   Its deletion causes no proportional-gadget refresh during scanning of a directory.
 *   The final update of directory proportional gadget is done by call refreshwindow(win,1)
 *   below via the same function - fixprop(win).
*/
        else if (Window)
            if (config->dynamicflags & UPDATE_QUIETGETDIR) fixprop(win); //HUX
                                                                         /* * End of deleted code
 */
    }
    UnLock(mylock);

    if (Window) {
        unbusy();
        if (tot == 1) okay();
    }
    if (use_exall) {
        if (exall_control) FreeDosObject(DOS_EXALLCONTROL, exall_control);
        if (exall_buffer) FreeMem(exall_buffer, EXALL_BUFSIZE);
    }
    startnotify(win);
    return (1);
}

/* Set the size of lister WIN's vertical slider knob from the number of entries and visible lines. */
void fixprop(win)
int win;
{
    if (win > -1 && !status_iconified && !lister_hold[win]) {
        if (!scrollers_on())
            FixSliderBody(Window, &vert_propgad[win], dopus_curwin[win]->total, scrdata_dispwin_lines, 0);
        fixvertprop(win);
    }
}

/* Set the position of lister WIN's vertical slider from the current top entry (offset). */
void fixvertprop(win)
int win;
{
    if (win > -1 && !status_iconified) {
        if (scrollers_on())
            scrollers_set(win, dopus_curwin[win]->total, scrdata_dispwin_lines, dopus_curwin[win]->offset);
        else
            FixSliderPot(Window, &vert_propgad[win], dopus_curwin[win]->offset, dopus_curwin[win]->total,
                     scrdata_dispwin_lines, 2);
    }
}

/* Same as fixprop/fixvertprop for the horizontal slider (width of the longest line vs. visible width). */
void fixhorizprop(win)
int win;
{
    if (win > -1 && !status_iconified && !lister_hold[win]) {
        fixhlen(win);
        if (!HBARS_ON) return;
        if (scrollers_on())
            scrollers_set(win + 2, dopus_curwin[win]->hlen, scrdata_dispwin_nchars[win], dopus_curwin[win]->hoffset);
        else if (Window) {
            FixSliderBody(NULL, &horiz_propgad[win], dopus_curwin[win]->hlen, scrdata_dispwin_nchars[win], 0);
            FixSliderPot(Window, &horiz_propgad[win], dopus_curwin[win]->hoffset, dopus_curwin[win]->hlen,
                         scrdata_dispwin_nchars[win], 2);
        }
    }
}

/*
 * The user moved the vertical slider: read its position and redraw the lister from there. Returns 1 if it
 * moved.
 */
int doposprop(win)
int win;
{
    int i;

    if (win < 0 || status_iconified) return (0);
    if (scrollers_on())
        i = scrollers_top(win);
    else {
        if (!(status_flags & STATUS_NEWLOOK) && vert_propgad[win].MutualExclude) ShowSlider(Window, &vert_propgad[win]);
        i = GetSliderPos(&vert_propgad[win], dopus_curwin[win]->total, scrdata_dispwin_lines);
    }
    if (dopus_curwin[win]->offset == i) return (0);
    dopus_curwin[win]->offset = i;
    displaydir(win);
    return (1);
}

/* The user moved the horizontal slider: scroll the lister sideways. */
void doposhprop(win)
int win;
{
    int i;

    if (!status_iconified && win > -1 && HBARS_ON) {
        if (scrollers_on())
            i = scrollers_top(win + 2);
        else {
            if (!(status_flags & STATUS_NEWLOOK) && horiz_propgad[win].MutualExclude)
                ShowSlider(Window, &horiz_propgad[win]);
            i = GetSliderPos(&horiz_propgad[win], dopus_curwin[win]->hlen, scrdata_dispwin_nchars[win]);
        }
        if (dopus_curwin[win]->hoffset == i) return;
        dopus_curwin[win]->hoffset = i;
        dopus_curwin[win]->oldoff = -1;
        displaydir(win);
    }
}

/*
 * Make sure a path ends with ':' or '/' (TackOn) and show it in the path string gadget GAD with the cursor at
 * the end.
 */
void checkdir(str, gad)
char *str;
struct Gadget *gad;
{
    struct StringInfo *sinfo;

    TackOn(str, NULL, 256);
    if (gad) {
        sinfo = (struct StringInfo *)gad->SpecialInfo;
        gad->Flags |= GADGHNONE;
        sinfo->BufferPos = strlen(str);
        RefreshGList(gad, Window, NULL, 1);
        gad->Flags &= ~GADGHNONE;
    }
}

/* Scroll lister WIN one line up (DIR < 0) or down. */
void verticalscroll(win, dir)
int win, dir;
{
    if (win < 0 || dopus_curwin[win]->total <= scrdata_dispwin_lines) return;

    if (dir < 0) {
        --dopus_curwin[win]->offset;
        if (dopus_curwin[win]->offset < 0) {
            dopus_curwin[win]->offset = 0;
            return;
        }
    }
    else {
        ++dopus_curwin[win]->offset;
        if (dopus_curwin[win]->offset > dopus_curwin[win]->total - scrdata_dispwin_lines) {
            dopus_curwin[win]->offset = dopus_curwin[win]->total - scrdata_dispwin_lines;
            return;
        }
    }
    fixvertprop(win);
    displaydir(win);
}

/* Scroll lister WIN sideways by one character width. */
void horizontalscroll(win, dir)
int win, dir;
{
    if (win < 0 || dopus_curwin[win]->total == 0 || dopus_curwin[win]->firstentry->type == ENTRY_DEVICE) return;
    if (dir < 0) {
        if (dopus_curwin[win]->hoffset == 0) return;
        dopus_curwin[win]->hoffset -= scrdata_font_xsize;
        if (dopus_curwin[win]->hoffset < 0) dopus_curwin[win]->hoffset = 0;
    }
    else {
        if (dopus_curwin[win]->hoffset == (dopus_curwin[win]->hlen - scrdata_dispwin_nchars[win])) return;
        dopus_curwin[win]->hoffset += scrdata_font_xsize;
        if (dopus_curwin[win]->hoffset > (dopus_curwin[win]->hlen - scrdata_dispwin_nchars[win]))
            dopus_curwin[win]->hoffset = dopus_curwin[win]->hlen - scrdata_dispwin_nchars[win];
    }
    refreshwindow(win, 1);
}

/* Scroll so that the first selected entry of TYPE (file/directory, -2 = any) is at the top. */
void findfirstsel(win, type)
int win, type;
{
    struct Directory *sel;
    int a;

    if (win < 0 || dopus_curwin[win]->total <= scrdata_dispwin_lines) return;
    sel = dopus_curwin[win]->firstentry;
    a = 0;
    while (sel) {
        if (sel->selected) {
            if (type == -2 || ENTRYTYPE(sel->type) == type) break;
        }
        sel = sel->next;
        ++a;
    }
    if (sel) {
        dopus_curwin[win]->offset = a;
        if (dopus_curwin[win]->offset > dopus_curwin[win]->total - scrdata_dispwin_lines)
            dopus_curwin[win]->offset = dopus_curwin[win]->total - scrdata_dispwin_lines;
        fixvertprop(win);
        displaydir(win);
    }
    return;
}

/*
 * Jump to the first entry starting with letter C (keyboard "type a letter"). Lower case = files only, upper
 * case = any entry; with the keyboard cursor active the cursor moves there (cursor.c).
 */
void findfirstchar(win, c)
int win;
char c;
{
    struct Directory *sel;
    int a = 0, b = 0, file = 1, rev;
    char d;

    if (cursor_jump_letter(win, c)) return; /* cursor line: exact first-letter match, files and folders */
    if (_isupper(c)) {
        file = 0;
        c = ToLower(c);
    }
    if (dopus_curwin[win]->total <= scrdata_dispwin_lines) {
        /* everything fits: no scrolling, just move the cursor */
        rev = (config->sortflags & (win ? SORT_RREVERSE : SORT_LREVERSE)) ? 1 : 0;
        for (sel = dopus_curwin[win]->firstentry; sel; sel = sel->next) {
            d = ToLower(sel->name[0]);
            if (((rev && d <= c) || (!rev && d >= c)) && (!file || ENTRYTYPE(sel->type) == ENTRY_FILE)) break;
        }
        if (sel) cursor_to_entry(win, sel);
        return;
    }
    rev = (config->sortflags & (win ? SORT_RREVERSE : SORT_LREVERSE)) ? 1 : 0;
    sel = dopus_curwin[win]->firstentry;
    while (sel) {
        d = ToLower(sel->name[0]);
        if ((rev && (d <= c)) || (!rev && (d >= c))) {
            if (!file || ENTRYTYPE(sel->type) == ENTRY_FILE) {
                b = 1;
                break;
            }
        }
        /*if (sel->next)*/ sel = sel->next;
        ++a;
    }
    if (!b)
        dopus_curwin[win]->offset = dopus_curwin[win]->total - scrdata_dispwin_lines;
    else {
        dopus_curwin[win]->offset = a;
        if (dopus_curwin[win]->offset > dopus_curwin[win]->total - scrdata_dispwin_lines)
            dopus_curwin[win]->offset = dopus_curwin[win]->total - scrdata_dispwin_lines;
    }
    if (dopus_curwin[win]->offset < 0) dopus_curwin[win]->offset = 0;
    if (b && sel) kb_cursor[win] = sel;
    fixvertprop(win);
    displaydir(win);
}

/* Show protection bits, date and comment of ENTRY in the status bar (when it was just selected). */
void doinfodisplay(entry, state)
struct Directory *entry;
int state;
{
    char buf[MAXDISPLAYLENGTH], pbuf[10], dbuf[30];

    buf[0] = 0;
    if (entry->selected == state) {
        getprot(entry->protection, pbuf);
        nodayseedate(&(entry->date), dbuf);
        lsprintf(buf, "%8s %18s ", pbuf, dbuf);
        if (entry->type != ENTRY_CUSTOM && entry->comment) strcat(buf, entry->comment);
    }
    dostatustext(buf);
}

/*
 * Format a DateStamp as "date time" text. An Amiga DateStamp is days since 1.1.1978 + minutes since midnight +
 * ticks (1/50 s) in the current minute.
 */
void nodayseedate(ds, date)
struct DateStamp *ds;
char *date;
{
    char datebuf[16], timebuf[16];
    struct DOpusDateTime dt;

    copy_datestamp(ds, &dt.dat_Stamp);
    initdatetime(&dt, datebuf, timebuf, 0);
    lsprintf(date, "%s %s", datebuf, timebuf);
}

/*
 * Scroll lister WIN so that entry DIR is visible (used while a function works through the files, "follow"
 * mode).
 */
void displaydirgiven(win, dir, bypass)
int win;
struct Directory *dir;
char bypass;
{
    struct Directory *display;
    int off;

    if (win < 0 || (!bypass && !(config->dynamicflags & UPDATE_SCROLL))) return;

    display = dopus_curwin[win]->firstentry;
    off = 0;
    while (display) {
        if (display == dir) break;
        display = display->next;
        ++off;
    }
    if (!display) return;
    dopus_curwin[win]->offset = off;
    if (dopus_curwin[win]->oldoff > -1) {
        if (dopus_curwin[win]->offset >= dopus_curwin[win]->oldoff &&
            dopus_curwin[win]->offset < dopus_curwin[win]->oldoff + scrdata_dispwin_lines)
            dopus_curwin[win]->offset = dopus_curwin[win]->oldoff;
    }
    if (dopus_curwin[win]->offset > dopus_curwin[win]->total - scrdata_dispwin_lines)
        dopus_curwin[win]->offset = dopus_curwin[win]->total - scrdata_dispwin_lines;
    if (dopus_curwin[win]->offset < 0) dopus_curwin[win]->offset = 0;
    if (dopus_curwin[win]->offset != dopus_curwin[win]->oldoff) {
        displaydir(win);
        fixvertprop(win);
    }
}

/* Return to the scroll position stored before a function started following the files it works on. */
void endfollow(win)
int win;
{
    if (win > -1 && scrdata_old_offset_store > -1) {
        dopus_curwin[win]->offset = scrdata_old_offset_store;
        if (dopus_curwin[win]->offset > (dopus_curwin[win]->total - scrdata_dispwin_lines))
            dopus_curwin[win]->offset = dopus_curwin[win]->total - scrdata_dispwin_lines;
        if (dopus_curwin[win]->offset < 0) dopus_curwin[win]->offset = 0;
        fixvertprop(win);
        displaydir(win);
        scrdata_old_offset_store = -1;
    }
}

/*
 * Redraw lister WIN for its current offset (see the file header for the blitter trick). The variables: l = how
 * far the offset moved since the last draw; tl/bl = range of rows to draw; ds = 1 if the old content can be
 * scrolled with ClipBlit; sc = scroll direction. ClipBlit(..., 0xc0) copies a rectangle within the same
 * RastPort; 0xc0 is the "minterm" = plain copy (destination = source).
 */
void displaydir(win)
int win;
{
    int d, a, l, tl, bl, b, ds, my, c, /*f,*/ pw, px, lpst8, sc, to, y, idx;
    char sbuf[MAXDISPLAYLENGTH];
    struct Directory *entry;
    struct Region *oldreg, *newreg;
    struct Rectangle rect;

    if (win < 0 || status_iconified || lister_hold[win]) return;
    if (dopus_curwin[win]->oldoff == -1) colhead_draw(win);
    cursor_validate(win);
    l = dopus_curwin[win]->oldoff - dopus_curwin[win]->offset;
    entry = dopus_curwin[win]->firstentry;
    if (l < 0) {
        tl = scrdata_dispwin_lines - 1 + l;
        bl = scrdata_dispwin_lines;
        a = -l;
    }
    else {
        tl = -1;
        bl = l;
        a = l;
    }
    b = scrdata_dispwin_lines - 1;
    if (dopus_curwin[win]->oldoff == -1 || a > b) {
        tl = -1;
        bl = scrdata_dispwin_lines;
        ds = 0;
        sc = 0;
    }
    else {
        b = ABSI(l);
        if (config->dynamicflags & UPDATE_NOTIFY && b > (scrdata_dispwin_lines / 4)) {
            tl = -1;
            bl = scrdata_dispwin_lines;
            ds = 0;
            sc = 0;
        }
        else {
            if (b == 0)
                d = 0;
            else
                d = -(dopus_curwin[win]->oldoff - dopus_curwin[win]->offset) / b;
            ds = 1;
            sc = d;
        }
    }
    for (a = 0; a < dopus_curwin[win]->offset; a++) {
        if (!entry) break;
        entry = entry->next;
    }
    if (sc < 0 && ds) {
        c = b - 1;
        for (a = 0; a < c; a++) {
            if (!entry) break;
            entry = entry->next;
        }
    }
    if (ds) {
        if (sc < 0)
            my = scrdata_font_baseline;
        else
            my = (scrdata_font_baseline + scrdata_dirwin_height) - scrdata_font_ysize;
    }
    else
        my = scrdata_font_ysize + scrdata_font_baseline + (tl * scrdata_font_ysize);
    my += scrdata_dirwin_ypos[win];
    lpst8 = scrdata_dirwin_height - scrdata_font_ysize;

    ++tl;
    idx = dopus_curwin[win]->offset + ((sc < 0) ? b - 1 - tl : tl); /* the number of the entry, also behind the last one */
    for (a = 0; a < tl; a++) {
        if (!entry) break;
        if (sc < 0)
            entry = entry->last;
        else
            entry = entry->next;
    }
    pw = scrdata_dispwin_nchars[win];
    px = scrdata_dirwin_xpos[win] - dopus_curwin[win]->hoffset + 1;
    to = 0;
    if (tl < bl) {
        if ((newreg = NewRegion())) {
            rect.MinX = scrdata_dirwin_xpos[win] + 1;
            rect.MinY = scrdata_dirwin_ypos[win];
            rect.MaxX = rect.MinX + scrdata_dispwin_width[win] - 3;
            rect.MaxY = rect.MinY + scrdata_dispwin_height - 1;

            OrRectRegion(newreg, &rect);
            oldreg = InstallClipRegion(Window->WLayer, newreg);
        }
        for (a = tl; a < bl; a++) {
            y = my;
            if (ds) {
                if (sc > 0)
                    ClipBlit(&dir_rp[win], scrdata_dirwin_xpos[win], scrdata_font_ysize + scrdata_dirwin_ypos[win],
                             &dir_rp[win], scrdata_dirwin_xpos[win], scrdata_dirwin_ypos[win],
                             scrdata_dirwin_width[win], lpst8, 0xc0);
                else
                    ClipBlit(&dir_rp[win], scrdata_dirwin_xpos[win], scrdata_dirwin_ypos[win], &dir_rp[win],
                             scrdata_dirwin_xpos[win], scrdata_font_ysize + scrdata_dirwin_ypos[win],
                             scrdata_dirwin_width[win], lpst8, 0xc0);
            }
            else
                my += scrdata_font_ysize;
            DT("L+", entry ? entry->name : NULL, to, pw, px);
            builddisplaystring(entry, sbuf, win);
            DT("D+", entry ? entry->name : NULL, to, pw, px);
            entry_text(win, entry, &sbuf[to], pw, px, y, stripe_row(entry, idx));
            idx += (sc < 0) ? -1 : 1;
            DT("D-", entry ? entry->name : NULL, 0, 0, 0);
            if (entry) {
                if (sc < 0)
                    entry = entry->last;
                else
                    entry = entry->next;
            }
        }
        if (newreg) {
            InstallClipRegion(Window->WLayer, oldreg);
            DisposeRegion(newreg);
        }
    }
    dopus_curwin[win]->oldoff = dopus_curwin[win]->offset;
    dopus_curwin[win]->oldhoff = dopus_curwin[win]->hoffset;
}

/* Draw a single entry at X,Y (Y = text baseline), clipped to the lister. */
void display_entry(entry, win, x, y)
struct Directory *entry;
int win, x, y;
{
    char dispbuf[MAXDISPLAYLENGTH];
    struct Region *oldreg, *newreg;
    struct Rectangle rect;

    builddisplaystring(entry, dispbuf, win);
    if ((newreg = NewRegion())) {
        rect.MinX = scrdata_dirwin_xpos[win] + 1;
        rect.MinY = y - scrdata_font_baseline;
        rect.MaxX = rect.MinX + scrdata_dispwin_width[win] - 3;
        rect.MaxY = rect.MinY + scrdata_font_ysize - 1;

        OrRectRegion(newreg, &rect);
        oldreg = InstallClipRegion(Window->WLayer, newreg);
    }
    entry_text(win, entry, dispbuf, scrdata_dispwin_nchars[win], x, y,
               stripe_row(entry, dopus_curwin[win]->offset +
                                     (y - scrdata_font_baseline - scrdata_dirwin_ypos[win]) / scrdata_font_ysize));
    if (newreg) {
        InstallClipRegion(Window->WLayer, oldreg);
        DisposeRegion(newreg);
    }
}

#define TEXT_END  0x00 // End of TextCoded string
#define TEXT_MOVE 0x01 // Move cursor
#define TEXT_PENS 0x02 // Text pens (fgpen<<8 | bgpen)
#define TEXT_STYL 0x03 // Font style

struct TextCode {
    char type;  // 0 = control code
    UBYTE code; // TEXT_xxxx defined above
    union {
        WORD skip; // TEXT_MOVE
        struct {
            UBYTE fg, bg;
        } tc_pens; // TEXT_PENS
        struct {
            UBYTE style, stylemask;
        } tc_style; // TEXT_STYL
    } mode;
};
/*
 * Write one TextCode (a 4-byte control code: type/code + value) into a display string. Display strings are byte
 * strings in which such codes can be embedded; drawentry() executes them.
 */
static void inline PUTCODE(char **c, UWORD x, WORD y)
{
    ULONG *tc = (ULONG *)(*c);

    *tc = (x << 16) | (y & 0xFFFF);
    *c += sizeof(struct TextCode);
}

/*
 * The background BG of a part of a row, or the dots that stand for a darker one (only where no text is, it would be hard
 * to read). The pen is FG again afterwards.
 */
static void row_fill(struct RastPort *rp, int x0, int y0, int x1, int y1, int fg, int bg, struct StripePen *dots)
{
    if (dots)
        stripe_dots(rp, x0, y0, x1, y1, dots->pen, bg);
    else {
        SetAPen(rp, bg);
        RectFill(rp, x0, y0, x1, y1);
    }
    SetAPen(rp, fg);
}

/*
 * Text() for a row of a lister. With a grid (columns.c) a row is higher than its font: fill what Text() leaves empty
 * above and below the characters.
 */
static void row_text(struct RastPort *rp, char *text, int len, int y0, int y1, int fg, int bg)
{
    int x0 = rp->cp_x, x1;

    Text(rp, text, len);
    x1 = rp->cp_x - 1;
    if (!(grid_top + grid_bottom) || x1 < x0) return;
    SetAPen(rp, bg);
    if (grid_top) RectFill(rp, x0, y0, x1, y0 + grid_top - 1);
    if (grid_bottom) RectFill(rp, x0, y1 - grid_bottom + 1, x1, y1);
    SetAPen(rp, fg);
}

/* text should start with TEXT_PENS! */
/*
 * Draw a display string: plain characters are collected and drawn with Text() in one go; control codes change
 * pens, move the drawing position (columns) or fill the rest of the row. Drawing a whole run of characters with
 * one Text() call is much faster than character by character. STRIPE = 1: the row has the darker background.
 */
static void drawentry(char *text, int win, int stripe)
{
    struct StripePen *s, *dots = NULL;
    struct RastPort *rp = &dir_rp[win];
    int len = 0, /*x0=rp->cp_x,*/ x, y0, y1, fg = 1, bg = 0;
    char *t = NULL;
    struct TextCode *c = (struct TextCode *)text;
    WORD skip;
    BOOL quit = FALSE;

    y0 = rp->cp_y - scrdata_font_baseline;
    y1 = y0 + scrdata_font_ysize - 1;

    while (!quit) {
        switch (c->type) {
            case 0: // control code - flush string and perfrom action
                if (len) row_text(rp, t, len, y0, y1, fg, bg);
                t = NULL;
                len = 0;

                switch (c->code) // action code
                {
                    case TEXT_PENS:
                        SetABPenDrMd(rp, fg = screen_pens[c->mode.tc_pens.fg].pen,
                                     bg = screen_pens[c->mode.tc_pens.bg].pen, JAM2);
                        dots = NULL;
                        if (stripe && (c->mode.tc_pens.bg == config->filesbg || c->mode.tc_pens.bg == config->dirsbg)) {
                            s = &stripe_pens[c->mode.tc_pens.bg != config->filesbg];
                            if (s->dots)
                                dots = s;
                            else
                                SetBPen(rp, bg = s->pen);
                        }
                        break;
                    case TEXT_STYL: SetSoftStyle(rp, c->mode.tc_style.style, c->mode.tc_style.stylemask); break;
                    case TEXT_END:
                        x = scrdata_dirwin_xpos[win] + scrdata_dispwin_width[win] - 1;
                        if (rp->cp_x < x) row_fill(rp, rp->cp_x, y0, x, y1, fg, bg, dots);
                        Move(rp, x, rp->cp_y);
                        quit = TRUE;
                        break;
                    case TEXT_MOVE:
                        skip = c->mode.skip;
                        x = rp->cp_x + skip;
                        if (skip < 0) {
                            row_fill(rp, x, y0, x + scrdata_font_xsize, y1, fg, bg, dots);
                            x += scrdata_font_xsize;
                        }
                        if (rp->cp_x < x) row_fill(rp, rp->cp_x, y0, x, y1, fg, bg, dots);
                        Move(rp, x, rp->cp_y);
                        break;
                }
                c++;
                break;
            default:
                if (!t) t = &(c->type);
                len++;
                c = (struct TextMode *)(&(c->code));
                break;
        }
    }
}

/*
 * Draw entry text BUF at X,Y in lister WIN: directory tree entries get their tree lines drawn as real lines
 * instead of the "+-|" characters; normal entries are passed to drawentry(). STRIPE: see stripe_row().
 */
void entry_text(win, entry, buf, len, x, y, stripe)
int win;
struct Directory *entry;
char *buf;
int len, x, y, stripe;
{
    struct RastPort *rp = &dir_rp[win];
    int a, final = 0, top = y - scrdata_font_baseline, left = x;

    Move(rp, x, y);
    if (entry && entry->type == ENTRY_CUSTOM && entry->subtype == CUSTOMENTRY_DIRTREE) {
        char pbuf[MAXDISPLAYLENGTH], *c = pbuf;

        PUTCODE(&c, ((struct TextCode *)buf)->code, ((struct TextCode *)buf)->mode.skip);

        for (a = sizeof(struct TextCode); buf[a]; a++)
            if (strchr("+-| ", buf[a]) == NULL) break;
        PUTCODE(&c, TEXT_MOVE, (a - sizeof(struct TextCode)) * scrdata_font_xsize);
        while (buf[a]) *c++ = buf[a++];
        *c++ = 0;
        *c++ = TEXT_END;

        drawentry(pbuf, win, stripe);

        y -= scrdata_font_baseline;
        for (a = sizeof(struct TextCode); buf[a]; a++) {
            if (buf[a] == '|') {
                if (buf[a + 1] == '-')
                    draw_dirtree_gfx(rp, x, y, DIRTREEGFX_VERTCROSS);
                else
                    draw_dirtree_gfx(rp, x, y, DIRTREEGFX_VERT);
            }
            else if (buf[a] == '-') {
                draw_dirtree_gfx(rp, x, y, (final) ? DIRTREEGFX_FINALCROSS : DIRTREEGFX_CROSS);
                final = 1 - final;
            }
            else if (buf[a] == '+')
                draw_dirtree_gfx(rp, x, y, DIRTREEGFX_BRANCH);
            else if (buf[a] != ' ')
                break;
            x += scrdata_font_xsize;
        }
    }
    else
        drawentry(buf, win, stripe);
    if (config->listgrid & LISTGRID_STYLE) grid_draw(win, entry, left, top);
    if (entry && entry == kb_cursor[win] && win == data_active_window && cursor_shown()) cursor_frame(win, top);
}

/*
 * Format a file size: as plain bytes, or with KMG set as a short "12.3K / 45M / 1.2G" text that fits the size
 * column.
 */
void buildkmgstring(char *buf, unsigned long long size, int kmgmode)
{
    char tmp[32], unit;
    int shift;
    ULONG tenths;

    if (!kmgmode) {
        num_printf(buf, "%llu", size);
        return;
    }
    if (size > 1024) {
        if (size > 1024 * 1024 * 1024) {
            shift = 30;
            unit = 'G';
        }
        else if (size > 1024 * 1024) {
            shift = 20;
            unit = 'M';
        }
        else {
            shift = 10;
            unit = 'K';
        }
        tenths = (size * 10 + (1 << (shift - 1))) >> shift;
        if (tenths < 1000)
            num_tenths(tmp, tenths, unit);
        else /* no room for decimals */
            num_printf(tmp, "%lu%lc", tenths / 10, unit);
        lsprintf(buf, "%5s", tmp);
    }
    else {
        num_printf(tmp, "%llu", size);
        lsprintf(buf, "%4s", tmp);
    }
}

/* A name that does not fit its column is shown as "Begin...end" (the start of the name, "...", and the end including the
   extension) instead of being cut off at the right. Copies the characters to *dst (advancing it) and returns the pixel width
   used, or -1 if there is no room for that (column far too narrow): the caller then truncates the old way. */
/*
 * Shorten a long file name in the middle ("Begin...end.ext") so that it fits MAXW pixels, keeping the
 * extension. Uses TextFit(), which tells how many characters of a string fit into a pixel width (it can also
 * count from the end, direction -1). Returns -1 if shortening makes no sense (the caller then cuts the name at
 * the end).
 */
static int putnamemiddle(struct RastPort *rp, char *name, int len, int maxw, char **dst, int xsize)
{
    struct TextExtent te;
    int ew = TextLength(rp, "...", 3);
    int avail = maxw - ew, headb, tailb, headw, tailw, tw, extw = 0, i;
    char *dot;

    if (avail < 6 * xsize || len < 4) return (-1);
    dot = strrchr(name, '.');
    if (dot && dot > name && (len - (int)(dot - name)) <= 8) extw = TextLength(rp, dot, len - (int)(dot - name));
    tw = extw + 3 * xsize; /* the extension plus a few characters of context */
    if (tw < avail / 3) tw = avail / 3;
    if (tw > avail / 2) tw = avail / 2;
    tailb = TextFit(rp, &name[len - 1], len, &te, NULL, -1, tw, 0x7FFF);
    tailw = te.te_Width;
    headb = TextFit(rp, name, len - tailb, &te, NULL, 1, avail - tailw, 0x7FFF);
    headw = te.te_Width;
    if (headb < 1 || tailb < 1 || headb + tailb >= len) return (-1);
    for (i = 0; i < headb; i++) *(*dst)++ = name[i];
    *(*dst)++ = '.';
    *(*dst)++ = '.';
    *(*dst)++ = '.';
    for (i = len - tailb; i < len; i++) *(*dst)++ = name[i];
    return (headw + ew + tailw);
}

/*
 * Build the display string for one entry (see the file header): choose colours from the entry type and
 * selection state, then add the configured columns in the configured order, each padded to its column width.
 */
void builddisplaystring(display, sbuf, win)
struct Directory *display;
char *sbuf;
int win;
{
    char sizebuf[32], utfname[112]; /* was 20: a negative 64 bit size printed unsigned has 20 digits + NUL */
    char *sbuf0 = sbuf;
    int fg, bg;
    char *sptr, *c;
    int a, b, w, l, w1;
    unsigned long long dsz = 0;
    struct TextExtent te;
    //D(char *dbg=sbuf;)

    DT("B+", display ? display->name : NULL, win, config->displaylength[win][DISPLAY_NAME], scrdata_font_xsize);
    if (display) switch (ENTRYTYPE(display->type)) {
            case ENTRY_CUSTOM:
                if (display->comment) {
                    if (display->subtype == CUSTOMENTRY_USER) {
                        if (display->selected) {
                            fg = config->filesselfg;
                            bg = config->filesselbg;
                        }
                        else {
                            if ((((int)display->size) & 0xff) == 0xff)
                                fg = config->filesfg;
                            else
                                fg = ((int)display->size) & 0xff;
                            if ((((int)display->size) & 0xff00) == 0xff00)
                                bg = config->filesbg;
                            else
                                bg = (((int)display->size) & 0xff00) >> 8;
                        }
                    }
                    else {
                        if (display->selected) {
                            fg = config->dirsselfg;
                            bg = config->dirsselbg;
                        }
                        else {
                            fg = config->dirsfg;
                            bg = config->dirsbg;
                        }
                    }
                    PUTCODE(&sbuf, TEXT_PENS, fg << 8 | bg);

                    for (sptr = display->comment; *sptr;) *sbuf++ = *sptr++;
                }
                break;
            case ENTRY_DEVICE:
                if (display->size == DLT_DEVICE || display->size == DLT_VOLUME) {
                    if (display->selected) {
                        fg = config->filesselfg;
                        bg = config->filesselbg;
                    }
                    else {
                        fg = config->filesfg;
                        bg = config->filesbg;
                    }
                }
                else {
                    if (display->selected) {
                        fg = config->dirsselfg;
                        bg = config->dirsselbg;
                    }
                    else {
                        fg = config->dirsfg;
                        bg = config->dirsbg;
                    }
                }
                PUTCODE(&sbuf, TEXT_PENS, fg << 8 | bg);

                sptr = display->name;
                w = TextLength(&dir_rp[win], sptr, b = strlen(sptr)) + scrdata_font_xsize;
                if (w > config->displaylength[win][DISPLAY_NAME]) {
                    b = TextFit(&dir_rp[win], sptr, b, &te, NULL, 1,
                                config->displaylength[win][DISPLAY_NAME] - scrdata_font_xsize, 0x7FFF);
                    w = te.te_Width + scrdata_font_xsize;
                }
                for (; *sptr && b; b--) *sbuf++ = *sptr++;
                PUTCODE(&sbuf, TEXT_MOVE, config->displaylength[win][DISPLAY_NAME] - w);
                sptr = display->comment;
                w = TextLength(&dir_rp[win], sptr, b = strlen(sptr));
                if (w > config->displaylength[win][DISPLAY_SIZE]) {
                    b = TextFit(&dir_rp[win], sptr, b, &te, NULL, 1, config->displaylength[win][DISPLAY_SIZE], 0x7FFF);
                    w = te.te_Width;
                }
                for (; *sptr && b; b--) *sbuf++ = *sptr++;
                break;
            default:
                if (ENTRYTYPE(display->type) == ENTRY_FILE) {
                    if (display->selected) {
                        fg = config->filesselfg;
                        bg = config->filesselbg;
                    }
                    else {
                        int pc = kb_name_colour(display->name); /* DirectoryOpus.opts [colours]: per name pattern */
                        fg = pc ? pc : config->filesfg;
                        bg = config->filesbg;
                    }
                }
                else {
                    if (display->selected) {
                        fg = config->dirsselfg;
                        bg = config->dirsselbg;
                    }
                    else {
                        fg = config->dirsfg;
                        bg = config->dirsbg;
                    }
                }
                PUTCODE(&sbuf, TEXT_PENS, fg << 8 | bg);

                if (display->type < ENTRY_DEVICE || (display->type > ENTRY_DEVICE && display->size >= 0)) {
                    int kmg = config->listerdisplayflags[win] & SIZE_KMG;

                    dsz = ((long long)display->size < 0) ? (unsigned long long)(ULONG)display->size
                                                         : (unsigned long long)display->size;

                /* hybrid size display: the exact number of bytes up to 9,999,999 (7 digits); above that the leading digits are what
           matters and the number would not fit the size column, so use the compact form with a unit (K/M/G style) */
#ifndef NO_HYBRID_SIZE
                    if (!kmg && dsz > 9999999ULL) kmg = 1;
#endif
                    buildkmgstring(sizebuf, dsz, kmg);
                }
                else
                    sizebuf[0] = 0;

                for (a = 0; a < DISPLAY_LAST + 1; a++) {
                    w = 0;
                    switch (config->displaypos[win][a]) {
                        case DISPLAY_NAME:
                            if ((sptr = display->name)) {
                                if ((config->listerdisplayflags[win] & LISTER_UTF8) &&
                                    utf8_to_latin1(sptr, utfname, sizeof(utfname)))
                                    sptr = utfname; /* display only: the entry itself keeps its real bytes */
                                switch (display->subtype) {
                                    case ST_SOFTLINK:
                                    case ST_LINKDIR:
                                    case ST_LINKFILE: l = 1; break;
                                    default: l = 0;
                                }
                                if (l) PUTCODE(&sbuf, TEXT_STYL, FSF_UNDERLINED << 8 | FSF_UNDERLINED);

                                w = TextLength(&dir_rp[win], sptr, b = strlen(sptr));
                                if (w > (config->displaylength[win][DISPLAY_NAME] - scrdata_font_xsize)) {
#ifdef NO_MIDDLE_NAME
                                    int mw = -1; /* debug variant: old truncation only */
#else
                                    int mw =
                                        putnamemiddle(&dir_rp[win], sptr, b,
                                                      config->displaylength[win][DISPLAY_NAME] - scrdata_font_xsize,
                                                      &sbuf, scrdata_font_xsize);
#endif

                                    if (mw >= 0) {
                                        w = mw;
                                        b = 0;
                                    } /* "Begin...end" already copied */
                                    else {
                                        b = TextFit(&dir_rp[win], sptr, b, &te, NULL, 1,
                                                    config->displaylength[win][DISPLAY_NAME] - scrdata_font_xsize,
                                                    0x7FFF);
                                        w = te.te_Width;
                                    }
                                }
                                for (; *sptr && b; b--) *sbuf++ = *sptr++;
                                if (l) PUTCODE(&sbuf, TEXT_STYL, FS_NORMAL << 8 | FSF_UNDERLINED);
                            }
                            PUTCODE(&sbuf, TEXT_MOVE, config->displaylength[win][DISPLAY_NAME] - w);
                            break;
                        case DISPLAY_SIZE:
                            sptr = sizebuf;
                            w = TextLength(&dir_rp[win], sptr, b = strlen(sptr)) + scrdata_font_xsize;
                            l = config->displaylength[win][DISPLAY_SIZE] - w;
                            if (l < 0 && sizebuf[0] && dsz > 9999) { /* narrow column: the short form */
                                buildkmgstring(sizebuf, dsz, 1);
                                w = TextLength(&dir_rp[win], sptr, b = strlen(sptr)) + scrdata_font_xsize;
                                l = config->displaylength[win][DISPLAY_SIZE] - w;
                            }
                            if (l < 0 && sizebuf[0] && dsz > 9999) { /* and without decimals */
                                ULONG v = (ULONG)((dsz + 512) >> 10);

                                for (c = "KMGT"; v > 999 && c[1]; c++) v = (v + 512) >> 10;
                                lsprintf(sizebuf, "%ld%lc", (long)v, (long)*c);
                                w = TextLength(&dir_rp[win], sptr, b = strlen(sptr)) + scrdata_font_xsize;
                                l = config->displaylength[win][DISPLAY_SIZE] - w;
                            }
                            if (l < 0 && !sizebuf[0])
                                l = 0;
                            else if (l < 0) { /* still too long: a mark, because a number with missing digits misleads */
                                sptr = "*";
                                w = TextLength(&dir_rp[win], sptr, b = 1) + scrdata_font_xsize;
                                l = max(config->displaylength[win][DISPLAY_SIZE] - w, 0);
                            }
                            PUTCODE(&sbuf, TEXT_MOVE, l);
                            for (; *sptr && b; b--) *sbuf++ = *sptr++;
                            PUTCODE(&sbuf, TEXT_MOVE, scrdata_font_xsize);
                            break;
                        case DISPLAY_PROTECT:
                            w = 0;
                            if ((sptr = display->protbuf)) {
                                w = TextLength(&dir_rp[win], sptr, b = strlen(sptr));
                                if (w > config->displaylength[win][DISPLAY_PROTECT]) {
                                    b = TextFit(&dir_rp[win], sptr, b, &te, NULL, 1,
                                                config->displaylength[win][DISPLAY_PROTECT], 0x7FFF);
                                    w = b ? TextLength(&dir_rp[win], sptr, b) : 0;
                                }
                                for (; *sptr && b; b--) *sbuf++ = *sptr++;
                            }
                            PUTCODE(&sbuf, TEXT_MOVE,
                                    config->displaylength[win][DISPLAY_PROTECT] - w + scrdata_font_xsize);
                            break;
                        case DISPLAY_DATE:
                            if ((sptr = display->datebuf)) {
                                /* the time is behind the last blank (a date can have some, too) */
                                for (c = sptr + strlen(sptr); c > sptr && *c != ' '; c--);
                                if (c == sptr) c += strlen(sptr);
                                while (c > sptr && *c == ' ' && c[-1] == ' ') c--;
                                w = TextLength(&dir_rp[win], sptr, b = (int)c - (int)sptr) + scrdata_font_xsize;
                                for (; *c == ' '; c++);
                                if (w + TextLength(&dir_rp[win], c, strlen(c)) > config->displaylength[win][DISPLAY_DATE]) {
                                    /* narrow column: only the date, cut off if necessary */
                                    w -= scrdata_font_xsize;
                                    if (w > config->displaylength[win][DISPLAY_DATE]) {
                                        b = TextFit(&dir_rp[win], sptr, b, &te, NULL, 1,
                                                    config->displaylength[win][DISPLAY_DATE], 0x7FFF);
                                        w = b ? TextLength(&dir_rp[win], sptr, b) : 0;
                                    }
                                    for (; *sptr && b; b--) *sbuf++ = *sptr++;
                                    PUTCODE(&sbuf, TEXT_MOVE, config->displaylength[win][DISPLAY_DATE] - w);
                                }
                                else {
                                    for (; *sptr && b; b--) *sbuf++ = *sptr++;
                                    sptr = c;
                                    w1 = config->displaylength[win][DISPLAY_DATE] - w;
                                    w = TextLength(&dir_rp[win], sptr, b = strlen(sptr));
                                    PUTCODE(&sbuf, TEXT_MOVE, w1 - w + scrdata_font_xsize);
                                    for (; *sptr /* && b*/; /*b--*/) *sbuf++ = *sptr++;
                                }
                                PUTCODE(&sbuf, TEXT_MOVE, scrdata_font_xsize);
                            }
                            else
                                PUTCODE(&sbuf, TEXT_MOVE,
                                        config->displaylength[win][DISPLAY_DATE] - w + scrdata_font_xsize);
                            break;
                        case DISPLAY_COMMENT:
                            if ((sptr = display->comment)) {
                                w = TextLength(&dir_rp[win], sptr, b = strlen(sptr));
                                if (w > (config->displaylength[win][DISPLAY_COMMENT] - scrdata_font_xsize)) {
                                    b = TextFit(&dir_rp[win], sptr, b, &te, NULL, 1,
                                                config->displaylength[win][DISPLAY_COMMENT] - scrdata_font_xsize,
                                                0x7FFF);
                                    w = te.te_Width;
                                }
                                for (; *sptr && b; b--) *sbuf++ = *sptr++;
                            }
                            PUTCODE(&sbuf, TEXT_MOVE, config->displaylength[win][DISPLAY_COMMENT] - w);
                            break;
                        case DISPLAY_FILETYPE:
                            if ((sptr = display->description)) {
                                w = TextLength(&dir_rp[win], sptr, b = strlen(sptr));
                                if (w > (config->displaylength[win][DISPLAY_FILETYPE] - scrdata_font_xsize)) {
                                    b = TextFit(&dir_rp[win], sptr, b, &te, NULL, 1,
                                                config->displaylength[win][DISPLAY_FILETYPE] - scrdata_font_xsize,
                                                0x7FFF);
                                    w = te.te_Width;
                                }
                                for (; *sptr && b; b--) *sbuf++ = *sptr++;
                            }
                            PUTCODE(&sbuf, TEXT_MOVE, config->displaylength[win][DISPLAY_FILETYPE] - w);
                            break;
                        case DISPLAY_OWNER:
                            if (AccountsBase || muBase) {
                                if (!display->network || !(sptr = display->network->owner))
                                    sptr = globstring[STR_NETWORK_NO_OWNER];
                                w = TextLength(&dir_rp[win], sptr, b = strlen(sptr));
                                if (w > (config->displaylength[win][DISPLAY_OWNER] - scrdata_font_xsize)) {
                                    b = TextFit(&dir_rp[win], sptr, b, &te, NULL, 1,
                                                config->displaylength[win][DISPLAY_OWNER] - scrdata_font_xsize, 0x7FFF);
                                    w = te.te_Width;
                                }
                                for (; *sptr && b; b--) *sbuf++ = *sptr++;
                            }
                            PUTCODE(&sbuf, TEXT_MOVE, config->displaylength[win][DISPLAY_OWNER] - w);
                            break;
                        case DISPLAY_GROUP:
                            if (AccountsBase || muBase) {
                                if (!display->network || !(sptr = display->network->group))
                                    sptr = globstring[STR_NETWORK_NO_GROUP];
                                w = TextLength(&dir_rp[win], sptr, b = strlen(sptr));
                                if (w > (config->displaylength[win][DISPLAY_GROUP] - scrdata_font_xsize)) {
                                    b = TextFit(&dir_rp[win], sptr, b, &te, NULL, 1,
                                                config->displaylength[win][DISPLAY_GROUP] - scrdata_font_xsize, 0x7FFF);
                                    w = te.te_Width;
                                }
                                for (; *sptr && b; b--) *sbuf++ = *sptr++;
                            }
                            PUTCODE(&sbuf, TEXT_MOVE, config->displaylength[win][DISPLAY_GROUP] - w);
                            break;
                        case DISPLAY_NETPROT:
                            if ((AccountsBase || muBase) && display->network) {
                                sptr = display->network->net_protbuf;
                                w = TextLength(&dir_rp[win], sptr, b = 9 /*strlen(sptr)*/);
                                for (; *sptr && b; b--) *sbuf++ = *sptr++;
                            }
                            PUTCODE(&sbuf, TEXT_MOVE, config->displaylength[win][DISPLAY_NETPROT] - w);
                            break;
                    }
                }
                break;
        }
    else
        PUTCODE(&sbuf, TEXT_PENS, config->filesbg << 8 | config->filesbg);
    *sbuf++ = 0;
    *sbuf++ = TEXT_END;
    DT("B-", display ? display->name : NULL, (int)(sbuf - sbuf0), 0, 0);
    //D(KDump(dbg,64);)
}
static const UWORD testdays[] = { 7695, 7726, 7754, 7785, 7815, 7846, 7876, 7907, 7938, 7968, 7999, 8029 };

/*
 * Measure the widest possible date text (including "Yesterday"/weekday names when substitution is on) and the
 * protection bits with the lister font, to set the column widths.
 */
void getprotdatelengths(struct RastPort *rp)
{
    struct DateTime dt;
    char day[LEN_DATSTRING], date[LEN_DATSTRING];
    int a, b, l;

    config->displaylength[0][DISPLAY_DATE] = 0;
    DateStamp(&dt.dat_Stamp);
    dt.dat_Format = dateformat(config->dateformat);
    dt.dat_Flags = 0;
    if (config->dateformat & DATE_12HOUR) dt.dat_Flags |= DDTF_12HOUR;
    if (config->dateformat & DATE_SUBST) dt.dat_Flags |= DDTF_SUBST;
    if (dt.dat_Flags & DDTF_SUBST) {
        dt.dat_Stamp.ds_Days--;
        dt.dat_StrDay = day;
        dt.dat_StrDate = date;
        dt.dat_StrTime = NULL;
        for (a = 0; a < 7; a++) {
            DateToStr(&dt);

            for (l = 0; day[l] && (day[l] != ' '); l++);
            b = TextLength(rp, day, l);
            D(bug("WeekDay: %s (%ld px)\n", day, b));
            if (b > config->displaylength[0][DISPLAY_DATE]) config->displaylength[0][DISPLAY_DATE] = b;

            if (a < 4) {
                for (l = 0; date[l] && (date[l] != ' '); l++);
                date[l] = 0;
                germandate(date);
                l = strlen(date);
                b = TextLength(rp, date, l);
                D(bug("Date: %s (%ld px)\n", date, b));
                if (b > config->displaylength[0][DISPLAY_DATE]) config->displaylength[0][DISPLAY_DATE] = b;
            }
            dt.dat_Stamp.ds_Days++;
        }
        D(bug("max = %ld\n", config->displaylength[0][DISPLAY_DATE]));
    }
    dt.dat_StrDay = NULL;
    dt.dat_StrDate = date;
    dt.dat_StrTime = NULL;
    for (a = 0; a < 12; a++) {
        dt.dat_Stamp.ds_Days = testdays[a];
        DateToStr(&dt);
        for (l = 0; date[l] && (date[l] != ' '); l++);
        date[l] = 0;
        germandate(date);
        l = strlen(date);
        b = TextLength(rp, date, l);
        D(bug("Date: %s (%ld px)\n", date, b));
        if (b > config->displaylength[0][DISPLAY_DATE]) config->displaylength[0][DISPLAY_DATE] = b;
    }
    D(bug("max = %ld\n", config->displaylength[0][DISPLAY_DATE]));
    dt.dat_StrDay = NULL;
    dt.dat_StrDate = NULL;
    dt.dat_StrTime = date;
    dt.dat_Stamp.ds_Minute = 488;
    dt.dat_Stamp.ds_Tick = 400;
    StampToStr((struct DOpusDateTime *)&dt);
    for (l = 0; date[l] /*&& (date[l]!=' ')*/; l++);
    b = TextLength(rp, date, l);
    D(bug("Time: %s (%ld px)\n", date, b));
    config->displaylength[0][DISPLAY_DATE] += b + scrdata_font_xsize;
    D(bug("sum = %ld\n", config->displaylength[0][DISPLAY_DATE]));

    config->displaylength[0][DISPLAY_PROTECT] = TextLength(rp, str_protbits, 8);
    D(bug("Protect: %ld px\n", config->displaylength[0][DISPLAY_PROTECT]));
    a = TextLength(rp, "RWED RWED", 9);
    b = TextLength(rp, "---- ----", 9);
    config->displaylength[0][DISPLAY_NETPROT] = (a > b) ? a : b;
    D(bug("NetProtect: %ld px\n", config->displaylength[0][DISPLAY_NETPROT]));

    config->displaylength[1][DISPLAY_DATE] = config->displaylength[0][DISPLAY_DATE];
    config->displaylength[1][DISPLAY_PROTECT] = config->displaylength[0][DISPLAY_PROTECT];
    config->displaylength[1][DISPLAY_NETPROT] = config->displaylength[0][DISPLAY_NETPROT];

    setsizedisplen(rp);
}

/* Width of the size column: room for "9999M" with K/M/G sizes, or for 7 digits otherwise. */
void setsizedisplen(struct RastPort *rp)
{
    int a, b; /* were 'char': pixel widths overflow 8 bits with wide fonts */
    char buf[16];

    num_printf(buf, "%ldM", 9999);
    a = TextLength(rp, buf, strlen(buf)) + scrdata_font_xsize;
    num_printf(buf, "%ld", 9999999);
    b = TextLength(rp, buf, strlen(buf)) + scrdata_font_xsize;

    config->displaylength[0][DISPLAY_SIZE] = (config->listerdisplayflags[0] & SIZE_KMG) ? a : b;
    config->displaylength[1][DISPLAY_SIZE] = (config->listerdisplayflags[1] & SIZE_KMG) ? a : b;
    col_fix_auto(); /* widths set with the mouse */

    D(bug("SizeL: %ld px\n", config->displaylength[0][DISPLAY_SIZE]));
    D(bug("SizeR: %ld px\n", config->displaylength[1][DISPLAY_SIZE]));
}
