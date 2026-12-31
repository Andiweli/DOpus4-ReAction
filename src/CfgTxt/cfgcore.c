/*

cfgcore - Directory Opus 4 configuration <-> text, the reusable part (used by the CfgTxt tool and by ConfigOpus; the Python version is tools/cfgtxt.py,
same text format).  API: cfgcore.h.

Field descriptors (offsets from the compiler) are in the generated cfgfields.h.  Only configuration version 10022 is handled.
The file layout: struct Config | 100 menu function strings | 100 menu name strings | 32 drive function strings | records:
filetypes ("\006F"), button banks ("\003G"), hotkeys ("\005H"); strings are NUL terminated.

*/

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/rdargs.h>
#include <graphics/gfx.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <setjmp.h>
#include <string.h>
#include "dopus/config.h"
#include "cfgcore.h"

#define CONFIG_VERSION_NOW 10022
#define MAXTYPES           200
#define MAXBANKS           32
#define MAXHOTKEYS         128
#define MAXV               160

enum { K_U8 = 1, K_S8, K_U16, K_S16, K_S32, K_U32, K_STR, K_RECT, K_STRUCT, K_PTR };
struct FDesc {
    const char *name;
    int off;
    int kind;
    int nd, d0, d1;
};
#include "cfgfields.h"

/* ---------------------------------------------------------------- errors: fatal ones longjmp back to the API function */
static jmp_buf jb;
static char errbuf[200];
#define FAIL(m)                                                                                                        \
    do {                                                                                                               \
        strcpy(errbuf, m);                                                                                             \
        longjmp(jb, 1);                                                                                                \
    } while (0)
/* Remember the first error of a text conversion ("line LN: WHAT ARG"); later errors are ignored. */
static void perr(int ln, const char *what, const char *arg) /* a text error: remember the first one */
{
    if (!errbuf[0]) sprintf(errbuf, "line %d: %s %s", ln, what, arg ? arg : "");
}

/* ---------------------------------------------------------------- memory */
struct Chunk {
    struct Chunk *next;
    long size;
};
static struct Chunk *chunks;
/*
 * Allocate memory that is freed all at once by xfree_all() (a simple remember list, so error exits cannot
 * leak).
 */
static void *xalloc(long size)
{
    struct Chunk *c = (struct Chunk *)AllocMem(size + sizeof(struct Chunk), MEMF_ANY | MEMF_CLEAR);
    if (!c) FAIL("out of memory");
    c->size = size + sizeof(struct Chunk);
    c->next = chunks;
    chunks = c;
    return (void *)(c + 1);
}
/* Free everything xalloc() handed out. */
static void xfree_all(void)
{
    struct Chunk *c;
    while ((c = chunks)) {
        chunks = c->next;
        FreeMem(c, c->size);
    }
}

/* ---------------------------------------------------------------- growable text buffer */
struct Buf {
    char *p;
    long len, cap;
};
/* Make the growing output buffer B big enough for NEED more bytes. */
static void bgrow(struct Buf *b, long need)
{
    if (b->len + need + 1 > b->cap) {
        long nc = b->cap ? b->cap * 2 : 65536;
        char *np;
        while (nc < b->len + need + 1) nc *= 2;
        np = (char *)xalloc(nc);
        if (b->p) memcpy(np, b->p, b->len);
        b->p = np;
        b->cap = nc;
    }
}
/* Append string S to buffer B. */
static void bput(struct Buf *b, const char *s)
{
    long n = strlen(s);
    bgrow(b, n);
    memcpy(b->p + b->len, s, n);
    b->len += n;
    b->p[b->len] = 0;
}
/* Append number V (UNS = unsigned) to buffer B. */
static void bnum(struct Buf *b, long v, int uns)
{
    char t[24];
    if (uns)
        sprintf(t, "%lu", (unsigned long)v);
    else
        sprintf(t, "%ld", v);
    bput(b, t);
}
/* Append a byte string as a "quoted" string with escapes for special bytes. */
static void bstr(struct Buf *b, const UBYTE *s, int n) /* quoted, up to the first NUL or N bytes */
{
    char t[8];
    int i;
    bput(b, "\"");
    for (i = 0; i < n && s[i]; i++) {
        UBYTE c = s[i];
        if (c == '"')
            bput(b, "\\\"");
        else if (c == '\\')
            bput(b, "\\\\");
        else if (c >= 32 && c < 127) {
            t[0] = c;
            t[1] = 0;
            bput(b, t);
        }
        else {
            sprintf(t, "\\x%02x", (unsigned)c);
            bput(b, t);
        }
    }
    bput(b, "\"");
}
/* bstr() for a 0-terminated string. */
static void bstrz(struct Buf *b, const UBYTE *s)
{
    bstr(b, s ? s : (const UBYTE *)"", s ? strlen((const char *)s) : 0);
}

/* ---------------------------------------------------------------- the model */
struct FT {
    UBYTE w[sizeof(struct wr_dopusfiletype)];
    UBYTE *recog, *fn[FILETYPE_FUNCNUM], *icon;
};
struct BK {
    UBYTE g[GADCOUNT][sizeof(struct newdopusfunction)];
    UBYTE *fn[GADCOUNT], *nm[GADCOUNT];
};
struct HK {
    UBYTE h[sizeof(struct dopushotkey)];
    UBYTE *fn;
};

