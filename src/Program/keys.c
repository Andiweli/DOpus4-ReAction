/*

Directory Opus 4 - configurable keyboard bindings and text options  (added in 4.17pre19.b*, not part of the original sources)

A plain text file  PROGDIR:DirectoryOpus.opts  (else  S:DirectoryOpus.opts)  is read at startup.  Syntax:

    ; comment (also # at the start of a line)
    [options]
    profile = amiga                 ; or "commander" (Shift+cursor selects, PageUp/PageDown page): chooses the DEFAULT key bindings
    find.timeout = 1500             ; ms between letters of a find-as-you-type
    cursor.acts.on.commands = yes   ; commands act on the cursor line when nothing is selected
    delete.cursor.confirm = always  ; always | config : Delete on the cursor line always asks (default) or follows the config
    path.tab = leave                ; Tab in the path gadget: leave | apply | cancel | switch | complete
    path.esc = cancel               ; Esc in the path gadget: cancel | leave | apply
    cursor.show = auto              ; cursor frame: auto (hidden until a key is used, a mouse click in a lister hides it) |
                                    ; always | never (no frame, cursor keys scroll like 4.16)
    [keys]
    cursor.pagedown = shift+down, pagedown      ; an action = one or more keys, "none" = unbound
    extend.down = none
    run "*Quit" = f10                           ; a key that runs a function: same text as a button's function
    run "Checksum {f} ALGO=MD5" quiet = ctrl+m  ;   (* internal, & ARexx, % Workbench, $ batch, ! CD, else AmigaDOS;
                                                ;    {f} etc. work as in buttons)

    viewer.highlight = yes          ; yes|no: the viewer shows C, asm, scripts, ARexx, Python, HTML, Markdown in colour (ANSI)

    [colours]                       ; pattern or @group = 1-15 or #RRGGBB
    *.c = 6                         ; file names matching a pattern (* and ?, no case) are drawn in this pen (1..15) - unselected files only
    *.asm = 7

A key is  [ctrl+][shift+][alt+]NAME , NAME = up down left right return enter space tab backspace esc del help insert pageup pagedown
home end f1..f10 kp0..kp9 (numeric keypad; defaults: kp8/kp2 = up/down, kp7/kp1 = first/last, kp9/kp3 = page), and the letters a..z and
digits 0..9 (taken from the current keymap, so "ctrl+z" is the key labelled Z also on a German keyboard; a letter WITHOUT ctrl/alt
takes that letter away from find-as-you-type).  A key bound to a new action is taken away from its old action.  Unknown names are
reported in the status line (first problem only) and ignored.

run "FUNCTION" [flags] = keys : FUNCTION is run like a button with that function. Flags (optional, any order): quiet (no output
window), async, reload (reload the files afterwards), rescan (re-read both listers afterwards).  Everything after the LAST quote is
flags/keys, so the function itself may contain quotes and "=".  Put comments of run lines on a line of their own.

How it works: kb_defaults() builds the default table (from the profile) with the same parser the file uses; kb_handle_key() is called
from the RAWKEY case in doidcmp.c AFTER the user's own hotkeys and the Commodore-key shortcuts; if the key is bound the action is
carried out (cursor.c) and the old hard-coded handling is skipped.  Keys that are not in the table (Left/Right scrolling, Help, letters
for find-as-you-type ...) keep their old behaviour.

*/

#include "dopus.h"
#include <devices/inputevent.h>
#include <proto/keymap.h>

struct Library *KeymapBase; /* only opened when a letter/digit key is bound (keymap-correct letters) */

#define MAXBIND 96

/* actions (numbers are internal only) */
enum {
    KA_NONE = 0,
    KA_UP,
    KA_DOWN,
    KA_PGUP,
    KA_PGDN,
    KA_FIRST,
    KA_LAST,
    KA_XUP,
    KA_XDOWN,
    KA_XPGUP,
    KA_XPGDN,
    KA_XFIRST,
    KA_XLAST,
    KA_TOGGLE,
    KA_TOGGLEUP,
    KA_RANGE,
    KA_ACTIVATE,
    KA_PATH,
    KA_PARENT,
    KA_ESCAPE,
    KA_SWITCH,
    KA_DEVICELIST,
    KA_BUFPREV,
    KA_BUFNEXT,
    KA_COUNT
};

