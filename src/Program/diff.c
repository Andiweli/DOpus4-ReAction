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
 * diff.c - the command Diff (4.22): show the differences between two text files in the viewer
 *
 * Which files: one selected in each lister; or one selected file and the file of the same name in the other lister; or
 * two files selected in the active lister and none in the other; or (ARexx) two names.  The result is a normal "unified diff" (3 lines of
 * context) in T:; the viewer colours it (hilitecore.h, L_DIFF) and deletes the file when it is closed.
 *
 * DiffPatch (4.22) writes the same text as a file that "patch" can use: NAME.diff (NAME = the file of the other lister,
 * the "+++" one) in the other lister's directory, or ARexx: DiffPatch OLD NEW [PATCHFILE].
 *
 * Method ("patience diff"): equal lines get the same number (read_lines, number_lines).  A range of both files is
 * compared by cutting off what is equal at its start and end, then looking for lines that occur exactly once in both
 * files' ranges; the longest series of those that is in the same order on both sides are fixed points, and the gaps
 * between them are compared in the same way.  Where there is no such line, small ranges are solved exactly (longest
 * common subsequence), big ones are shown as replaced.  The memory needed only grows with the number of lines.
 */

#include "dopus.h"

#define CONTEXT   3
#define LCS_CELLS 250000 /* biggest table for the exact method (bytes) */
#define MAXDEPTH  40     /* nested ranges (stack) */

struct dfile {
    char name[FILEBUF_SIZE + 256];
    char *buf;
    long size;
    long lines;
    int binary;  /* has 0 bytes */
    long *start; /* LINES + 1 offsets into BUF */
    long *id;    /* equal lines (of both files) have equal numbers; until number_lines(): the checksum of the line */
};

struct diff {
    struct dfile f[2];
    long *match;        /* line of file 0 -> line of file 1, -1 = removed */
    long *cnt[2], *pos; /* per line number: how often in the range, where in file 1 */
    long *pile, *prev;  /* the longest series (see unique_lines) */
    BPTR out;
    long fill, err;
    char obuf[4096];
};

/* Free everything of D. */
static void free_diff(struct diff *d)
{
    int i;

    for (i = 0; i < 2; i++) {
        if (d->f[i].buf) FreeVec(d->f[i].buf);
        if (d->f[i].start) FreeVec(d->f[i].start);
        if (d->f[i].id) FreeVec(d->f[i].id);
        if (d->cnt[i]) FreeVec(d->cnt[i]);
    }
    if (d->match) FreeVec(d->match);
    if (d->pos) FreeVec(d->pos);
    if (d->pile) FreeVec(d->pile);
    if (d->prev) FreeVec(d->prev);
    FreeVec(d);
}

static long *longs(long n)
{
    return (AllocVec((n + 2) * sizeof(long), MEMF_ANY | MEMF_CLEAR));
}

/* Load file F and find its lines. Returns 0 or an error number. */
static int read_lines(struct dfile *f)
{
    BPTR fh;
    long i, n, *start, *id;
    ULONG h;
    char *p, *end, *line;

    if (!(fh = Open(f->name, MODE_OLDFILE))) return (IoErr());
    Seek(fh, 0, OFFSET_END);
    f->size = Seek(fh, 0, OFFSET_BEGINNING);
    if (f->size < 0) {
        i = IoErr();
        Close(fh);
        return (i ? i : ERROR_SEEK_ERROR);
    }
    if (!(f->buf = AllocVec(f->size + 1, MEMF_ANY))) {
        Close(fh);
        return (ERROR_NO_FREE_STORE);
    }
    n = Read(fh, f->buf, f->size);
    i = IoErr();
    Close(fh);
    if (n != f->size) return ((n < 0 && i) ? i : ERROR_SEEK_ERROR);
    /* few passes and simple loops: a plain 68020 needs its time for a megabyte */
    end = f->buf + f->size;
    for (p = f->buf, n = 1; p < end;)
        if (*p++ == '\n') n++;
    if (!(start = f->start = longs(n)) || !(id = f->id = longs(n))) return (ERROR_NO_FREE_STORE);
    for (p = f->buf; p < end;) {
        *start++ = (line = p) - f->buf;
        h = 0;
        do {
            n = (UBYTE)*p++;
            h = (h << 5) + h + n;
            if (!n) f->binary = 1;
        } while (n != '\n' && p < end);
        *id++ = h + (p - line);
    }
    f->lines = start - f->start;
    *start = f->size;
    return (0);
}

