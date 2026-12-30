/*

Directory Opus 4 - ConfigOpus "Keys" page  (added in 4.17pre19.b*, not part of the original sources)

One list for (nearly) every key Directory Opus reacts to:

  - the actions of the [keys] section of DirectoryOpus.opts (see Program/keys.c): cursor.up, parent, ...
    An action with no line in the file reads "(default)"; "Default" removes the line again.
  - the run lines of the [keys] section:  run "*Quit" = f10  - a key that runs a function like a button.
    "New function" asks for the function text and then for the key; "No key" / "Default" removes the line.
  - the shortcut keys of the buttons, menu entries and drive buttons, and the global hotkeys, from the
    configuration itself (only those that have a key). Set key changes that entry's key in the configuration
    (it is saved with the configuration, Save in the Configure menu); No key / Default removes it.

Pick a line, press "Set key" / "Add key" and then the key (with Ctrl / Shift / Alt as wanted; Amiga only for
buttons, menus, drives and hotkeys). A key given to an action or run line is taken away from the other actions
and run lines. A button / menu / drive key is checked BEFORE the Keys bindings when DOpus runs, so if the new key
is also the key of such an entry, the title bar says so.

Okay writes the [keys] section back: only action lines and run lines are rewritten; everything else in the file
(options, colours, comments) stays as it is. Cancel restores everything, also the button keys.

*/

#include "config.h"
#include "cfgra.h"

extern char opts_path[256];
void find_opts_file(void);
char *read_file(char *path, int *len);

#define NKEYACT 24
static const char *keyact[NKEYACT] = { "cursor.up",     "cursor.down",      "cursor.pageup", "cursor.pagedown",
                                       "cursor.first",  "cursor.last",      "extend.up",     "extend.down",
                                       "extend.pageup", "extend.pagedown",  "extend.first",  "extend.last",
                                       "select.toggle", "select.toggle.up", "select.range",  "activate",
                                       "pathgadget",    "parent",           "escape",        "lister.switch",
                                       "devicelist",    "buffer.prev",      "buffer.next",   NULL };
static const struct {
    const char *name;
    UBYTE code;
} kname[] = { { "up", 0x4C },    { "down", 0x4D },  { "right", 0x4E },  { "left", 0x4F },      { "return", 0x44 },
              { "enter", 0x43 }, { "space", 0x40 }, { "tab", 0x42 },    { "backspace", 0x41 }, { "esc", 0x45 },
              { "del", 0x46 },   { "help", 0x5F },  { "insert", 0x47 }, { "pageup", 0x48 },    { "pagedown", 0x49 },
              { "home", 0x70 },  { "end", 0x71 },   { "f1", 0x50 },     { "f2", 0x51 },        { "f3", 0x52 },
              { "f4", 0x53 },    { "f5", 0x54 },    { "f6", 0x55 },     { "f7", 0x56 },        { "f8", 0x57 },
              { "f9", 0x58 },    { "f10", 0x59 },   { "kp0", 0x0F },    { "kp1", 0x1D },       { "kp2", 0x1E },
              { "kp3", 0x1F },   { "kp4", 0x2D },   { "kp5", 0x2E },    { "kp6", 0x2F },       { "kp7", 0x3D },
              { "kp8", 0x3E },   { "kp9", 0x3F },   { NULL, 0 } };

/* the file's key list per action, and whether the file has a line for it (also part of cfg_hash()) */
char keys_ovbuf[NKEYACT][96], keys_ovset[NKEYACT];
static char keys_orig_buf[NKEYACT][96], keys_orig_set[NKEYACT];

/* run lines: HEAD = everything before the "=" (run "FUNCTION" flags), KEYS = the key list; also in cfg_hash() */
#define MAXRUN 32
struct keys_run keys_runs[MAXRUN];
int keys_nrun;
static struct keys_run keys_orig_runs[MAXRUN];
static int keys_orig_nrun;

/* the lines of the list */
#define KR_ACT   0
#define KR_RUN   1
#define KR_BUT   2
#define KR_MENU  3
#define KR_DRIVE 4
#define KR_HOT   5
#define MAXSHORT 160 /* buttons + menus + drives + hotkeys that have a key */
static struct shortcut {
    UBYTE type;
    APTR ptr;          /* struct newdopusfunction / dopusfunction / dopushotkey */
    UWORD okey, oqual; /* as on entry to the page (Cancel puts them back) */
} shorts[MAXSHORT];
static int nshort;

#define MAXROWS (NKEYACT - 1 + MAXRUN + MAXSHORT)
static struct {
    UBYTE type;
    short idx; /* action number, run number or index into shorts[] */
} rows[MAXROWS];
static int nrows;
static char (*keys_items)[80]; /* the list texts (AllocVec: MAXROWS lines) */
static char **keys_ptrs;

static struct DOpusRemember *keys_key = NULL;

/* Skip leading spaces and cut trailing ones (in place). */
static char *trimmed(s)
char *s;
{
    char *e;
    while (*s == ' ' || *s == '\t' || *s == '\r') s++;
    e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
    return (s);
}

