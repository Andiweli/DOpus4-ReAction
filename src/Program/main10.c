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

*/

/*
 * main10.c - assorted helpers: dates, the device list, ARexx command requester, centring windows, cloning
 * screens, unique port names.
 */

#include "dopus.h"

/*
 * The German date formats are made of those of DOS: "30-Dez-26" -> "30. Dez 26", "30-12-26" -> "30.12.26" or
 * "30.12.2026". Names of days stay as they are. BUF needs two characters more.
 */
void germandate(char *buf)
{
    char *second;

    if (!(config->dateformat & DATE_GER) || !_isdigit(buf[0]) || !_isdigit(buf[1]) || buf[2] != '-') return;
    if (!(second = strchr(buf + 3, '-'))) return;
    buf[2] = '.';
    if (config->dateformat & DATE_AUS) {
        *second++ = '.';
        if (!(config->dateformat & DATE_USA)) return;
        memmove(second + 2, second, strlen(second) + 1);
        second[0] = (second[2] < '7' || (second[2] == '7' && second[3] < '8')) ? '2' : '1'; /* 1978 ... 2077 */
        second[1] = (second[0] == '2') ? '0' : '9';
        return;
    }
    *second = ' ';
    memmove(buf + 4, buf + 3, strlen(buf + 3) + 1);
    buf[3] = ' ';
}

/* A date in numbers as the present date format of DOS writes it, for StrToDate(). BUF holds LEN_DATSTRING characters. */
static void dosdate(char *buf, int day, int month, int year)
{
    struct DateTime dt;

    lsprintf(buf, "%02ld-%02ld-%02ld", day, month, year);
    if (dateformat(config->dateformat) == FORMAT_CDN) return;
    memset(&dt, 0, sizeof(dt));
    dt.dat_Format = FORMAT_CDN;
    dt.dat_StrDate = buf;
    if (!StrToDate(&dt)) return;
    dt.dat_Format = dateformat(config->dateformat);
    DateToStr(&dt);
}

/*
 * Back: every "30. Dez 26", "30.12.26" and "30.12.2026" in the text the user has typed becomes a date that StrToDate()
 * understands with the present date format. BUF needs 8 characters more. Longer texts than 99 characters are cut.
 */
void plaindates(char *buf)
{
    char text[100], *p = text, *q, *name, *year;
    int day, month, y;

    strncpy(text, buf, sizeof(text) - 1);
    text[sizeof(text) - 1] = 0;
    while (*p) {
        if (!_isdigit(*p)) {
            *buf++ = *p++;
            continue;
        }
        for (day = 0, q = p; _isdigit(*q); q++) day = day * 10 + *q - '0';
        if (*q == '.' && q - p < 3) {
            for (name = q + 1; *name == ' '; name++);
            if (_isdigit(*name)) { /* the month is a number, too: only with a year */
                for (month = 0, q = name; _isdigit(*q); q++) month = month * 10 + *q - '0';
                if (*q == '.' && q - name < 3 && day > 0 && day < 32 && month > 0 && month < 13) {
                    for (year = q + 1; *year == ' '; year++);
                    for (y = 0, q = year; _isdigit(*q); q++) y = y * 10 + *q - '0';
                    if (q - year == 2 || q - year == 4) {
                        dosdate(buf, day, month, y % 100);
                        buf += strlen(buf);
                        p = q;
                        continue;
                    }
                }
            }
            else {
                for (q = name; (UBYTE)*q > ' ' && !_isdigit(*q) && *q != '.' && *q != '-'; q++);
                if (q > name && q - name <= 12) {
                    while (_isdigit(*p)) *buf++ = *p++;
                    *buf++ = '-';
                    while (name < q) *buf++ = *name++;
                    for (year = q; *year == '.' || *year == ' '; year++);
                    if (year > q && _isdigit(*year)) {
                        for (q = year; _isdigit(*q); q++);
                        if (q - year == 4) year += 2;
                        *buf++ = '-';
                        while (year < q) *buf++ = *year++;
                    }
                    p = q;
                    continue;
                }
            }
        }
        while (_isdigit(*p)) *buf++ = *p++;
    }
    *buf = 0;
}

