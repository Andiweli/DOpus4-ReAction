/*

Directory Opus 4 - ConfigOpus "Options" page  (added in 4.17pre19.b*, not part of the original sources)

Edits the settings that DirectoryOpus reads from the text file DirectoryOpus.opts (see Program/keys.c) plus the per-lister display flags of the
config (UTF-8 names, letter jump).  The file is searched next to DirectoryOpus (PROGDIR: when DirectoryOpus started ConfigOpus, else the drawer above
the Modules drawer), then in S:; a missing file is created next to DirectoryOpus.  Saving only touches the [options] keys this page knows: every other line of the file
(comments, [keys] bindings, unknown keys) is kept as it is.  DirectoryOpus re-reads the file when ConfigOpus ends.

*/

#include "config.h"
#include "cfgra.h"

/* state of the page (struct OptState: config.h; hashed by cfg_hash() so leaving the page with unapplied changes can be noticed) */
struct OptState opt_state, opt_orig;

char opts_path[256];
static char timeout_buf[8];
static const char *tabnames[] = { "leave", "apply", "cancel", "switch", "complete", NULL };
static const char *escnames[] = { "cancel", "leave", "apply", NULL };
static const char *shownames[] = { "auto", "always", "never", NULL };
#define OPT_SHOWBITS 112 /* opt_state.lf bits 16/32/64 = cursor.show auto/always/never */
#define NOPTKEYS     7

/* Does file NAME exist (can it be locked)? */
static int file_exists(path)
char *path;
{
    BPTR l = Lock(path, ACCESS_READ);
    if (l) {
        UnLock(l);
        return (1);
    }
    return (0);
}

/* Find DirectoryOpus.opts (see the comment at the top) and put its path into opts_path. */
void find_opts_file()
{
    /* Started by DirectoryOpus, ConfigOpus inherits its home drawer: PROGDIR: is the DirectoryOpus drawer.  Started
       from Workbench or a Shell, PROGDIR: is the Modules drawer and DirectoryOpus is one level up. */
    int indopus = file_exists("PROGDIR:DirectoryOpus");

    if (file_exists("PROGDIR:DirectoryOpus.opts"))
        strcpy(opts_path, "PROGDIR:DirectoryOpus.opts");
    else if (!indopus && file_exists("PROGDIR:/DirectoryOpus.opts"))
        strcpy(opts_path, "PROGDIR:/DirectoryOpus.opts");
    else if (file_exists("S:DirectoryOpus.opts"))
        strcpy(opts_path, "S:DirectoryOpus.opts");
    else /* will be created next to DirectoryOpus */
        strcpy(opts_path, indopus ? "PROGDIR:DirectoryOpus.opts" : "PROGDIR:/DirectoryOpus.opts");
}

/* the whole file in a buffer (NUL terminated), or NULL if it does not exist / is too big */
/* Read a whole text file into a new 0-terminated buffer (NULL if missing). */
char *read_file(path, len)
char *path;
int *len;
{
    BPTR fh;
    char *buf = NULL;
    int size;

    *len = 0;
    if (!(fh = Open(path, MODE_OLDFILE))) return (NULL);
    Seek(fh, 0, OFFSET_END);
    size = Seek(fh, 0, OFFSET_BEGINNING);
    if (size >= 0 && size <= 65536 && (buf = AllocVec(size + 2, MEMF_ANY))) {
        if (Read(fh, buf, size) == size) {
            buf[size] = 0;
            *len = size;
        }
        else {
            FreeVec(buf);
            buf = NULL;
        }
    }
    Close(fh);
    return (buf);
}

/* Skip leading spaces and cut trailing ones (in place). */
static char *trimmed(s)
char *s;
{
    char *e;
    while (*s && (*s == ' ' || *s == '\t' || *s == '\r')) s++;
    e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
    return (s);
}

/* Position of word V in the NULL-terminated word list LIST, -1 if not there. */
static int index_of(v, names)
char *v;
const char **names;
{
    int i;
    for (i = 0; names[i]; i++)
        if (!stricmp(v, names[i])) return (i);
    return (-1);
}

