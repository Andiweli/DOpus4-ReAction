/*

Directory Opus 4 - keyboard navigation (cursor line)

Added in 4.17pre19.b* (not part of the original GPL sources).

HOW IT WORKS
  - Every lister (win 0 = left, 1 = right) has ONE cursor entry, kb_cursor[win]: a pointer into the buffer that is
    currently shown (dopus_curwin[win]).  It is only a pointer; the row index is found by walking the list when needed
    (cursor_index), so sorting/re-reading cannot leave a stale index behind.
  - The cursor is drawn as a 1-pixel frame by entry_text() (main2.c) -> cursor_frame(), but only in the ACTIVE lister.
    Because the frame is part of the row's pixels, any normal repaint of a row (displaydir, display_entry) includes it.
    Colour: config->cursorcol (a pen; 0 = COMPLEMENT/inverted).
  - VISIBILITY (4.21, DirectoryOpus.opts "cursor.show"): auto (default) = the frame is hidden until a cursor key, Space,
    Enter or a typed letter is used; the first such key only SHOWS the frame (a typed letter shows it and jumps). A mouse
    click into a lister (doselection) hides it again.  always = the 4.20 behaviour.  never = no frame at all; the cursor
    keys scroll the lister as in 4.16 and Space/Enter do nothing.  A hidden cursor is never the implicit target of a
    command (cursor_implicit_target), so a button never acts on an entry the user cannot see.
  - Pointer safety:  kb_cursorbuf[win] remembers which buffer the pointer belongs to; if the lister now shows another
    buffer the pointer is dropped (cursor_validate).  free_file_memory() (main3.c) clears the pointer if its entry is freed.
  - SCROLLING GOTCHA: displaydir() scrolls by BLITTING rows and only paints the newly exposed row.  A frame still on
    screen would be dragged along and leave copies.  cursor_goto() therefore repaints the old row without the frame
    (using the OLD offset) BEFORE the offset changes, then repaints the new row afterwards.

KEYS (all handled in doidcmp.c, IDCMP_RAWKEY)
  Up/Down -> cursor_key     Enter -> path gadget     Ctrl/Shift+Enter -> cursor_activate(launch=1)
  Space   -> cursor_toggle  Backspace -> FUNC_PARENT  typed letter -> findfirstchar() -> cursor_to_entry
  The mouse wheel (NM_WHEEL_*) shares the case labels but only scrolls.

*/

#include "dopus.h"

/* ---------------- keyboard cursor line ----------------
   One cursor entry per lister (kb_cursor), drawn as a complement frame by entry_text() when its lister is the active one.
   kb_cursorbuf remembers which buffer the pointer belongs to; a pointer from another buffer is dropped. free_file_memory()
   clears the pointer when the entry is freed. */
struct Directory *kb_cursor[2];
struct DirectoryWindow *kb_cursorbuf[2];
static int find_len; /* find-as-you-type buffer length (see below); keys that are not letters reset it */
static struct Directory *kb_anchor[2];     /* range selection anchor (see cursor_range) */
static struct Directory *kb_ext_anchor[2]; /* anchor of a Shift+cursor style extension (cursor_extend) */
extern int kb_opt_find_timeout, kb_opt_cursor_target;
static int cursor_awake; /* cursor.show = auto: the frame is shown (a key was used since the last mouse click in a lister) */

/* Is the cursor frame shown now (see VISIBILITY at the top)? */
int cursor_shown(void)
{
    if (kb_opt_cursor_show == CS_ALWAYS) return (1);
    if (kb_opt_cursor_show == CS_NEVER) return (0);
    return (cursor_awake);
}

/* Repaint the cursor row of the active lister (after the frame was switched on or off). */
void cursor_refresh(void)
{
    int w = data_active_window;

    if (!Window || status_iconified || w < 0 || w > 1 || !dopus_curwin[w] || dopus_curwin[w]->total < 1) return;
    cursor_validate(w);
    cursor_redraw(w, kb_cursor[w], cursor_index(w));
}

/* cursor.show = auto: a mouse click in a lister hides the frame again (called by doselection) */
void cursor_sleep(void)
{
    if (kb_opt_cursor_show != CS_AUTO || !cursor_awake) return;
    cursor_awake = 0;
    cursor_refresh();
}

/*
 * cursor.show = auto: a keyboard action while the frame is hidden only shows it. Returns 1 if it was hidden (the
 * caller then stops, so the first key press never acts on an entry the user could not see).
 */