static UBYTE *cfg; /* struct Config, MENUCOUNT/DRIVECOUNT entries inside */
static UBYTE *menufn[MENUCOUNT], *menunm[MENUCOUNT], *drvfn[DRIVECOUNT];
static struct FT *types;
static int ntypes;
static struct BK *banks;
static int nbanks;
static struct HK *hkeys;
static int nhk;

/* What an unused slot looks like.  Built-in defaults; a configuration's own (its most common empty entry) is written as [menu default] /
   [drive default] / [button default] and replaces these (see choose_defaults() / scan_defaults()). */
static struct newdopusfunction tmpl_menu, tmpl_btn;
static struct dopusfunction tmpl_drv;
/* The default button/menu/drive entries, used to leave out values that are equal to the defaults. */
static void builtin_templates(void)
{
    memset(&tmpl_menu, 0, sizeof(tmpl_menu));
    tmpl_menu.stack = 4000;
    tmpl_menu.key = 255;
    tmpl_menu.delay = 2;
    tmpl_menu.bpen = 1;
    tmpl_btn = tmpl_menu;
    memset(&tmpl_drv, 0, sizeof(tmpl_drv));
    tmpl_drv.key = 255;
    tmpl_drv.fpen = 1;
}
static void fill_blank_menu(struct newdopusfunction *e)
{
    *e = tmpl_menu;
    e->name = NULL;
    e->function = NULL;
}
static void fill_blank_btn(struct newdopusfunction *e)
{
    *e = tmpl_btn;
    e->name = NULL;
    e->function = NULL;
}
static void fill_blank_drive(struct dopusfunction *e)
{
    *e = tmpl_drv;
    e->function = NULL;
}

/* Empty the in-memory configuration model. */
static void reset_model(void)
{
    int i;
    cfg = (UBYTE *)xalloc(sizeof(struct Config));
    memset(menufn, 0, sizeof(menufn));
    memset(menunm, 0, sizeof(menunm));
    memset(drvfn, 0, sizeof(drvfn));
    types = (struct FT *)xalloc(sizeof(struct FT) * MAXTYPES);
    ntypes = 0;
    banks = (struct BK *)xalloc(sizeof(struct BK) * MAXBANKS);
    nbanks = 0;
    hkeys = (struct HK *)xalloc(sizeof(struct HK) * MAXHOTKEYS);
    nhk = 0;
    for (i = 0; i < MENUCOUNT; i++) fill_blank_menu(&((struct Config *)cfg)->menu[i]);
    for (i = 0; i < DRIVECOUNT; i++) fill_blank_drive(&((struct Config *)cfg)->drive[i]);
    ((struct Config *)cfg)->magic = 0xFACE;
}

/* ---------------------------------------------------------------- binary files */
/* Copy a string into xalloc() memory. */
static UBYTE *cstring(UBYTE *data, long len, long *pos) /* NUL terminated string at *pos; the pointer is into DATA */
{
    UBYTE *s = data + *pos;
    long p = *pos;
    while (p < len && data[p]) p++;
    if (p >= len) FAIL("truncated file");
    *pos = p + 1;
    return s;
}

/* Parse a binary DirectoryOpus.CFG into the in-memory model (fixed part + banks, file types, hotkeys). */
static void read_cfg(UBYTE *data, long len)
{
    long pos;
    int i, k;

    reset_model();
    if (len < (long)sizeof(struct Config)) FAIL("file too short");
    memcpy(cfg, data, sizeof(struct Config));
    if (((struct Config *)cfg)->magic != 0xFACE || ((struct Config *)cfg)->version != CONFIG_VERSION_NOW) {
        sprintf(errbuf, "not a version %d configuration (version %d)", CONFIG_VERSION_NOW,
                (int)((struct Config *)cfg)->version);
        longjmp(jb, 1);
    }
    pos = sizeof(struct Config);
    for (i = 0; i < MENUCOUNT; i++) menufn[i] = cstring(data, len, &pos);
    for (i = 0; i < MENUCOUNT; i++) menunm[i] = cstring(data, len, &pos);
    for (i = 0; i < DRIVECOUNT; i++) drvfn[i] = cstring(data, len, &pos);
    while (pos < len) {
        UBYTE t0 = data[pos], t1 = data[pos + 1];
        pos += 2;
        if (t0 == 6 && t1 == 'F') {
            struct FT *t;
            if (ntypes >= MAXTYPES) FAIL("too many filetypes");
            t = &types[ntypes++];
            memcpy(t->w, data + pos, sizeof(t->w));
            pos += sizeof(t->w);
            t->recog = cstring(data, len, &pos);
            for (k = 0; k < FILETYPE_FUNCNUM; k++) t->fn[k] = cstring(data, len, &pos);
            t->icon = cstring(data, len, &pos);
        }
        else if (t0 == 3 && t1 == 'G') {
            struct BK *b;
            if (nbanks >= MAXBANKS) FAIL("too many button banks");
            b = &banks[nbanks++];
            for (i = 0; i < GADCOUNT; i++) {
                memcpy(b->g[i], data + pos, sizeof(struct newdopusfunction));
                pos += sizeof(struct newdopusfunction);
            }
            for (i = 0; i < GADCOUNT; i++) b->fn[i] = cstring(data, len, &pos);
            for (i = 0; i < GADCOUNT; i++) b->nm[i] = cstring(data, len, &pos);
        }
        else if (t0 == 5 && t1 == 'H') {
            struct HK *h;
            if (nhk >= MAXHOTKEYS) FAIL("too many hotkeys");
            h = &hkeys[nhk++];
            memcpy(h->h, data + pos, sizeof(h->h));
            pos += sizeof(h->h);
            h->fn = cstring(data, len, &pos);
        }
        else {
            sprintf(errbuf, "unknown record %d,%d at %ld", (int)t0, (int)t1, pos - 2);
            longjmp(jb, 1);
        }
    }
}