static const struct {
    const char *name;
    int act;
} act_names[] = { { "cursor.up", KA_UP },          { "cursor.down", KA_DOWN },          { "cursor.pageup", KA_PGUP },
                  { "cursor.pagedown", KA_PGDN },  { "cursor.first", KA_FIRST },        { "cursor.last", KA_LAST },
                  { "extend.up", KA_XUP },         { "extend.down", KA_XDOWN },         { "extend.pageup", KA_XPGUP },
                  { "extend.pagedown", KA_XPGDN }, { "extend.first", KA_XFIRST },       { "extend.last", KA_XLAST },
                  { "select.toggle", KA_TOGGLE },  { "select.toggle.up", KA_TOGGLEUP }, { "select.range", KA_RANGE },
                  { "activate", KA_ACTIVATE },     { "pathgadget", KA_PATH },           { "parent", KA_PARENT },
                  { "escape", KA_ESCAPE },         { "lister.switch", KA_SWITCH },      { "devicelist", KA_DEVICELIST },
                  { "buffer.prev", KA_BUFPREV },   { "buffer.next", KA_BUFNEXT },       { NULL, 0 } };

static const struct {
    const char *name;
    UBYTE code;
} key_names[] = { { "up", 0x4C },    { "down", 0x4D },  { "right", 0x4E },  { "left", 0x4F },      { "return", 0x44 },
                  { "enter", 0x43 }, { "space", 0x40 }, { "tab", 0x42 },    { "backspace", 0x41 }, { "esc", 0x45 },
                  { "del", 0x46 },   { "help", 0x5F },  { "insert", 0x47 }, { "pageup", 0x48 },    { "pagedown", 0x49 },
                  { "home", 0x70 },  { "end", 0x71 },   { "kp0", 0x0F },    { "kp1", 0x1D },       { "kp2", 0x1E },
                  { "kp3", 0x1F },   { "kp4", 0x2D },   { "kp5", 0x2E },    { "kp6", 0x2F },       { "kp7", 0x3D },
                  { "kp8", 0x3E },   { "kp9", 0x3F },   { "f1", 0x50 },     { "f2", 0x51 },        { "f3", 0x52 },
                  { "f4", 0x53 },    { "f5", 0x54 },    { "f6", 0x55 },     { "f7", 0x56 },        { "f8", 0x57 },
                  { "f9", 0x58 },    { "f10", 0x59 },   { NULL, 0 } };

#define KM_SHIFT 1
#define KM_CTRL  2
#define KM_ALT   4
#define KM_CHAR  8 /* CODE is a character (a..z, 0..9) looked up through the keymap, not a raw key number */

/* run "FUNCTION" = key: the functions, in memory from AllocVec (the program's static data area is small) */
#define MAXKFUNC  32
#define KFUNC_LEN 200
#define KA_FUNC0  64 /* action number of kfunc[0]; kfunc[n] = KA_FUNC0 + n */
static struct kfunc {
    char func[KFUNC_LEN];
    int which;
} *kfunc;
static int nkfunc;

static struct {
    UBYTE code, mods, act;
} bind[MAXBIND];
static int nbind;

/* options */
int kb_opt_find_timeout = 1500;
int kb_opt_cursor_target = 1;
int kb_opt_delete_always = 1;
int kb_opt_path_tab = 0;    /* 0 leave 1 apply 2 cancel 3 switch 4 complete */
int kb_opt_view_hilite = 1; /* viewer colours source / scripts / Markdown (ANSI) */
int kb_opt_path_esc = 0;    /* 0 cancel 1 leave 2 apply */
int kb_opt_cursor_show = 0; /* cursor frame: CS_AUTO (until the mouse is used in a lister) CS_ALWAYS CS_NEVER */
static int profile_commander;

/*
 * [colours]: file names matching a pattern are drawn in a colour of their own (unselected files only).
 *     *.c       = 6            colour 1-15 of the configured palette
 *     *.lha     = #FF6A8C      a colour of its own (4.22): needs a screen with free colours, otherwise the closest one
 *     @pictures = #9BE38A      a ready-made group of file name extensions (4.22), see colgroups[]
 * The first matching rule counts.
 */
static struct {
    char pat[32];
    UBYTE pen;   /* 1-15, or 16 + number of the rule for a colour of its own */
    UBYTE group; /* 1 + index in colgroups[], 0 = PAT is a pattern */
    ULONG rgb;
} colrule[MAXCOLRULES];
static int ncolrule;