/* Number of the key action called NAME, -1 if unknown. */
static int action_index(name)
char *name;
{
    int i;
    for (i = 0; keyact[i]; i++)
        if (!stricmp(keyact[i], name)) return (i);
    return (-1);
}

/* Is the (trimmed) line P a run line ("run" followed by a space or a quote)? */
static int is_run_line(p)
char *p;
{
    return (!strnicmp(p, "run", 3) && (p[3] == ' ' || p[3] == '\t' || p[3] == '"'));
}

/*
 * Split a run line in place: the function ends at the LAST quote (it may contain quotes, "=" and ";"), after it
 * come flags, "=", the keys and maybe a ";" comment. HEAD and KEYS point into P afterwards. 0 if it is no run line.
 */
static int split_run_line(p, head, keys)
char *p, **head, **keys;
{
    char *q2, *eq, *c;

    if (!(q2 = strrchr(p, '"')) || q2 == strchr(p, '"')) return (0);
    if ((c = strchr(q2, ';'))) *c = 0;
    if (!(eq = strchr(q2, '='))) return (0);
    *eq = 0;
    *head = trimmed(p);
    *keys = trimmed(eq + 1);
    return (1);
}

/* Add a run line of the file to keys_runs[]. */
static void add_run_line(p)
char *p;
{
    char *head, *keys;

    if (keys_nrun >= MAXRUN || !split_run_line(p, &head, &keys) || strlen(head) >= sizeof(keys_runs[0].head)) return;
    strcpy(keys_runs[keys_nrun].head, head);
    strncpy(keys_runs[keys_nrun].keys, keys, 95);
    keys_runs[keys_nrun].keys[95] = 0;
    keys_nrun++;
}

/* Read the [keys] section of DirectoryOpus.opts: action lines into keys_ovbuf, run lines into keys_runs. */
static void keys_load()
{
    char *buf, *p, *next;
    int len, section = 0, i;

    for (i = 0; i < NKEYACT; i++) {
        keys_ovbuf[i][0] = 0;
        keys_ovset[i] = 0;
    }
    keys_nrun = 0;
    find_opts_file();
    if (!(buf = read_file(opts_path, &len))) return;
    for (p = buf; *p; p = next) {
        char *eq, *c;
        next = strchr(p, '\n');
        if (next)
            *next++ = 0;
        else
            next = p + strlen(p);
        p = trimmed(p);
        if (section == 1 && is_run_line(p)) {
            add_run_line(p);
            continue;
        }
        if ((c = strchr(p, ';'))) *c = 0;
        p = trimmed(p);
        if (!*p || *p == '#') continue;
        if (*p == '[') {
            section = (!strnicmp(p, "[keys]", 6)) ? 1 : 0;
            continue;
        }
        if (section != 1 || !(eq = strchr(p, '='))) continue;
        *eq = 0;
        if ((i = action_index(trimmed(p))) >= 0) {
            char *v = trimmed(eq + 1);
            strncpy(keys_ovbuf[i], v, 95);
            keys_ovbuf[i][95] = 0;
            keys_ovset[i] = 1;
        }
    }
    FreeVec(buf);
}

/* Key name of a raw key without qualifiers: from the table, else the letter/digit the keymap gives, else NULL. */
static char *raw_name(code, buf)
int code;
char *buf;
{
    int i;
    char ch[2];

    for (i = 0; kname[i].name; i++)
        if (kname[i].code == code) return ((char *)kname[i].name);
    ch[0] = 0;
    RawkeyToStr(code, 0, NULL, ch, 0);
    ch[0] = ToLower((UBYTE)ch[0]);
    if ((ch[0] >= 'a' && ch[0] <= 'z') || (ch[0] >= '0' && ch[0] <= '9')) {
        buf[0] = ch[0];
        buf[1] = 0;
        return (buf);
    }
    return (NULL);
}

/*
 * A button / menu / drive / hotkey key as text in the same form as the [keys] lines ("ctrl+shift+f5"), so it can
 * be compared with them. Left and right Shift / Alt are not told apart here. KEY 0xff (or ~0) = qualifiers only.
 */
static void fmt_key(key, qual, out)
UWORD key, qual;
char *out;
{
    char lb[4], *n;

    out[0] = 0;
    if ((key == 0xff || key == (UWORD)~0) && !qual) {
        strcpy(out, "-");
        return;
    }
    if (qual & IEQUALIFIER_CONTROL) strcat(out, "ctrl+");
    if (qual & (IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT)) strcat(out, "shift+");
    if (qual & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) strcat(out, "alt+");
    if (qual & IEQUALIFIER_LCOMMAND) strcat(out, "lamiga+");
    if (qual & IEQUALIFIER_RCOMMAND) strcat(out, "ramiga+");
    if (key == 0xff || key == (UWORD)~0) {
        if (out[0]) out[strlen(out) - 1] = 0;
        return;
    }
    if ((n = raw_name(key, lb)))
        strcat(out, n);
    else
        lsprintf(out + strlen(out), "$%02lx", (long)key);
}