/*
 * Prepare a DOpusDateTime for DateToStr() (dos.library: turns a DateStamp into date/time text in the configured
 * format).
 */
void initdatetime(datetime, datebuf, timebuf, foo)
struct DOpusDateTime *datetime;
char *datebuf, *timebuf;
int foo;
{
    datetime->dat_Format = dateformat(config->dateformat);
    datetime->dat_StrDay = (UBYTE *)NULL;
    datetime->dat_StrDate = (BYTE *)datebuf;
    datetime->dat_StrTime = (BYTE *)timebuf;
    if (foo == -1 || (foo && config->dateformat & DATE_SUBST))
        datetime->dat_Flags = DDTF_SUBST;
    else
        datetime->dat_Flags = 0;
    if (foo > 0 && config->dateformat & DATE_12HOUR) datetime->dat_Flags |= DDTF_12HOUR;
    StampToStr(datetime);
    if (datebuf) germandate(datebuf);
}

/* The "ARexx" function: ask for an ARexx command line and send it. */
void doarexx(rexx)
int rexx;
{
    char buf[256];

    buf[0] = 0;
    if (rexx)
        strcpy(buf, rexx_args[0]);
    else {
        strcpy(buf, str_arexx_command);
        if (!(whatsit(globstring[STR_ENTER_AREXX_COMMAND], 256, buf, (char *)-2))) return;
    }
    if (!buf[0]) return;
    if (!(strstri(buf, "address")) && buf[0] != '\"') {
        strcpy(str_arexx_command, buf);
        strcpy(&buf[1], str_arexx_command);
        buf[0] = '*';
        if (getfunction(buf, NULL) != -1) {
            dofunctionstring(buf, NULL, NULL, NULL);
            return;
        }
        strcpy(buf, str_arexx_command);
    }
    if (!(FindPort("REXX"))) {
        simplerequest(globstring[STR_AREXX_NOT_RUNNING], str_okaystring, NULL);
        return;
    }
    strcpy(str_arexx_command, buf);
    status_flags |= STATUS_DONEREXX;
    rexx_command(buf, NULL);
}

/*
 * The "CD" function: make the active lister's directory the current directory of DOpus's process
 * (CurrentDir()), so that programs started from DOpus inherit it.
 */
void setcurdir(rexx)
int rexx;
{
    static int time_through;
    char dir[256];
    BPTR lock;

    if (!rexx) {
        expand_path("", dir);
        if (!(whatsit(globstring[STR_ENTER_NEW_CD], 256, dir, (char *)-1))) {
            myabort();
            return;
        }
    }
    else
        strcpy(dir, rexx_args[0]);
    if (!(lock = Lock(dir, ACCESS_READ))) {
        doerror(-1);
        return;
    }
    if (lock = CurrentDir(lock)) {
        if (time_through) UnLock(lock);
        ++time_through;
    }
    okay();
}

/*
 * Show the device list in lister WIN: all devices (DF0:, DH0:...), volumes (disk names) and assigns. It walks
 * DOS's own list (DosList), reached through DOSBase -> RootNode -> DosInfo; all its pointers are BPTRs (BADDR()
 * converts them) and the names are BSTRs (BtoCStr()). Devices without a handler task (not mounted yet) are left
 * out.
 */
void dodevicelist(win)
int win;
{
    struct DeviceList *devlist;
    struct RootNode *rootnode;
    struct DosInfo *dosinfo;
    char devname[32];
    int type;
    static char type_order[4] = { DLT_DEVICE, DLT_VOLUME, DLT_DIRECTORY, -1 };
    struct Directory *addafter = NULL;

    if (status_iconified) return;
    makespecialdir(win, globstring[STR_DEVICE_LIST_TITLE]);

    dostatustext(globstring[STR_SCANNING_DEVICE_LIST]);
    busy();
    rootnode = (struct RootNode *)DOSBase->dl_Root;
    dosinfo = (struct DosInfo *)BADDR(rootnode->rn_Info);
    for (type = 0; type < 4; type++) {
        devlist = (struct DeviceList *)BADDR(dosinfo->di_DevInfo);
        while (devlist) {
            if (status_haveaborted) {
                myabort();
                break;
            }
            if (devlist->dl_Type == type_order[type] || (devlist->dl_Type > DLT_VOLUME && type_order[type] == -1)) {
                if (devlist->dl_Type != DLT_DEVICE || devlist->dl_Task) {
                    BtoCStr((BPTR)devlist->dl_Name, devname, 32);
                    strcat(devname, ":");
                    if (!(addfile(dopus_curwin[win], win, devname, devlist->dl_Type, 0, NULL, NULL, 0, 0, FALSE, NULL,
                                  addafter, 0, 0)))
                        break;
                }
            }
            devlist = (struct DeviceList *)BADDR(devlist->dl_Next);
        }
        if ((addafter = dopus_curwin[win]->firstentry))
            while (addafter->next) addafter = addafter->next;
    }
    refreshwindow(win, 3);
    unbusy();
    okay();
}