/* values with their defaults (the same as keys.c), then whatever the file says */
/* Read the [options] of DirectoryOpus.opts into opt_state (defaults for missing keys). */
void opts_load()
{
    char *buf, *p, *next;
    int len, section = 0, v, show = 0;

    opt_state.find_timeout = 1500;
    opt_state.bits = 1 | 2 | 4 | 16 | 512; /* cursor target, delete asks, amiga profile, Tab leave, Esc cancel */
    find_opts_file();
    if ((buf = read_file(opts_path, &len))) {
        for (p = buf; *p; p = next) {
            char *eq, *c;
            next = strchr(p, '\n');
            if (next)
                *next++ = 0;
            else
                next = p + strlen(p);
            if ((c = strchr(p, ';'))) *c = 0;
            p = trimmed(p);
            if (!*p || *p == '#') continue;
            if (*p == '[') {
                section = (!strnicmp(p, "[options]", 9)) ? 1 : 0;
                continue;
            }
            if (section != 1 || !(eq = strchr(p, '='))) continue;
            *eq = 0;
            {
                char *key = trimmed(p), *val = trimmed(eq + 1);
                if (!stricmp(key, "profile")) {
                    opt_state.bits &= ~12;
                    opt_state.bits |= (!stricmp(val, "commander")) ? 8 : 4;
                }
                else if (!stricmp(key, "find.timeout")) {
                    v = atoi(val);
                    if (v >= 200 && v <= 10000) opt_state.find_timeout = v;
                }
                else if (!stricmp(key, "cursor.acts.on.commands")) {
                    opt_state.bits &= ~1;
                    if (!stricmp(val, "yes") || !stricmp(val, "on") || !stricmp(val, "true") || !strcmp(val, "1"))
                        opt_state.bits |= 1;
                }
                else if (!stricmp(key, "delete.cursor.confirm")) {
                    opt_state.bits &= ~2;
                    if (!stricmp(val, "always")) opt_state.bits |= 2;
                }
                else if (!stricmp(key, "path.tab")) {
                    v = index_of(val, tabnames);
                    if (v >= 0) {
                        opt_state.bits &= ~496;
                        opt_state.bits |= 16 << v;
                    }
                }
                else if (!stricmp(key, "cursor.show")) {
                    v = index_of(val, shownames);
                    if (v >= 0) show = v;
                }
                else if (!stricmp(key, "path.esc")) {
                    v = index_of(val, escnames);
                    if (v >= 0) {
                        opt_state.bits &= ~3584;
                        opt_state.bits |= 512 << v;
                    }
                }
            }
        }
        FreeVec(buf);
    }
    opt_state.lf = (config->listerdisplayflags[0] & (LISTER_UTF8 | LISTER_JUMPFILES)) |
                   ((config->listerdisplayflags[1] & (LISTER_UTF8 | LISTER_JUMPFILES)) << 8) | (16 << show);
    lsprintf(timeout_buf, "%ld", (long)opt_state.find_timeout);
    opt_orig = opt_state;
}

/* the lister flags from the page into the config */
/* Copy the per-lister flags (UTF-8, letter jump) between opt_state and the configuration. */
static void apply_lister_flags()
{
    config->listerdisplayflags[0] = (config->listerdisplayflags[0] & ~(LISTER_UTF8 | LISTER_JUMPFILES)) |
                                    (opt_state.lf & (LISTER_UTF8 | LISTER_JUMPFILES));
    config->listerdisplayflags[1] = (config->listerdisplayflags[1] & ~(LISTER_UTF8 | LISTER_JUMPFILES)) |
                                    ((opt_state.lf >> 8) & (LISTER_UTF8 | LISTER_JUMPFILES));
}

/* the text of line "key = value" for the keys of the [options] section */
/* The text value of option KEY in opt_state (for writing the file). */
static void option_value(i, buf)
int i;
char *buf;
{
    int t, e;
    for (t = 0; t < 5 && !(opt_state.bits & (16 << t)); t++);
    for (e = 0; e < 3 && !(opt_state.bits & (512 << e)); e++);
    switch (i) {
        case 0:
            strcpy(buf, "profile = ");
            strcat(buf, (opt_state.bits & 8) ? "commander" : "amiga");
            break;
        case 1: lsprintf(buf, "find.timeout = %ld", (long)opt_state.find_timeout); break;
        case 2:
            strcpy(buf, "cursor.acts.on.commands = ");
            strcat(buf, (opt_state.bits & 1) ? "yes" : "no");
            break;
        case 3:
            strcpy(buf, "delete.cursor.confirm = ");
            strcat(buf, (opt_state.bits & 2) ? "always" : "config");
            break;
        case 4:
            strcpy(buf, "path.tab = ");
            strcat(buf, tabnames[t < 5 ? t : 0]);
            break;
        case 5:
            strcpy(buf, "path.esc = ");
            strcat(buf, escnames[e < 3 ? e : 0]);
            break;
        case 6:
            for (t = 0; t < 3 && !(opt_state.lf & (16 << t)); t++);
            strcpy(buf, "cursor.show = ");
            strcat(buf, shownames[t < 3 ? t : 0]);
            break;
    }
}
static const char *optkeys[] = {
    "profile", "find.timeout", "cursor.acts.on.commands", "delete.cursor.confirm", "path.tab", "path.esc", "cursor.show", NULL
};