/* Key and qualifier of shortcut S. */
static void short_get(s, key, qual)
struct shortcut *s;
UWORD *key, *qual;
{
    if (s->type == KR_HOT) {
        *key = ((struct dopushotkey *)s->ptr)->code;
        *qual = ((struct dopushotkey *)s->ptr)->qualifier;
    }
    else if (s->type == KR_DRIVE) {
        *key = ((struct dopusfunction *)s->ptr)->key;
        *qual = ((struct dopusfunction *)s->ptr)->qual;
    }
    else {
        *key = ((struct newdopusfunction *)s->ptr)->key;
        *qual = ((struct newdopusfunction *)s->ptr)->qual;
    }
}

/* Give shortcut S the key KEY with qualifiers QUAL (0xff, 0 = no key). */
static void short_set(s, key, qual)
struct shortcut *s;
UWORD key, qual;
{
    if (s->type == KR_HOT) {
        ((struct dopushotkey *)s->ptr)->code = (key == 0xff) ? (UWORD)~0 : key;
        ((struct dopushotkey *)s->ptr)->qualifier = qual;
    }
    else if (s->type == KR_DRIVE) {
        ((struct dopusfunction *)s->ptr)->key = key;
        ((struct dopusfunction *)s->ptr)->qual = qual;
    }
    else {
        ((struct newdopusfunction *)s->ptr)->key = key;
        ((struct newdopusfunction *)s->ptr)->qual = qual;
    }
}

/* Does a button/menu entry/drive/hotkey have a key at all? */
static int has_key(key, qual)
UWORD key, qual;
{
    return (!((key == 0xff || key == (UWORD)~0) && !qual));
}

/* Collect the buttons, menu entries, drives and hotkeys that have a key (on entry to the page). */
static void collect_shortcuts()
{
    struct dopusgadgetbanks *bank;
    struct dopushotkey *hk;
    int a;

#define ADDSHORT(t, p, k, q, ok)                                                                                       \
    if (ok && has_key(k, q) && nshort < MAXSHORT) {                                                                    \
        shorts[nshort].type = t;                                                                                       \
        shorts[nshort].ptr = (APTR)(p);                                                                                \
        shorts[nshort].okey = k;                                                                                       \
        shorts[nshort].oqual = q;                                                                                      \
        nshort++;                                                                                                      \
    }
    nshort = 0;
    for (bank = firstbank; bank; bank = bank->next)
        for (a = 0; a < GADCOUNT; a++)
            ADDSHORT(KR_BUT, &bank->gadgets[a], bank->gadgets[a].key, bank->gadgets[a].qual,
                     bank->gadgets[a].function && bank->gadgets[a].function[0]);
    for (a = 0; a < MENUCOUNT; a++)
        ADDSHORT(KR_MENU, &config->menu[a], config->menu[a].key, config->menu[a].qual,
                 config->menu[a].function && config->menu[a].function[0]);
    for (a = 0; a < DRIVECOUNT; a++)
        ADDSHORT(KR_DRIVE, &config->drive[a], config->drive[a].key, config->drive[a].qual,
                 config->drive[a].function && config->drive[a].function[0]);
    for (hk = firsthotkey; hk; hk = hk->next) ADDSHORT(KR_HOT, hk, hk->code, hk->qualifier, 1);
#undef ADDSHORT
}

/* "Button: Copy" etc. for shortcut S (BUF: room for 40 characters). */
static void short_label(s, buf)
struct shortcut *s;
char *buf;
{
    static const int what[] = { 0, 0, STR_KEYS_BUTTON, STR_KEYS_MENU, STR_KEYS_DRIVE, STR_KEYS_HOTKEY };
    char *name;

    if (s->type == KR_HOT)
        name = ((struct dopushotkey *)s->ptr)->name;
    else if (s->type == KR_DRIVE)
        name = ((struct dopusfunction *)s->ptr)->name;
    else
        name = ((struct newdopusfunction *)s->ptr)->name;
    lsprintf(buf, "%s: %.24s", cfg_string[what[s->type]], name ? name : "");
}

/* The function text of run line N (between the first and the last quote of its head); longer than MAX (>= 10)
   characters, it is shown as "begin...end" so that lines starting alike can be told apart. */
static void run_label(n, buf, max)
int n, max;
char *buf;
{
    char *q1 = strchr(keys_runs[n].head, '"'), *q2 = strrchr(keys_runs[n].head, '"');
    int l = (q1 && q2 > q1) ? (int)(q2 - q1 - 1) : 0, e;

    buf[0] = 0;
    if (l <= max) {
        if (l) strncat(buf, q1 + 1, l);
        return;
    }
    e = (max - 3) / 3; /* characters kept from the end */
    strncat(buf, q1 + 1, max - 3 - e);
    strcat(buf, "...");
    strncat(buf, q2 - e, e);
}