static int cursor_wake(win)
int win;
{
    int idx;

    if (kb_opt_cursor_show != CS_AUTO || cursor_awake) return (0);
    cursor_awake = 1;
    idx = cursor_fix(win); /* into the visible rows: it may have been scrolled away meanwhile */
    if (idx >= 0) {
        cursor_redraw(win, kb_cursor[win], idx);
        cursor_info(win);
    }
    return (1);
}

/* cursor.show = never: the cursor keys scroll the lister like in 4.16 (KIND = CM_*) */
static void cursor_scroll(win, kind)
int win, kind;
{
    struct DirectoryWindow *d = dopus_curwin[win];
    int lines = scrdata_dispwin_lines, max = d->total - lines;

    if (max <= 0) return;
    switch (kind) {
        case CM_UP: verticalscroll(win, -1); return;
        case CM_DOWN: verticalscroll(win, 1); return;
        case CM_PGUP: d->offset -= lines; break;
        case CM_PGDN: d->offset += lines; break;
        case CM_FIRST: d->offset = 0; break;
        case CM_LAST: d->offset = max; break;
    }
    if (d->offset > max) d->offset = max;
    if (d->offset < 0) d->offset = 0;
    fixvertprop(win);
    displaydir(win);
}

/*
 * Draw the cursor frame (a 1-pixel rectangle) around the row whose top is TOP in lister WIN. Pen 0 in the
 * configuration means "inverted": COMPLEMENT mode flips the pixels, so drawing the same frame twice removes it
 * again.
 */
void cursor_frame(win, top)
int win, top;
{
    struct RastPort *rp = &dir_rp[win];
    int x0 = scrdata_dirwin_xpos[win] + 1, x1 = x0 + scrdata_dispwin_width[win] - 3, y1;

    y1 = top + scrdata_font_ysize - 1 - grid_bottom; /* not over the line of the grid: inverted, it has another colour */

    if (config->cursorcol > 0 && config->cursorcol < 16) {
        SetDrMd(rp, JAM1);
        SetAPen(rp, screen_pens[(int)config->cursorcol].pen);
    }
    else
        SetDrMd(rp, COMPLEMENT);
    Move(rp, x0, top);
    Draw(rp, x1, top);
    Draw(rp, x1, y1);
    Draw(rp, x0, y1);
    Draw(rp, x0, top);
    SetDrMd(rp, JAM2);
}

/* The entry at position IDX (0 = first) in lister WIN, or NULL. */
static struct Directory *cursor_entry_at(win, idx)
int win, idx;
{
    struct Directory *e = dopus_curwin[win]->firstentry;

    while (e && idx-- > 0) e = e->next;
    return (e);
}

/* "Cursor lands on the directory we just left": cursor_remember_parent() stores the leaf name and the directory being
   left; as soon as a DIFFERENT directory with entries is shown in that lister, cursor_validate() looks the name up,
   puts the cursor there (view centred if it was off screen) and forgets it. */
static char leave_name[2][108];
static char leave_from[2][256];

/*
 * Before going to the parent directory: remember the name of the directory we leave, so that the cursor can
 * land on it in the parent listing (cursor_find_left()).
 */
void cursor_remember_parent(win)
int win;
{
    char *p = str_pathbuffer[win];
    int len = strlen(p), i;

    leave_name[win][0] = 0;
    while (len > 0 && p[len - 1] == '/') --len; /* "Work:A/B/" -> "Work:A/B" */
    if (len < 1 || p[len - 1] == ':') return;   /* a volume root: parent = device list, nothing to remember */
    for (i = len; i > 0 && p[i - 1] != '/' && p[i - 1] != ':'; i--);
    if (len - i < 1 || len - i >= (int)sizeof(leave_name[0])) return;
    strncpy(leave_name[win], p + i, len - i);
    leave_name[win][len - i] = 0;
    strncpy(leave_from[win], dopus_curwin[win]->directory, sizeof(leave_from[0]) - 1);
    leave_from[win][sizeof(leave_from[0]) - 1] = 0;
}

/*
 * After going to the parent: put the cursor on the directory we came from (remembered by
 * cursor_remember_parent()).
 */