/*
 * Give every line its number: the first line with the same text has the same one. A last line without line feed is
 * different from one with it. Returns how many numbers there are, 0 without memory.
 */
static long number_lines(struct diff *d)
{
    long total = d->f[0].lines + d->f[1].lines, size, *table, ids = 1, l, n, t;
    ULONG h;
    int i;
    struct dfile *f, *g;

    for (size = 256; size < total * 2; size <<= 1);
    if (!(table = longs(size))) return (0); /* entries: 1 + number of the line, file 1 after file 0 */
    for (i = 0; i < 2; i++) {
        f = &d->f[i];
        for (l = 0; l < f->lines; l++) {
            char *p = f->buf + f->start[l];
            long len = f->start[l + 1] - f->start[l];

            h = f->id[l];
            for (n = (h ^ (h >> 15)) & (size - 1); (t = table[n]); n = (n + 1) & (size - 1)) {
                t--;
                g = &d->f[0];
                if (t >= g->lines) t -= (g++)->lines;
                if (g->start[t + 1] - g->start[t] == len && !memcmp(g->buf + g->start[t], p, len)) {
                    f->id[l] = g->id[t];
                    break;
                }
            }
            if (!table[n]) {
                table[n] = 1 + l + (i ? d->f[0].lines : 0);
                f->id[l] = ids++;
            }
        }
    }
    FreeVec(table);
    return (ids);
}

/*
 * Match the lines that occur once in A0..A1-1 of file 0 and once in B0..B1-1 of file 1, as many as possible that are
 * in the same order (longest increasing series of their positions in file 1). Returns how many.
 */
static long unique_lines(struct diff *d, long a0, long a1, long b0, long b1)
{
    long *a = d->f[0].id, *b = d->f[1].id, i, len = 0, lo, hi, mid, p;

    for (i = a0; i < a1; i++) d->cnt[0][a[i]]++;
    for (i = b0; i < b1; i++) {
        d->cnt[1][b[i]]++;
        d->pos[b[i]] = i;
    }
    /* pile[k] = line of file 0 that ends the best series of k + 1 lines; prev = the line before it in its series */
    for (i = a0; i < a1; i++) {
        if (d->cnt[0][a[i]] != 1 || d->cnt[1][a[i]] != 1) continue;
        p = d->pos[a[i]];
        for (lo = 0, hi = len; lo < hi;) {
            mid = (lo + hi) / 2;
            if (d->pos[a[d->pile[mid]]] < p)
                lo = mid + 1;
            else
                hi = mid;
        }
        d->prev[i] = lo ? d->pile[lo - 1] : -1;
        d->pile[lo] = i;
        if (lo == len) len++;
    }
    if (len)
        for (i = d->pile[len - 1]; i >= 0; i = d->prev[i]) d->match[i] = d->pos[a[i]];
    for (i = a0; i < a1; i++) d->cnt[0][a[i]] = 0;
    for (i = b0; i < b1; i++) d->cnt[1][b[i]] = 0;
    return (len);
}

/* The exact method for a small range: longest common subsequence with a table of N * M steps. */
static void exact(struct diff *d, long a0, long a1, long b0, long b1)
{
    long *a = d->f[0].id, *b = d->f[1].id, n = a1 - a0, m = b1 - b0, i, j;
    UBYTE *step;
    UWORD *row, diag, up;

    step = AllocVec(n * m, MEMF_ANY);
    row = AllocVec((m + 1) * sizeof(UWORD), MEMF_ANY | MEMF_CLEAR);
    if (step && row) {
        /* from the end to the start; row[j] = best for the lines from i and j on */
        for (i = n - 1; i >= 0; i--) {
            for (diag = 0, j = m - 1; j >= 0; j--) {
                up = row[j];
                if (a[a0 + i] == b[b0 + j]) {
                    row[j] = diag + 1;
                    step[i * m + j] = 0;
                }
                else if (up >= row[j + 1])
                    step[i * m + j] = 1; /* leave out the line of file 0 */
                else {
                    row[j] = row[j + 1];
                    step[i * m + j] = 2;
                }
                diag = up;
            }
        }
        for (i = j = 0; i < n && j < m;) {
            switch (step[i * m + j]) {
                case 0: d->match[a0 + i++] = b0 + j++; break;
                case 1: i++; break;
                default: j++;
            }
        }
    }
    if (row) FreeVec(row);
    if (step) FreeVec(step);
}