/* Append a line to the output buffer. */
static void append(out, pos, text)
char *out, *text;
int *pos;
{
    strcpy(out + *pos, text);
    *pos += strlen(text);
}

/* the keys that were not in the file yet, as lines */
/* Write the [options] keys the file did not contain yet. */
static void emit_missing(out, pos, written)
char *out;
int *pos, *written;
{
    char val[80];
    int i;

    for (i = 0; i < NOPTKEYS; i++) {
        if (written[i]) continue;
        option_value(i, val);
        append(out, pos, val);
        append(out, pos, "\n");
        written[i] = 1;
    }
}

/* write the seven keys into the file, keeping every other line. Returns 1 on success. */
/* Write DirectoryOpus.opts: every line kept, only the known [options] keys replaced (see the top comment). */
static int opts_save()
{
    char *old, *out, *p, *next, val[80];
    int len, section = 0, have_section = 0, written[NOPTKEYS], i, pos = 0, ok = 0;
    BPTR fh;

    for (i = 0; i < NOPTKEYS; i++) written[i] = 0;
    old = read_file(opts_path, &len);
    if (!(out = AllocVec((old ? len : 0) + 1024, MEMF_ANY))) {
        if (old) FreeVec(old);
        return (0);
    }
    out[0] = 0;

    if (old) {
        for (p = old; *p; p = next) {
            char line[256], key[64], *t, *eq;
            int ln, n2, matched = -1;

            next = strchr(p, '\n');
            ln = next ? (int)(next - p) : (int)strlen(p);
            next = next ? next + 1 : p + ln;
            n2 = (ln > 255) ? 255 : ln;
            strncpy(line, p, n2);
            line[n2] = 0;
            t = line;
            while (*t == ' ' || *t == '\t') t++;
            if (*t == '[') {
                if (section == 1) emit_missing(out, &pos, written); /* leaving [options]: add what was missing */
                section = (!strnicmp(t, "[options]", 9)) ? 1 : 0;
                if (section == 1) have_section = 1;
            }
            else if (section == 1 && *t && *t != ';' && *t != '#' && (eq = strchr(t, '='))) {
                int kl = (int)(eq - t);
                char *k;
                if (kl > 63) kl = 63;
                strncpy(key, t, kl);
                key[kl] = 0;
                k = trimmed(key);
                for (i = 0; optkeys[i]; i++)
                    if (!stricmp(k, optkeys[i])) matched = i;
            }
            if (matched >= 0) {
                if (!written[matched]) { /* replace this line (a duplicate of a known key is dropped) */
                    option_value(matched, val);
                    append(out, &pos, val);
                    append(out, &pos, "\n");
                    written[matched] = 1;
                }
            }
            else { /* keep the line exactly as it was */
                strncpy(out + pos, p, ln);
                pos += ln;
                out[pos++] = '\n';
                out[pos] = 0;
            }
        }
        if (section == 1) emit_missing(out, &pos, written);
    }
    if (!have_section) { /* no [options] section yet: add one at the end */
        append(out, &pos, "[options]\n");
        emit_missing(out, &pos, written);
    }
    if ((fh = Open(opts_path, MODE_NEWFILE))) {
        ok = (Write(fh, out, pos) == pos);
        Close(fh);
    }
    FreeVec(out);
    if (old) FreeVec(old);
    return (ok);
}