/* The extensions are stored with a blank on both sides: easy to search. */
static const struct {
    const char *name, *ext;
} colgroups[] = {
    { "@archives", " lha lzh lzx zip rar 7z tar gz tgz bz2 xz dms adf adz hdf iso z arc ace zoo " },
    { "@pictures", " iff ilbm lbm ham ham8 png jpg jpeg gif bmp tif tiff pcx webp svg ico pict tga psd " },
    { "@sounds", " mod med mmd s3m xm it ahx hvl sid mp3 ogg flac wav aiff aif 8svx svx mid midi " },
    { "@videos", " avi mpg mpeg mp4 mkv mov wmv flv anim cdxl webm " },
    { "@sources", " c h cpp cc hpp cxx a asm s i e rexx rx py pl lua js bas pas rs go java sh mak " },
    { "@texts", " txt doc readme md guide htm html xml css ini cfg prefs log pdf rtf nfo " },
    { "@icons", " info " },
    { NULL, NULL }
};

/* Does file NAME belong to the extension list EXT? ("mod.song" and "readme" count as well) */
static int groupmatch(ext, name)
const char *ext;
char *name;
{
    char buf[16], *dot, *e;
    int i, pass;

    dot = strrchr(name, '.');
    for (pass = 0; pass < 2; pass++) {
        /* 1st: what follows the last point, or the whole name; 2nd: what comes before the first one (mod.song) */
        e = (pass == 0 && dot) ? dot + 1 : name;
        buf[0] = ' ';
        for (i = 1; i < 14 && *e && (*e != '.' || pass == 0); e++) buf[i++] = ToLower(*e);
        buf[i] = ' ';
        buf[i + 1] = 0;
        if (i > 1 && i < 14 && strstr(ext, buf)) return (1);
        if (!dot || strnicmp(name, "mod.", 4)) break;
    }
    return (0);
}

/* The colour of its own (0xRRGGBB) that logical pen PEN (16...) stands for, -1 = not in use. */
long kb_rule_rgb(pen)
int pen;
{
    pen -= 16;
    return ((pen >= 0 && pen < ncolrule && colrule[pen].pen >= 16) ? (long)colrule[pen].rgb : -1);
}

/* Value of a colour rule: 1-15 or #RRGGBB. Returns the logical pen for rule number RULE, 0 = wrong. */
static int parse_rule_colour(val, rule)
char *val;
int rule;
{
    ULONG rgb = 0;
    int i, d;

    if (*val != '#') {
        i = atoi(val);
        return ((i < 1 || i > 15) ? 0 : i);
    }
    for (i = 1; i < 7; i++) {
        d = ToLower(val[i]);
        if (d >= '0' && d <= '9')
            d -= '0';
        else if (d >= 'a' && d <= 'f')
            d -= 'a' - 10;
        else
            return (0);
        rgb = rgb << 4 | d;
    }
    if (val[7]) return (0);
    colrule[rule].rgb = rgb;
    return (16 + rule);
}

/* Simple wildcard match ("*" and "?", case-insensitive) used by the [colours] name patterns. */
static int globmatch(pat, s)
char *pat, *s;
{
    for (; *pat; pat++, s++) {
        if (*pat == '*') {
            while (pat[1] == '*') pat++;
            if (!pat[1]) return (1);
            for (; *s; s++)
                if (globmatch(pat + 1, s)) return (1);
            return (0);
        }
        if (!*s) return (0);
        if (*pat != '?' && ToLower(*pat) != ToLower(*s)) return (0);
    }
    return (!*s);
}

/* the pen for NAME from the first matching rule, or 0 */
/* The pen for file name NAME from the [colours] rules, 0 = default colour. */
int kb_name_colour(name)
char *name;
{
    int i;
    for (i = 0; i < ncolrule; i++)
        if (colrule[i].group ? groupmatch(colgroups[colrule[i].group - 1].ext, name) : globmatch(colrule[i].pat, name))
            return (colrule[i].pen);
    return (0);
}
static char kb_msg[100]; /* first problem found while reading the file, shown once in the status line */

/*
 * Remember the first problem found in DirectoryOpus.opts (line number and text) to report it once
 * (kb_report()).
 */
static void kb_error(line, what, arg)
int line;
const char *what, *arg;
{
    if (!kb_msg[0]) lsprintf(kb_msg, "DirectoryOpus.opts line %ld: %s %s", (long)line, what, arg ? arg : "");
}

/* Remove key CODE+MODS from every action. */
static void unbind_key(code, mods)
int code, mods;
{
    int i;
    for (i = 0; i < nbind; i++)
        if (bind[i].code == code && bind[i].mods == mods) {
            bind[i] = bind[--nbind];
            i--;
        }
}