/* Compare lines A0..A1-1 of file 0 with B0..B1-1 of file 1 (see the file header). */
static void compare_range(struct diff *d, long a0, long a1, long b0, long b1, int depth)
{
    long *a = d->f[0].id, *b = d->f[1].id, i, b2;

    while (a0 < a1 && b0 < b1 && a[a0] == b[b0]) d->match[a0++] = b0++;
    while (a0 < a1 && b0 < b1 && a[a1 - 1] == b[b1 - 1]) d->match[--a1] = --b1;
    if (a0 >= a1 || b0 >= b1) return;
    if (depth < MAXDEPTH && unique_lines(d, a0, a1, b0, b1)) {
        while (a0 < a1) {
            for (i = a0; i < a1 && d->match[i] < 0; i++); /* the next fixed point */
            b2 = (i < a1) ? d->match[i] : b1;
            compare_range(d, a0, i, b0, b2, depth + 1);
            a0 = i + 1;
            b0 = b2 + 1;
        }
    }
    else if ((a1 - a0) <= LCS_CELLS / (b1 - b0) && b1 - b0 < 65000 && a1 - a0 < 65000)
        exact(d, a0, a1, b0, b1);
}

/* Output through our own buffer: one dos call per line is slow. LEN = 0 writes what is left. */
static void put(struct diff *d, char *text, long len)
{
    long n;

    do {
        if ((n = sizeof(d->obuf) - d->fill) > len) n = len;
        CopyMem(text, d->obuf + d->fill, n);
        d->fill += n;
        text += n;
        if (d->fill == sizeof(d->obuf) || !len) {
            if (!d->err && d->fill && Write(d->out, d->obuf, d->fill) != d->fill && !(d->err = IoErr()))
                d->err = ERROR_DISK_FULL;
            d->fill = 0;
        }
        len -= n;
    } while (len > 0);
}

/* Write line L of file F with MARK in front. */
static void put_line(struct diff *d, char mark, struct dfile *f, long l)
{
    long len = f->start[l + 1] - f->start[l];

    put(d, &mark, 1);
    put(d, f->buf + f->start[l], len);
    if (f->buf[f->start[l + 1] - 1] != '\n') put(d, "\n\\ No newline at end of file\n", 29);
}

/* "--- name  date" / "+++ name  date" */
static void put_name(struct diff *d, char *mark, char *name)
{
    char date[LEN_DATSTRING], time[LEN_DATSTRING], line[FILEBUF_SIZE + 400];
    struct DateTime dt;
    struct FileInfoBlock *fib;
    BPTR lock;

    date[0] = time[0] = 0;
    if ((fib = AllocDosObject(DOS_FIB, NULL))) {
        if ((lock = Lock(name, ACCESS_READ))) {
            if (Examine(lock, fib)) {
                memset(&dt, 0, sizeof(dt));
                dt.dat_Stamp = fib->fib_Date;
                dt.dat_Format = FORMAT_DOS;
                dt.dat_StrDate = date;
                dt.dat_StrTime = time;
                DateToStr(&dt);
            }
            UnLock(lock);
        }
        FreeDosObject(DOS_FIB, fib);
    }
    lsprintf(line, "%s %s\t%s %s\n", mark, name, date, time);
    put(d, line, strlen(line));
}