/* Build the list lines: actions, run lines, then buttons / menus / drives / hotkeys with a key. */
static void keys_fill()
{
    int i;
    char label[48], kb[40];

    nrows = 0;
    for (i = 0; i < NKEYACT - 1; i++) {
        rows[nrows].type = KR_ACT;
        rows[nrows].idx = i;
        lsprintf(keys_items[nrows], cfg_ra ? "%s\t%s" : " %-22s %s", keyact[i], keys_ovset[i] ? keys_ovbuf[i] : "(default)");
        nrows++;
    }
    for (i = 0; i < keys_nrun; i++) {
        rows[nrows].type = KR_RUN;
        rows[nrows].idx = i;
        run_label(i, label, 22);
        lsprintf(keys_items[nrows], cfg_ra ? "%s\t%.50s" : " %-22s %.50s", label, keys_runs[i].keys);
        nrows++;
    }
    for (i = 0; i < nshort; i++) {
        UWORD k, q;
        rows[nrows].type = shorts[i].type;
        rows[nrows].idx = i;
        short_label(&shorts[i], label);
        short_get(&shorts[i], &k, &q);
        fmt_key(k, q, kb);
        lsprintf(keys_items[nrows], cfg_ra ? "%s\t%s" : " %-22.22s %s", label, kb);
        nrows++;
    }
    for (i = 0; i < nrows; i++) keys_ptrs[i] = keys_items[i];
    keys_ptrs[nrows] = NULL;
}

/* Does run line I have a key (is it written to the file)? */
#define RUN_HASKEY(i) (keys_runs[i].keys[0] && stricmp(keys_runs[i].keys, "none"))

/*
 * Write the [keys] section back. Every other line is kept. An action or run line is replaced where it stands (kept
 * word for word, comment included, if its keys did not change); a removed one is dropped; new ones are added at the
 * end of the [keys] section.
 */
static int keys_save()
{
    char *old, *out, *p, *next, act_done[NKEYACT], run_done[MAXRUN];
    int len, section = 0, i, pos = 0, done = 0, ok = 0;
    BPTR fh;

    old = read_file(opts_path, &len);
    if (!(out = AllocVec((old ? len : 0) + 2048 + MAXRUN * 340, MEMF_ANY))) {
        if (old) FreeVec(old);
        return (0);
    }
    out[0] = 0;
    memset(act_done, 0, sizeof(act_done));
    memset(run_done, 0, sizeof(run_done));
#define EMIT_LINE(src, n)                                                                                              \
    {                                                                                                                  \
        strncpy(out + pos, src, n);                                                                                    \
        pos += n;                                                                                                      \
        out[pos++] = '\n';                                                                                             \
        out[pos] = 0;                                                                                                  \
    }
#define EMIT_ACT(i)                                                                                                    \
    {                                                                                                                  \
        lsprintf(out + pos, "%s = %s\n", keyact[i], keys_ovbuf[i]);                                                    \
        pos += strlen(out + pos);                                                                                      \
        act_done[i] = 1;                                                                                               \
    }
#define EMIT_RUN(i)                                                                                                    \
    {                                                                                                                  \
        lsprintf(out + pos, "%s = %s\n", keys_runs[i].head, keys_runs[i].keys);                                        \
        pos += strlen(out + pos);                                                                                      \
        run_done[i] = 1;                                                                                               \
    }
#define EMIT_REST()                                                                                                    \
    {                                                                                                                  \
        for (i = 0; i < NKEYACT - 1; i++)                                                                              \
            if (keys_ovset[i] && !act_done[i]) EMIT_ACT(i);                                                            \
        for (i = 0; i < keys_nrun; i++)                                                                                \
            if (RUN_HASKEY(i) && !run_done[i]) EMIT_RUN(i);                                                            \
        done = 1;                                                                                                      \
    }
    if (old) {
        for (p = old; *p; p = next) {
            char line[400], key[64], *t, *eq, *head, *keys;
            int ln, n2, a;
            next = strchr(p, '\n');
            ln = next ? (int)(next - p) : (int)strlen(p);
            next = next ? next + 1 : p + ln;
            n2 = (ln > 399) ? 399 : ln;
            strncpy(line, p, n2);
            line[n2] = 0;
            t = line;
            while (*t == ' ' || *t == '\t') t++;
            if (*t == '[') {
                if (section == 1) { /* the [keys] section ends here: new lines go before its trailing blank lines */
                    int blank = 0;
                    while (pos >= 2 && out[pos - 1] == '\n' && out[pos - 2] == '\n') pos--, blank++;
                    out[pos] = 0;
                    EMIT_REST();
                    while (blank-- > 0) out[pos++] = '\n';
                    out[pos] = 0;
                }
                section = (!strnicmp(t, "[keys]", 6)) ? 1 : 0;
            }
            else if (section == 1 && is_run_line(t)) {
                if (!split_run_line(t, &head, &keys)) continue; /* broken: DirectoryOpus ignores it too */
                for (i = 0; i < keys_nrun; i++)
                    if (!run_done[i] && !stricmp(keys_runs[i].head, head)) break;
                if (i < keys_nrun && RUN_HASKEY(i)) {
                    if (!stricmp(keys_runs[i].keys, keys)) {
                        EMIT_LINE(p, ln);
                        run_done[i] = 1;
                    }
                    else
                        EMIT_RUN(i);
                }
                else if (i < keys_nrun)
                    run_done[i] = 1; /* its key was taken away: the line goes */
                continue;
            }
            else if (section == 1 && *t && *t != ';' && *t != '#' && (eq = strchr(t, '='))) {
                int kl = (int)(eq - t);
                if (kl > 63) kl = 63;
                strncpy(key, t, kl);
                key[kl] = 0;
                if ((a = action_index(trimmed(key))) >= 0) {
                    if (keys_ovset[a] && !act_done[a]) EMIT_ACT(a);
                    continue;
                }
            }
            EMIT_LINE(p, ln);
        }
        if (section == 1) EMIT_REST();
    }
    if (!done) {
        strcpy(out + pos, "\n[keys]\n");
        pos += strlen(out + pos);
        EMIT_REST();
    }
#undef EMIT_LINE
#undef EMIT_ACT
#undef EMIT_RUN
#undef EMIT_REST
    if ((fh = Open(opts_path, MODE_NEWFILE))) {
        ok = (Write(fh, out, pos) == pos);
        Close(fh);
    }
    FreeVec(out);
    if (old) FreeVec(old);
    return (ok);
}