/* "Hunt": search the directory tree of NAME for files matching a pattern; COMPLETENAME gets the found path. */
int huntfile(name, completename, aa)
char *name, *completename;
int *aa;
{
    char buf[FILEBUF_SIZE];
    int rec;

    StrToUpper(name, buf);
    if (LMatchPatternI(str_hunt_name_parsed, buf)) {
        char mesbuf[300], *ptr;

        if (ptr = BaseName(completename)) {
            strcpy(buf, BaseName(completename));
            *ptr = 0;
        }
        else
            buf[0] = 0;

        *aa = 1;
        lsprintf(mesbuf, globstring[STR_FOUND_A_MATCH], buf, completename);
        if ((rec = simplerequest(mesbuf, str_okaystring, globstring[STR_ABORT], globstring[STR_SKIP], NULL)) == 1) {
            if (!status_iconified) {
                unbusy();
                advancebuf(data_active_window, 1);
                strcpy(str_pathbuffer[data_active_window], completename);
                startgetdir(data_active_window, 3);
                busy();
            }
            return (-3);
        }
        else if (rec == 2)
            return (0);
        else if (rec == 0)
            return (-1);
    }
    else
        *aa = 0;
    return (0);
}

/* Update the free/used space display of lister WIN's volume in the disk name bar. */
void checksize(win)
int win;
{
    BPTR mylock;

    main_proc->pr_WindowPtr = (APTR)-1;
    if (mylock = Lock(str_pathbuffer[win], ACCESS_READ)) {
        UnLock(mylock);
        seename(win);
    }
    else
        displayname(win, 1);
    if (config->errorflags & ERROR_ENABLE_DOS) main_proc->pr_WindowPtr = (APTR)Window;
}

/* Centre a NewWindow over DOpus's window (or the screen) and keep it inside the screen. */
void centerwindow(wind)
struct NewWindow *wind;
{
    int h, w, pw, ph;

    if (!status_iconified && Window) {
        w = Window->WScreen->Width;
        h = Window->WScreen->Height;
        pw = Window->Width;
        ph = Window->Height;
    }
    else {
        struct Screen scrbuf;

        GetWBScreen(&scrbuf);
        pw = w = scrbuf.Width;
        ph = h = scrbuf.Height;
    }

    if (wind->Width > w) wind->Width = w;
    if (wind->Height > h) wind->Height = h;
    wind->LeftEdge = (pw - wind->Width) / 2;
    wind->TopEdge = (ph - wind->Height) / 2;
    wind->Type = CUSTOMSCREEN;

    if (!status_publicscreen)
        wind->Screen = MainScreen;
    else {
        if (Window)
            wind->Screen = Window->WScreen;
        else
            wind->Type = WBENCHSCREEN;
        if (!status_iconified && Window) {
            wind->LeftEdge += Window->LeftEdge;
            wind->TopEdge += Window->TopEdge;
        }
    }
}

/*
 * A time as the 12 hour clock shows it ("4:05:00P") in the 24 hour form that StrToDate() needs. TIME is unchanged if it
 * is something else. BUF holds 12 characters.
 */
