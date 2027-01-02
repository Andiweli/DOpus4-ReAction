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
 * main5.c - copying and deleting single files, wildcard rename, small entry helpers
 *
 * copyfile() copies one file: open the source (asynchronously, with read-ahead, through the asyncio code),
 * create the destination, copy the data in big blocks, then copy the date, protection bits, comment and owner.
 * Encryption (the "Encrypt" function) is a simple XOR with a random sequence seeded from the password - not
 * real security.
 *
 * On the Amiga a file has: data, a name (max 107 characters), protection bits ("hsparwed"), a date stamp, a
 * comment (max 79 characters) and, on multi-user file systems, owner/group ids. "Copy" in DOpus can keep each
 * of these (config->copyflags).
 */

#include "dopus.h"
#ifndef __PPC__
#define ASIO_REGARGS
#endif
#include <clib/asyncio_protos.h>

struct Library *AsyncIOBase;

/* TRUE if the volume holding NAME is write protected (read-only media, protected disk) */
/*
 * Is the volume that holds NAME write-protected (or a read-only file system such as a CD)? Info() fills an
 * InfoData whose id_DiskState says ID_WRITE_PROTECTED. Copying then does not try to set the archive bit on the
 * source.
 */
int volume_write_protected(name)
char *name;
{
    struct InfoData __aligned vinfo;
    BPTR vlock;
    int ro = 0;

    if ((vlock = Lock(name, ACCESS_READ))) {
        if (Info(vlock, &vinfo) && vinfo.id_DiskState == ID_WRITE_PROTECTED) ro = 1;
        UnLock(vlock);
    }
    return ro;
}

/*
 * The whole copy job in bytes, for the lowest bar of the progress window (flag 2, tasks.c and raprogress.c). dofilefunction()
 * sets TOTAL (0 = not known or not wanted: no bar) and corrects BASE = the bytes of everything before the present file at each
 * entry, so skipped files count as done. copyfile() adds what it copied.
 */
unsigned long long copyjob_total, copyjob_base;
static int copyjob_width;

/* Start a job of TOTAL bytes. */
void copyjob_start(total)
unsigned long long total;
{
    copyjob_total = total;
    copyjob_base = 0;
    copyjob_width = -1;
}

/* Show DONE bytes of the job. A message to the other task only when the bar (300 pixels) grows; it never goes back. */
void copyjob_show(done)
unsigned long long done;
{
    char buf[60], part[24], all[24];
    int w;

    if (!copyjob_total) return;
    if (done > copyjob_total) done = copyjob_total;
    w = (int)(done * 300 / copyjob_total);
    if (w <= copyjob_width) return;
    copyjob_width = w;
    if (copyjob_total >= 10 * 1024 * 1024) {
        ULONG d = (ULONG)(done * 10 >> 20), t = (ULONG)(copyjob_total * 10 >> 20);

        num_tenths(part, d, 0);
        num_tenths(all, t, 0);
        lsprintf(buf, "%s / %s MB", part, all);
    }
    else
        num_printf(buf, "%lu / %lu KB", (ULONG)((done + 1023) >> 10), (ULONG)((copyjob_total + 1023) >> 10));
    dotaskmsg(hotkeymsg_port, PROGRESS_UPDATE, w, 300, buf, 2);
}

/*
 * Copy file SRC to DST. ERR receives the DOS error code on failure. PASSWORD/ENCRYPTSTATE: encrypt or decrypt
 * while copying (Encrypt function). Returns 1 = OK, 0 = failed, -1 = aborted by the user (the half-written
 * destination is deleted).
 */
