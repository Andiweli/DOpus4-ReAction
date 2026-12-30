/*
 * raicon.c - ReAction version of the Icon Information requester. doiconinfo() reads the icon and calls it before
 * it opens the classic requester.
 *
 * This program is free software; you can redistribute it and/or modify it under the terms of the GNU General
 * Public License as published by the Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version. See COPYING / GPL-README.txt.
 */

#include "iconinfo.h"
#include <workbench/icon.h>
#include "../ra/radlg.h"

void remapimage(struct Image *icon);

#define TT_NEW  100 /* tool types that can be added */
#define TT_SIZE 256 /* size of the string gadget */

/* Add the line "TEXT: VALUE" to BUF (size 512). The underscore of a shortcut is left out. */
static void info_line(char *buf, char *text, char *value)
{
    char *p = buf + strlen(buf);

    if (!text || strlen(buf) + strlen(text) + strlen(value) > 500) return;
    if (*buf) *p++ = '\n';
    for (; *text; text++)
        if (*text != '_') *p++ = *text;
    lsprintf(p, ": %s", value);
}

static void info_number(char *buf, char *text, long value)
{
    char num[16];

    lsprintf(num, "%ld", value);
    info_line(buf, text, num);
}

/* Double the size of a picture of W x H pixels. Slanted edges are followed (Scale2x), so that no new colours are needed. */
static void icon_double(UWORD *from, UWORD *to, int w, int h)
{
    int x, y, w2 = w * 2;
    UWORD c, up, down, left, right;

    for (y = 0; y < h; y++, to += w2) {
        for (x = 0; x < w; x++, from++, to += 2) {
            c = *from;
            up = y ? from[-w] : c;
            down = (y < h - 1) ? from[w] : c;
            left = x ? from[-1] : c;
            right = (x < w - 1) ? from[1] : c;
            to[0] = to[1] = to[w2] = to[w2 + 1] = c;
            if (up == down || left == right) continue;
            if (left == up) to[0] = left;
            if (up == right) to[1] = right;
            if (left == down) to[w2] = left;
            if (down == right) to[w2 + 1] = right;
        }
    }
}

/*
 * Picture P shows IMAGE, SCALE = 1 or 2 times as large. MASK = the mask of icon.library or NULL: then the pixels with
 * the colour of the background that touch the edge are the ones around the icon.
 */
static int icon_picture(struct RaGui *g, struct RaPicture *p, struct Image *image, PLANEPTR mask, int scale)
{
    struct RastPort rp;
    struct BitMap *bm;
    UWORD *pix, *all; /* pen + 256 * mask */
    UBYTE *pens, *masks;
    int w = image->Width, h = image->Height, depth = g->dri->dri_Depth, x, y, a, b, row = ((w + 15) >> 4) * 2, num = w * h, more;

    if (depth > 8) depth = 8;
    if (!p->mask && !ra_picalloc(g, p, w * scale, h * scale, depth)) return (0);
    if (!(all = AllocVec(num * 5 * sizeof(UWORD) + num * 8, MEMF_ANY | MEMF_CLEAR))) return (0);
    if (!(bm = AllocBitMap(w, h, depth, BMF_CLEAR, NULL))) {
        FreeVec(all);
        return (0);
    }
    InitRastPort(&rp);
    rp.BitMap = bm;
    DrawImage(&rp, image, -image->LeftEdge, -image->TopEdge);
    WaitBlit();
    if (mask) { /* AROS: the masks of old icons are (nearly) empty */
        for (a = b = 0; a < row * h; a++)
            for (x = mask[a]; x; x &= x - 1) b++;
        if (b < num / 8) mask = NULL;
    }
    for (y = 0, pix = all; y < h; y++) {
        for (x = 0; x < w; x++, pix++) {
            for (a = b = 0; a < depth; a++)
                if (bm->Planes[a][y * bm->BytesPerRow + (x >> 3)] & (0x80 >> (x & 7))) b |= 1 << a;
            if (!mask || (mask[y * row + (x >> 3)] & (0x80 >> (x & 7)))) b |= 256;
            *pix = b;
        }
    }
    FreeBitMap(bm);
    for (more = !mask; more;) {
        for (y = more = 0, pix = all; y < h; y++) {
            for (x = 0; x < w; x++, pix++) {
                if (*pix != 256 + g->dri->dri_Pens[BACKGROUNDPEN]) continue;
                if (x && x < w - 1 && y && y < h - 1 && (pix[-1] & 256) && (pix[1] & 256) && (pix[-w] & 256) && (pix[w] & 256))
                    continue;
                *pix = 0;
                more = 1;
            }
        }
    }
    pix = all;
    if (scale > 1) {
        icon_double(all, all + num, w, h);
        pix += num;
        num *= 4;
    }
    pens = (UBYTE *)(all + w * h * 5);
    masks = pens + num;
    for (a = 0; a < num; a++) {
        pens[a] = pix[a];
        masks[a] = pix[a] >> 8;
    }
    ra_picpixels(p, pens, masks);
    FreeVec(all);
    return (1);
}