/* Append raw bytes to the binary output. */
static void bout(struct Buf *b, const void *p, long n)
{
    bgrow(b, n);
    memcpy(b->p + b->len, p, n);
    b->len += n;
    b->p[b->len] = 0;
}
/* Append a 0-terminated string (with its terminator) to the binary output. */
static void bzstr(struct Buf *b, const UBYTE *s)
{
    if (s) bout(b, s, strlen((const char *)s));
    bout(b, "", 1);
    b->len += 0;
}

/* Write the model back as a binary configuration file in exactly the original layout. */
static void write_cfg(struct Buf *o)
{
    int i, k;
    struct Config *c = (struct Config *)cfg;
    static UBYTE zero4[4] = { 0, 0, 0, 0 };
    /* 10 KB: on the heap - on the stack it overflowed the 4 KB default Shell stack and froze the Amiga */
    UBYTE *tmp = (UBYTE *)xalloc(sizeof(struct Config));

    memcpy(tmp, cfg, sizeof(struct Config));
    for (i = 0; i < MENUCOUNT; i++) {
        ((struct Config *)tmp)->menu[i].name = NULL;
        ((struct Config *)tmp)->menu[i].function = NULL;
    }
    for (i = 0; i < DRIVECOUNT; i++) ((struct Config *)tmp)->drive[i].function = NULL;
    bout(o, tmp, sizeof(struct Config));
    for (i = 0; i < MENUCOUNT; i++) bzstr(o, menufn[i]);
    for (i = 0; i < MENUCOUNT; i++) bzstr(o, menunm[i]);
    for (i = 0; i < DRIVECOUNT; i++) bzstr(o, drvfn[i]);
    for (i = 0; i < ntypes; i++) {
        struct FT *t = &types[i];
        UBYTE w[sizeof(struct wr_dopusfiletype)];
        memcpy(w, t->w, sizeof(w));
        ((struct wr_dopusfiletype *)w)->next = NULL;
        bout(o, "\006F", 2);
        bout(o, w, sizeof(w));
        bzstr(o, t->recog);
        for (k = 0; k < FILETYPE_FUNCNUM; k++) bzstr(o, t->fn[k]);
        bzstr(o, t->icon);
    }
    for (i = 0; i < nbanks; i++) {
        struct BK *b = &banks[i];
        bout(o, "\003G", 2);
        for (k = 0; k < GADCOUNT; k++) {
            UBYTE g[sizeof(struct newdopusfunction)];
            memcpy(g, b->g[k], sizeof(g));
            ((struct newdopusfunction *)g)->name = NULL;
            ((struct newdopusfunction *)g)->function = NULL;
            bout(o, g, sizeof(g));
        }
        for (k = 0; k < GADCOUNT; k++) bzstr(o, b->fn[k]);
        for (k = 0; k < GADCOUNT; k++) bzstr(o, b->nm[k]);
    }
    for (i = 0; i < nhk; i++) {
        UBYTE h[sizeof(struct dopushotkey)];
        memcpy(h, hkeys[i].h, sizeof(h));
        ((struct dopushotkey *)h)->next = NULL;
        ((struct dopushotkey *)h)->func.function = NULL;
        bout(o, "\005H", 2);
        bout(o, h, sizeof(h));
        bzstr(o, hkeys[i].fn);
    }
    (void)c;
    (void)zero4;
}

/* ---------------------------------------------------------------- text: dump */
/* Size in bytes of one element of a field of KIND (byte, word, long). */
static int elemsize(int kind)
{
    switch (kind) {
        case K_U8:
        case K_S8: return 1;
        case K_U16:
        case K_S16: return 2;
        default: return 4;
    }
}
/* Read a number of KIND from memory P (big-endian, as the 68k stores it). */
static long getnum(const UBYTE *p, int kind)
{
    switch (kind) {
        case K_U8: return *p;
        case K_S8: return (signed char)*p;
        case K_U16: return *(const UWORD *)p;
        case K_S16: return *(const WORD *)p;
        case K_S32: return *(const LONG *)p;
        default: return (long)*(const ULONG *)p;
    }
}
/* Append N numbers of KIND from P as "a, b, c". */
static void putnums(struct Buf *b, const UBYTE *p, int kind, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        if (i) bput(b, ", ");
        bnum(b, getnum(p + i * elemsize(kind), kind), kind == K_U32);
    }
}
/* Is field NAME in the SKIP list (fields written separately)? */
static int skipped(const char *name, const char **skip)
{
    for (; skip && *skip; skip++)
        if (!strcmp(*skip, name)) return 1;
    return 0;
}
/* Total size of field F in bytes. */
static int field_bytes(const struct FDesc *f)
{
    switch (f->kind) {
        case K_STR: return (f->nd > 1) ? f->d0 * f->d1 : f->d0;
        case K_RECT: return 8 * ((f->nd > 0) ? f->d0 : 1);
        default: {
            int n = (f->nd == 0) ? 1 : (f->nd == 1) ? f->d0 : f->d0 * f->d1;
            return n * elemsize(f->kind);
        }
    }
}
/* Are all N bytes at P zero? */
static int allzero(const UBYTE *p, int n)
{
    while (n-- > 0)
        if (*p++) return 0;
    return 1;
}