/* Write the differences as a unified diff. */
static void put_diff(struct diff *d)
{
    long a = 0, b = 0, a0, b0, a1, b1, i, j, same;
    char line[80];

    put_name(d, "---", d->f[0].name);
    put_name(d, "+++", d->f[1].name);
#define LINE_SAME(x, y) ((x) < d->f[0].lines && (y) < d->f[1].lines && d->match[x] == (y))
    FOREVER
    {
        while (LINE_SAME(a, b)) a++, b++;
        if (a >= d->f[0].lines && b >= d->f[1].lines) break;
        /* a hunk: from CONTEXT lines before the difference to CONTEXT lines after the last one that is close */
        a0 = a - CONTEXT;
        if (a0 < 0) a0 = 0;
        if (b - (a - a0) < 0) a0 = a - b;
        b0 = b - (a - a0);
        for (same = 0, a1 = a, b1 = b; same <= 2 * CONTEXT && (a1 < d->f[0].lines || b1 < d->f[1].lines);) {
            if (LINE_SAME(a1, b1)) {
                a1++, b1++, same++;
                continue;
            }
            same = 0;
            if (a1 < d->f[0].lines && d->match[a1] < 0)
                a1++;
            else
                b1++;
        }
        a = a1;
        b = b1;
        if (same > CONTEXT) {
            a1 -= same - CONTEXT;
            b1 -= same - CONTEXT;
        }
        lsprintf(line, "@@ -%ld,%ld +%ld,%ld @@\n", (a1 > a0) ? a0 + 1 : a0, a1 - a0, (b1 > b0) ? b0 + 1 : b0, b1 - b0);
        put(d, line, strlen(line));
        for (i = a0, j = b0; i < a1 || j < b1;) {
            if (i < a1 && j < b1 && LINE_SAME(i, j)) {
                put_line(d, ' ', &d->f[0], i);
                i++, j++;
            }
            else if (i < a1 && d->match[i] < 0)
                put_line(d, '-', &d->f[0], i++);
            else
                put_line(d, '+', &d->f[1], j++);
        }
    }
    put(d, "", 0);
}

/* The only selected file of lister WIN (SECOND: the second one), NULL if there is none; *COUNT = number selected. */
static struct Directory *selected_file(int win, int second, int *count)
{
    struct Directory *e, *found = NULL;
    int n = 0;

    e = dopus_curwin[win]->firstentry;
    if (!str_pathbuffer[win][0] || (e && e->type == ENTRY_CUSTOM) || dopus_curwin[win]->xai) e = NULL;
    for (; e; e = e->next)
        if (e->selected && ENTRYTYPE(e->type) == ENTRY_FILE && n++ == second) found = e;
    *count = n;
    return (found);
}

/* Find out which two files are meant and put their names into F. Returns 0 if it is not clear. */
static int which_files(struct dfile *f, int rexx)
{
    int win = data_active_window, here, there, dummy;
    struct Directory *e, *o;

    if (rexx && rexx_argcount >= 2) {
        strcpy(f[0].name, rexx_args[0]);
        strcpy(f[1].name, rexx_args[1]);
        return (1);
    }
    e = selected_file(win, 0, &here);
    o = selected_file(1 - win, 0, &there);
    if (here == 2 && !there) {
        o = selected_file(win, 1, &dummy);
        StrCombine(f[1].name, str_pathbuffer[win], o->name, sizeof(f[1].name));
    }
    else if (here == 1 && there <= 1 && str_pathbuffer[1 - win][0])
        StrCombine(f[1].name, str_pathbuffer[1 - win], there ? o->name : e->name, sizeof(f[1].name));
    else
        return (0);
    StrCombine(f[0].name, str_pathbuffer[win], e->name, sizeof(f[0].name));
    return (1);
}

/* A lister that shows a real directory (not a device list, buffer list or archive)? */
static int real_dir(int win)
{
    struct Directory *first = dopus_curwin[win]->firstentry;

    return (str_pathbuffer[win][0] && !dopus_curwin[win]->xai &&
            (!first || (first->type != ENTRY_CUSTOM && ENTRYTYPE(first->type) != ENTRY_DEVICE)));
}

/*
 * DiffPatch: the name of the patch file in PATH. Returns the lister it goes to (to read it again), -1 for an ARexx name,
 * -2 if the user does not want to replace a file that is already there.
 */