static char *plaintime(char *time, char *buf)
{
    int part[3] = { 0, 0, 0 }, a, pm;
    char *p = time;

    for (a = 0; a < 3; a++) {
        if (!_isdigit(*p)) return (time);
        for (; _isdigit(*p) && part[a] < 100; p++) part[a] = part[a] * 10 + *p - '0';
        if (*p != ':') break;
        p++;
    }
    pm = (*p | 32) == 'p';
    if ((!pm && (*p | 32) != 'a') || part[0] < 1 || part[0] > 12 || part[1] > 59 || part[2] > 59) return (time);
    if (p[1] && ((p[1] | 32) != 'm' || p[2])) return (time);
    lsprintf(buf, "%02ld:%02ld:%02ld", part[0] % 12 + (pm ? 12 : 0), part[1], part[2]);
    return (buf);
}

/* Split user input like "12-Mar-25 14:00" into date and time parts (DIS says which parts were present). */
char *parsedatetime(buf, dbuf, tbuf, dis)
char *buf, *dbuf, *tbuf;
int *dis;
{
    unsigned char *datebuf, *timebuf, *ptr, *temp, dbuffer[80], mydtbuf[20], mytmbuf[20];
    struct DOpusDateTime datetime;
    int a, b, c, swap = 0;
    char plain[12];

    timebuf = datebuf = NULL;
    *dis = 0;
    strcpy(dbuffer, buf);
    b = strlen(dbuffer);
    for (a = 0; a < b; a++)
        if (!(_isspace(dbuffer[a]))) break;
    if (a == b) goto getout;
    if (dbuffer[a] == '>') {
        ++a;
        *dis = 2;
        goto getout;
    }
    datebuf = &dbuffer[a];

    for (++a; a < b; a++) {
        if (_isspace(dbuffer[a])) {
            dbuffer[a] = 0;
            break;
        }
        if (dbuffer[a] == ':') swap = 1;
    }
    if (a >= b) goto getout;
    for (++a; a < b; a++)
        if (!(_isspace(dbuffer[a]))) break;
    if (a >= b) goto getout;

    if (dbuffer[a] == '>') {
        ++a;
        *dis = 1;
        goto getout;
    }

    timebuf = &dbuffer[a];
    for (++a; a < b; a++) {
        if (_isspace(dbuffer[a])) {
            dbuffer[a] = 0;
            break;
        }
    }
    if (a == b) goto getout;
    c = a;
    for (++a; a < b; a++) {
        if (dbuffer[a] == '>') {
            c = a + 1;
            *dis = 1;
            break;
        }
    }
    a = c;
getout:
    ptr = &buf[a];
    if (swap) {
        temp = datebuf;
        datebuf = timebuf;
        timebuf = temp;
    }
    if (timebuf) timebuf = (unsigned char *)plaintime((char *)timebuf, plain);
    DateStamp(&(datetime.dat_Stamp));
    initdatetime(&datetime, mydtbuf, mytmbuf, -1);
    D(bug("parsedatetime: datebuf=%s, timebuf=%s\n\tmydtbuf=%s, mytmbuf=%s\n", datebuf, timebuf, mydtbuf, mytmbuf));

    c = 0;
    if (datebuf && (a = strlen(datebuf)) < 16 && a > 2)
        strcpy(dbuf, datebuf);
    else {
        if ((*dis) != 2) {
            c = 1;
            strcpy(dbuf, mydtbuf);
        }
        else {
            char *fptr;

            switch (dateformat(config->dateformat)) {
                case FORMAT_INT: fptr = "78-01-01"; break;
                case FORMAT_USA:
                case FORMAT_AUS: fptr = "01-01-78"; break;
                default: fptr = "1-Jan-78"; break;
            }
            strcpy(dbuf, fptr);
        }
    }
    if (timebuf && (a = strlen(timebuf)) < 9 && a > 2) {
        strcpy(tbuf, timebuf);
        if (!(*dis)) *dis = -1;
    }
    else
        strcpy(tbuf, c ? (char *)mytmbuf : (char *)"00:00:00");

    D(bug("dbuf=%s\ttbuf=%s\nparsedatetime(%s)=%ld\n", dbuf, tbuf, buf, *dis));
    return (ptr);
}

