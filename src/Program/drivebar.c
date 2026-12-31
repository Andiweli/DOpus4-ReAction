/*
 * drivebar.c - the drive buttons as a row below the path field of each lister. GPL.
 *
 * With "Drive buttons below the file lists" (ConfigOpus, Drives; LOOK_DRIVESBELOW) there is no column of drives at the
 * left of the button bank. Instead all drives that have a name and are no headings are shown side by side below each of
 * the two listers, over its whole width, and a click opens the drive in the lister above. If the names are too long for the buttons, all
 * buttons of that side show the name of the device ("DH0:"). If even these do not fit side by side, there are more
 * rows; what is left then comes with the right mouse button or the wheel, as in the column.
 *
 * SetUp() asks drivebar_plan() for the height, layoutcenter() may move the split at any time after that, and
 * drivebar_show() draws everything and makes the gadgets for the current split.
 */

#include "dopus.h"

#define SHORTLEN 32

struct DriveBar {
    struct Gadget gad[2 * USEDRIVECOUNT];
    char label[USEDRIVECOUNT][SHORTLEN]; /* the names of the devices */
    UBYTE drive[USEDRIVECOUNT];          /* numbers of the drives that are shown */
};

int drivebar_rows, drivebar_ypos; /* no rows: the drives are in the column at the left (or nowhere) */

static struct DriveBar *bar;
static struct DOpusRemember *bar_key; /* the borders of the buttons */
static int bar_num, bar_cols, bar_maxcols, bar_offset;
static int bar_width; /* so wide has a button to be for all full names */

/* "DH0:" for the path of a drive button: its device, also if the path begins with the name of a volume; or an assign. */
static void devicename(char *path, char *buf)
{
    struct DosList *list, *dl;
    struct MsgPort *task;
    char *c, *name;
    int l;

    *buf = 0;
    if (!path || !(c = strchr(path, ':')) || (l = c - path) < 1 || l > SHORTLEN - 2) return;
    CopyMem(path, buf, l);
    buf[l] = 0;
    if ((list = LockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS | LDF_READ))) {
        if (!FindDosEntry(list, buf, LDF_DEVICES | LDF_ASSIGNS) && (dl = FindDosEntry(list, buf, LDF_VOLUMES)) &&
            (task = dl->dol_Task)) {
            for (dl = list; (dl = NextDosEntry(dl, LDF_DEVICES));) {
                if (dl->dol_Task != task) continue;
                name = (char *)BADDR(dl->dol_Name);
                if ((l = *(UBYTE *)name) > SHORTLEN - 2) l = SHORTLEN - 2;
                CopyMem(name + 1, buf, l);
                buf[l] = 0;
                break;
            }
        }
        UnLockDosList(LDF_DEVICES | LDF_VOLUMES | LDF_ASSIGNS | LDF_READ);
    }
    strcat(buf, ":");
}

/* Use ROWS rows (SetUp() takes some away on a low screen). */
void drivebar_setrows(int rows)
{
    drivebar_rows = rows;
    if (!rows) return;
    bar_cols = (bar_num + rows - 1) / rows;
    if (bar_cols > bar_maxcols) bar_cols = bar_maxcols;
}

/* Find out which drives there are and how many rows they need, in a window that is WIDTH x HEIGHT pixels large inside. */
void drivebar_plan(int width, int height)
{
    struct RastPort rp;
    struct dopusfunction *d;
    int a, l, w = 0, blanks, limit;

    drivebar_rows = bar_num = bar_offset = 0;
    if (!(config->lookflags & LOOK_DRIVESBELOW)) return;
    if (!bar && !(bar = (struct DriveBar *)astring(sizeof(struct DriveBar)))) return;

    InitRastPort(&rp);
    SetFont(&rp, scr_font[FONT_GADGETS]);
    blanks = 2 * TextLength(&rp, " ", 1) + 4; /* a blank on both sides, and the border */
    limit = TextLength(&rp, "DH10:", 5);      /* a longer one (an assign) is rather cut off */
    bar_width = 0;
    for (a = 0; a < USEDRIVECOUNT; a++) {
        d = &config->drive[a];
        if (!d->name[0] || (d->which & FLAG_HEADING)) continue;
        devicename(d->function, bar->label[bar_num]);
        if ((l = TextLength(&rp, d->name, strlen(d->name))) > bar_width) bar_width = l;
        if ((l = TextLength(&rp, bar->label[bar_num], strlen(bar->label[bar_num]))) > w) w = l;
        bar->drive[bar_num++] = a;
    }
    if (!bar_num) return;
    if (w > limit) w = limit;
    if (!w || w > bar_width) w = bar_width;
    bar_width += blanks;
    if ((bar_maxcols = (width / 2) / (w + 8)) < 1) bar_maxcols = 1;
    a = (bar_num + bar_maxcols - 1) / bar_maxcols;
    l = (height < 320) ? 2 : 3;
    drivebar_setrows((a > l) ? l : a);
}

/* Left edge and width of button N of side WIN. */
static int button_x(int win, int n, int *w)
{
    int x0 = win ? scrdata_dispwin_center : scrdata_xoffset, all = scrdata_diskname_width[win] + 4, x;

    n %= bar_cols;
    x = all * n / bar_cols;
    *w = all * (n + 1) / bar_cols - x;
    return (x0 + x);
}