/*
 * Show and edit icon DOBJ of file NAME (shown as TITLE). FIB is the file's data or NULL if there is only the icon,
 * INFO the disk's data (disk icons), DATE the text of its date. Returns -1 = cancel, 0 = skip, 1 = saved,
 * RA_FAILED = no ReAction.
 */
int ra_iconinfo(struct VisInfo *vis, char *name, char *title, struct DiskObject *dobj, struct FileInfoBlock *fib,
                struct InfoData *info, char *date)
{
    enum { RID_SAVE = 1, RID_SKIP, RID_CANCEL, RID_REMAP, RID_IMAGE, RID_STACK, RID_COMMENT, RID_TOOL, RID_LIST,
           RID_TT, RID_NEW, RID_DELETE, RID_BIT };
    char *buttons[3] = { string_table[STR_SAVE], string_table[STR_SKIP], string_table[STR_CANCEL] };
    struct Window *ref = NULL;
    struct Screen *screen = NULL;
    struct Image *image1 = (struct Image *)dobj->do_Gadget.GadgetRender, *image2 = NULL;
    struct DOpusRemember *key = NULL;
    struct RaGui *g;
    struct RaPicture pic1, pic2;
    PLANEPTR mask1 = NULL, mask2 = NULL;
    Object *bit[6], *bits = NULL, *image, *stack = NULL, *comment = NULL, *tool = NULL, *list = NULL, *tt = NULL,
        *del = NULL, *types = NULL, *left, *right, *upper, *fields = NULL, *root, *picture = NULL;
    char **ttarray = NULL, **oldtt = dobj->do_ToolTypes, *oldtool = dobj->do_DefaultTool, *text = NULL, *ptr;
    char infotext[512], wintitle[120], namebuf[256], *colon;
    BPTR lock;
    int a, b, id, code, event, ret = 2, ttcount = 0, ttmax = 0, cur = -1, type = dobj->do_Type, commit, hasbits, scale;

    if (vis->vi_screen) {
        if (vis->vi_flags & VISF_WINDOW)
            ref = (struct Window *)vis->vi_screen;
        else
            screen = vis->vi_screen;
    }
    if (!image1 || !(g = ra_dialogon(ref, screen, RAF(RA_STRING) | RAF(RA_CHECKBOX) | RAF(RA_LISTBROWSER))))
        return (RA_FAILED);
    g->compact = (g->screen->Height < 320);

    if (dobj->do_Gadget.Flags & GFLG_GADGHIMAGE) image2 = (struct Image *)dobj->do_Gadget.SelectRender;
    hasbits = (fib && type != WBDISK);

    LStrnCpy(wintitle, title, 80);
    wintitle[80] = 0;
    if (!wintitle[0]) { /* the icon of a disk: the name of its volume */
        LStrnCpy(namebuf, name, 255);
        namebuf[255] = 0;
        if ((colon = strchr(namebuf, ':'))) colon[1] = 0;
        if (colon && (lock = Lock(namebuf, ACCESS_READ))) {
            if (NameFromLock(lock, namebuf, 255) && (colon = strchr(namebuf, ':'))) {
                *colon = 0;
                LStrnCpy(wintitle, namebuf, 80);
                wintitle[80] = 0;
            }
            UnLock(lock);
        }
    }
    lsprintf(wintitle + strlen(wintitle), " (%s)", icon_type_names[type - 1]);