/* Copy a DateStamp (days, minutes, ticks). */
void copy_datestamp(source, dest)
struct DateStamp *source, *dest;
{
    dest->ds_Days = source->ds_Days;
    dest->ds_Minute = source->ds_Minute;
    dest->ds_Tick = source->ds_Tick;
}
/*
 * Copy the display mode, size and depth of screen ORIGINAL (or Workbench) into the NewScreen CLONE; returns the
 * mode ID.
 */
ULONG clone_screen(original, clone)
struct Screen *original;
struct ExtNewScreen *clone;
{
    struct Screen scrbuf;

    /*    if (system_version2)*/ {
        struct Screen *screen = NULL;
        ULONG modes;

        if (original || (original = screen = LockPubScreen(NULL))) {
            clone->Width = original->Width;
            clone->Height = original->Height;
            if ((clone->Depth = original->RastPort.BitMap->Depth) > config->scrdepth) clone->Depth = config->scrdepth;
            clone->ViewModes = original->ViewPort.Modes;
            modes = GetVPModeID(&original->ViewPort);
            if (screen) UnlockPubScreen(NULL, screen);
            return (modes);
        }
    }

    GetScreenData((char *)&scrbuf, sizeof(struct Screen), (original) ? CUSTOMSCREEN : WBENCHSCREEN, original);

    clone->Width = scrbuf.Width;
    clone->Height = scrbuf.Height;
    if ((clone->Depth = scrbuf.RastPort.BitMap->Depth) > 8) clone->Depth = 8;
    clone->ViewModes = scrbuf.ViewPort.Modes;
    return ((ULONG)clone->ViewModes);
}

/*
 * Copy STRING into memory from remember list MEMKEY (*COPY = NULL if STRING is NULL). Returns 0 if out of
 * memory.
 */
int copy_string(string, copy, memkey)
char *string, **copy;
struct DOpusRemember **memkey;
{
    if (!string) {
        *copy = NULL;
        return (1);
    }
    if (!(*copy = LAllocRemember(memkey, strlen(string) + 1, 0))) return (0);
    strcpy(*copy, string);
    return (1);
}

/* Case-insensitive strstr(): pointer to SUBSTRING inside STRING, or NULL. */
char *strstri(string, substring)
char *string, *substring;
{
    int a, len, sublen;

    len = (strlen(string) - (sublen = strlen(substring))) + 1;
    if (len < 1) return (NULL);

    for (a = 0; a < len; a++) {
        if (Strnicmp(&string[a], substring, sublen) == 0) return (string + a);
    }
    return (NULL);
}

/*
 * Create a public message port with the first free name BASE.1, BASE.2... (and the matching ConfigOpus reply
 * port name must be free too). COUNT gets the number used. Done inside Forbid() so no other program can take
 * the name in between.
 */
struct MsgPort *CreateUniquePort(base, buffer, count)
char *base, *buffer;
int *count;
{
    int a;
    struct MsgPort *port;

    Forbid();
    for (a = 0;; a++) {
        lsprintf(buffer, "%s%ld", config_replyport_basename, a);
        if (!(FindPort(buffer))) {
            lsprintf(buffer, "%s.%ld", base, a + 1);
            if (!(FindPort(buffer))) {
                port = LCreatePort(buffer, 0);
                if (count) *count = a;
                break;
            }
        }
    }
    Permit();
    return (port);
}

/*
 * Find out what is in a disk drive (UNIT) and read its directory into lister WIN (used for disk-change events).
 */
int identify_and_load(win, unit)
int win, unit;
{
    char buf[20];
    BPTR lock;
    APTR wsave;

    wsave = main_proc->pr_WindowPtr;
    main_proc->pr_WindowPtr = (APTR)-1;

    lsprintf(buf, "DF%ld:", unit);
    if (!(lock = Lock(buf, ACCESS_READ))) {
        lsprintf(buf, "PC%ld:", unit);
        if (!(lock = Lock(buf, ACCESS_READ))) return (0);
    }
    UnLock(lock);

    main_proc->pr_WindowPtr = wsave;

    if (win > -1) {
        strcpy(str_pathbuffer[win], buf);
        startgetdir(win, SGDFLAGS_CANMOVEEMPTY);
    }
    return (1);
}