/*
 * Write the fields of a structure as "name = value" lines, driven by the field descriptor table (cfgfields.h),
 * so the text format follows the structure automatically.
 */
static void dump_fields(struct Buf *b, const UBYTE *base, const struct FDesc *tab, const char **skip)
{
    const struct FDesc *f;
    char key[48];
    int i, n;

    for (f = tab; f->name; f++) {
        const UBYTE *p = base + f->off;
        if (f->kind == K_PTR || f->kind == K_STRUCT || skipped(f->name, skip)) continue;
        if ((!strncmp(f->name, "pad", 3) || !strcmp(f->name, "morepadding")) && allzero(p, field_bytes(f))) continue;
        switch (f->kind) {
            case K_STR:
                if (f->nd > 1) {
                    for (i = 0; i < f->d0; i++) {
                        sprintf(key, "%s.%d = ", f->name, i);
                        bput(b, key);
                        bstr(b, p + i * f->d1, f->d1);
                        bput(b, "\n");
                    }
                }
                else {
                    sprintf(key, "%s = ", f->name);
                    bput(b, key);
                    bstr(b, p, f->d0);
                    bput(b, "\n");
                }
                break;
            case K_RECT:
                n = (f->nd > 0) ? f->d0 : 1;
                for (i = 0; i < n; i++) {
                    sprintf(key, "%s.%d = ", f->name, i);
                    bput(b, key);
                    putnums(b, p + i * 8, K_S16, 4);
                    bput(b, "\n");
                }
                break;
            default:
                if (f->nd == 2) {
                    for (i = 0; i < f->d0; i++) {
                        sprintf(key, "%s.%d = ", f->name, i);
                        bput(b, key);
                        putnums(b, p + i * f->d1 * elemsize(f->kind), f->kind, f->d1);
                        bput(b, "\n");
                    }
                }
                else {
                    sprintf(key, "%s = ", f->name);
                    bput(b, key);
                    putnums(b, p, f->kind, (f->nd == 0) ? 1 : f->d0);
                    bput(b, "\n");
                }
        }
    }
}

/* Is button/menu entry E identical to template T? */
static int same_nf(const struct newdopusfunction *e, const struct newdopusfunction *t)
{
    return e->which == t->which && e->stack == t->stack && e->key == t->key && e->qual == t->qual &&
           e->type == t->type && e->pri == t->pri && e->delay == t->delay && e->fpen == t->fpen && e->bpen == t->bpen &&
           e->pad == t->pad && e->pad2[0] == t->pad2[0] && e->pad2[1] == t->pad2[1] && e->pad2[2] == t->pad2[2];
}
/* Is drive entry E identical to template T? */
static int same_df(const struct dopusfunction *e, const struct dopusfunction *t)
{
    return e->which == t->which && e->stack == t->stack && e->key == t->key && e->qual == t->qual &&
           e->type == t->type && e->pri == t->pri && e->delay == t->delay && e->fpen == t->fpen && e->bpen == t->bpen &&
           e->pad == t->pad;
}
static int
blank_menu(const struct newdopusfunction *e, const UBYTE *name, const UBYTE *fn, const struct newdopusfunction *t)
{
    return (!name || !name[0]) && (!fn || !fn[0]) && same_nf(e, t);
}
static int blank_drive(const struct dopusfunction *e, const UBYTE *fn)
{
    return !e->name[0] && (!fn || !fn[0]) && same_df(e, &tmpl_drv);
}