static void cursor_find_left(win)
int win;
{
    struct DirectoryWindow *d = dopus_curwin[win];
    struct Directory *e;
    int idx = 0;

    if (!leave_name[win][0] || d->total < 1 || stricmp(d->directory, leave_from[win]) == 0) return;
    for (e = d->firstentry; e; e = e->next, idx++)
        if (stricmp(e->name, leave_name[win]) == 0) break;
    leave_name[win][0] = 0; /* consumed, found or not */
    if (!e) return;
    kb_cursor[win] = e;
    if (idx < d->offset || idx >= d->offset + scrdata_dispwin_lines) {
        d->offset = idx - scrdata_dispwin_lines / 2;
        if (d->offset > d->total - scrdata_dispwin_lines) d->offset = d->total - scrdata_dispwin_lines;
        if (d->offset < 0) d->offset = 0;
        fixvertprop(win);
    }
}

/* make the pointer valid for the buffer now shown; default = first visible entry */
/*
 * Drop the cursor pointer if it belongs to a buffer other than the one lister WIN shows now (see "Pointer
 * safety").
 */
void cursor_validate(win)
int win;
{
    struct DirectoryWindow *d = dopus_curwin[win];

    if (kb_cursorbuf[win] != d) {
        /* another buffer is shown now (Parent, Esc from the device list, buffer cycling...): take the cursor that was
           remembered for it, if that entry still exists (compare pointers only - it may have been freed) */
        struct Directory *e;

        kb_cursorbuf[win] = d;
        kb_cursor[win] = NULL;
        for (e = d->firstentry; e && d->cursor; e = e->next)
            if (e == d->cursor) {
                kb_cursor[win] = e;
                break;
            }
    }
    if (d->total > 0) {
        cursor_find_left(win); /* after Parent the left directory wins over a remembered cursor */
        if (!kb_cursor[win]) kb_cursor[win] = cursor_entry_at(win, d->offset);
    }
    if (kb_cursorbuf[win] == d) d->cursor = kb_cursor[win];
}

/* Row number of the cursor entry in lister WIN (walks the list), -1 if there is none. */
int cursor_index(win)
int win;
{
    struct Directory *e = dopus_curwin[win]->firstentry;
    int i = 0;

    while (e) {
        if (e == kb_cursor[win]) return (i);
        e = e->next;
        ++i;
    }
    return (-1);
}

/* Repaint the row of ENTRY (row IDX) in lister WIN, with or without the frame as appropriate. */
void cursor_redraw(win, entry, idx)
int win, idx;
struct Directory *entry;
{
    int o = idx - dopus_curwin[win]->offset;

    if (!entry || status_iconified || o < 0 || o >= scrdata_dispwin_lines) return;
    display_entry(entry, win, scrdata_dirwin_xpos[win] - dopus_curwin[win]->hoffset + 1,
                  scrdata_font_baseline + (scrdata_font_ysize * o) + scrdata_dirwin_ypos[win]);
}

/* Status line: attributes, date and comment of the cursor entry (what a mouse click on an entry shows), and the FULL name first if
   the lister had to shorten it ("Begin...end").  Only for the active lister. */
/* Show the cursor entry's details (size, date, protection, comment) in the status line. */
void cursor_info(win)
int win;
{
    struct Directory *e;
    char buf[MAXDISPLAYLENGTH], pbuf[10], dbuf[30];

    if (win != data_active_window || status_iconified || dopus_curwin[win]->total < 1) return;
    e = kb_cursor[win];
    if (!e || ENTRYTYPE(e->type) == ENTRY_CUSTOM) {
        dostatustext("");
        return;
    }
    buf[0] = 0;
    if (ENTRYTYPE(e->type) != ENTRY_DEVICE) {
        getprot(e->protection, pbuf);
        nodayseedate(&(e->date), dbuf);
        if (TextLength(&dir_rp[win], e->name, strlen(e->name)) >
            config->displaylength[win][DISPLAY_NAME] - scrdata_font_xsize)
            lsprintf(buf, "%s   ", e->name); /* the name is shortened in the list: show it whole */
        lsprintf(buf + strlen(buf), "%8s %18s ", pbuf, dbuf);
        if (e->comment) strncat(buf, e->comment, sizeof(buf) - strlen(buf) - 1);
    }
    dostatustext(buf);
}