/* Remove all keys of action ACT. */
static void unbind_action(act)
int act;
{
    int i;
    for (i = 0; i < nbind; i++)
        if (bind[i].act == act) {
            bind[i] = bind[--nbind];
            i--;
        }
}

/* parse one key spec like "ctrl+shift+up"; returns 1 and sets *code,*mods, or 0 */
/*
 * Turn a key name like "shift+up" or "ctrl+kp7" into a raw key code and a modifier mask. Returns 0 if unknown.
 */
static int parse_key(spec, code, mods)
char *spec;
int *code, *mods;
{
    char tok[16];
    int m = 0, n, i;

    for (;;) {
        char *plus = strchr(spec, '+');
        n = plus ? (int)(plus - spec) : (int)strlen(spec);
        if (n < 1 || n >= (int)sizeof(tok)) return (0);
        strncpy(tok, spec, n);
        tok[n] = 0;
        for (i = 0; tok[i]; i++) tok[i] = ToLower(tok[i]);
        if (plus) {
            if (!strcmp(tok, "ctrl") || !strcmp(tok, "control"))
                m |= KM_CTRL;
            else if (!strcmp(tok, "shift"))
                m |= KM_SHIFT;
            else if (!strcmp(tok, "alt"))
                m |= KM_ALT;
            else
                return (0);
            spec = plus + 1;
            continue;
        }
        for (i = 0; key_names[i].name; i++)
            if (!strcmp(tok, key_names[i].name)) {
                *code = key_names[i].code;
                *mods = m;
                return (1);
            }
        if (!tok[1] && ((tok[0] >= 'a' && tok[0] <= 'z') || (tok[0] >= '0' && tok[0] <= '9'))) {
            *code = tok[0];
            *mods = m | KM_CHAR;
            return (1);
        }
        return (0);
    }
}

/* Strip spaces at both ends of S (in place). */
static char *trim(s)
char *s;
{
    char *e;
    while (*s && _isspace(*s)) s++;
    e = s + strlen(s);
    while (e > s && _isspace(e[-1])) *--e = 0;
    return (s);
}

/* Bind every key of the comma-separated LIST to action number ACT (replacing its old keys). */
static void bind_keys(act, list, line)
int act, line;
char *list;
{
    int code, mods;
    char *p;

    unbind_action(act);
    if (!stricmp(trim(list), "none")) return (1);
    for (p = list; p && *p;) {
        char *comma = strchr(p, ','), *spec;
        if (comma) *comma = 0;
        spec = trim(p);
        if (*spec) {
            if (!parse_key(spec, &code, &mods))
                kb_error(line, "unknown key", spec);
            else if (nbind < MAXBIND) {
                unbind_key(code, mods);
                bind[nbind].code = code;
                bind[nbind].mods = mods;
                bind[nbind].act = act;
                nbind++;
            }
        }
        p = comma ? comma + 1 : NULL;
    }
}

/* "action = key, key": bind the keys to the action called ACTION. Returns 1 if the action name is known. */
static int set_action_keys(action, list, line)
char *action, *list;
int line;
{
    int act = 0, i;

    for (i = 0; act_names[i].name; i++)
        if (!stricmp(act_names[i].name, action)) {
            act = act_names[i].act;
            break;
        }
    if (!act) {
        kb_error(line, "unknown action", action);
        return (0);
    }
    bind_keys(act, list, line);
    return (1);
}

/*
 * One line  run "FUNCTION" [flags] = keys  (P = the whole line, comments not yet removed). The function ends at
 * the LAST quote of the line, so it may itself contain quotes, "=" and ";"; after it come the flags, "=" and
 * the keys (a ";" there starts a comment).
 */