/* the most common numeric setting among the EMPTY entries (no name, no function); the first of equals wins; unchanged if there are none */
#define MAXTMPL 256
static void choose_menu_default(struct newdopusfunction *out, int which)
{
    static struct newdopusfunction cand[MAXTMPL];
    static int cnt[MAXTMPL];
    int n = 0, i, k, b, total = 0;
    struct newdopusfunction *e;

    if (which == 0)
        total = MENUCOUNT;
    else
        for (i = 0; i < nbanks; i++) total += GADCOUNT;
    for (i = 0; i < total; i++) {
        const UBYTE *nm, *fn;
        if (which == 0) {
            e = &((struct Config *)cfg)->menu[i];
            nm = menunm[i];
            fn = menufn[i];
        }
        else {
            int bi = i / GADCOUNT, gi = i % GADCOUNT;
            e = (struct newdopusfunction *)banks[bi].g[gi];
            nm = banks[bi].nm[gi];
            fn = banks[bi].fn[gi];
        }
        if ((nm && nm[0]) || (fn && fn[0])) continue;
        for (k = 0; k < n; k++)
            if (same_nf(&cand[k], e)) break;
        if (k == n && n < MAXTMPL) {
            cand[n] = *e;
            cnt[n] = 0;
            n++;
        }
        if (k < n) cnt[k]++;
    }
    if (!n) return;
    b = 0;
    for (k = 1; k < n; k++)
        if (cnt[k] > cnt[b]) b = k;
    *out = cand[b];
    out->name = NULL;
    out->function = NULL;
}
static void choose_defaults(void)
{
    struct dopusfunction *d = ((struct Config *)cfg)->drive;
    static struct dopusfunction dc[DRIVECOUNT];
    static int dn[DRIVECOUNT];
    int i, k, n = 0, b;

    builtin_templates();
    choose_menu_default(&tmpl_menu, 0);
    choose_menu_default(&tmpl_btn, 1);
    for (i = 0; i < DRIVECOUNT; i++) {
        if (d[i].name[0] || (drvfn[i] && drvfn[i][0])) continue;
        for (k = 0; k < n; k++)
            if (same_df(&dc[k], &d[i])) break;
        if (k == n) {
            dc[n] = d[i];
            dn[n] = 0;
            n++;
        }
        dn[k]++;
    }
    if (n) {
        b = 0;
        for (k = 1; k < n; k++)
            if (dn[k] > dn[b]) b = k;
        tmpl_drv = dc[b];
        tmpl_drv.function = NULL;
    }
}

/*
 * Write the whole configuration as text: only values that differ from the defaults, then the buttons, menus,
 * file types and hotkeys.
 */
static void dump_text(struct Buf *b)
{
    static const char *skipcfg[] = { "menu", "drive", "version", "magic", NULL };
    static const char *skipfn[] = { "name", "function", NULL };
    static const char *skiphk[] = { "func", NULL };
    struct Config *c = (struct Config *)cfg;
    char t[64];
    int i, k;

    bput(b, "; Directory Opus 4 configuration - text form of DirectoryOpus.CFG (version 10022).\n");
    bput(b, "; Edit with any text editor, then convert back with  cfgtxt build.  Strings are \"quoted\"; \\xNN is a "
            "byte given in hex;\n");
    bput(b, "; sections that are left out (blank menu entries, buttons, drives) keep their default (blank) value.\n\n");
    choose_defaults();
    bput(b, "[config]\n");
    dump_fields(b, cfg, fields_Config, skipcfg);
    sprintf(t, "version = %d\n\n", (int)c->version);
    bput(b, t);
    bput(b, "[menu default]\n");
    dump_fields(b, (UBYTE *)&tmpl_menu, fields_newdopusfunction, skipfn);
    bput(b, "\n");
    bput(b, "[drive default]\n");
    dump_fields(b, (UBYTE *)&tmpl_drv, fields_dopusfunction, skipfn);
    bput(b, "\n");
    bput(b, "[button default]\n");
    dump_fields(b, (UBYTE *)&tmpl_btn, fields_newdopusfunction, skipfn);
    bput(b, "\n");
    for (i = 0; i < MENUCOUNT; i++) {
        struct newdopusfunction *e = &c->menu[i];
        if (blank_menu(e, menunm[i], menufn[i], &tmpl_menu)) continue;
        sprintf(t, "[menu %d]\nname = ", i);
        bput(b, t);
        bstrz(b, menunm[i]);
        bput(b, "\nfunction = ");
        bstrz(b, menufn[i]);
        bput(b, "\n");
        dump_fields(b, (UBYTE *)e, fields_newdopusfunction, skipfn);
        bput(b, "\n");
    }
    for (i = 0; i < DRIVECOUNT; i++) {
        struct dopusfunction *e = &c->drive[i];
        if (blank_drive(e, drvfn[i])) continue;
        sprintf(t, "[drive %d]\nname = ", i);
        bput(b, t);
        bstr(b, (UBYTE *)e->name, sizeof(e->name));
        bput(b, "\nfunction = ");
        bstrz(b, drvfn[i]);
        bput(b, "\n");
        dump_fields(b, (UBYTE *)e, fields_dopusfunction, skipfn);
        bput(b, "\n");
    }
    for (i = 0; i < ntypes; i++) {
        struct FT *ft = &types[i];
        bput(b, "[filetype]\n");
        dump_fields(b, ft->w, fields_wr_dopusfiletype, NULL);
        bput(b, "recognition = ");
        bstrz(b, ft->recog);
        bput(b, "\n");
        for (k = 0; k < FILETYPE_FUNCNUM; k++) {
            sprintf(t, "function.%d = ", k);
            bput(b, t);
            bstrz(b, ft->fn[k]);
            bput(b, "\n");
        }
        bput(b, "iconpath = ");
        bstrz(b, ft->icon);
        bput(b, "\n\n");
    }
    for (i = 0; i < nbanks; i++) {
        struct BK *bk = &banks[i];
        sprintf(t, "[bank %d]\n\n", i);
        bput(b, t);
        for (k = 0; k < GADCOUNT; k++) {
            struct newdopusfunction *g = (struct newdopusfunction *)bk->g[k];
            if (blank_menu(g, bk->nm[k], bk->fn[k], &tmpl_btn)) continue;
            sprintf(t, "[button %d.%d]\nname = ", i, k);
            bput(b, t);
            bstrz(b, bk->nm[k]);
            bput(b, "\nfunction = ");
            bstrz(b, bk->fn[k]);
            bput(b, "\n");
            dump_fields(b, bk->g[k], fields_newdopusfunction, skipfn);
            bput(b, "\n");
        }
    }
    for (i = 0; i < nhk; i++) {
        struct dopushotkey *h = (struct dopushotkey *)hkeys[i].h;
        bput(b, "[hotkey]\n");
        dump_fields(b, hkeys[i].h, fields_dopushotkey, skiphk);
        bput(b, "function = ");
        bstrz(b, hkeys[i].fn);
        bput(b, "\n");
        dump_fields(b, (UBYTE *)&h->func, fields_dopusfunction, skipfn);
        bput(b, "name_func = ");
        bstr(b, (UBYTE *)h->func.name, sizeof(h->func.name));
        bput(b, "\n\n");
    }
}

