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


/*
 * compare.c - the commands Compare and CompareFiles (4.22): select what is different between the two listers
 *
 * Both listers get a new selection: entries the other one does not have, files with a later date than the file of the
 * same name there, and files with the same date but another size (these on both sides). Copy then brings the other side
 * up to date. Only what the listers already show is used, nothing is read from disk, so it is quick on floppies too.
 * Directories that exist on both sides are selected only if GetSizes has been used on both and the sizes differ.
 *
 * CompareFiles also reads the files that have the same size on both sides. Equal contents count as equal whatever the
 * dates say; if they differ the newer one is selected, or both if the dates are the same. The two files are read in
 * turns in big pieces: little head movement, and few disk changes with two floppies in one drive.
 */

#include "dopus.h"

/* FAT disks and archives store the time in steps of two seconds: smaller differences are none */
#define TICKS_EQUAL (2 * TICKS_PER_SECOND)

/* Hash value of NAME, upper and lower case being the same. */
static ULONG name_hash(char *name)
{
    ULONG h = 0;

    while (*name) h = h * 33 + ToLower(*name++);
    return (h ^ (h >> 15));
}

#define CMP_BUF_MAX (512 * 1024)

struct filepair { /* two files whose contents have to be compared */
    struct Directory *here, *there;
};

/* How much later is date A than B: 1, 0 = the same, -1. */
static int date_order(struct DateStamp *a, struct DateStamp *b)
{
    long d = a->ds_Days - b->ds_Days, t;

    if (d > 1) return (1);
    if (d < -1) return (-1);
    t = (d * 1440 + a->ds_Minute - b->ds_Minute) * 60 * TICKS_PER_SECOND + a->ds_Tick - b->ds_Tick;
    return ((t >= TICKS_EQUAL) ? 1 : (t <= -TICKS_EQUAL) ? -1 : 0);
}

/* Can the contents of lister WIN be compared (not empty without a path, not a device or buffer list)? */
static int can_compare(int win)
{
    struct Directory *first = dopus_curwin[win]->firstentry;

    return (str_pathbuffer[win][0] && (!first || (first->type != ENTRY_CUSTOM && ENTRYTYPE(first->type) != ENTRY_DEVICE)));
}

/* Select entry E of lister WIN. */
static void mark(struct Directory *e, int win)
{
    e->selected = 1;
    updateselectinfo(e, win, 0);
}

/*
 * Fill BUF with the next SIZE bytes of FH, in slices so that Abort works. Returns 0 if that was not possible
 * (status_haveaborted tells whether the user stopped it).
 */
static int read_piece(BPTR fh, char *buf, int size)
{
    int n;

    while (size > 0) {
        if (status_haveaborted) return (0);
        n = (size > COPY_PROG_SLICE) ? COPY_PROG_SLICE : size;
        if (Read(fh, buf, n) != n) return (0);
        buf += n;
        size -= n;
    }
    return (1);
}

/* Are the two files of P equal? 1 = yes, 0 = no, -1 = one of them could not be read (or aborted). BUF: 2 * BUFSIZE bytes. */
static int same_contents(struct filepair *p, int win, char *buf, int bufsize)
{
    char name[FILEBUF_SIZE + 256];
    BPTR f1, f2 = 0;
    long long left = p->here->size, size = left;
    int n, ret = -1;

    StrCombine(name, str_pathbuffer[win], p->here->name, sizeof(name));
    if ((f1 = Open(name, MODE_OLDFILE))) {
        StrCombine(name, str_pathbuffer[1 - win], p->there->name, sizeof(name));
        if ((f2 = Open(name, MODE_OLDFILE))) {
            for (ret = 1; ret == 1 && left > 0; left -= n) {
                n = (left > bufsize) ? bufsize : (int)left;
                if (!read_piece(f1, buf, n) || !read_piece(f2, buf + bufsize, n))
                    ret = -1;
                else if (memcmp(buf, buf + bufsize, n))
                    ret = 0;
                dotaskmsg(hotkeymsg_port, PROGRESS_UPDATE, (int)((size - left + n) * 100 / size), 100, NULL, 1);
            }
            Close(f2);
        }
        Close(f1);
    }
    return (ret);
}

/*
 * Compare the contents of COUNT pairs and select those that differ. Returns the number of pairs that could not be read,
 * -1 if aborted, -2 without memory.
 */