/* the cursor index, forced into the visible rows (it may have been scrolled away with the wheel/scroller) */
/* Make sure lister WIN has a valid cursor (first entry if none); returns 0 if the lister is empty. */
int cursor_fix(win)
int win;
{
    int idx, old, lines = scrdata_dispwin_lines;
    struct Directory *oe;

    cursor_validate(win);
    if (dopus_curwin[win]->total < 1) return (-1);
    idx = old = cursor_index(win);
    if (idx < 0) idx = dopus_curwin[win]->offset;
    if (idx < dopus_curwin[win]->offset)
        idx = dopus_curwin[win]->offset;
    else if (idx >= dopus_curwin[win]->offset + lines)
        idx = dopus_curwin[win]->offset + lines - 1;
    if (idx >= dopus_curwin[win]->total) idx = dopus_curwin[win]->total - 1;
    if (idx != old) {
        oe = kb_cursor[win];
        kb_cursor[win] = cursor_entry_at(win, idx);
        if (old >= 0) cursor_redraw(win, oe, old);
        cursor_redraw(win, kb_cursor[win], idx);
        if (kb_cursorbuf[win] == dopus_curwin[win]) dopus_curwin[win]->cursor = kb_cursor[win];
    }
    return (idx);
}

/* Move the cursor of lister WIN to entry number IDX, scrolling if needed (see "SCROLLING GOTCHA" above). */
void cursor_goto(win, idx)
int win, idx;
{
    struct DirectoryWindow *d = dopus_curwin[win];
    struct Directory *oe;
    int old, oldoff = d->offset, lines = scrdata_dispwin_lines, maxoff;

    if (d->total < 1) return;
    cursor_validate(win);
    old = cursor_index(win);
    if (idx < 0) idx = 0;
    if (idx >= d->total) idx = d->total - 1;
    oe = kb_cursor[win];
    kb_cursor[win] = cursor_entry_at(win, idx);
    if (idx < d->offset)
        d->offset = idx;
    else if (idx >= d->offset + lines)
        d->offset = idx - lines + 1;
    maxoff = d->total - lines;
    if (maxoff < 0) maxoff = 0;
    if (d->offset > maxoff) d->offset = maxoff;
    if (d->offset < 0) d->offset = 0;
    if (d->offset != oldoff) {
        /* the list is about to be blitted: first repaint the old row WITHOUT the frame, or the blit drags it along */
        if (old >= 0 && oe != kb_cursor[win]) {
            int newoff = d->offset;
            d->offset = oldoff; /* old row index is relative to the OLD offset */
            cursor_redraw(win, oe, old);
            d->offset = newoff;
        }
        fixvertprop(win);
        displaydir(win);
        cursor_redraw(win, kb_cursor[win], idx); /* row may have been blitted in without its frame */
    }
    else if (oe != kb_cursor[win]) {
        if (old >= 0) cursor_redraw(win, oe, old);
        cursor_redraw(win, kb_cursor[win], idx);
    }
    dopus_curwin[win]->cursor = kb_cursor[win]; /* remember for when this buffer is shown again */
    cursor_info(win);
}

/* index the cursor moves to for movement KIND (CM_*), clamped to the list */
static int move_target(win, idx, kind)
int win, idx, kind;
{
    int n = dopus_curwin[win]->total, lines = scrdata_dispwin_lines;

    switch (kind) {
        case CM_UP: idx -= 1; break;
        case CM_DOWN: idx += 1; break;
        case CM_PGUP: idx -= lines; break;
        case CM_PGDN: idx += lines; break;
        case CM_FIRST: idx = 0; break;
        case CM_LAST: idx = n - 1; break;
    }
    if (idx >= n) idx = n - 1;
    if (idx < 0) idx = 0;
    return (idx);
}

/* move the cursor (KIND = CM_UP/DOWN/PGUP/PGDN/FIRST/LAST); ends any Shift-style extension */
/* Move the cursor by KIND (line up/down, page up/down, first, last). */
void cursor_move(win, kind)
int win, kind;
{
    int idx;

    find_len = 0;
    kb_ext_anchor[win] = NULL;
    if (kb_opt_cursor_show == CS_NEVER) {
        cursor_scroll(win, kind);
        return;
    }
    if (cursor_wake(win) || (idx = cursor_fix(win)) < 0) return;
    cursor_goto(win, move_target(win, idx, kind));
}