static void set_run_keys(p, line)
char *p;
int line;
{
    char *q1, *q2, *eq, *w, *c;
    int which, n;

    q1 = strchr(p, '"');
    q2 = strrchr(p, '"');
    if (!q1 || q2 == q1) {
        kb_error(line, "run needs a function in quotes:", p);
        return;
    }
    if ((c = strchr(q2, ';'))) *c = 0;
    if (!(eq = strchr(q2, '='))) {
        kb_error(line, "run line without = keys:", p);
        return;
    }
    *eq = 0;
    *q2 = 0;
    n = (int)(q2 - q1 - 1);
    if (n < 1 || n >= KFUNC_LEN) {
        kb_error(line, "run: function empty or too long", NULL);
        return;
    }
    which = FLAG_OUTWIND | FLAG_WB2F | FLAG_DOPUSF | FLAG_CDSOURCE; /* what a new button gets */
    for (w = strtok(q2 + 1, " \t"); w; w = strtok(NULL, " \t")) {
        if (!stricmp(w, "quiet"))
            which &= ~FLAG_OUTWIND;
        else if (!stricmp(w, "async"))
            which |= FLAG_ASYNC;
        else if (!stricmp(w, "reload"))
            which |= FLAG_RELOAD;
        else if (!stricmp(w, "rescan"))
            which |= FLAG_SCANSRCE | FLAG_SCANDEST;
        else
            kb_error(line, "run: unknown flag", w);
    }
    if (!kfunc && !(kfunc = AllocVec(MAXKFUNC * sizeof(struct kfunc), MEMF_ANY))) return;
    if (nkfunc >= MAXKFUNC) {
        kb_error(line, "too many run lines", NULL);
        return;
    }
    strncpy(kfunc[nkfunc].func, q1 + 1, n);
    kfunc[nkfunc].func[n] = 0;
    kfunc[nkfunc].which = which;
    bind_keys(KA_FUNC0 + nkfunc, trim(eq + 1), line);
    nkfunc++;
}

/*
 * The built-in key table, written as text and parsed with the same code as the file - so the defaults and the
 * file format can never disagree.
 */
static void kb_defaults(void)
{
    static const char *common[][2] = { { "cursor.up", "up, kp8" },
                                       { "cursor.down", "down, kp2" },
                                       { "cursor.first", "ctrl+up, home, kp7" },
                                       { "cursor.last", "ctrl+down, end, kp1" },
                                       { "select.toggle", "space" },
                                       { "select.toggle.up", "shift+space" },
                                       { "select.range", "ctrl+space" },
                                       { "activate", "ctrl+return, shift+return, ctrl+enter, shift+enter" },
                                       { "pathgadget", "return, enter" },
                                       { "parent", "backspace" },
                                       { "escape", "esc" },
                                       { "lister.switch", "tab" },
                                       { "devicelist", "alt+return" },
                                       { "buffer.prev", "alt+left" },
                                       { "buffer.next", "alt+right" },
                                       { NULL, NULL } };
    int i;
    char tmp[80];

    nbind = 0;
    for (i = 0; common[i][0]; i++) {
        strcpy(tmp, common[i][1]);
        set_action_keys((char *)common[i][0], tmp, 0);
    }
    if (profile_commander) { /* Shift+cursor selects; PageUp/PageDown page */
        strcpy(tmp, "shift+down");
        set_action_keys("extend.down", tmp, 0);
        strcpy(tmp, "shift+up");
        set_action_keys("extend.up", tmp, 0);
        strcpy(tmp, "pagedown, kp3");
        set_action_keys("cursor.pagedown", tmp, 0);
        strcpy(tmp, "pageup, kp9");
        set_action_keys("cursor.pageup", tmp, 0);
        strcpy(tmp, "shift+pagedown");
        set_action_keys("extend.pagedown", tmp, 0);
        strcpy(tmp, "shift+pageup");
        set_action_keys("extend.pageup", tmp, 0);
        strcpy(tmp, "shift+home");
        set_action_keys("extend.first", tmp, 0);
        strcpy(tmp, "shift+end");
        set_action_keys("extend.last", tmp, 0);
    }
    else { /* classic Amiga: Shift+cursor = page */
        strcpy(tmp, "shift+down, pagedown, kp3");
        set_action_keys("cursor.pagedown", tmp, 0);
        strcpy(tmp, "shift+up, pageup, kp9");
        set_action_keys("cursor.pageup", tmp, 0);
    }
}

/* 1 if V is "yes", "on", "true" or "1", else 0. */
static int yesno(v)
char *v;
{
    return (!stricmp(v, "yes") || !stricmp(v, "on") || !stricmp(v, "true") || !stricmp(v, "1"));
}

/* Index of V in the word list LIST, -1 if not found. */
static int choose(v, list)
char *v;
const char *list; /* "leave|apply|cancel": index of v or -1 */
{
    char tmp[64], *p, *q;
    int i = 0;
    strncpy(tmp, list, 63);
    tmp[63] = 0;
    for (p = tmp; p; i++) {
        q = strchr(p, '|');
        if (q) *q = 0;
        if (!stricmp(p, v)) return (i);
        p = q ? q + 1 : NULL;
    }
    return (-1);
}