/* Remove SPEC from the comma-separated key list LIST (in place); an emptied list becomes "none". */
static void remove_spec(list, spec)
char *list, *spec;
{
    char tmp[96], *p, *comma, outb[96];

    strcpy(tmp, list);
    outb[0] = 0;
    for (p = tmp; p && *p;) {
        char *s;
        comma = strchr(p, ',');
        if (comma) *comma = 0;
        s = trimmed(p);
        if (*s && stricmp(s, spec)) {
            if (outb[0]) strcat(outb, ", ");
            strcat(outb, s);
        }
        p = comma ? comma + 1 : NULL;
    }
    strcpy(list, outb[0] ? outb : "none");
}

/* A key can only do one thing: remove SPEC from every action and run line except row type TYPE number KEEP. */
static void steal_key(spec, type, keep)
char *spec;
int type, keep;
{
    int i;
    for (i = 0; i < NKEYACT - 1; i++)
        if (keys_ovset[i] && !(type == KR_ACT && i == keep)) remove_spec(keys_ovbuf[i], spec);
    for (i = 0; i < keys_nrun; i++)
        if (!(type == KR_RUN && i == keep)) remove_spec(keys_runs[i].keys, spec);
}

static struct RaGui *keys_ra; /* the ReAction window of this page, */
static Object *keys_info, *keys_list; /* its line for messages and its list */

/* A message: in the title bar of the screen, or in the ReAction window. */
static void keys_msg(text)
char *text;
{
    if (keys_ra)
        cra_info(keys_ra, keys_info, (text == cfg_string[STR_KEYS_SCREEN]) ? cfg_string[STR_KEYS_HINT] : text);
    else
        doscreentitle(text);
}

/*
 * If SPEC is also the key of a button / menu entry / drive / hotkey (other than shortcut number SELF), say so in
 * the title bar: those are checked first when DOpus runs. Returns 1 if a clash was shown.
 */
static int show_clash(spec, self)
char *spec;
int self;
{
    int i;
    char kb[40], label[48];
    static char msg[160];

    for (i = 0; i < nshort; i++) {
        UWORD k, q;
        if (i == self) continue;
        short_get(&shorts[i], &k, &q);
        fmt_key(k, q, kb);
        if (!stricmp(kb, spec)) {
            short_label(&shorts[i], label);
            lsprintf(msg, cfg_string[STR_KEYS_ALSO], spec, label);
            keys_msg(msg);
            return (1);
        }
    }
    return (0);
}

/*
 * Wait for the user to press a key (with qualifiers) and turn it into a key name such as "shift+f5" (SPEC); the
 * raw key and the qualifiers go to *CODE / *QUAL. USE_AMIGA = the Amiga keys may be used (buttons, menus...).
 * Returns 1 if a key was pressed, 0 if cancelled (Esc).
 */