int copyfile(src, dst, err, /*size,*/ password, encryptstate)
char *src, *dst;
int *err /*,size*/;
char *password;
int encryptstate;
{
    struct FileInfoBlock __aligned cfinfo;
    char *buffer;
    int out, length, suc, readsize, ret = 0, buffer_size;
    int prog = (config->dynamicflags & UPDATE_PROGRESSIND_COPY);
    int inhandle, outhandle;
    struct AsyncFile *infile;
    struct DateStamp ds, *dsp;
    unsigned long long copied = 0;

    buffer = NULL;
    inhandle = 0;
    outhandle = 0;

    if (password) {
        int a, encrypt = 1;

        for (a = 0; password[a]; a++) encrypt *= password[a];
        Seed(encrypt);
    }

    suc = lockandexamine(src, &cfinfo);

    if (!suc) {
        *err = IoErr();
        return (0);
    }

    /* Sizes are 64 bit here.  The old code kept the size in a signed int and looped "while (size>0)": a file of 2 GB or more (negative
       as an int) was never read - the copy "succeeded" with an EMPTY destination, and Move then deleted the source.  Now the amount to
       copy is an unsigned 64 bit number; if the 32 bit size is saturated (0xFFFFFFFF = "4 GB or more") the real size is asked from the
       file system (bigfilesize) and, if that is impossible, the copy simply runs to end of file. */
    {
        unsigned long long fsize = (ULONG)cfinfo.fib_Size, left, size_read = 0, size_write = 0, size_total;
        int unknown = 0, pshift = 0, eof = 0;

        if (fsize == 0xFFFFFFFFULL) {
            long long big = bigfilesize(src);
            if (big >= 0)
                fsize = (unsigned long long)big;
            else
                unknown = 1; /* "at least 4 GB", read until EOF */
        }

        /*
         * An empty file: create it and copy only the attributes. Note "MODE_NEWFILE" creates or truncates a
         * file.
         */
        if (fsize == 0 && !unknown) {
            if (!(out = Open(dst, MODE_NEWFILE))) goto failed;
            if (!Close(out)) { /* see the Close() check below */
                LONG cerr = IoErr() ? IoErr() : ERROR_SEEK_ERROR;
                DeleteFile(dst);
                *err = cerr;
                return (0);
            }
            if (config->copyflags & COPY_DATE) setdate(dst, &(cfinfo.fib_Date));
            if (config->copyflags & COPY_PROT)
                SetProtection(dst, cfinfo.fib_Protection & ((config->copyflags & COPY_COPYARC) ? ~0 : ~FIBF_ARCHIVE));
            if (config->copyflags & COPY_NOTE) SetComment(dst, cfinfo.fib_Comment);
            SetOwner(dst, (cfinfo.fib_OwnerUID << 16) | cfinfo.fib_OwnerGID);
            return (1);
        }

        if (fsize <= COPY_BUF_SIZE) {
            dotaskmsg(hotkeymsg_port, PROGRESS_UPDATE, 100, 100, NULL, 1);
            prog = 0;
        }
        else
            dotaskmsg(hotkeymsg_port, PROGRESS_UPDATE, 0, 100, NULL, 1);

        /* Buffer policy: as much of the file as fits in one go, but at most 75% of the largest free memory block
       and at most COPY_BUF_MAX (4 MB). A file that fits is read and written in ONE piece, so a single disk
       does not seek back and forth between reading and writing; the asynchronous read-ahead (which keeps reading
       from the source while we write, i.e. makes the head move on a single disk) is only used for files that
       need several chunks. */
        {
            ULONG cap = AvailMem(MEMF_ANY | MEMF_LARGEST);
            cap = (cap / 4) * 3;
            if (cap > COPY_BUF_MAX) cap = COPY_BUF_MAX;
            if (cap < COPY_BUF_SIZE) cap = COPY_BUF_SIZE;
            buffer_size = (fsize < cap) ? (int)fsize : (int)cap;
        }

        infile = NULL;
        if ((unsigned long long)buffer_size < fsize) infile = OpenAsync(src, MODE_READ, ASYNC_READ_SIZE);
        if (!infile && (!(inhandle = Open(src, MODE_OLDFILE)))) goto failed;

        if (!(outhandle = Open(dst, MODE_NEWFILE))) goto failed;

        while (buffer_size > 0) {
            if ((buffer = AllocMem(buffer_size, MEMF_ANY))) break;
            buffer_size /= 2;
        }
        if (!buffer) goto failed;

        /* progress: the bar takes ints, so scale big totals down (read + write = 2 x size) */
        size_total = fsize * 2;
        while ((size_total >> pshift) > 0x7FFFFFFFULL) pshift++;
#define PROGV(v) ((int)(((unsigned long long)(v)) >> pshift))
/* V = bytes read + bytes written so far: this file's bar and the bar of the whole job */
#define SHOWPROG(v) \
    do { \
        if (prog) dotaskmsg(hotkeymsg_port, PROGRESS_UPDATE, PROGV(v), PROGV(size_total), NULL, 1); \
        copyjob_show(copyjob_base + ((unsigned long long)(v) >> 1)); \
    } while (0)
        left = fsize;

        while (!eof && (unknown || left > 0)) {
            readsize = (unknown || left > (unsigned long long)buffer_size) ? buffer_size : (int)left;
            {
                /* read the piece in slices so the progress bar can move while the (large) buffer fills (4.23: also when
                   reading ahead; the bar used to stand still for up to 4 MB) */
                int got = 0;
                length = 0;
                while (got < readsize) {
                    int n = readsize - got, r;
                    if (n > COPY_PROG_SLICE) n = COPY_PROG_SLICE;
                    r = infile ? ReadAsync(infile, buffer + got, n) : Read(inhandle, buffer + got, n);
                    if (r < 0) {
                        length = -1;
                        break;
                    }
                    got += r;
                    if (r < n) break; /* end of file */
                    SHOWPROG(size_read + got + size_write);
                    if (status_haveaborted) {
                        ret = -1;
                        goto failed;
                    }
                }
                if (length >= 0) length = got;
            }

            /* a read error (-1) used to be ignored: the copy "succeeded" with a truncated file */
            if (length < 0) goto failed;
            if (length < readsize) eof = 1; /* short read = end of file (also ends the unknown-size case) */

            if (!unknown) left -= (unsigned long long)readsize;
            size_read += length;

            SHOWPROG(size_read + size_write);

            if (status_haveaborted) {
                ret = -1;
                goto failed;
            }

            if (password) {
                int a;
                char enbyte;

                if (encryptstate) {
                    for (a = 0; a < length; a++) {
                        enbyte = Random(9999);
                        buffer[a] += enbyte;
                    }
                }
                else {
                    for (a = 0; a < length; a++) {
                        enbyte = Random(9999);
                        buffer[a] -= enbyte;
                    }
                }
            }

            if (length > 0) {
                /* write the piece in slices as well; a short write (disk full) is an error */
                int put = 0;
                while (put < length) {
                    int n = length - put, w;
                    if (n > COPY_PROG_SLICE) n = COPY_PROG_SLICE;
                    w = Write(outhandle, buffer + put, n);
                    if (w != n) goto failed;
                    put += w;
                    if (put < length) SHOWPROG(size_read + size_write + put);
                    if (status_haveaborted) {
                        ret = -1;
                        goto failed;
                    }
                }
            }
            size_write += length;

            SHOWPROG(size_read + size_write);

            if (status_haveaborted) {
                ret = -1;
                goto failed;
            }
        }

        /* the source delivered less than its directory entry promised (file shrank, bad read): do NOT report success */
        if (!unknown && size_write < fsize) {
            SetIoErr(ERROR_SEEK_ERROR);
            goto failed;
        }
        copied = size_write;
    }

    if (infile)
        CloseAsync(infile);
    else /*if (inhandle)*/
        Close(inhandle);
    infile = NULL;
    inhandle = 0;
    /* Close() writes out what the file system still holds and can fail (disk full, network or removed medium).
       Its result used to be ignored: the copy was reported as done and Move then deleted the original. */
    if (!Close(outhandle)) {
        LONG cerr = IoErr() ? IoErr() : ERROR_SEEK_ERROR;
        outhandle = 0;
        DeleteFile(dst);
        SetIoErr(cerr); /* for "failed:" - DeleteFile() changed it */
        goto failed;
    }
    outhandle = 0;

    FreeMem(buffer, buffer_size);

    if (config->copyflags & COPY_DATE) {
        setdate(dst, &(cfinfo.fib_Date));
        dsp = &cfinfo.fib_Date;
    }
    else {
        DateStamp(&ds);
        dsp = &ds;
    }
    copy_datestamp(dsp, &dos_copy_date);

    if (config->copyflags & COPY_PROT)
        SetProtection(dst, cfinfo.fib_Protection & ((config->copyflags & COPY_COPYARC) ? ~0 : ~FIBF_ARCHIVE));
    dos_copy_protection = cfinfo.fib_Protection;

    if (config->copyflags & COPY_NOTE) {
        SetComment(dst, cfinfo.fib_Comment);
        strcpy(dos_copy_comment, cfinfo.fib_Comment);
    }
    else
        dos_copy_comment[0] = 0;

    copyjob_base += copied;
    return (1);

failed:
    *err = IoErr();
    if (buffer) FreeMem(buffer, buffer_size);
    if (infile) CloseAsync(infile);
    if (inhandle) Close(inhandle);
    if (/* outfile || */ outhandle) {
        Close(outhandle);
        DeleteFile(dst);
    }
    return (ret);
}

