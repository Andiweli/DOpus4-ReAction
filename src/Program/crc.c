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
 * crc.c - the command CRC (4.22): the CRC32 checksum of files, without starting a program
 *
 * The same CRC32 as zip, PNG, Split and the Checksum tool (C/Checksum: also MD5, SHA-1, SHA-256 and checking lists).
 * One file: the value is shown in the status line. Several files: a list "crc  name" (md5sum format, so
 * "Checksum CHECK list" can check it later) is shown in the viewer. ARexx: CRC [FILE ...]; RESULT is the value, or the
 * values separated by spaces, in the order of the files.
 */

#include "dopus.h"

#define CRC_BUF (64 * 1024)

static ULONG crctab[256];

/* The table for the polynomial 0xEDB88320 (as in Split/splitcore.h). */
static void crc_make(void)
{
    ULONG i, j, c;

    if (crctab[1]) return;
    for (i = 0; i < 256; i++) {
        for (c = i, j = 0; j < 8; j++) c = (c & 1) ? (0xEDB88320 ^ (c >> 1)) : (c >> 1);
        crctab[i] = c;
    }
}

/*
 * CRC32 of file NAME into *CRC, reading BUF in pieces of CRC_BUF bytes. SIZE = the size for the progress bar (0 = no bar).
 * Returns 0 or the dos error (-1 = aborted).
 */
static int crc_file(char *name, ULONG *crc, UBYTE *buf, long long size)
{
    BPTR fh;
    long n, i;
    long long done = 0;
    ULONG c = 0xFFFFFFFF;

    if (!(fh = Open(name, MODE_OLDFILE))) return (IoErr());
    while ((n = Read(fh, buf, CRC_BUF)) > 0) {
        for (i = 0; i < n; i++) c = crctab[(c ^ buf[i]) & 0xff] ^ (c >> 8);
        done += n;
        if (size > 0) dotaskmsg(hotkeymsg_port, PROGRESS_UPDATE, (int)(done * 100 / size), 100, NULL, 1);
        if (status_haveaborted) {
            Close(fh);
            return (-1);
        }
    }
    i = (n < 0) ? IoErr() : 0;
    Close(fh);
    *crc = ~c;
    return (i);
}

/* CRC as 8 lowercase hex digits (as md5sum and the Checksum tool; lsprintf gives capitals) */
static void crc_hex(char *out, ULONG crc)
{
    int i;

    for (i = 7; i >= 0; i--, crc >>= 4) out[i] = "0123456789abcdef"[crc & 15];
    out[8] = 0;
}

/* The files to use: the selected files of the active lister, ENTRY_FILE only. Returns how many. */
static int crc_count(void)
{
    struct Directory *e;
    int n = 0;

    if (!str_pathbuffer[data_active_window][0] || dopus_curwin[data_active_window]->xai) return (0);
    for (e = dopus_curwin[data_active_window]->firstentry; e; e = e->next)
        if (e->selected && e->type != ENTRY_CUSTOM && ENTRYTYPE(e->type) == ENTRY_FILE) n++;
    return (n);
}

/* The command. */
void crc_files(int rexx)
{
    static int counter;
    struct Directory *e = NULL;
    int count, i, err = 0, byargs = (rexx && rexx_argcount > 0), progress;
    char name[FILEBUF_SIZE + 256], temp[40], line[FILEBUF_SIZE + 80], *result = NULL;
    UBYTE *buf;
    ULONG crc;
    BPTR list = 0;

    count = byargs ? rexx_argcount : crc_count();
    if (!count) {
        dostatustext(globstring[STR_CRC_WHICH]);
        DisplayBeep(NULL);
        return;
    }
    if (!(buf = AllocVec(CRC_BUF, MEMF_ANY)) || !(result = AllocVec(count * 9 + 1, MEMF_ANY | MEMF_CLEAR))) {
        if (buf) FreeVec(buf);
        doerror(ERROR_NO_FREE_STORE);
        return;
    }
    crc_make();
    if (count > 1 && !byargs) {
        lsprintf(temp, "T:dopus%lx_%ld.crc", (long)FindTask(NULL), (long)++counter);
        if (!(list = Open(temp, MODE_NEWFILE))) err = IoErr();
    }
    /* a progress window for several files, or for one big one */
    if (!(progress = (count > 1)) && !byargs) {
        for (e = dopus_curwin[data_active_window]->firstentry; !(e->selected && ENTRYTYPE(e->type) == ENTRY_FILE);) e = e->next;
        progress = (e->size > 1024 * 1024);
    }
    if (progress) dotaskmsg(hotkeymsg_port, PROGRESS_OPEN, 1, count, globstring[STR_CRC_TITLE], 1);
    if (!byargs) e = dopus_curwin[data_active_window]->firstentry;
    for (i = 0; i < count && !err; i++) {
        long long size = 0;

        if (byargs)
            StrCombine(name, rexx_args[i], "", sizeof(name));
        else {
            while (!(e->selected && e->type != ENTRY_CUSTOM && ENTRYTYPE(e->type) == ENTRY_FILE)) e = e->next;
            StrCombine(name, str_pathbuffer[data_active_window], e->name, sizeof(name));
            size = e->size;
        }
        if (progress) {
            dotaskmsg(hotkeymsg_port, PROGRESS_UPDATE, i + 1, count, NULL, 0);
            dotaskmsg(hotkeymsg_port, PROGRESS_UPDATE, 0, 100, FilePart(name), 1);
        }
        if ((err = crc_file(name, &crc, buf, progress ? size : 0))) break;
        crc_hex(result + i * 9, crc);
        if (i < count - 1) strcat(result, " ");
        if (list) {
            lsprintf(line, "%s  %s\n", result + i * 9, FilePart(name));
            if (FPuts(list, line)) err = IoErr();
        }
        if (!byargs) e = e->next;
    }
    if (progress) dotaskmsg(hotkeymsg_port, PROGRESS_CLOSE, 0, 0, NULL, 0);
    FreeVec(buf);
    if (list) {
        Close(list);
        if (err) DeleteFile(temp);
    }
    if (err) {
        FreeVec(result);
        if (err == -1)
            myabort();
        else
            doerror(err);
        return;
    }
    /* ARexx RESULT (also when the command came without arguments: rexx is only set when there are some) */
    StrCombine(rexx_return_text, result, "", sizeof(rexx_return_text));
    if (list) {
        okay();
        view_delete_file = 1; /* the viewer deletes it when it is closed */
        if (!viewfile(temp, temp, FUNC_READ, NULL, NULL, 0, 1)) DeleteFile(temp);
        view_delete_file = 0;
    }
    else if (count > 1)
        okay();
    else {
        lsprintf(line, globstring[STR_CRC_RESULT], FilePart(name), result);
        dostatustext(line);
    }
    FreeVec(result);
}