/* old interface: DIR = -1/+1, QUAL = qualifiers (Ctrl = first/last, Shift = page) */
/* Cursor up/down key handler: DIR = -1/+1, QUAL decides plain move / page / extend selection. */
void cursor_key(win, dir, qual)
int win, dir;
UWORD qual;
{
    if (qual & IEQUALIFIER_CONTROL)
        cursor_move(win, (dir < 0) ? CM_FIRST : CM_LAST);
    else if (qual & IEQUALIFIER_ANYSHIFT)
        cursor_move(win, (dir < 0) ? CM_PGUP : CM_PGDN);
    else
        cursor_move(win, (dir < 0) ? CM_UP : CM_DOWN);
}

/* select or deselect entry E (row index I) without touching the cursor */
static void ext_set(win, e, i, state)
int win, i, state;
struct Directory *e;
{
    if (!e || (e->selected ? 1 : 0) == state) return;
    if (ENTRYTYPE(e->type) == ENTRY_CUSTOM && (e->subtype != CUSTOMENTRY_USER || !(e->size & CUSTENTRY_CANSELECT)))
        return;
    e->selected = state ? TRUE : FALSE;
    updateselectinfo(e, win, 0);
    cursor_redraw(win, e, i);
}

/* Shift+cursor style selection (Explorer / Total Commander): the line where the extension started is the anchor; moving the
   cursor selects everything between the anchor and the cursor, moving back towards the anchor deselects the lines left behind. */
/*
 * Shift+cursor style selection: move the cursor and select everything between the anchor and the new position.
 */
void cursor_extend(win, kind)
int win, kind;
{
    struct DirectoryWindow *d = dopus_curwin[win];
    struct Directory *e;
    int idx, ai = -1, i, nw, oldlo, oldhi, newlo, newhi, lo, hi;

    find_len = 0;
    if (kb_opt_cursor_show == CS_NEVER) {
        cursor_scroll(win, kind);
        return;
    }
    if (cursor_wake(win) || (idx = cursor_fix(win)) < 0) return;
    if (kb_ext_anchor[win]) {
        for (e = d->firstentry, i = 0; e; e = e->next, i++)
            if (e == kb_ext_anchor[win]) {
                ai = i;
                break;
            }
    }
    if (ai < 0) { /* start of a new extension: the line under the cursor is the anchor and gets selected */
        ai = idx;
        kb_ext_anchor[win] = kb_cursor[win];
        ext_set(win, kb_cursor[win], idx, 1);
    }
    nw = move_target(win, idx, kind);
    oldlo = (ai < idx) ? ai : idx;
    oldhi = (ai < idx) ? idx : ai;
    newlo = (ai < nw) ? ai : nw;
    newhi = (ai < nw) ? nw : ai;
    lo = (oldlo < newlo) ? oldlo : newlo;
    hi = (oldhi > newhi) ? oldhi : newhi;
    for (e = d->firstentry, i = 0; e && i <= hi; e = e->next, i++) {
        int inold, innew;
        if (i < lo) continue;
        inold = (i >= oldlo && i <= oldhi);
        innew = (i >= newlo && i <= newhi);
        if (innew && !inold)
            ext_set(win, e, i, 1);
        else if (inold && !innew)
            ext_set(win, e, i, 0);
    }
    doselinfo(win);
    cursor_goto(win, nw);
}

/* Enter / Ctrl+Enter */
/* Enter the cursor entry if it is a directory or device, or launch it if it is a file (LAUNCH = 1). */
void cursor_activate(win, launch)
int win, launch;
{
    find_len = 0;
    kb_ext_anchor[win] = NULL;
    if (kb_opt_cursor_show == CS_NEVER || cursor_wake(win) || cursor_fix(win) < 0) return;
    busy();
    activate_entry(win, kb_cursor[win], launch);
    unbusy();
}

/* Space: toggle selection of the cursor entry, move down unless on the last line.
   Shift+Space (UP set): the same, but move up unless on the first line. */
/* Toggle the selection of the cursor entry and move the cursor down (UP = 1: up). */
void cursor_toggle(win, up)
int win, up;
{
    int idx;
    struct Directory *e;

    find_len = 0;
    kb_ext_anchor[win] = NULL;
    if (kb_opt_cursor_show == CS_NEVER || cursor_wake(win) || (idx = cursor_fix(win)) < 0) return;
    e = kb_cursor[win];
    kb_anchor[win] = e; /* range selection starts here */
    if (e && (ENTRYTYPE(e->type) != ENTRY_CUSTOM || e->subtype != CUSTOMENTRY_USER || (e->size & CUSTENTRY_CANSELECT)))
        toggleselect(win, idx - dopus_curwin[win]->offset, e);
    if (up ? idx > 0 : idx < dopus_curwin[win]->total - 1)
        cursor_goto(win, up ? idx - 1 : idx + 1);
    else {
        cursor_redraw(win, e, idx);
        cursor_info(win);
    }
}

