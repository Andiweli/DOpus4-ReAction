/*
 * boldfont.c - a bold version of any font (ReAction edition, not part of the original sources). Included by
 * Program/ra_prog.c and Config/ra_cfg.c.
 *
 * SetSoftStyle() would have to be called at every place where DirectoryOpus draws text, and it cannot be used for the
 * fonts of screens, menus and ReAction gadgets, which are given as a TextAttr. So here a real font is made in memory: every
 * character is drawn a second time, one pixel to the right. AddFont() makes it known under a name of its own
 * ("helvetica-DOpusBold.font"), under which everybody can open it.
 *
 * Several programs (DirectoryOpus, ConfigOpus) can use the same one. Whoever finds one that is not open any more, removes
 * it: bold_purge().
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the GNU General
 * Public License as published by the Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See COPYING / GPL-README.txt.
 */

#undef MIN
#undef MAX
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

#define BOLD_SUFFIX "-DOpusBold.font"

struct BoldFont {
    struct TextFont font;
    char name[64];
    /* followed by tf_CharLoc, tf_CharSpace, tf_CharKern, tf_CharData */
};

/* Is this one of our fonts? */
static int bold_own(struct TextFont *tf)
{
    char *name = tf->tf_Message.mn_Node.ln_Name;
    int len, suffix = sizeof(BOLD_SUFFIX) - 1;

    if (!name || (len = strlen(name)) <= suffix || len >= 64) return (0);
    return (!strcmp(name + len - suffix, BOLD_SUFFIX) && name == ((struct BoldFont *)tf)->name);
}

/* Free the bold fonts that nobody uses any more. */
void bold_purge(void)
{
    struct TextFont *tf, *next, *still;

    Forbid();
    for (tf = (struct TextFont *)GfxBase->TextFonts.lh_Head;
         (next = (struct TextFont *)tf->tf_Message.mn_Node.ln_Succ); tf = next) {
        if (tf->tf_Accessors || !bold_own(tf)) continue;
        StripFont(tf); /* first: its extension can forbid RemFont() */
        RemFont(tf);
        for (still = (struct TextFont *)GfxBase->TextFonts.lh_Head; still && still != tf;
             still = (struct TextFont *)still->tf_Message.mn_Node.ln_Succ);
        if (!still) FreeVec(tf);
    }
    Permit();
}

/* The N (1..16) pixels of ROW that begin with number X, at the left of the result. */
static UWORD bold_get(UBYTE *row, ULONG x, int n)
{
    ULONG v;

    row += x >> 3;
    v = ((ULONG)row[0] << 16) | (((x & 7) + n > 8) ? (ULONG)row[1] << 8 : 0) | (((x & 7) + n > 16) ? row[2] : 0);
    return ((UWORD)((v >> (8 - (x & 7))) & (0xffff0000UL >> n)));
}

/* Set the pixels V in ROW, the first one is number X. */
static void bold_put(UBYTE *row, ULONG x, UWORD v)
{
    ULONG bits = (ULONG)v << (8 - (x & 7));

    row += x >> 3;
    row[0] |= bits >> 16;
    if (bits & 0xffff) {
        row[1] |= bits >> 8;
        if (bits & 0xff) row[2] |= bits;
    }
}

/* Has character number X, WIDTH pixels wide, any pixel? */
static int bold_empty(struct TextFont *tf, ULONG x, int width)
{
    int a, y;

    for (y = 0; y < tf->tf_YSize; y++)
        for (a = 0; a < width; a += 16)
            if (bold_get((UBYTE *)tf->tf_CharData + y * tf->tf_Modulo, x + a, MIN(width - a, 16))) return (0);
    return (1);
}

/* The bold version of TF, which is closed then. Returns TF itself if there can be none. */
struct TextFont *bold_open(struct TextFont *tf)
{
    struct BoldFont *bold;
    struct TextFont *font;
    struct TextAttr attr;
    char name[64];
    UBYTE *from, *to;
    ULONG *loc, *oldloc, x, newx, size;
    WORD *space, *kern, adv;
    int num, a, b, n, y, w, neww, smear, prop, room, modulo;