    /* what cannot be changed */
    infotext[0] = 0;
    if (type == WBDISK) {
        info_number(infotext, specific_gadtext[0][0], info->id_NumBlocks);
        info_number(infotext, specific_gadtext[0][1], info->id_NumBlocksUsed);
        info_number(infotext, specific_gadtext[0][2], info->id_NumBlocks - info->id_NumBlocksUsed);
        info_number(infotext, specific_gadtext[0][3], info->id_BytesPerBlock);
    }
    else if (type == WBTOOL || type == WBPROJECT) {
        if (fib) {
            info_number(infotext, string_table[STR_BLOCKS], fib->fib_NumBlocks);
            info_number(infotext, string_table[STR_BYTES], fib->fib_Size);
        }
        else {
            info_line(infotext, string_table[STR_BLOCKS], "---");
            info_line(infotext, string_table[STR_BYTES], "---");
        }
    }
    info_line(infotext, specific_gadtext[type - 1][4], date);
    if (type == WBDISK) {
        a = (info->id_DiskState == ID_VALIDATING) ? STR_VALIDATING :
            (info->id_DiskState == ID_WRITE_PROTECTED) ? STR_WRITE_PROTECTED : STR_READ_WRITE;
        LStrCat(infotext, "\n");
        LStrCat(infotext, string_table[a]);
    }

    if (type == WBTOOL || type == WBPROJECT)
        stack = ra_number(g, RID_STACK, dobj->do_StackSize < 4096 ? 4096 : dobj->do_StackSize, 99999999);