/* Place the cursor on a given entry (typed-character jump) */
/* Put the cursor on ENTRY and make it visible. */
void cursor_to_entry(win, entry)
int win;
struct Directory *entry;
{
    struct Directory *e = dopus_curwin[win]->firstentry;
    int i = 0;

    if (kb_opt_cursor_show == CS_NEVER) return;
    if (kb_opt_cursor_show == CS_AUTO) cursor_awake = 1; /* a typed letter shows the frame AND jumps */
    while (e && e != entry) {
        e = e->next;
        ++i;
    }
    if (e) cursor_goto(win, i);
}


/* ---------------- find as you type ----------------
   Letters typed in quick succession (less than FIND_TIMEOUT_MS apart) build a prefix; the cursor jumps to the first entry whose name starts
   with it (ignoring case).  The first letter searches from the line AFTER the cursor (so pressing one letter repeatedly - slowly - walks through
   all matches), longer prefixes search from the cursor line itself (so refining a match keeps it).  The status line shows "Find: abc".
   Backspace removes the last letter while a find is active; Esc or any cursor/Space/Enter key ends it.
   Default: files AND folders.  With LISTER_JUMPFILES (popup "Letter jump: files only") a lower-case FIRST letter only matches files. */
static char find_buf[40];
static int find_win = -1;
static ULONG find_sec, find_micro;

/* Is a find-as-you-type search running in lister WIN (and not timed out)? */
static int find_active(win)
int win;
{
    LONG dt;

    if (find_len < 1 || find_win != win) return (0);
    dt = ((LONG)time_current_sec - (LONG)find_sec) * 1000 + ((LONG)time_current_micro - (LONG)find_micro) / 1000;
    return (dt >= 0 && dt < kb_opt_find_timeout);
}

/* Show the search text (or "no match") in the status bar. */
static void find_status(win, nomatch)
int win, nomatch;
{
    char buf[64];

    lsprintf(buf, "Find: %s%s", find_buf, nomatch ? "   (no match)" : "");
    dostatustext(buf);
    find_win = win;
    find_sec = time_current_sec;
    find_micro = time_current_micro;
}

/* search for the prefix from entry index START, wrapping; returns 1 and moves the cursor if found */
static int find_search(win, start)
int win, start;
{
    struct DirectoryWindow *d = dopus_curwin[win];
    struct Directory *e;
    int i, n = d->total, k, filesonly;

    filesonly = (config->listerdisplayflags[win] & LISTER_JUMPFILES) && !_isupper(find_buf[0]);
    if (n < 1) return (0);
    k = start % n;
    e = cursor_entry_at(win, k);
    for (i = 0; i < n && e; i++) {
        int j;
        for (j = 0; find_buf[j] && ToLower(e->name[j]) == ToLower(find_buf[j]); j++);
        if (!find_buf[j] && (!filesonly || ENTRYTYPE(e->type) == ENTRY_FILE)) {
            cursor_goto(win, k);
            return (1);
        }
        e = e->next;
        k++;
        if (!e) {
            e = d->firstentry;
            k = 0;
        }
    }
    return (0);
}

/* Typed character: returns 1 if handled, 0 = no exact match for a single first letter (caller falls back to the old "nearest name") */
/*
 * Find-as-you-type: add letter C to the search text and move the cursor to the first entry whose name starts
 * with it. The search text is cleared after kb_opt_find_timeout milliseconds without typing.
 */
int cursor_jump_letter(win, c)
int win;
char c;
{
    int idx;

    if (kb_opt_cursor_show == CS_NEVER) return (0); /* old behaviour: the lister scrolls to the nearest name */
    if (kb_opt_cursor_show == CS_AUTO && !cursor_awake) {
        cursor_awake = 1; /* a typed letter shows the frame AND jumps */
        cursor_refresh();
    }
    if ((idx = cursor_fix(win)) < 0) return (0);
    if (!find_active(win)) find_len = 0;
    if (find_len < (int)sizeof(find_buf) - 2) {
        find_buf[find_len++] = c;
        find_buf[find_len] = 0;
    }
    if (find_search(win, (find_len == 1) ? idx + 1 : idx)) {
        find_status(win, 0);
        return (1);
    }
    if (find_len == 1) {
        find_len = 0;
        return (0);
    } /* single letter, no exact match: old behaviour */
    find_status(win, 1);
    return (1);
}