    if (!tf || !tf->tf_CharLoc || tf->tf_Style & FSF_COLORFONT || tf->tf_Flags & FPF_REVPATH || bold_own(tf)) return (tf);
    for (a = 0; a < 63 - (int)sizeof(BOLD_SUFFIX) && tf->tf_Message.mn_Node.ln_Name[a]; a++)
        name[a] = tf->tf_Message.mn_Node.ln_Name[a];
    name[a] = 0;
    if (a > 5 && !strcmp(name + a - 5, ".font")) name[a - 5] = 0;
    strcat(name, BOLD_SUFFIX);
    attr.ta_Name = (STRPTR)name;
    attr.ta_YSize = tf->tf_YSize;
    attr.ta_Style = attr.ta_Flags = 0;
    if ((font = OpenFont(&attr))) {
        if (bold_own(font) && font->tf_YSize == tf->tf_YSize) {
            CloseFont(tf);
            return (font);
        }
        CloseFont(font);
    }

    oldloc = (ULONG *)tf->tf_CharLoc;
    num = tf->tf_HiChar - tf->tf_LoChar + 2; /* and one for all missing characters */
    prop = (tf->tf_Flags & FPF_PROPORTIONAL);
    smear = (tf->tf_BoldSmear < 1) ? 1 : (tf->tf_BoldSmear > 4) ? 4 : tf->tf_BoldSmear;
    for (a = 0, size = 0; a < num; a++) size += (oldloc[a] & 0xffff) + smear;
    if (size > 65000) return (tf);
    modulo = ((size + 15) >> 4) * 2;
    size = sizeof(struct BoldFont) + num * (sizeof(ULONG) + 2 * sizeof(WORD)) + modulo * tf->tf_YSize + 8;
    if (!(bold = AllocVec(size, MEMF_PUBLIC | MEMF_CLEAR))) return (tf);

    font = &bold->font;
    *font = *tf;
    memset(&font->tf_Message, 0, sizeof(struct Message));
    strcpy(bold->name, name);
    font->tf_Message.mn_Node.ln_Name = bold->name;
    font->tf_Message.mn_Node.ln_Type = NT_FONT;
    font->tf_Message.mn_Length = sizeof(struct TextFont);
    font->tf_Style &= ~FSF_TAGGED;
    font->tf_Flags = (font->tf_Flags & ~(FPF_DISKFONT | FPF_REMOVED)) | FPF_ROMFONT; /* bold_purge() removes it, nobody else */
    font->tf_Accessors = 0;
    loc = (ULONG *)(bold + 1);
    space = (WORD *)(loc + num);
    kern = space + num;
    font->tf_CharLoc = loc;
    if (tf->tf_CharSpace) font->tf_CharSpace = space;
    if (tf->tf_CharKern) font->tf_CharKern = kern;
    font->tf_CharData = kern + num;
    font->tf_Modulo = modulo;

    for (a = 0, newx = 0; a < num; a++) {
        x = oldloc[a] >> 16;
        w = oldloc[a] & 0xffff;
        adv = tf->tf_CharSpace ? ((WORD *)tf->tf_CharSpace)[a] : tf->tf_XSize;
        kern[a] = tf->tf_CharKern ? ((WORD *)tf->tf_CharKern)[a] : 0;
        neww = w;
        if (w && !bold_empty(tf, x, w)) {
            neww += smear;
            if (prop)
                adv += smear;
            else if (kern[a] + neww > adv) /* all have the same width: it does not leave its own place */
                neww = MAX(w, adv - kern[a]);
        }
        space[a] = adv;
        for (y = 0; y < tf->tf_YSize; y++) {
            from = (UBYTE *)tf->tf_CharData + y * tf->tf_Modulo;
            to = (UBYTE *)font->tf_CharData + y * modulo;
            for (b = 0; b < w; b += 16) {
                for (n = 0; n <= smear; n++) {
                    if ((room = neww - b - n) > w - b) room = w - b;
                    if (room > 0) bold_put(to, newx + b + n, bold_get(from, x + b, MIN(room, 16)));
                }
            }
        }
        loc[a] = (newx << 16) | neww;
        newx += neww;
    }

    AddFont(font);
    if (!(font = OpenFont(&attr))) {
        bold_purge();
        return (tf);
    }
    CloseFont(tf);
    return (font);
}