static int capture_key(spec, code, qual, use_amiga)
char *spec;
UWORD *code, *qual;
int use_amiga;
{
    struct IntuiMessage *m;
    ULONG idcmp = Window->IDCMPFlags;
    int result = -1;
    char lb[4], *n;

    if (keys_ra) {
        n = cfg_string[STR_KEYS_PRESS];
        while ((result = cra_capturekey(n, code, qual)) == 1) {
            if (!use_amiga && (*qual & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND)))
                n = cfg_string[STR_KEYS_AMIGA];
            else if (!raw_name(*code, lb))
                n = cfg_string[STR_KEYS_BADKEY];
            else {
                fmt_key(*code, *qual, spec);
                break;
            }
            DisplayBeep(NULL);
        }
        return (result);
    }
    ModifyIDCMP(Window, idcmp | IDCMP_RAWKEY);
    keys_msg(cfg_string[STR_KEYS_PRESS]);
    while (result < 0) {
        Wait(1 << Window->UserPort->mp_SigBit);
        while (m = (struct IntuiMessage *)GetMsg(Window->UserPort)) {
            if (m->Class == IDCMP_RAWKEY && !(m->Code & 0x80) && !(m->Code >= 0x60 && m->Code <= 0x67) && result < 0) {
                UWORD q =
                    m->Qualifier & (IEQUALIFIER_CONTROL | IEQUALIFIER_LSHIFT | IEQUALIFIER_RSHIFT | IEQUALIFIER_LALT |
                                    IEQUALIFIER_RALT | IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND);
                if (m->Code == 0x45 && !q)
                    result = 0;
                else if (!use_amiga && (q & (IEQUALIFIER_LCOMMAND | IEQUALIFIER_RCOMMAND))) {
                    DisplayBeep(NULL);
                    keys_msg(cfg_string[STR_KEYS_AMIGA]);
                }
                else if (!(n = raw_name(m->Code, lb))) {
                    DisplayBeep(NULL);
                    keys_msg(cfg_string[STR_KEYS_BADKEY]);
                }
                else {
                    fmt_key(m->Code, q, spec);
                    *code = m->Code;
                    *qual = q;
                    result = 1;
                }
            }
            ReplyMsg((struct Message *)m);
        }
    }
    ModifyIDCMP(Window, idcmp);
    keys_msg(cfg_string[STR_KEYS_SCREEN]);
    return (result);
}

/* the hint line, right of the Okay button (cut to the window width if a translation is longer) */
static void keys_hint()
{
    struct TextExtent te;
    int x = x_off + 136, n, room;

    room = Window->Width - Window->BorderRight - 4 - x;
    n = strlen(cfg_string[STR_KEYS_HINT]);
    if (room > 0)
        n = TextFit(rp, cfg_string[STR_KEYS_HINT], n, &te, NULL, 1, room, rp->TxHeight + 1);
    else
        n = 0;
    SetAPen(rp, screen_pens[1].pen);
    SetBPen(rp, screen_pens[0].pen);
    SetDrMd(rp, JAM1);
    Move(rp, x, y_off + 170);
    Text(rp, cfg_string[STR_KEYS_HINT], n);
    SetDrMd(rp, JAM2);
}

/* Rebuild and redraw the list (SEL: the line to keep selected, -1 none). */
static void keys_show(sel)
int sel;
{
    keys_fill();
    if (keys_ra) {
        ra_listset(keys_ra, keys_list, keys_ptrs, sel);
        return;
    }
    keyslist.items = keys_ptrs;
    keyslist.itemselected = sel;
    RefreshListView(&keyslist, 1);
}

/* No key (or, DEF = 1, the default) for row SEL. Returns the row that is selected then. */
static int keys_clear(sel, def)
int sel, def;
{
    int i, idx = rows[sel].idx;

    if (rows[sel].type == KR_ACT) {
        strcpy(keys_ovbuf[idx], def ? "" : "none");
        keys_ovset[idx] = !def;
    }
    else if (rows[sel].type == KR_RUN) { /* a line without a key makes no sense: remove it */
        for (i = idx; i < keys_nrun - 1; i++) keys_runs[i] = keys_runs[i + 1];
        keys_nrun--;
        sel = -1;
    }
    else
        short_set(&shorts[idx], 0xff, 0);
    return (sel);
}

/* Set / Add a key on row SEL (ADD: append to an action's or run line's list instead of replacing it). */
static void keys_setkey(sel, add)
int sel, add;
{
    char spec[40];
    UWORD code, qual;
    int type = rows[sel].type, idx = rows[sel].idx, clash;
    char *list = NULL;

    if ((clash = capture_key(spec, &code, &qual, type >= KR_BUT)) <= 0) return;
    if (clash == 2) { /* ReAction: the button for "no key" */
        keys_show(keys_clear(sel, 0));
        return;
    }
    if (type == KR_ACT || type == KR_RUN) {
        steal_key(spec, type, idx);
        list = (type == KR_ACT) ? keys_ovbuf[idx] : keys_runs[idx].keys;
        if (add && (type == KR_RUN || keys_ovset[idx]) && list[0] && stricmp(list, "none") &&
            strlen(list) + strlen(spec) < 90) {
            strcat(list, ", ");
            strcat(list, spec);
        }
        else
            strcpy(list, spec);
        if (type == KR_ACT) keys_ovset[idx] = 1;
        clash = show_clash(spec, -1);
    }
    else {
        short_set(&shorts[idx], code, qual);
        clash = show_clash(spec, idx);
    }
    keys_show(sel);
    if (!clash) keys_msg(cfg_string[STR_KEYS_SCREEN]);
}

/* Undo everything done on the page (Cancel). */
static void keys_restore()
{
    int i;

    memcpy(keys_ovbuf, keys_orig_buf, sizeof(keys_ovbuf));
    memcpy(keys_ovset, keys_orig_set, sizeof(keys_ovset));
    memcpy(keys_runs, keys_orig_runs, sizeof(keys_runs));
    keys_nrun = keys_orig_nrun;
    for (i = 0; i < nshort; i++) short_set(&shorts[i], shorts[i].okey, shorts[i].oqual);
}