/* One "key = value" line from the [options] section. */
static void apply_option(key, val, line)
char *key, *val;
int line;
{
    int v;
    if (!stricmp(key, "profile")) { /* handled before the defaults were built */
    }
    else if (!stricmp(key, "find.timeout")) {
        v = atoi(val);
        if (v >= 200 && v <= 10000)
            kb_opt_find_timeout = v;
        else
            kb_error(line, "find.timeout out of range (200-10000):", val);
    }
    else if (!stricmp(key, "cursor.acts.on.commands"))
        kb_opt_cursor_target = yesno(val);
    else if (!stricmp(key, "delete.cursor.confirm")) {
        v = choose(val, "config|always");
        if (v < 0)
            kb_error(line, "expected always|config:", val);
        else
            kb_opt_delete_always = v;
    }
    else if (!stricmp(key, "path.tab")) {
        v = choose(val, "leave|apply|cancel|switch|complete");
        if (v < 0)
            kb_error(line, "bad path.tab:", val);
        else
            kb_opt_path_tab = v;
    }
    else if (!stricmp(key, "viewer.highlight")) {
        v = choose(val, "no|yes");
        if (v < 0)
            kb_error(line, "expected yes|no:", val);
        else
            kb_opt_view_hilite = v;
    }
    else if (!stricmp(key, "lister.header")) {
        v = choose(val, "no|yes");
        if (v < 0)
            kb_error(line, "expected yes|no:", val);
        else
            kb_opt_lister_header = v;
    }
    else if (!stricmp(key, "cursor.show")) {
        v = choose(val, "auto|always|never");
        if (v < 0)
            kb_error(line, "expected auto|always|never:", val);
        else
            kb_opt_cursor_show = v;
    }
    else if (!stricmp(key, "path.esc")) {
        v = choose(val, "cancel|leave|apply");
        if (v < 0)
            kb_error(line, "bad path.esc:", val);
        else
            kb_opt_path_esc = v;
    }
    else
        kb_error(line, "unknown option", key);
}

/* read the options file (once, at startup) */
/*
 * Read DirectoryOpus.opts (next to the configuration) - sections [keys], [options], [colours] - on top of the
 * defaults.
 */