    /*
     * left: the image and the texts below it. It is a button that stays pressed after a click and shows the second image
     * then. Around the icon the background of the window is seen. Small icons are shown twice as large if there is room.
     */
    memset(&pic1, 0, sizeof(pic1));
    memset(&pic2, 0, sizeof(pic2));
    if (IconBase->lib_Version >= 44)
        IconControl(dobj, ICONCTRLA_GetImageMask1, (ULONG)&mask1, ICONCTRLA_GetImageMask2, (ULONG)&mask2, TAG_END);
    a = image1->Width;
    b = image1->Height;
    if (image2 && image2->Width > a) a = image2->Width;
    if (image2 && image2->Height > b) b = image2->Height;
    scale = (a <= 100 && b <= 100 && b * 2 + 280 < g->screen->Height && a * 2 + 280 < g->screen->Width) ? 2 : 1;
    if (icon_picture(g, &pic1, image1, mask1, scale) && (!image2 || icon_picture(g, &pic2, image2, mask2, scale)))
        picture = ra_picture(g, &pic1, image2 ? &pic2 : NULL);
    if (picture)
        image = ra_new(g, RA_BUTTON, GA_ID, RID_IMAGE, GA_RelVerify, TRUE, BUTTON_PushButton, TRUE, BUTTON_Transparent, TRUE,
                       BUTTON_RenderImage, (ULONG)picture, image2 ? BUTTON_SelectImage : TAG_IGNORE, (ULONG)picture, TAG_END);
    else {
        scale = 1;
        image = ra_new(g, RA_BUTTON, GA_ID, RID_IMAGE, GA_RelVerify, TRUE, BUTTON_PushButton, TRUE, BUTTON_RenderImage,
                       (ULONG)image1, image2 ? BUTTON_SelectImage : TAG_IGNORE, (ULONG)image2, TAG_END);
    }
    left = ra_new(g, RA_LAYOUT, VGROUP, ADD(image), CHILD_MinWidth, a * scale + 16, CHILD_MinHeight, b * scale + 12,
                  ADD(ra_textlines(g, infotext, LALIGN_TOP)), CHILD_WeightedHeight, 0,
                  stack ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)stack, stack ? CHILD_WeightedHeight : TAG_IGNORE, 0,
                  stack ? CHILD_Label : TAG_IGNORE, stack ? (ULONG)ra_label(g, string_table[STR_STACK]) : 0, TAG_END);

    if (hasbits) {
        for (a = 0; a < 6; a++) {
            b = (fib->fib_Protection & protect_flags[a]) ? 1 : 0;
            if (protect_flags[a] < 16) b = !b; /* r, w, e, d are stored inverted */
            bit[a] = ra_check(g, RID_BIT + a, string_table[STR_SCRIPT + a], b);
        }
        bits = ra_new(g, RA_LAYOUT, VGROUP, ADD(bit[0]), ADD(bit[1]), ADD(bit[2]), ADD(bit[3]), ADD(bit[4]),
                      ADD(bit[5]), TAG_END);
    }
    /* right: the protection bits */
    right = ra_new(g, RA_LAYOUT, VGROUP, bits ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)bits,
                   bits ? CHILD_WeightedHeight : TAG_IGNORE, 0,
                   ADD(ra_button(g, RID_REMAP, string_table[STR_REMAP_COLORS])), CHILD_WeightedHeight, 0, TAG_END);
    upper = ra_new(g, RA_LAYOUT, HGROUP, FRAME, ADD(left), ADD(right), CHILD_WeightedWidth, 0, TAG_END);

    if (hasbits) comment = ra_string(g, RID_COMMENT, fib->fib_Comment, 80, 40);
    if (type == WBDISK || type == WBPROJECT) tool = ra_string(g, RID_TOOL, oldtool ? oldtool : "", 257, 40);
    if (comment || tool)
        fields = ra_new(g, RA_LAYOUT, VGROUP, comment ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)comment,
                        comment ? CHILD_Label : TAG_IGNORE,
                        comment ? (ULONG)ra_label(g, string_table[STR_COMMENT]) : 0,
                        tool ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)tool, tool ? CHILD_Label : TAG_IGNORE,
                        tool ? (ULONG)ra_label(g, string_table[STR_DEFAULT_TOOL]) : 0, TAG_END);

    /* tool types: our own copy of the array; the strings are the icon's until they are edited */
    if (type == WBTOOL || type == WBPROJECT || type == WBDRAWER) {
        for (; oldtt && oldtt[ttcount]; ttcount++);
        ttmax = ttcount + TT_NEW;
        if (!(ttarray = LAllocRemember(&key, (ttmax + 1) * sizeof(char *), MEMF_CLEAR))) g->failed = 1;
        else
            for (a = 0; a < ttcount; a++) ttarray[a] = oldtt[a];
        list = ra_listbrowser(g, RID_LIST, ttarray, -1);
        tt = ra_string(g, RID_TT, "", TT_SIZE, 34);
        del = ra_button(g, RID_DELETE, string_table[STR_DELETE]);
        types = ra_new(g, RA_LAYOUT, VGROUP, LAYOUT_AddImage, (ULONG)ra_text(g, string_table[STR_TOOLTYPES], 0),
                       CHILD_WeightedHeight, 0, ADD(list), CHILD_MinHeight, g->dri->dri_Font->tf_YSize * (g->compact ? 4 : 6),
                       ADD(ra_new(g, RA_LAYOUT, HGROUP, ADD(ra_button(g, RID_NEW, string_table[STR_NEW])),
                                  CHILD_WeightedWidth, 0, ADD(del), CHILD_WeightedWidth, 0, ADD(tt), TAG_END)),
                       CHILD_WeightedHeight, 0, TAG_END);
    }

    root = ra_new(g, RA_LAYOUT, ROOT, ADD(upper), fields ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)fields,
                  fields ? CHILD_WeightedHeight : TAG_IGNORE, 0, types ? LAYOUT_AddChild : TAG_IGNORE, (ULONG)types,
                  ADD(ra_buttonrow(g, RID_SAVE, buttons, 3)), CHILD_WeightedHeight, 0, TAG_END);
    g->freeheight = 1;

    if (!ra_open(g, wintitle, ref, root)) {
        LFreeRemember(&key);
        ra_enddialog(g);
        return (RA_FAILED);
    }
    if (tt) {
        ra_set(g, tt, GA_Disabled, TRUE, TAG_END);
        ra_set(g, del, GA_Disabled, TRUE, TAG_END);
    }

    while (ret == 2) {
        event = ra_event(g, &id, &code);
        if (event == EV_CANCEL) ret = -1;
        if (event != EV_GADGET) continue;

        /* the tool type in the string gadget is taken over by Return and before anything else happens to the list */
        commit = (cur >= 0 && (id == RID_TT || id == RID_LIST || id == RID_NEW || id == RID_SAVE));
        a = -1;
        if (id == RID_LIST) {
            a = ra_get(list, LISTBROWSER_Selected);
            if (a == cur) commit = 0;
        }
        if (cur >= 0 && (commit || id == RID_DELETE)) {
            char buf[TT_SIZE];

            ra_getstring(tt, buf, TT_SIZE);
            if (id == RID_DELETE || !buf[0]) {
                for (b = cur; b < ttcount; b++) ttarray[b] = ttarray[b + 1]; /* with the final NULL */
                ttcount--;
                if (a > cur) a--;
            }
            else if (strncmp(buf, ttarray[cur], TT_SIZE - 1) && (ptr = LAllocRemember(&key, strlen(buf) + 1, 0))) {
                strcpy(ptr, buf); /* unchanged ones stay as they are, even if longer than the gadget */
                ttarray[cur] = ptr;
            }
            cur = -1;
            if (id != RID_SAVE) {
                ra_listset(g, list, ttarray, a);
                ra_set(g, tt, STRINGA_TextVal, (ULONG)"", GA_Disabled, TRUE, TAG_END);
                ra_set(g, del, GA_Disabled, TRUE, TAG_END);
            }
        }

        switch (id) {
            case RID_SKIP: ret = 0; break;
            case RID_CANCEL: ret = -1; break;

            case RID_REMAP:
                remapimage(image1);
                if (image2) remapimage(image2);
                if (picture) {
                    icon_picture(g, &pic1, image1, mask1, scale);
                    if (image2) icon_picture(g, &pic2, image2, mask2, scale);
                }
                RefreshGList((struct Gadget *)root, g->win, NULL, 1);
                break;

            case RID_NEW:
                if (ttcount >= ttmax) break;
                ttarray[ttcount] = "";
                a = ttcount++;
                ra_listset(g, list, ttarray, a);
            case RID_LIST:
                if (a < 0 || a >= ttcount || a == cur) break;
                cur = a;
                ra_set(g, tt, GA_Disabled, FALSE, STRINGA_TextVal, (ULONG)ttarray[a], TAG_END);
                ra_set(g, del, GA_Disabled, FALSE, TAG_END);
                ra_activate(g, root, tt);
                break;

            case RID_SAVE: ret = 1; break;
        }
    }

    if (ret == 1) {
        ra_busy(g, 1);
        LStrnCpy(namebuf, name, 255);
        namebuf[255] = 0;
        if ((ptr = strstr(namebuf, ".info"))) *ptr = 0;

        if (stack) dobj->do_StackSize = ra_getnumber(stack, 4096, 99999999);
        if (tool && (text = LAllocRemember(&key, 260, MEMF_CLEAR))) {
            ra_getstring(tool, text, 257);
            dobj->do_DefaultTool = text;
        }
        if (comment) {
            char buf[80];

            ra_getstring(comment, buf, 80);
            SetComment(namebuf, buf);
        }
        if (types) dobj->do_ToolTypes = ttcount ? ttarray : NULL;

        if (IconBase->lib_Version >= 44)
            PutIconTags(namebuf, dobj, ICONPUTA_NotifyWorkbench, TRUE, ICONPUTA_OptimizeImageSpace, TRUE, TAG_END);
        else
            PutDiskObject(namebuf, dobj);

        dobj->do_DefaultTool = oldtool;
        dobj->do_ToolTypes = oldtt;

        if (hasbits) {
            b = 15;
            for (a = 0; a < 6; a++) {
                if (!ra_get(bit[a], GA_Selected)) continue;
                if (protect_flags[a] < 16)
                    b &= ~protect_flags[a];
                else
                    b |= protect_flags[a];
            }
            SetProtection(namebuf, b);
        }
    }
    ra_enddialog(g);
    LFreeRemember(&key);
    return (ret);
}