/* Leave the page: free what it allocated. */
static void keys_leave()
{
    RemoveListView(&keyslist, 1);
    LFreeRemember(&keys_key);
    keys_items = NULL;
    keys_ptrs = NULL;
}

/* The Keys page loop: select a line, then Set key / Add key / No key / Default / New function. */
int dokeysconfig()
{
    ULONG class;
    USHORT gadgetid;
    struct ConfigUndo *undo;
    struct Gadget *gad;
    struct DOpusListView *view;
    int sel = -1;

    showconfigscreen(CFG_KEYS);
    undo = makeundo(UNDO_MAIN);
    if (!(keys_items = LAllocRemember(&keys_key, MAXROWS * sizeof(*keys_items), MEMF_CLEAR)) ||
        !(keys_ptrs = LAllocRemember(&keys_key, (MAXROWS + 1) * sizeof(char *), MEMF_CLEAR))) {
        LFreeRemember(&keys_key);
        doundo(undo, 0);
        return (0);
    }
    keys_load();
    memcpy(keys_orig_buf, keys_ovbuf, sizeof(keys_ovbuf));
    memcpy(keys_orig_set, keys_ovset, sizeof(keys_ovset));
    memcpy(keys_orig_runs, keys_runs, sizeof(keys_runs));
    keys_orig_nrun = keys_nrun;
    collect_shortcuts();
    keys_fill();
    keyslist.items = keys_ptrs;
    keyslist.itemselected = -1;
    keyslist.topitem = 0;
    setuplist(&keyslist, 20, 18);
    if (!AddListView(&keyslist, 1)) {
        LFreeRemember(&keys_key);
        doundo(undo, 0);
        return (0);
    }
    AddGadgetBorders(&keys_key, keysgadgets, 5, screen_pens[config->gadgettopcol].pen,
                     screen_pens[config->gadgetbotcol].pen);
    SetAPen(rp, screen_pens[1].pen);
    SetBPen(rp, screen_pens[0].pen);
    SetDrMd(rp, JAM2); /* the list view leaves its own pens set */
    AddGadgets(Window, keysgadgets, keysgadtxt, 5, screen_pens[config->gadgettopcol].pen,
               screen_pens[config->gadgetbotcol].pen, 1);
    keys_hint();

    FOREVER
    {
        Wait(1 << Window->UserPort->mp_SigBit);
        while (IMsg = getintuimsg()) {
            view = ListViewIDCMP(&keyslist, IMsg);
            if (view != (struct DOpusListView *)-1) {
                if (view) sel = view->itemselected;
                continue;
            }
            class = IMsg->Class;
            gadgetid = 0;
            if (class == IDCMP_GADGETUP || class == IDCMP_GADGETDOWN) {
                gad = (struct Gadget *)IMsg->IAddress;
                gadgetid = gad->GadgetID;
            }
            ReplyMsg((struct Message *)IMsg);
            if (class != IDCMP_GADGETUP) continue;
            switch (gadgetid) {
                case KEYS_SET:
                case KEYS_ADD:
                    if (sel < 0 || sel >= nrows) {
                        DisplayBeep(NULL);
                        break;
                    }
                    keys_setkey(sel, gadgetid == KEYS_ADD);
                    break;
                case KEYS_CLEAR:
                case KEYS_DEFAULT:
                    if (sel < 0 || sel >= nrows) {
                        DisplayBeep(NULL);
                        break;
                    }
                    sel = keys_clear(sel, gadgetid == KEYS_DEFAULT);
                    keys_show(sel);
                    break;
                case KEYS_NEW: {
                    char func[KEYS_RUN_HEAD - 12];

                    func[0] = 0;
                    if (keys_nrun >= MAXRUN || !getstring(cfg_string[STR_KEYS_ENTERFUNC], func, sizeof(func) - 1, 0) ||
                        !func[0]) {
                        if (keys_nrun >= MAXRUN) DisplayBeep(NULL);
                        break;
                    }
                    lsprintf(keys_runs[keys_nrun].head, "run \"%s\"", func);
                    strcpy(keys_runs[keys_nrun].keys, "none");
                    keys_nrun++;
                    sel = NKEYACT - 1 + keys_nrun - 1;
                    keys_show(sel);
                    keys_setkey(sel, 0);
                    if (keys_nrun && !stricmp(keys_runs[keys_nrun - 1].keys, "none")) { /* no key pressed (Esc): forget it */
                        keys_nrun--;
                        sel = -1;
                        keys_show(sel);
                    }
                    break;
                }
                case OPT_CANCEL:
                    keys_restore();
                    keys_leave();
                    doundo(undo, UNDO_MAIN);
                    doundo(undo, 0);
                    return (0);
                case OPT_OKAY:
                    if (!keys_save()) {
                        char ebuf[80];
                        lsprintf(ebuf, cfg_string[STR_SAVE_FAILED], IoErr());
                        request(ebuf);
                    }
                    keys_leave();
                    doundo(undo, 0);
                    return (1);
            }
        }
    }
}