static int compare_contents(struct filepair *pairs, int count, int win, int *newer, int *differ)
{
    char *buf;
    int bufsize = CMP_BUF_MAX, i, r, d, unread = 0;

    while (!(buf = AllocVec(bufsize * 2, MEMF_ANY)))
        if ((bufsize /= 2) < 2048) return (-2);
    if (AvailMem(MEMF_ANY) < 100000 && bufsize > 8192) { /* leave something for the others */
        FreeVec(buf);
        bufsize = 8192;
        if (!(buf = AllocVec(bufsize * 2, MEMF_ANY))) return (-2);
    }
    dotaskmsg(hotkeymsg_port, PROGRESS_OPEN, 1, count, globstring[STR_COMPARE_TITLE], 1);
    for (i = 0; i < count && !status_haveaborted; i++) {
        dotaskmsg(hotkeymsg_port, PROGRESS_UPDATE, i + 1, count, NULL, 0);
        dotaskmsg(hotkeymsg_port, PROGRESS_UPDATE, -2, 0, pairs[i].here->name, 1);
        if ((r = same_contents(&pairs[i], win, buf, bufsize)) == -1) unread++;
        if (r) continue;
        d = date_order(&pairs[i].here->date, &pairs[i].there->date);
        if (d >= 0) mark(pairs[i].here, win);
        if (d <= 0) mark(pairs[i].there, 1 - win);
        if (d)
            newer[(d > 0) ? win : 1 - win]++;
        else
            (*differ)++;
    }
    dotaskmsg(hotkeymsg_port, PROGRESS_CLOSE, 0, 0, NULL, 0);
    FreeVec(buf);
    return (status_haveaborted ? -1 : unread);
}

/* Both commands: WIN is "here" in the status line, CONTENTS = CompareFiles. */
void compare_listers(int win, int contents)
{
    struct Directory **table, *e, *o;
    struct filepair *pairs = NULL;
    int npairs = 0, unread = 0;
    int other = 1 - win, w, only[2], newer[2], differ = 0, d;
    ULONG size, n;

    if (!can_compare(0) || !can_compare(1) || (contents && (dopus_curwin[0]->xai || dopus_curwin[1]->xai))) {
        dostatustext(globstring[STR_COMPARE_NEEDS_DIRS]);
        DisplayBeep(NULL);
        return;
    }
    /* a hash table of the other side's entries, at most half full */
    for (size = 64; size < (ULONG)dopus_curwin[other]->total * 2 + 2; size <<= 1);
    if (!(table = AllocVec(size * sizeof(*table), MEMF_ANY | MEMF_CLEAR)) ||
        (contents && !(pairs = AllocVec((dopus_curwin[win]->total + 1) * sizeof(*pairs), MEMF_ANY)))) {
        if (table) FreeVec(table);
        doerror(ERROR_NO_FREE_STORE);
        return;
    }
    for (w = 0; w < 2; w++) {
        only[w] = newer[w] = 0;
        for (e = dopus_curwin[w]->firstentry; e; e = e->next) e->selected = 0;
        dopus_curwin[w]->filesel = dopus_curwin[w]->dirsel = 0;
        dopus_curwin[w]->bytessel = 0;
    }
    for (e = dopus_curwin[other]->firstentry; e; e = e->next) {
        for (n = name_hash(e->name) & (size - 1); table[n]; n = (n + 1) & (size - 1));
        table[n] = e;
        mark(e, other); /* until its partner is found */
        only[other]++;
    }
    for (e = dopus_curwin[win]->firstentry; e; e = e->next) {
        for (n = name_hash(e->name) & (size - 1); (o = table[n]); n = (n + 1) & (size - 1))
            if (!Stricmp(o->name, e->name)) break;
        if (!o) {
            mark(e, win);
            only[win]++;
            continue;
        }
        o->selected = 0;
        updateselectinfo(o, other, 0);
        only[other]--;
        if (ENTRYTYPE(e->type) != ENTRYTYPE(o->type))
            d = 2; /* a file here, a directory there */
        else if (ENTRYTYPE(e->type) == ENTRY_DIRECTORY)
            d = (e->size != -1 && o->size != -1 && e->size != o->size) ? 2 : 0;
        else if (contents && e->size == o->size) {
            d = 0;
            if (e->size > 0) {
                pairs[npairs].here = e;
                pairs[npairs++].there = o;
            }
        }
        else if (!(d = date_order(&e->date, &o->date)) && e->size != o->size)
            d = 2;
        if (d == 1) newer[win]++;
        if (d == -1) newer[other]++;
        if (d == 2) differ++;
        if (d > 0) mark(e, win);
        if (d == -1 || d == 2) mark(o, other);
    }
    FreeVec(table);
    if (npairs) unread = compare_contents(pairs, npairs, win, newer, &differ);
    if (pairs) FreeVec(pairs);
    refreshwindow(0, 0);
    refreshwindow(1, 0);
    if (unread == -1) {
        myabort();
        return;
    }
    if (unread == -2) {
        doerror(ERROR_NO_FREE_STORE);
        return;
    }
    if (unread) { /* nothing can be said about them: do not let it look as if all was well */
        num_printf(str_select_info, globstring[STR_COMPARE_UNREAD], unread);
        dostatustext(str_select_info);
        DisplayBeep(NULL);
        return;
    }
    if (only[0] + only[1] + newer[0] + newer[1] + differ == 0)
        strcpy(str_select_info, globstring[contents ? STR_COMPARE_IDENTICAL : STR_COMPARE_SAME]);
    else
        num_printf(str_select_info, globstring[STR_COMPARE_RESULT], only[win], newer[win], only[other], newer[other], differ);
    dostatustext(str_select_info);
}