/*
 * The first selected FILE of directory buffer DIR (NULL if none). The check... functions below are used to
 * decide whether a function has anything to do.
 */
struct Directory *checktot(dir)
struct DirectoryWindow *dir;
{
    struct Directory *first;

    if (!dir) return (NULL);
    first = dir->firstentry;
    while (first) {
        if (first->selected && first->type <= ENTRY_FILE) break;
        first = first->next;
    }
    return (first);
}

/* The first selected DIRECTORY of DIR. */
struct Directory *checkdirtot(dir)
struct DirectoryWindow *dir;
{
    struct Directory *first;

    if (!dir) return (NULL);
    first = dir->firstentry;
    while (first) {
        if (first->selected && ENTRYTYPE(first->type) == ENTRY_DIRECTORY) break;
        first = first->next;
    }
    return (first);
}

/* The first selected DEVICE entry of DIR (in the device list). */
struct Directory *checkdevtot(dir)
struct DirectoryWindow *dir;
{
    struct Directory *first;

    if (!dir) return (NULL);
    first = dir->firstentry;
    while (first) {
        if (first->selected && first->type == ENTRY_DEVICE) break;
        first = first->next;
    }
    return (first);
}

/* The first selected entry of any kind. */
struct Directory *checkalltot(dir)
struct DirectoryWindow *dir;
{
    struct Directory *first;