/* Memory for the list, and what is needed to undo everything. */
static int keys_begin()
{
    if (!(keys_items = LAllocRemember(&keys_key, MAXROWS * sizeof(*keys_items), MEMF_CLEAR)) ||
        !(keys_ptrs = LAllocRemember(&keys_key, (MAXROWS + 1) * sizeof(char *), MEMF_CLEAR))) {
        LFreeRemember(&keys_key);
        return (0);
    }
    keys_load();
    memcpy(keys_orig_buf, keys_ovbuf, sizeof(keys_ovbuf));
    memcpy(keys_orig_set, keys_ovset, sizeof(keys_ovset));
    memcpy(keys_orig_runs, keys_runs, sizeof(keys_runs));
    keys_orig_nrun = keys_nrun;
    collect_shortcuts();
    keys_fill();
    return (1);
}

enum { KP_LIST = ID_USER, KP_SET, KP_ADD, KP_CLEAR, KP_DEFAULT, KP_NEW };

/* A new line for a function that the user enters, with the key pressed next. */
static void keys_newrun(g)
struct RaGui *g;
{
    char func[KEYS_RUN_HEAD - 12];
    int num = keys_nrun;

    func[0] = 0;
    if (num >= MAXRUN) {
        DisplayBeep(NULL);
        return;
    }
    if (!getstring(cfg_string[STR_KEYS_ENTERFUNC], func, sizeof(func) - 1, 0) || !func[0]) return;
    lsprintf(keys_runs[num].head, "run \"%s\"", func);
    strcpy(keys_runs[num].keys, "none");
    keys_nrun++;
    keys_show(NKEYACT - 1 + num);
    keys_setkey(NKEYACT - 1 + num, 0);
    if (keys_nrun > num && !stricmp(keys_runs[num].keys, "none")) { /* cancelled */
        keys_nrun--;
        keys_show(-1);
    }
}

/* The page as a ReAction window. */
int ra_keys()
{
    struct RaGui *g;
    struct ConfigUndo *undo;
    Object *body;
    char *text[5], ebuf[80];
    int a, id, code, sel, r = RA_FAILED;

    if (!(g = cra_begin(RAF(RA_LISTBROWSER)))) return (RA_FAILED);
    if (!keys_begin()) {
        cra_end(g);
        return (RA_FAILED);
    }
    undo = makeundo(UNDO_MAIN);
    cra_help(cfg_string[STR_KEYS_SCREEN], NULL);
    keys_list = ra_listcolumns(g, KP_LIST, keys_ptrs, -1, 45);
    keys_info = ra_infobox(g);
    for (a = 0; a < 4; a++) text[a] = cfg_string[STR_KEYS_SET + a];
    text[4] = cfg_string[STR_KEYS_NEW];
    g->freeheight = 1;
    body = ra_new(g, RA_LAYOUT, VGROUP, ADD(keys_list), CHILD_MinHeight, 120, CHILD_MinWidth,
                  (g->screen->Width > 700) ? 560 : g->screen->Width - 80, ADD(ra_buttonrow(g, KP_SET, text, 5)),
                  CHILD_WeightedHeight, 0, ADD(keys_info), CHILD_WeightedHeight, 0, TAG_END);
    if (cra_open(g, cfg_string[STR_KEYS_SCREEN], cra_root(g, body, 0))) {
        keys_ra = g;
        keys_msg(cfg_string[STR_KEYS_SCREEN]);
        for (r = -1; r < 0;) {
            id = 0;
            switch (cra_event(g, &id, &code)) {
                case EV_CANCEL: r = 0; break;
                case EV_OKAY:
                    if (id) r = 1;
                    break;
                case EV_GADGET:
                    sel = (LONG)ra_get(keys_list, LISTBROWSER_Selected);
                    if (id == KP_LIST) {
                        if (ra_get(keys_list, LISTBROWSER_RelEvent) != LBRE_DOUBLECLICK) break;
                        id = KP_SET;
                    }
                    if (id == KP_NEW) {
                        keys_newrun(g);
                        break;
                    }
                    if (sel < 0 || sel >= nrows) {
                        keys_msg(cfg_string[STR_RA_SELECTFIRST]);
                        break;
                    }
                    keys_msg(cfg_string[STR_KEYS_SCREEN]);
                    if (id == KP_SET || id == KP_ADD)
                        keys_setkey(sel, id == KP_ADD);
                    else if (id == KP_CLEAR || id == KP_DEFAULT)
                        keys_show(keys_clear(sel, id == KP_DEFAULT));
                    break;
            }
        }
        if (r && !keys_save()) {
            lsprintf(ebuf, cfg_string[STR_SAVE_FAILED], IoErr());
            request(ebuf);
        }
    }
    keys_ra = NULL;
    cra_end(g);
    if (r != 1) {
        keys_restore();
        doundo(undo, UNDO_MAIN);
    }
    doundo(undo, 0);
    LFreeRemember(&keys_key);
    keys_items = NULL;
    keys_ptrs = NULL;
    return (r);
}