void kb_init(void)
{
    static const char *files[] = { "PROGDIR:DirectoryOpus.opts", "S:DirectoryOpus.opts", NULL };
    BPTR fh = 0;
    char *buf = NULL, *p, *next;
    int size = 0, i, line = 0, section = 0;

    kb_msg[0] = 0;
    kb_opt_find_timeout = 1500;
    kb_opt_cursor_target = 1;
    kb_opt_delete_always = 1;
    kb_opt_path_tab = 0;
    kb_opt_path_esc = 0;
    kb_opt_view_hilite = 1;
    kb_opt_lister_header = 1;
    kb_opt_cursor_show = CS_AUTO;
    profile_commander = 0;
    ncolrule = 0; /* defaults (also when re-read) */
    nkfunc = 0;
    for (i = 0; files[i] && !fh; i++) fh = Open((STRPTR)files[i], MODE_OLDFILE);
    if (fh) {
        Seek(fh, 0, OFFSET_END);
        size = Seek(fh, 0, OFFSET_BEGINNING);
        if (size > 0 && size <= 32768 && (buf = AllocVec(size + 2, MEMF_ANY))) {
            if (Read(fh, buf, size) == size)
                buf[size] = 0;
            else {
                FreeVec(buf);
                buf = NULL;
            }
        }
        Close(fh);
    }
    /* pass 1 (on a copy): only the profile - it decides the defaults; pass 2 below = everything else */
    if (buf) {
        char *copy = AllocVec(size + 2, MEMF_ANY);
        if (copy) {
            CopyMem(buf, copy, size + 1);
            for (p = copy; *p; p = next) {
                char *eq;
                next = strchr(p, '\n');
                if (next)
                    *next++ = 0;
                else
                    next = p + strlen(p);
                p = trim(p);
                if ((eq = strchr(p, '=')) && !strnicmp(p, "profile", 7)) {
                    char *val, *c;
                    *eq = 0;
                    val = trim(eq + 1);
                    if ((c = strchr(val, ';'))) *c = 0;
                    val = trim(val);
                    if (!stricmp(val, "commander"))
                        profile_commander = 1;
                    else if (!stricmp(val, "amiga"))
                        profile_commander = 0;
                    else
                        kb_error(0, "unknown profile", val);
                }
            }
            FreeVec(copy);
        }
    }
    kb_defaults();
    if (!buf) return;
    for (p = buf; *p; p = next) {
        char *eq, *c;
        ++line;
        next = strchr(p, '\n');
        if (next)
            *next++ = 0;
        else
            next = p + strlen(p);
        p = trim(p);
        if (section == 2 && !strnicmp(p, "run", 3) && (p[3] == ' ' || p[3] == '\t' || p[3] == '"')) {
            set_run_keys(p + 3, line); /* has its own comment rule (the function may contain ";") */
            continue;
        }
        if ((c = strchr(p, ';'))) *c = 0;
        p = trim(p);
        if (!*p || *p == '#') continue;
        if (*p == '[') {
            if (!strnicmp(p, "[options]", 9))
                section = 1;
            else if (!strnicmp(p, "[keys]", 6))
                section = 2;
            else if (!strnicmp(p, "[colours]", 9) || !strnicmp(p, "[colors]", 8))
                section = 3;
            else {
                section = 0;
                kb_error(line, "unknown section", p);
            }
            continue;
        }
        if (!(eq = strchr(p, '='))) {
            kb_error(line, "expected key = value:", p);
            continue;
        }
        *eq = 0;
        {
            char *key = trim(p), *val = trim(eq + 1);
            if (section == 1)
                apply_option(key, val, line);
            else if (section == 2)
                set_action_keys(key, val, line);
            else if (section == 3) { /* pattern = pen */
                int pen = 0, g = 0;
                if (ncolrule >= MAXCOLRULES) {
                    kb_error(line, "too many colour rules:", key);
                    continue;
                }
                if (*key == '@') { /* a group */
                    while (colgroups[g].name && stricmp(colgroups[g].name, key)) g++;
                    g = colgroups[g].name ? g + 1 : -1;
                }
                if (g < 0 || strlen(key) > 31 || !(pen = parse_rule_colour(val, ncolrule)))
                    kb_error(line, "bad colour rule:", key);
                else {
                    strcpy(colrule[ncolrule].pat, key);
                    colrule[ncolrule].group = g;
                    colrule[ncolrule].pen = pen;
                    ncolrule++;
                }
            }
            else
                kb_error(line, "entry outside [options]/[keys]:", key);
        }
    }
    FreeVec(buf);
    for (i = 0; i < nbind; i++)
        if (bind[i].mods & KM_CHAR) {
            if (!KeymapBase) KeymapBase = OpenLibrary("keymap.library", 36);
            break;
        }
}

/* Free what kb_init() allocated (at quit). */
void kb_free(void)
{
    if (kfunc) FreeVec(kfunc);
    kfunc = NULL;
    nkfunc = 0;
    if (KeymapBase) CloseLibrary(KeymapBase);
    KeymapBase = NULL;
}

/* shown once by doidcmp() when the window is up */
/* Show the first problem found in DirectoryOpus.opts in the status bar (once, at start-up). */
void kb_report(void)
{
    if (kb_msg[0]) {
        dostatustext(kb_msg);
        kb_msg[0] = 0;
    }
}

/*
 * The action bound to key CODE with qualifiers QUAL (Shift/Ctrl/Alt folded into KM_ bits); KA_NONE if unbound.
 */
static int lookup(code, qual)
int code;
UWORD qual;
{
    int mods = 0, i;
    if (qual & IEQUALIFIER_ANYSHIFT) mods |= KM_SHIFT;
    if (qual & IEQUALIFIER_CONTROL) mods |= KM_CTRL;
    if (qual & (IEQUALIFIER_LALT | IEQUALIFIER_RALT)) mods |= KM_ALT;
    for (i = 0; i < nbind; i++)
        if (bind[i].code == code && bind[i].mods == mods) return (bind[i].act);
    if (KeymapBase) { /* letters and digits: what the keymap makes of this key without qualifiers */
        struct InputEvent ie;
        char ch[4];

        memset(&ie, 0, sizeof(ie));
        ie.ie_Class = IECLASS_RAWKEY;
        ie.ie_Code = code;
        if (MapRawKey(&ie, ch, sizeof(ch), NULL) == 1) {
            int c = ToLower((UBYTE)ch[0]);
            for (i = 0; i < nbind; i++)
                if ((bind[i].mods & KM_CHAR) && bind[i].code == c && bind[i].mods == (mods | KM_CHAR))
                    return (bind[i].act);
        }
    }
    return (KA_NONE);
}