/* Backspace while a find is active: drop the last letter; returns 1 if it was consumed */
/*
 * Backspace while searching: remove the last search letter. Returns 0 if no search was active (Backspace then
 * means "parent").
 */
int cursor_find_backspace(win)
int win;
{
    if (!find_active(win)) {
        find_len = 0;
        return (0);
    }
    find_buf[--find_len] = 0;
    if (find_len < 1) {
        dostatustext("");
        return (1);
    }
    find_search(win, cursor_fix(win));
    find_status(win, 0);
    return (1);
}

/* Esc while a find is active: cancel it; returns 1 if it was consumed */
/* Esc while searching: end the search. Returns 1 if a search was active. */
int cursor_find_cancel(win)
int win;
{
    if (!find_active(win)) {
        find_len = 0;
        return (0);
    }
    find_len = 0;
    dostatustext("");
    return (1);
}

/* ---------------- range selection (anchor: kb_anchor, declared at the top) ----------------
   Space remembers the entry it toggled as the ANCHOR; Ctrl+Space selects everything from the anchor to the cursor (inclusive) and moves
   the anchor to the cursor, so ranges can be extended in steps.  Without an anchor only the cursor entry is selected. */
/* Select everything from the anchor (the last toggled entry) to the cursor. */
void cursor_range(win)
int win;
{
    struct DirectoryWindow *d = dopus_curwin[win];
    struct Directory *e;
    int idx, ai = -1, i, lo, hi;

    find_len = 0;
    kb_ext_anchor[win] = NULL;
    if (kb_opt_cursor_show == CS_NEVER || cursor_wake(win) || (idx = cursor_fix(win)) < 0) return;
    if (kb_anchor[win]) { /* the anchor may be gone or in another buffer: look it up */
        for (e = d->firstentry, i = 0; e; e = e->next, i++)
            if (e == kb_anchor[win]) {
                ai = i;
                break;
            }
    }
    if (ai < 0) ai = idx;
    lo = (ai < idx) ? ai : idx;
    hi = (ai < idx) ? idx : ai;
    for (e = d->firstentry, i = 0; e && i <= hi; e = e->next, i++) {
        if (i < lo) continue;
        if (e->selected) continue;
        if (ENTRYTYPE(e->type) == ENTRY_CUSTOM && (e->subtype != CUSTOMENTRY_USER || !(e->size & CUSTENTRY_CANSELECT)))
            continue;
        e->selected = TRUE;
        updateselectinfo(e, win, 0);
        cursor_redraw(win, e, i);
    }
    kb_anchor[win] = kb_cursor[win];
    doselinfo(win);
}

/* ---------------- Esc in the path string gadget ----------------
   The path gadgets are plain string gadgets; Intuition swallows Esc while one is active.  A small edit hook turns Esc into
   "end the gadget with GADGETUP code 0x45" without changing the text; doidcmp.c then calls cursor_path_escape(), which throws
   the half-typed text away and shows the real directory again - like clicking away, but cancelling the edit. */
struct Hook path_edithook;
static char path_workbuf[260];

/*
 * A "hook" is the Amiga's standard callback: a struct Hook holding a function pointer, called with the hook in
 * a0, an object in a2 and a message in a1. This one is an EDIT HOOK for the path string gadgets: Intuition
 * calls it for every key typed into the gadget (SGH_KEY). For Esc it ends editing without accepting the text.
 */
static __saveds ULONG PathEditHookFunc(register struct Hook *hook __asm("a0"),
                                       register struct SGWork *sgw __asm("a2"),
                                       register ULONG *msg __asm("a1"))
{
    if (*msg == SGH_KEY && sgw->IEvent && sgw->IEvent->ie_Class == IECLASS_RAWKEY && sgw->IEvent->ie_Code == 0x45) {
        sgw->Code = 0x45;
        sgw->Actions = SGA_END; /* end, do not use (no change to the buffer) */
        return (~0);
    }
    return (0);
}

/*
 * Install the edit hook (and the work buffer string gadgets with hooks need) into the shared StringExtend
 * structure.
 */