static int patch_name(char *path, int size, struct dfile *f, int rexx)
{
    int win = 1 - data_active_window, n;
    char name[40], text[300], *base = FilePart(f[1].name);
    BPTR lock;

    if (rexx && rexx_argcount >= 3) {
        StrCombine(path, rexx_args[2], "", size);
        return (-1);
    }
    if (!real_dir(win)) win = 1 - win;
    /* 30 characters in all, so that it works on every file system */
    if ((n = strlen(base)) > 25) n = 25;
    CopyMem(base, name, n);
    strcpy(name + n, ".diff");
    StrCombine(path, str_pathbuffer[win], name, size);
    if (!rexx && (lock = Lock(path, ACCESS_READ))) {
        UnLock(lock);
        lsprintf(text, globstring[STR_FILE_EXISTS_REPLACE], name);
        if (!simplerequest(text, globstring[STR_REPLACE], str_cancelstring, NULL)) return (-2);
    }
    return (win);
}

/* The commands Diff and DiffPatch (SAVE). ARexx: RESULT = 0 the same, 1 different, -1 nothing compared. */
void diff_files(int rexx, int save)
{
    static int counter;
    struct diff *d;
    long i, ids;
    int err = 0;
    char temp[FILEBUF_SIZE + 256], text[200];
    int win = -1;

    rexx_return_value = -1;
    if (!(d = AllocVec(sizeof(*d), MEMF_ANY | MEMF_CLEAR))) {
        doerror(ERROR_NO_FREE_STORE);
        return;
    }
    if (!which_files(d->f, rexx)) {
        dostatustext(globstring[STR_DIFF_WHICH]);
        DisplayBeep(NULL);
        free_diff(d);
        return;
    }
    dostatustext(globstring[STR_COMPARE_TITLE]);
    if ((err = read_lines(&d->f[0])) || (err = read_lines(&d->f[1]))) {
        free_diff(d);
        doerror(err);
        return;
    }
    {
        char *p = d->f[0].buf, *q = d->f[1].buf, *end = p + ((d->f[0].size < d->f[1].size) ? d->f[0].size : d->f[1].size);

        while (p < end && *p == *q) p++, q++;
        i = p - d->f[0].buf;
    }
    if (i == d->f[0].size && i == d->f[1].size) {
        free_diff(d);
        dostatustext(globstring[STR_DIFF_SAME]);
        rexx_return_value = 0;
        return;
    }
    if (d->f[0].binary || d->f[1].binary) {
        num_printf(text, globstring[STR_DIFF_BINARY], i, i);
        free_diff(d);
        dostatustext(text);
        rexx_return_value = 1;
        return;
    }
    if (!(ids = number_lines(d)) || !(d->match = longs(d->f[0].lines)) || !(d->cnt[0] = longs(ids)) ||
        !(d->cnt[1] = longs(ids)) || !(d->pos = longs(ids)) || !(d->pile = longs(d->f[0].lines)) ||
        !(d->prev = longs(d->f[0].lines))) {
        free_diff(d);
        doerror(ERROR_NO_FREE_STORE);
        return;
    }
    for (i = 0; i < d->f[0].lines; i++) d->match[i] = -1;
    compare_range(d, 0, d->f[0].lines, 0, d->f[1].lines, 0);

    if (save) {
        if ((win = patch_name(temp, sizeof(temp), d->f, rexx)) == -2) {
            free_diff(d);
            okay();
            return;
        }
    }
    else
        lsprintf(temp, "T:dopus%lx_%ld.diff", (long)FindTask(NULL), (long)++counter);
    if ((d->out = Open(temp, MODE_NEWFILE))) {
        put_diff(d);
        err = d->err;
        Close(d->out);
    }
    else if (!(err = IoErr()))
        err = ERROR_OBJECT_NOT_FOUND;
    free_diff(d);
    if (err) {
        DeleteFile(temp);
        doerror(err);
        return;
    }
    rexx_return_value = 1;
    if (save) {
        if (win >= 0) rereadlister(win, SGDFLAGS_CANMOVEEMPTY);
        lsprintf(text, globstring[STR_DIFF_SAVED], FilePart(temp));
        dostatustext(text);
        return;
    }
    okay();
    view_delete_file = 1; /* the viewer deletes it when it is closed */
    if (!viewfile(temp, temp, FUNC_READ, NULL, NULL, 0, 1)) DeleteFile(temp);
    view_delete_file = 0;
}