/* ---------------------------------------------------------------- text: parse */
struct Val {
    int isstr;
    long n;
    UBYTE *s;
};
static int nvals;
static struct Val vals[MAXV];

/* Value of hex digit C, -1 if it is none. */
static int hexv(int c)
{
    return (c >= '0' && c <= '9')   ? c - '0'
           : (c >= 'a' && c <= 'f') ? c - 'a' + 10
           : (c >= 'A' && c <= 'F') ? c - 'A' + 10
                                    : -1;
}

/* parse "a, b, "str", ..." into vals[]; returns 0 on error */
/* Parse a "value, value, ..." list (numbers, "strings", hex bytes) for one field. */
static int parse_values(char *s)
{
    nvals = 0;
    for (;;) {
        while (*s == ' ' || *s == '\t' || *s == ',') s++;
        if (!*s) break;
        if (nvals >= MAXV) return 0;
        if (*s == '"') {
            UBYTE *o = (UBYTE *)xalloc(strlen(s) + 1);
            int n = 0;
            s++;
            while (*s && *s != '"') {
                if (*s == '\\' && s[1]) {
                    if (s[1] == 'x' && hexv(s[2]) >= 0 && hexv(s[3]) >= 0) {
                        o[n++] = hexv(s[2]) * 16 + hexv(s[3]);
                        s += 4;
                    }
                    else {
                        o[n++] = s[1];
                        s += 2;
                    }
                }
                else
                    o[n++] = *s++;
            }
            if (*s != '"') return 0;
            s++;
            o[n] = 0;
            vals[nvals].isstr = 1;
            vals[nvals].s = o;
            vals[nvals].n = n;
            nvals++;
        }
        else {
            char *e;
            int neg = 0;
            unsigned long u;
            if (*s == '-') {
                neg = 1;
                s++;
            }
            u = strtoul(s, &e, 0);
            if (e == s) return 0;
            vals[nvals].isstr = 0;
            vals[nvals].n = neg ? -(long)u : (long)u;
            vals[nvals].s = NULL;
            nvals++;
            s = e;
        }
    }
    return 1;
}

/* Store number V of KIND at P (big-endian). */
static void putnum(UBYTE *p, int kind, long v)
{
    switch (elemsize(kind)) {
        case 1: *p = (UBYTE)v; break;
        case 2: *(UWORD *)p = (UWORD)v; break;
        default: *(ULONG *)p = (ULONG)v;
    }
}

/* store vals[] into field KEY ("name" or "name.row") of the struct at BASE; returns 0 if the field is unknown */
/* Store a parsed value into the field it names. */
static int set_field(UBYTE *base, const struct FDesc *tab, const char *key)
{
    char name[48];
    const struct FDesc *f;
    int row = -1, i;
    const char *dot = strchr(key, '.');

    if (dot) {
        strncpy(name, key, dot - key);
        name[dot - key] = 0;
        row = atoi(dot + 1);
    }
    else
        strcpy(name, key);
    if (!strcmp(name, "pad4")) strcpy(name, "listgrid"); /* its name in the files of older versions */
    if (!strcmp(name, "pad8")) strcpy(name, "lookflags");
    for (f = tab; f->name; f++)
        if (!strcmp(f->name, name)) break;
    if (!f->name || f->kind == K_PTR || f->kind == K_STRUCT) return 0;
    switch (f->kind) {
        case K_STR: {
            int len = (f->nd > 1) ? f->d1 : f->d0;
            UBYTE *dst = base + f->off + ((f->nd > 1 && row >= 0) ? row * len : 0);
            memset(dst, 0, len);
            if (nvals > 0 && vals[0].isstr) memcpy(dst, vals[0].s, (vals[0].n >= len) ? len - 1 : vals[0].n);
            return 1;
        }
        case K_RECT: {
            UBYTE *dst = base + f->off + ((row >= 0) ? row * 8 : 0);
            for (i = 0; i < 4 && i < nvals; i++) *(WORD *)(dst + i * 2) = (WORD)vals[i].n;
            return 1;
        }
        default: {
            int es = elemsize(f->kind);
            int cols = (f->nd == 2) ? f->d1 : (f->nd == 1) ? f->d0 : 1;
            UBYTE *dst = base + f->off + ((f->nd == 2 && row >= 0) ? row * cols * es : 0);
            for (i = 0; i < nvals && i < cols; i++) putnum(dst + i * es, f->kind, vals[i].n);
            return 1;
        }
    }
}