void init_path_edithook(void)
{
    path_edithook.h_Entry = (ULONG (*)())PathEditHookFunc;
    path_edithook.h_SubEntry = NULL;
    path_edithook.h_Data = NULL;
    string_extend.EditHook = &path_edithook;
    string_extend.WorkBuffer = (UBYTE *)path_workbuf;
}

/* Esc in the path gadget: put the lister's real directory back into the gadget (undo the typing). */
void cursor_path_escape(win)
int win;
{
    if (win < 0 || win > 1) return;
    strncpy(str_pathbuffer[win], dopus_curwin[win]->directory, 255);
    str_pathbuffer[win][255] = 0;
    checkdir(str_pathbuffer[win], &path_strgadget[win]);
}

/* ---------------- the cursor line as the implicit target of commands ----------------
   When NOTHING is selected in the active lister, a function button / menu / hotkey that works on files acts on the cursor
   entry instead (like a one-entry selection that is removed again afterwards).  It reuses the existing "single file"
   mechanism (func_single_file, see dofunctionstring()/handlefunctionss() in custom.c), which selects the entry for the
   duration of the function and deselects it again - the same thing a double-click filetype action does.
   Delete included: single-file mode would skip the confirmation requester, so FUNC_DELETE asks whenever func_cursor_implicit is set,
   whatever the DELETE_ASK config says (an invisible selection must never delete silently). */
static int wants_file_function(function)
int function;
{
    switch (function) {
        case FUNC_READ:
        case FUNC_HEXREAD:
        case FUNC_ANSIREAD:
        case FUNC_SMARTREAD:
        case FUNC_SHOW:
        case FUNC_PLAY:
        case FUNC_LOOPPLAY:
        case FUNC_PRINT:
        case FUNC_COPY:
        case FUNC_COPYAS:
        case FUNC_MOVE:
        case FUNC_MOVEAS:
        case FUNC_RENAME:
        case FUNC_COMMENT:
        case FUNC_COMMENTREC:
        case FUNC_PROTECT:
        case FUNC_DATESTAMP:
        case FUNC_ICONINFO:
        case FUNC_ADDICON:
        case FUNC_ENCRYPT:
        case FUNC_CLONE:
        case FUNC_RUN:
        case FUNC_AUTO:
        case FUNC_AUTO2:
        case FUNC_AUTO3:
        case FUNC_AUTO4:
        case FUNC_BYTE:
        case FUNC_CHECKFIT:
        case FUNC_DIFF:
        case FUNC_DIFFPATCH:
        case FUNC_CRC:
        case FUNC_DELETE: return (1);
    }
    return (0);
}

/* does the function string (segments separated by '|') use the selected files? */
static int string_wants_file(func)
char *func;
{
    char seg[256], *p;
    int n = 0, function;

    for (;;) {
        if (*func == '|' && func[1] != '|')
            n = -1;
        else if (*func && n < 255)
            seg[n++] = *func;
        if (n < 0 || !*func) {
            if (n < 0) n = 0;
            seg[n] = 0;
            for (p = seg; *p && _isspace(*p); p++);
            if (*p == FC_INTERNAL) {
                char *fp;
                if ((function = getfunction(p, &fp)) != -1 && wants_file_function(function)) return (1);
            }
            for (p = seg; *p; p++)
                if (*p == '{' && (p[1] == 'o' || p[1] == 'O' || p[1] == 'f' || p[1] == 'F')) return (1);
            if (!*func) break;
            n = 0;
        }
        func++;
    }
    return (0);
}

/* Called by dofunctionstring() when nothing is selected: returns the cursor entry's name if FUNC should act on it, else NULL */
int func_cursor_implicit; /* set while a function runs on the implicit cursor target (Delete must still ask) */

/*
 * Functions like Copy work on the selected files; with nothing selected they can use the cursor entry instead.
 * If function FUNC would like a target and nothing is selected, return the cursor entry's name (else NULL).
 */
char *cursor_implicit_target(func, win)
char *func;
int win;
{
    struct Directory *e;

    if (!kb_opt_cursor_target || !cursor_shown() || win < 0 || win > 1 || status_iconified ||
        dopus_curwin[win]->total < 1)
        return (NULL);
    cursor_validate(win);
    e = kb_cursor[win];
    if (!e || cursor_index(win) < 0) return (NULL);
    if (ENTRYTYPE(e->type) != ENTRY_FILE && ENTRYTYPE(e->type) != ENTRY_DIRECTORY) return (NULL);
    if (!string_wants_file(func)) return (NULL);
    return (e->name);
}