/* Called for a key press (not a key-up, not a user hotkey). Returns 1 if the key was bound and handled; *function may be set. */
/*
 * Called from doidcmp.c for every key press: if CODE/QUAL is bound, do the action and return 1 (FUNCTION may be
 * set to a FUNC_xxx to run); return 0 to let the built-in key handling continue.
 */
int kb_handle_key(code, qual, function)
int code;
UWORD qual;
int *function;
{
    int act, win = data_active_window;

    if (status_iconified || !(act = lookup(code, qual))) return (0);
    switch (act) {
        case KA_UP: cursor_move(win, CM_UP); break;
        case KA_DOWN: cursor_move(win, CM_DOWN); break;
        case KA_PGUP: cursor_move(win, CM_PGUP); break;
        case KA_PGDN: cursor_move(win, CM_PGDN); break;
        case KA_FIRST: cursor_move(win, CM_FIRST); break;
        case KA_LAST: cursor_move(win, CM_LAST); break;
        case KA_XUP: cursor_extend(win, CM_UP); break;
        case KA_XDOWN: cursor_extend(win, CM_DOWN); break;
        case KA_XPGUP: cursor_extend(win, CM_PGUP); break;
        case KA_XPGDN: cursor_extend(win, CM_PGDN); break;
        case KA_XFIRST: cursor_extend(win, CM_FIRST); break;
        case KA_XLAST: cursor_extend(win, CM_LAST); break;
        case KA_TOGGLE: cursor_toggle(win, 0); break;
        case KA_TOGGLEUP: cursor_toggle(win, 1); break;
        case KA_RANGE: cursor_range(win); break;
        case KA_ACTIVATE: cursor_activate(win, 1); break;
        case KA_PATH: ActivateStrGad(&path_strgadget[win], Window); break;
        case KA_PARENT:
            if (!cursor_find_backspace(win)) *function = FUNC_PARENT;
            break;
        case KA_ESCAPE:
            if (cursor_find_cancel(win)) break;
            if (dopus_curwin[win] == dopus_specialwin[win]) incrementbuf(win, -1, 1);
            break;
        case KA_SWITCH: makeactive(1 - win, 1); break;
        case KA_DEVICELIST: *function = FUNC_DEVICELIST; break;
        case KA_BUFPREV: incrementbuf(win, -1, 1); break;
        case KA_BUFNEXT: incrementbuf(win, 1, 1); break;
        default:
            if (act >= KA_FUNC0 && act < KA_FUNC0 + nkfunc && kfunc) {
                struct dopusfuncpar par;

                defaultpar(&par);
                par.which = kfunc[act - KA_FUNC0].which;
                dofunctionstring(kfunc[act - KA_FUNC0].func, kfunc[act - KA_FUNC0].func, NULL, &par);
                break;
            }
            return (0);
    }
    return (1);
}

/* A path gadget ended (GADGETUP). CODE: 0x5f = Help (completion), 0x45 = Esc (from our edit hook), 0x09 = Tab, anything else = Return.
   Esc and Tab follow the path.esc / path.tab options: cancel (restore the real directory), leave (keep the text, just leave the
   gadget), apply (like Return: read the directory), switch (leave and make the other lister active), complete (path completion). */
/* A key that ended editing of a path gadget (Return, Esc, Tab, Help): do what the [options] say for it. */
void kb_path_exit(gadgetid, code, qual)
int gadgetid, code;
UWORD qual;
{
    int apply = 0;

    if (code == 0x5f) {
        do_path_completion(gadgetid, qual);
        return;
    }
    if (code == 0x45) { /* Esc: 0 cancel 1 leave 2 apply */
        if (kb_opt_path_esc == 0)
            cursor_path_escape(gadgetid);
        else if (kb_opt_path_esc == 2)
            apply = 1;
    }
    else if (code == 0x9) { /* Tab: 0 leave 1 apply 2 cancel 3 switch 4 complete */
        switch (kb_opt_path_tab) {
            case 1: apply = 1; break;
            case 2: cursor_path_escape(gadgetid); break;
            case 3: makeactive(1 - gadgetid, 1); break;
            case 4: do_path_completion(gadgetid, qual); break;
        }
    }
    else
        apply = 1; /* Return */
    if (apply) {
        makeactive(gadgetid, 0);
        startgetdir(gadgetid, SGDFLAGS_CANMOVEEMPTY);
    }
}