/* The Options page loop. Returns 1 = Okay, 0 = Cancel. */
int dooptionsconfig()
{
    ULONG class;
    USHORT code, gadgetid;
    struct ConfigUndo *undo;
    struct Gadget *gad;
    int a;

    showconfigscreen(CFG_OPTIONS);
    undo = makeundo(UNDO_MAIN);
    opts_load();
    inittickgads(opt_gadgets, opt_state.bits, opt_state.lf);
    makestring(timeout_buf, NULL);

    FOREVER
    {
        Wait(1 << Window->UserPort->mp_SigBit);
        while (IMsg = getintuimsg()) {
            class = IMsg->Class;
            code = IMsg->Code;
            if (class == IDCMP_GADGETUP || class == IDCMP_GADGETDOWN) {
                gad = (struct Gadget *)IMsg->IAddress;
                gadgetid = gad->GadgetID;
            }
            ReplyMsg((struct Message *)IMsg);
            switch (class) {
                case IDCMP_GADGETUP:
                case IDCMP_GADGETDOWN:
                    if (gadgetid >= STRING_BASE) { /* the find timeout */
                        processtickgad(opt_gadgets, 0, -1, -1);
                        a = atoi(timeout_buf);
                        if (a < 200)
                            a = 200;
                        else if (a > 10000)
                            a = 10000;
                        opt_state.find_timeout = a;
                        lsprintf(timeout_buf, "%ld", (long)a);
                        RefreshStrGad(opt_gadgets[5].gad, Window);
                    }
                    else if (gadgetid >= GAD_BASE) {
                        if (gadgetid < 5000)
                            opt_state.bits = processtickgad(opt_gadgets, opt_state.bits, gadgetid - GAD_BASE, 0);
                        else {
                            opt_state.lf = processtickgad(opt_gadgets, opt_state.lf, gadgetid - 5000, 1);
                            apply_lister_flags();
                        }
                    }
                    else
                        switch (gadgetid) {
                            case OPT_CANCEL:
                                doundo(undo, UNDO_MAIN);
                                opt_state = opt_orig;
                                removetickgads();
                                doundo(undo, 0);
                                return (0);
                            case OPT_OKAY:
                                processtickgad(opt_gadgets, 0, -1, -1);
                                a = atoi(timeout_buf);
                                if (a < 200)
                                    a = 200;
                                else if (a > 10000)
                                    a = 10000;
                                opt_state.find_timeout = a;
                                apply_lister_flags();
                                if (!opts_save()) {
                                    char ebuf[80];
                                    lsprintf(ebuf, cfg_string[STR_SAVE_FAILED], IoErr());
                                    request(ebuf);
                                }
                                removetickgads();
                                doundo(undo, 0);
                                return (1);
                        }
                    break;
            }
        }
    }
}

/* The page as a ReAction window. */
int ra_options()
{
    struct RaGui *g;
    struct CraTable tab;
    struct ConfigUndo *undo = makeundo(UNDO_MAIN);
    char *strings[1] = { timeout_buf }, ebuf[80];
    int id, code, a, r = RA_FAILED;

    opts_load();
    if ((g = cra_begin(RAF(RA_STRING) | RAF(RA_CHECKBOX) | RAF(RA_CHOOSER)))) {
        Object *body = cra_table(g, &tab, opt_gadgets, 100, opt_state.bits, opt_state.lf, strings);

        cra_help(cfg_string[STR_OPTIONS_SCREEN], NULL);
        if (cra_open(g, cfg_string[STR_OPTIONS_SCREEN], cra_root(g, body, 0))) {
            for (r = -1; r < 0;) {
                switch (cra_event(g, &id, &code)) {
                    case EV_CANCEL: r = 0; break;
                    case EV_OKAY:
                        cra_tableread(&tab, NULL, NULL);
                        opt_state.bits = cra_readflags(&tab, 0, opt_state.bits);
                        opt_state.lf = cra_readflags(&tab, 1, opt_state.lf);
                        a = atoi(timeout_buf);
                        opt_state.find_timeout = (a < 200) ? 200 : (a > 10000) ? 10000 : a;
                        apply_lister_flags();
                        r = 1;
                        if (!opts_save()) {
                            lsprintf(ebuf, cfg_string[STR_SAVE_FAILED], IoErr());
                            if (request(ebuf)) r = -1; /* try again */
                        }
                        break;
                }
            }
        }
        cra_end(g);
    }
    doundo(undo, 0);
    return (r);
}