    if (!dir) return (NULL);
    first = dir->firstentry;
    while (first) {
        if (first->selected && first->type != ENTRY_DEVICE && first->type != ENTRY_CUSTOM) break;
        first = first->next;
    }
    return (first);
}

/* Enforcer HIT: with ARexx script sameselect.dopus */

/* Find the entry called NAME in buffer DIR (case-insensitive); COUNT receives its position. */
struct Directory *findfile(dir, name, count)
struct DirectoryWindow *dir;
char *name;
int *count;
{
    struct Directory *find;

    D(bug("findfile(%s)\n", name ? name : "<NULL>"));
    if (dir) {
        if (str_arcorgname[0]) name = str_arcorgname; /* required for double-click */

        find = dir->firstentry;
        if (count) *count = 0;
        while (find) {
            if (find->name && !(Stricmp(name, find->name))) return (find);

            find = find->next;
            if (count) ++(*count);
        }
    }
    return (NULL);
}

/*
 * Delete file/directory NAME (NAM = the name for messages). If it is protected against deletion ("d" bit clear)
 * the user is asked, and with UNPROTECT the bit is cleared and the delete retried. ERRCHECK = show errors in a
 * requester.
 */
int delfile(name, nam, errs, unprotect, errcheck)
char *name, *nam, *errs;
int unprotect, errcheck;
{
    int suc, a, err,
    try
        = 0, recplus = 0;
    char buf[300], buf2[100];

loop:
    suc = DeleteFile(name);
    if (!suc) {
        if ((err = IoErr()) == ERROR_OBJECT_NOT_FOUND)
            suc = 1;
        else {
            if (err == ERROR_DIRECTORY_NOT_EMPTY)
                return (-2);
            else if (err == ERROR_DELETE_PROTECTED && try == 0) {
                if (!(config->deleteflags & DELETE_SET)) {
                    if (!unprotect) {
                        doerror(ERROR_DELETE_PROTECTED);
                        geterrorstring(buf2, ERROR_DELETE_PROTECTED);
                        lsprintf(buf, globstring[STR_ERROR_OCCURED], globstring[STR_DELETING], nam, buf2);
                        strcat(buf, globstring[STR_SELECT_UNPROTECT]);
                        if (!(a = simplerequest(buf, globstring[STR_UNPROTECT], globstring[STR_ABORT],
                                                globstring[STR_UNPROTECT_ALL], globstring[STR_SKIP], NULL)))
                            return (-1);
                        if (a == 3) return (0);
                        if (a == 2) recplus = 1;
                    }
                }
                try
                    = 1;
                SetProtection(name, 0);
                goto loop;
            }
            else if (!errcheck)
                return (-2);
            doerror(err);
            if ((a = checkerror(errs, nam, err)) == 3) return (-1);
            if (a == 1) goto loop;
        }
    }
    else {
        if (recplus)
            suc = 2;
        else
            suc = 1;
    }
    return (suc);
}

/*
 * Rename with wildcards: SNAME is the source pattern ("#?.txt" or "*.txt"), DNAME the destination pattern
 * ("#?.doc"), NAME the actual file name. Builds the new name in NEWN by copying the parts that the wildcards
 * matched. Returns 0 if NAME does not fit the source pattern.
 */