/* Draw the buttons (not their borders) and set how they react. */
static void drivebar_draw(void)
{
    struct dopusfunction *d;
    struct Gadget *gad;
    char *text;
    int win, a, b, x, y, w, l, len, full;

    SetFont(main_rp, scr_font[FONT_GADGETS]);
    SetDrMd(main_rp, JAM2);
    for (win = 0; win < 2; win++) {
        full = (bar_width <= (scrdata_diskname_width[win] + 4) / bar_cols);
        for (a = 0; a < drivebar_rows * bar_cols; a++) {
            b = a + bar_offset;
            d = (b < bar_num) ? &config->drive[bar->drive[b]] : NULL;
            x = button_x(win, a, &w);
            y = drivebar_ypos + (a / bar_cols) * scrdata_gadget_height;
            SetAPen(main_rp, screen_pens[d ? d->bpen : 0].pen);
            rectfill(main_rp, x + 2, y, w - 4, scrdata_gadget_height - 2);
            gad = &bar->gad[win * USEDRIVECOUNT + a];
            gad->Flags = GFLG_GADGHNONE;
            if (!d) continue;
            text = (full || !bar->label[b][0]) ? d->name : bar->label[b];
            SetAPen(main_rp, screen_pens[d->fpen].pen);
            SetBPen(main_rp, screen_pens[d->bpen].pen);
            len = 0;
            l = buttontext(main_rp, text, &len, w - 4);
            Move(main_rp, x + (w - l) / 2, y + scr_font[FONT_GADGETS]->tf_Baseline +
                                               (scrdata_gadget_height - 2 - scr_font[FONT_GADGETS]->tf_YSize) / 2);
            Text(main_rp, text, len);
            if (isvaliddrive(bar->drive[b])) gad->Flags = gad->GadgetRender ? GFLG_GADGHIMAGE : GFLG_GADGHCOMP;
        }
    }
    SetFont(main_rp, scr_font[FONT_GENERAL]);
}

/* Draw the rows and add their gadgets to the main window; the old ones have been removed (removewindowgadgets()). */
void drivebar_show(void)
{
    struct Border *sel[4], *unsel[4];
    struct Gadget *gad;
    int width[4], win, a, b, n = 0, x, y, w, num;

    LFreeRemember(&bar_key);
    if (!drivebar_rows) return;
    num = drivebar_rows * bar_cols;
    SetAPen(main_rp, screen_pens[0].pen);
    rectfill(main_rp, scrdata_xoffset, drivebar_ypos - 1, scrdata_width, drivebar_rows * scrdata_gadget_height);
    for (win = 0; win < 2; win++) {
        for (a = 0; a < num; a++) {
            x = button_x(win, a, &w);
            y = drivebar_ypos + (a / bar_cols) * scrdata_gadget_height;
            do3dbox(main_rp, x + 2, y, w - 4, scrdata_gadget_height - 2);
            for (b = 0; b < n && width[b] != w; b++);
            if (b == n) { /* there are at most two widths on each side */
                sel[n] = unsel[n] = NULL;
                CreateGadgetBorders(&bar_key, w, scrdata_gadget_height, &sel[n], &unsel[n], 0,
                                    screen_pens[config->gadgettopcol].pen, screen_pens[config->gadgetbotcol].pen);
                width[n++] = w;
            }
            gad = &bar->gad[win * USEDRIVECOUNT + a];
            gad->LeftEdge = x;
            gad->TopEdge = y - 1;
            gad->Width = w;
            gad->Height = scrdata_gadget_height;
            gad->Activation = GACT_RELVERIFY;
            gad->GadgetType = GTYP_BOOLGADGET;
            gad->GadgetRender = (APTR)unsel[b];
            gad->SelectRender = (APTR)sel[b];
            gad->GadgetID = DRIVEBAR_BASE + win * USEDRIVECOUNT + a;
            gad->NextGadget = (a < num - 1) ? gad + 1 : NULL;
        }
    }
    drivebar_draw();
    for (win = 0; win < 2; win++) AddGList(Window, &bar->gad[win * USEDRIVECOUNT], -1, num, NULL);
}

/* Show the next (DIR = 1) or the previous drives, if they are not all visible. */
int drivebar_turn(int dir)
{
    int page = drivebar_rows * bar_cols, old = bar_offset;

    if (!drivebar_rows) return (0);
    bar_offset += dir * page;
    if (bar_offset >= bar_num) bar_offset = 0;
    if (bar_offset < 0) bar_offset = ((bar_num - 1) / page) * page;
    if (bar_offset != old && !status_iconified) drivebar_draw();
    return (1);
}

/* Is there more than one page of them? */
int drivebar_pages(void)
{
    return (drivebar_rows && bar_num > drivebar_rows * bar_cols);
}

/* The mouse wheel was turned at X, Y. Returns 0 if that is somewhere else. */
int drivebar_wheel(int x, int y, int dir)
{
    if (!drivebar_rows || y < drivebar_ypos - 1 || y >= drivebar_ypos + drivebar_rows * scrdata_gadget_height - 1 ||
        x < scrdata_xoffset || x >= scrdata_xoffset + scrdata_width)
        return (0);
    if (drivebar_pages()) drivebar_turn(dir);
    return (1);
}

/* The button with the ID GadgetID was pressed: the lister above becomes the active one. Returns DRIVEBAR_BASE + drive. */
int drivebar_press(int id)
{
    int a = (id -= DRIVEBAR_BASE) % USEDRIVECOUNT + bar_offset;

    if (!drivebar_rows || a >= bar_num || !isvaliddrive(bar->drive[a])) return (0);
    makeactive(id / USEDRIVECOUNT, 0);
    return (DRIVEBAR_BASE + bar->drive[a]);
}

void drivebar_free(void)
{
    LFreeRemember(&bar_key);
}