/* Make sure button bank A exists in the model. */
static void ensure_bank(int a)
{
    while (nbanks <= a) {
        int k;
        for (k = 0; k < GADCOUNT; k++) fill_blank_btn((struct newdopusfunction *)banks[nbanks].g[k]);
        nbanks++;
    }
}

/* The current parsed value as a string (xalloc() copy). */
static UBYTE *vstr(void)
{
    return (nvals > 0 && vals[0].isstr) ? vals[0].s : (UBYTE *)"";
}

/* pass 1: the [menu default] / [drive default] / [button default] blocks (on a COPY of the text) */
/* Remember the default entries so that missing ones in the text get them. */
static void scan_defaults(char *text)
{
    char *p = text;
    int target = 0; /* 1 menu, 2 drive, 3 button */

    builtin_templates();
    while (*p) {
        char *eol = strchr(p, '\n'), *line = p, *c, *eq;
        int inq = 0;
        if (eol) {
            *eol = 0;
            p = eol + 1;
        }
        else
            p += strlen(p);
        for (c = line; *c; c++) {
            if (*c == '\\' && inq && c[1]) {
                c++;
                continue;
            }
            if (*c == '"')
                inq = !inq;
            else if (*c == ';' && !inq) {
                *c = 0;
                break;
            }
        }
        while (*line == ' ' || *line == '\t' || *line == '\r') line++;
        if (!*line) continue;
        if (*line == '[') {
            target = !strncmp(line, "[menu default]", 14)     ? 1
                     : !strncmp(line, "[drive default]", 15)  ? 2
                     : !strncmp(line, "[button default]", 16) ? 3
                                                              : 0;
            continue;
        }
        if (!target || !(eq = strchr(line, '='))) continue;
        {
            char *key = line, *val = eq + 1, *kend = eq;
            while (kend > key && (kend[-1] == ' ' || kend[-1] == '\t')) kend--;
            *kend = 0;
            while (*val == ' ' || *val == '\t') val++;
            if (!parse_values(val)) continue;
            if (target == 2)
                set_field((UBYTE *)&tmpl_drv, fields_dopusfunction, key);
            else
                set_field((UBYTE *)(target == 1 ? &tmpl_menu : &tmpl_btn), fields_newdopusfunction, key);
        }
    }
}