int getwildrename(sname, dname, name, newn)
char *sname, *dname, *name, *newn;
{
    int a, b, c /*,flen,llen,d*/;

    char *spat = sname, *dpat = dname, *sn = name, *dn = newn;
    char c1, c2;

    D(bug("getwildrename(%s,%s,%s,)\n", sname, dname, name));
    /* check if filename matches source pattern */
    a = 1;
    b = 0;
    while (*spat) {
        if (*spat == '*') {
            b++;
            spat++;
            if (*spat)
                for (c1 = ToLower(*spat); c1 != ToLower(*sn); sn++);
        }
        else {
            c1 = ToLower(*spat);
            c2 = ToLower(*sn);

            if (c1 == c2) {
                spat++;
                sn++;
            }
            else {
                a = 0;
                break;
            }
        }
    }
    D(bug("getwildrename(): <%smatch>, %ld asterisks in source pattern\n", a ? "" : "no ", b));

    /* count asterisks in destination pattern */
    for (c = 0; *dpat; dpat++)
        if (*dpat == '*') c++;
    D(bug("getwildrename(): %ld asterisks in destination pattern\n", c));

    if (a && (b == c)) // try to build destination filename
    {
        spat = sname;
        dpat = dname;
        sn = name;

        while (*spat || *dpat || *sn) {
            // skip to wildcard part of filename
            if (*spat) {
                for (; *spat && (*spat != '*'); spat++, sn++);
                if (*spat) spat++;
            }
            // copy replacement text
            if (*dpat) {
                for (; *dpat && (*dpat != '*'); *dn++ = *dpat++);
                if (*dpat) dpat++;
            }
            // copy wildcard part of source filename
            if (*sn)
                for (c1 = ToLower(*spat); c1 != ToLower(*sn); sn++)
                    if (*spat != '*') *dn++ = *sn;
            *dn = 0;
            D(bug("getwildrename(): spat = %s, dpat = %s, sn = %s, destination name: %s\n", spat, dpat, sn, newn));
        }
        return 1;
    }
    return (0);
}

/*
 * Remember the date and protection of entry DIR so that they can be set on the copy (dos_copy_date/protection).
 */
void filloutcopydata(dir)
struct Directory *dir;
{
    dos_copy_date.ds_Days = dir->date.ds_Days;
    dos_copy_date.ds_Minute = dir->date.ds_Minute;
    dos_copy_date.ds_Tick = dir->date.ds_Tick;
    dos_copy_protection = dir->protection;
    if (dir->comment)
        strcpy(dos_copy_comment, dir->comment);
    else
        dos_copy_comment[0] = 0;
}

/* Same as filloutcopydata(), read from the file FIL on disk. */
void filloutcopydatafile(fil)
char *fil;
{
    struct FileInfoBlock __aligned fileinfo;

    if (lockandexamine(fil, &fileinfo)) {
        dos_copy_date.ds_Days = fileinfo.fib_Date.ds_Days;
        dos_copy_date.ds_Minute = fileinfo.fib_Date.ds_Minute;
        dos_copy_date.ds_Tick = fileinfo.fib_Date.ds_Tick;
        dos_copy_protection = fileinfo.fib_Protection;
        strcpy(dos_copy_comment, fileinfo.fib_Comment);
    }
}

/*
 * After DOpus itself changed a directory: store its new date stamp in the buffer, so that "re-read old buffers"
 * does not read it again needlessly.
 */
void update_buffer_stamp(win, true)
int win, true;
{
    struct FileInfoBlock __aligned fib;
    char dirbuf[256];
    struct DirectoryWindow *dirwin;

    if (win == -1 || !(config->dirflags & DIRFLAGS_REREADOLD)) return;

    dirwin = dopus_curwin[win];
    strcpy(dirbuf, str_pathbuffer[win]);
    FOREVER
    {
        if (true) {
            if (lockandexamine(dirbuf, &fib)) copy_datestamp(&fib.fib_Date, &dirwin->dirstamp);
            if (!(doparent(dirbuf)) || !(dirwin = findbuffer(dirbuf, win, 0, 1))) break;
        }
        else {
            if (!(dirwin = dirwin->next) || dirwin == dopus_curwin[win]) break;
            if (Strnicmp(dirwin->directory, dirbuf, strlen(dirbuf)) == 0) {
                dirwin->dirstamp.ds_Days = 0;
                dirwin->dirstamp.ds_Minute = 0;
                dirwin->dirstamp.ds_Tick = 0;
            }
        }
    }
}

/* Does key CODE with qualifiers QUAL match the hotkey of button/menu FUNC? (raw key code + exact qualifiers) */
int check_key_press(func, code, qual)
struct dopusfunction *func;
USHORT code, qual;
{
    if (!func->function || !func->function[0] || func->which & FLAG_HEADING || (func->key == 0xff && func->qual == 0) ||
        //        func->key==0 ||
        func->qual != qual)
        return (0);
    if (func->key == 0xff || func->key == code) return (1);
    return (0);
}