/* Read a configuration text file into the model, line by line; errors are reported with the line number. */
static int parse_text(char *text)
{
    char *p = text, *line;
    int ln = 0, sect = 0, cur = 0, errors = 0;
    struct newdopusfunction *me = NULL;
    struct dopusfunction *de = NULL;
    struct FT *ft = NULL;
    struct HK *hk = NULL;
    UBYTE **fnp = NULL, **nmp = NULL;
    int curbank = -1;

    { /* pass 1 on a copy: the default (blank) slot settings */
        char *copy = (char *)xalloc(strlen(text) + 2);
        strcpy(copy, text);
        scan_defaults(copy);
    }
    reset_model();
    while (*p) {
        char *eol = strchr(p, '\n'), *c, *eq;
        int inq = 0;
        line = p;
        ++ln;
        if (eol) {
            *eol = 0;
            p = eol + 1;
        }
        else
            p += strlen(p);
        for (c = line; *c; c++) { /* comment outside quotes */
            if (*c == '\\' && inq && c[1]) {
                c++;
                continue;
            }
            if (*c == '"')
                inq = !inq;
            else if (*c == ';' && !inq) {
                *c = 0;
                break;
            }
        }
        while (*line == ' ' || *line == '\t' || *line == '\r') line++;
        c = line + strlen(line);
        while (c > line && (c[-1] == ' ' || c[-1] == '\t' || c[-1] == '\r')) *--c = 0;
        if (!*line) continue;
        if (*line == '[') {
            int a = 0, b = 0;
            cur = 0;
            sect = 0;
            if (strstr(line, " default]")) {
                sect = 8;
            } /* read in pass 1 */
            else if (!strncmp(line, "[config]", 8)) {
                sect = 1;
            }
            else if (sscanf(line, "[menu %d]", &a) == 1 && a >= 0 && a < MENUCOUNT) {
                sect = 2;
                me = &((struct Config *)cfg)->menu[a];
                fnp = &menufn[a];
                nmp = &menunm[a];
            }
            else if (sscanf(line, "[drive %d]", &a) == 1 && a >= 0 && a < DRIVECOUNT) {
                sect = 3;
                de = &((struct Config *)cfg)->drive[a];
                fnp = &drvfn[a];
            }
            else if (!strncmp(line, "[filetype]", 10)) {
                if (ntypes >= MAXTYPES) {
                    perr(ln, "too many filetypes", NULL);
                    return 0;
                }
                ft = &types[ntypes++];
                memset(ft, 0, sizeof(*ft));
                ft->recog = (UBYTE *)"";
                ft->icon = (UBYTE *)"";
                {
                    int k;
                    for (k = 0; k < FILETYPE_FUNCNUM; k++) ft->fn[k] = (UBYTE *)"";
                }
                sect = 4;
            }
            else if (sscanf(line, "[bank %d]", &a) == 1 && a >= 0 && a < MAXBANKS) {
                ensure_bank(a);
                sect = 5;
                curbank = a;
            }
            else if (sscanf(line, "[button %d.%d]", &a, &b) == 2 && a >= 0 && a < MAXBANKS && b >= 0 && b < GADCOUNT) {
                ensure_bank(a);
                me = (struct newdopusfunction *)banks[a].g[b];
                fnp = &banks[a].fn[b];
                nmp = &banks[a].nm[b];
                sect = 6;
                curbank = a;
            }
            else if (!strncmp(line, "[hotkey]", 8)) {
                if (nhk >= MAXHOTKEYS) {
                    perr(ln, "too many hotkeys", NULL);
                    return 0;
                }
                hk = &hkeys[nhk++];
                memset(hk, 0, sizeof(*hk));
                hk->fn = (UBYTE *)"";
                fill_blank_drive(&((struct dopushotkey *)hk->h)->func);
                sect = 7;
            }
            else {
                perr(ln, "unknown section", line);
                errors++;
            }
            (void)cur;
            (void)curbank;
            continue;
        }
        if (sect == 8) continue;
        if (!(eq = strchr(line, '='))) {
            perr(ln, "expected key = value", NULL);
            errors++;
            continue;
        }
        {
            char *key = line, *val = eq + 1, *kend = eq;
            while (kend > key && (kend[-1] == ' ' || kend[-1] == '\t')) kend--;
            *kend = 0;
            while (*val == ' ' || *val == '\t') val++;
            if (!parse_values(val)) {
                perr(ln, "bad value", NULL);
                errors++;
                continue;
            }
            switch (sect) {
                case 1:
                    if (!strcmp(key, "version"))
                        ((struct Config *)cfg)->version = (UWORD)(nvals ? vals[0].n : CONFIG_VERSION_NOW);
                    else if (!set_field(cfg, fields_Config, key)) {
                        perr(ln, "unknown field", key);
                        errors++;
                    }
                    break;
                case 2:
                case 6:
                    if (!strcmp(key, "name"))
                        *nmp = vstr();
                    else if (!strcmp(key, "function"))
                        *fnp = vstr();
                    else if (!set_field((UBYTE *)me, fields_newdopusfunction, key)) {
                        perr(ln, "unknown field", key);
                        errors++;
                    }
                    break;
                case 3:
                    if (!strcmp(key, "function"))
                        *fnp = vstr();
                    else if (!set_field((UBYTE *)de, fields_dopusfunction, key)) {
                        perr(ln, "unknown field", key);
                        errors++;
                    }
                    break;
                case 4:
                    if (!strcmp(key, "recognition"))
                        ft->recog = vstr();
                    else if (!strncmp(key, "function.", 9)) {
                        int k = atoi(key + 9);
                        if (k >= 0 && k < FILETYPE_FUNCNUM) ft->fn[k] = vstr();
                    }
                    else if (!strcmp(key, "iconpath"))
                        ft->icon = vstr();
                    else if (!set_field(ft->w, fields_wr_dopusfiletype, key)) {
                        perr(ln, "unknown field", key);
                        errors++;
                    }
                    break;
                case 7: {
                    struct dopushotkey *h = (struct dopushotkey *)hk->h;
                    if (!strcmp(key, "function"))
                        hk->fn = vstr();
                    else if (!strcmp(key, "name_func")) {
                        memset(h->func.name, 0, sizeof(h->func.name));
                        if (nvals && vals[0].isstr)
                            memcpy(h->func.name, vals[0].s,
                                   (vals[0].n >= (long)sizeof(h->func.name)) ? sizeof(h->func.name) - 1 : vals[0].n);
                    }
                    else if (set_field(hk->h, fields_dopushotkey, key)) { /* code, qualifier, name */
                    }
                    else if (!set_field((UBYTE *)&h->func, fields_dopusfunction, key)) {
                        perr(ln, "unknown field", key);
                        errors++;
                    }
                    break;
                }
                default: perr(ln, "entry outside a section", NULL); errors++;
            }
        }
    }
    (void)fnp;
    (void)nmp;
    return errors == 0;
}


/* ---------------------------------------------------------------- API */
const char *cfgcore_error(void)
{
    return errbuf;
}
void cfgcore_free(void)
{
    xfree_all();
    chunks = NULL;
}
void *cfgcore_alloc(long size)
{
    return xalloc(size);
}

/* Public entry: binary configuration in memory -> text. */
int cfgcore_dump(const UBYTE *data, long len, struct CfgBuf *out)
{
    errbuf[0] = 0;
    if (setjmp(jb)) return 0;
    read_cfg((UBYTE *)data, len);
    dump_text((struct Buf *)out);
    return 1;
}

/* Public entry: text -> binary configuration in memory. */
int cfgcore_build(char *text, struct CfgBuf *out)
{
    errbuf[0] = 0;
    if (setjmp(jb)) return 0;
    if (!parse_text(text)) {
        if (!errbuf[0]) strcpy(errbuf, "errors in the text");
        return 0;
    }
    write_cfg((struct Buf *)out);
    return 1;
}
