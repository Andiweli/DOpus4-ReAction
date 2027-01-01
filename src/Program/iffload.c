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
 * iffload.c - DOpus's own picture and animation viewer for IFF ILBM pictures and ANIM animations
 *
 * IFF (Interchange File Format, EA 1985) is the Amiga's standard container format: a file is a "FORM" chunk of
 * some type (ILBM = picture, 8SVX = sound, ANIM = animation) containing typed chunks, each "4-letter ID +
 * 32-bit length + data". For a picture the important chunks are BMHD (size, depth, compression), CMAP
 * (palette), CAMG (Amiga display mode, e.g. HAM or EHB) and BODY (the pixels, usually compressed with
 * "ByteRun1" run-length encoding).
 *
 * ILBM pixels are stored the way the Amiga displays them: as bit planes (AMIGA-PRIMER section 8), line by line,
 * interleaved (row 0 of plane 0, row 0 of plane 1, ...). LoadPic() opens a screen in the picture's own mode,
 * decodes BODY straight into the screen's bit planes and waits for a click. ANIM files are sequences of "delta"
 * frames (DLTA chunks) that only describe what changed; the decode_riff... functions apply them (formats 5 and
 * 7).
 */

#include "dopus.h"
#include "radialogs.h"
#ifdef PICTRACE
/* Debug helper (compiled only with -DPICTRACE, build-pictrace.sh): appends one line to OUT:dopus_pic.log. */
static void pictrace(const char *tag, long a, long b)
{
    BPTR fh = Open("OUT:dopus_pic.log", MODE_READWRITE);
    if (fh) {
        char line[120];
        sprintf(line, "%s a=%ld b=%ld\n", tag, a, b);
        Seek(fh, 0, OFFSET_END);
        Write(fh, line, strlen(line));
        Close(fh);
    }
}
#define PT(tag, a, b) pictrace(tag, (long)(a), (long)(b))
#else
#define PT(tag, a, b)
#endif
#include <devices/newmouse.h>
#ifdef WITHPCHG
#ifdef __PPC__
#include <hardware/custom.h>
struct Custom *custom = 0x00DFF000;
#endif
#include <clib/pchglib_protos.h>
#endif

enum {
    PRINT_ASPECT,
    PRINT_IMAGE,
    PRINT_SHADE,
    PRINT_PLACE,
    PRINT_FORMFD,
    PRINT_TITLE,
    PRINT_OKAY,
    PRINT_CANCEL,
    PRINT_ABORT
};

#define DIMBUFSIZE sizeof(struct DimensionInfo)

struct AnimFrame {
    struct AnimFrame *next;
    struct AnimHeader *animheader;
    unsigned char *delta;
    unsigned char *cmap;
    int cmapsize;
};

struct DOpusAnim {
    struct AnimFrame initial_frame;
    struct AnimFrame *first_frame;
    struct AnimFrame *current_frame;
    struct AnimFrame *last_frame;
    struct BitMap *frame_bm[2], *initialframe_bm;
    struct Image frameimage;
    int framecount, framenum, framedisp, speed, framespersec, type;
};

static struct NewWindow iffwin = { 0,
                                   0,
                                   0,
                                   0,
                                   255,
                                   255,
                                   IDCMP_MOUSEBUTTONS | IDCMP_RAWKEY | IDCMP_INTUITICKS | IDCMP_INACTIVEWINDOW,
                                   WFLG_RMBTRAP | WFLG_BORDERLESS | WFLG_SIMPLE_REFRESH | WFLG_NOCAREREFRESH,
                                   NULL,
                                   NULL,
                                   NULL,
                                   NULL,
                                   NULL,
                                   0,
                                   0,
                                   0,
                                   0,
                                   CUSTOMSCREEN };

static char *picbuffer, *picturename;
static unsigned char *bodyptr;
static ULONG buffersize, bufferpos;

static ULONG *colourtable_8;
static UWORD *copperlist, *colourtable_4;

static struct ViewPort *ivp;

static int numcolours, currange, copperheight, screenwidth, screenheight, bitmapwidth, bitmapheight, viewflags;
static int palette32, got_dpan;
static char doublebuffer;
static char specialformat;

static struct BitMapHeader bmhd;

static struct BitMap *iffbm[2];
static struct Window *iffwindow;

#ifdef WITHPCHG
static struct PCHGHeader *pchghead;
static char *sham;
#endif

#ifdef DO_DBUF
static struct DBufInfo *dbufinfo;
static struct MsgPort *dbufport;
#endif

static char iffscreenname[34];

static struct DOpusAnim anim;

/* Show the picture's size and depth in the title (when the viewer shows info). */
static inline void dotitle(struct BitMapHeader *bmhd)
{
    char title[100], modes[140], cols[30];

    getcolstring(cols);
    getviewmodes(modes);
    lsprintf(title, "%ld x %ld x %ld (page %ld x %ld) %s cols (%s)", bmhd->bmh_Width, bmhd->bmh_Height, bmhd->bmh_Depth,
             bmhd->bmh_PageWidth, bmhd->bmh_PageHeight, cols, modes);
    dostatustext(title);
}

/*
 * Load and show IFF picture or animation NAME (see the file header). Returns 1 = shown, 0 = not an IFF picture
 * / error, -1 = the user aborted a series.
 */
/* Text of the last datatypes failure in LoadPic() (shown by showpic() for IFFERR_DATATYPE). */
char dt_error[200];

/* Put the reason for a failed NewDTObject() into dt_error: datatypes' own texts (DTERROR_...) or the DOS error. */
static void dt_set_error(err, name)
LONG err;
{
    char buf[160], shortname[64], *p;
    STRPTR txt = NULL;
    int pct = 0;

    strncpy(shortname, BaseName(name), sizeof(shortname) - 1); /* keep the line short and the buffers safe */
    shortname[sizeof(shortname) - 1] = 0;

    if (err >= DTERROR_UNKNOWN_DATATYPE && err < DTERROR_UNKNOWN_DATATYPE + 100) txt = GetDTString(err);
    if (txt) {
        /* some datatypes texts are printf formats with the file name ("Unknown data type for %s") */
        for (p = txt; *p; p++)
            if (*p == '%') pct++;
        if (pct == 1 && strstr(txt, "%s")) {
            if (strlen(txt) < 80) {
                lsprintf(buf, txt, shortname);
                txt = buf;
            }
            else
                txt = NULL;
        }
        else if (pct)
            txt = NULL; /* any other format: do not pass it to lsprintf, show only the number */
    }
    else {
        buf[0] = 0;
        if (err) Fault(err, NULL, buf, sizeof(buf));
        if (buf[0]) txt = buf;
    }
    lsprintf(dt_error, "Datatypes: %s (%ld)", txt ? (char *)txt : "error", err);
}

int LoadPic(name)
char *name;
{
    struct DOpusRemember *iffkey;
    int retcode, a, gotbody = 0, brush = 0, scroll = 1, mp = 1, isanim = 0, extflag = 0, colourptr = -1, coloursize,
                    imagewidth, imageheight, minwidth, minheight, maxwidth, maxheight, depth, coppersize, viewmode,
                    maxframes;
    UWORD colourlist[4];
    ULONG chunkid, chunksize, chunkbuf[3];
    struct DimensionInfo *dimension;
    DisplayInfoHandle *handle;
    char dimbuf[DIMBUFSIZE], *ptr;
    DPAnimChunk dpan;
    struct AnimFrame *cur_frame = NULL, *frame;
    CRange cyclerange[6];
    APTR dto = NULL;
    BOOL dt_ok = 0;

    picturename = name;
    PT("---- LoadPic", strlen(name), 0);
    dt_error[0] = 0;
    viewmode = -1;
    anim.speed = 50000;
    anim.framespersec = 20;
    maxframes = 65535;
    copperlist = NULL;
    iffwindow = NULL;
    iffscreen = NULL;
    iffscreenname[0] = 0;
    copperheight = 0;
    currange = 0;
    doublebuffer = 0;
    bodyptr = NULL;
    bufferpos = 0;
    iffkey = NULL;
    anim.framecount = 0;
    specialformat = 0;
    anim.initialframe_bm = NULL;
    palette32 = 0;
    got_dpan = 0;
    anim.type = 0;
    anim.first_frame = NULL;
    anim.last_frame = NULL;
    anim.initial_frame.cmap = NULL;
#ifdef WITHPCHG
    pchghead = NULL;
    sham = NULL;
#endif
#ifdef DO_DBUF
    dbufinfo = NULL;
    dbufport = NULL;
#endif
    for (a = 0; a < 2; a++) iffbm[a] = anim.frame_bm[a] = NULL;

    if (readfile(name, &picbuffer, (int *)&buffersize)) return (0);

    if (!chunkread(chunkbuf, sizeof(ULONG) * 3) || chunkbuf[0] != ID_FORM ||
        ((chunkbuf[2] != ID_ANIM) && (chunkbuf[2] != ID_ILBM))) {
    DTload:
        if (DataTypesBase) {
            dto = NewDTObject(name, DTA_GroupID, GID_PICTURE, PDTA_FreeSourceBitMap, TRUE, TAG_END);
            PT("dt-new obj/ioerr", dto, dto ? 0 : IoErr());
            if (dto) {
                struct BitMapHeader *dto_bmhd = NULL;
                ULONG got;

                if ((got = GetDTAttrs(dto, PDTA_ModeID, (Tag)&viewmode, PDTA_BitMapHeader, (Tag)&dto_bmhd,
                                      PDTA_ColorRegisters, (Tag)&colourptr, PDTA_NumColors, (Tag)&coloursize,
                                      TAG_DONE)) == 4 &&
                    dto_bmhd) {
                    PT("dt-attrs got/modeid", got, viewmode);
                    PT("dt-colregs ptr/num", colourptr, coloursize);
                    D(bug("viewmode(0) = %08lx\n", viewmode));
                    bmhd = *dto_bmhd;
                    coloursize *= 3;
                    FreeVec(picbuffer); /* the file copy read above is not needed: the datatype has its own */
                    picbuffer = NULL;

                    dt_ok = TRUE;
                }
                else {
                    /* the original kept the object (leak) and said "not ILBM" */
                    lsprintf(dt_error, "Datatypes: picture gave %ld of 4 attributes", got);
                    DisposeDTObject(dto);
                    dto = NULL;
                }
            }
            else
                dt_set_error(IoErr(), name); /* why the datatype refused the file (memory, unknown type, ...) */
        }
        if (!dt_ok) {
            retcode = (DataTypesBase && dt_error[0]) ? IFFERR_DATATYPE : IFFERR_NOTILBM;
            goto endiff;
        }
    }
    if (!dt_ok) {
        if (chunkbuf[2] == ID_ANIM) isanim = 1;

        while (bufferpos <= buffersize) {
            if (!chunkread(&chunkid, sizeof(int)) || !chunkread(&chunksize, sizeof(int)) ||
                ((bufferpos + chunksize) > buffersize))
                break;
            switch (chunkid) {
                case ID_FORM: bufferpos += 4; continue;
                case ID_DPAN:
                    if (!isanim) break;
                    if (!(chunkread(&dpan, sizeof(DPAnimChunk)))) {
                        retcode = IFFERR_BADIFF;
                        goto endiff;
                    }
                    chunksize = 0;
                    maxframes = dpan.nframes;
                    if ((anim.framespersec = dpan.framespersecond) > 0) anim.speed = 1000000 / dpan.framespersecond;
                    got_dpan = 1;
                    break;
                case ID_ANHD:
                    if (isanim && anim.framecount < maxframes &&
                        (frame = LAllocRemember(&iffkey, sizeof(struct AnimFrame), MEMF_CLEAR))) {
                        frame->animheader = (struct AnimHeader *)(picbuffer + bufferpos);
                        if (frame->animheader->ah_Interleave != 1) doublebuffer = 1;
                        if (!anim.type) anim.type = frame->animheader->ah_Operation;

                        if (cur_frame)
                            cur_frame->next = frame;
                        else
                            anim.first_frame = frame;
                        cur_frame = frame;
                    }
                    break;
                case ID_DLTA:
                    if (isanim && anim.framecount < maxframes && cur_frame) {
                        cur_frame->delta = picbuffer + bufferpos;
                        ++anim.framecount;
                    }
                    break;
                case ID_BMHD:
                    if (!chunkread(&bmhd, sizeof(struct BitMapHeader))) {
                        retcode = IFFERR_BADIFF;
                        goto endiff;
                    }
                    if ((!isanim) && (bmhd.bmh_Depth > 8)) goto DTload;
                    chunksize = 0;
                    break;
                case ID_CMAP:
                    if (colourptr == -1) {
                        colourptr = bufferpos;
                        coloursize = chunksize;
                        anim.initial_frame.cmap = (unsigned char *)&picbuffer[bufferpos];
                        anim.initial_frame.cmapsize = chunksize;
                    }
                    else if (isanim && anim.framecount < maxframes && cur_frame) {
                        cur_frame->cmap = (unsigned char *)&picbuffer[bufferpos];
                        cur_frame->cmapsize = chunksize;
                    }
                    break;
                case ID_GRAB: brush = 1; break;
                case ID_CAMG:
                    if (!chunkread(&viewmode, sizeof(int))) {
                        retcode = IFFERR_BADIFF;
                        goto endiff;
                    }
                    chunksize = 0;
                    D(bug("viewmode(0) = %08lx\n", viewmode));
                    break;
                case ID_CTBL:
                    if ((copperlist = LAllocRemember(&iffkey, chunksize, MEMF_CLEAR))) {
                        coppersize = chunksize;
                        copperheight = chunksize / 32;
                        CopyMem((char *)&picbuffer[bufferpos], (char *)copperlist, chunksize);
                        CopyMem((char *)&picbuffer[bufferpos], (char *)colourlist, 8);
                    }
                    break;
                case ID_DYCP: mp = 0; break;
#ifdef WITHPCHG
                case ID_SHAM:
                    if (!(pchghead =
                              PCHG_SHAM2PCHG((UWORD *)&picbuffer[bufferpos], chunksize, (viewmode & LACE) ? 2 : 1))) {
                        retcode = IFFERR_NOMEM;
                        goto endiff;
                    }
                    sham = &picbuffer[bufferpos];
                    specialformat = 1;
                    break;
                case ID_PCHG:
                    pchghead = (struct PCHGHeader *)&picbuffer[bufferpos];
                    specialformat = 1;
                    break;
#endif
                case ID_CRNG:
                    if (currange < 6) {
                        CopyMem((char *)&picbuffer[bufferpos], (char *)&cyclerange[currange], sizeof(CRange));
                        if (cyclerange[currange].rate <= CRNG_NORATE ||
                            cyclerange[currange].low == cyclerange[currange].high)
                            cyclerange[currange].active = 0;
                        if (cyclerange[currange].rate > CRNG_NORATE)
                            cyclerange[currange].rate = 16384 / cyclerange[currange].rate;
                        else
                            cyclerange[currange].rate = 0;
                        ++currange;
                    }
                    break;
                case ID_BODY:
                    if (!gotbody) {
                        gotbody = 1;
                        bodyptr = picbuffer + bufferpos;
                    }
                    break;
            }
            if (chunksize) {
                bufferpos += chunksize;
                if (chunksize & 1) ++bufferpos;
            }
        }

        if (!gotbody) {
            retcode = IFFERR_BADIFF;
            goto endiff;
        }

        if (copperlist) specialformat = 1;
    }

    depth = bmhd.bmh_Depth;
    PT("bmhd w/h", bmhd.bmh_Width, bmhd.bmh_Height);
    PT("bmhd depth/dt_ok", depth, dt_ok);
    PT("bmhd pagew/pageh", bmhd.bmh_PageWidth, bmhd.bmh_PageHeight);

    if (colourptr > -1) {
        numcolours = coloursize / 3;

        if (/*system_version2>=OSVER_39 &&*/ !specialformat)
            colourtable_8 = LAllocRemember(&iffkey, (coloursize + 2) * 4, MEMF_CLEAR);

        colourtable_4 = LAllocRemember(&iffkey, numcolours * sizeof(UWORD), MEMF_CLEAR);
    }

    if (!colourtable_8 && !colourtable_4) {
        retcode = IFFERR_BADIFF;
        goto endiff;
    }

    if ((config->viewbits & VIEWBITS_8BITSPERGUN || bmhd.bmh_Pad & BMHF_CMAPOK) && colourtable_8) palette32 = 1;

    build_palettes(&picbuffer[colourptr], coloursize, colourtable_4, colourtable_8);

    imagewidth = bmhd.bmh_Width;
    screenwidth = bmhd.bmh_Width;
    imageheight = bmhd.bmh_Height;
    screenheight = bmhd.bmh_Height;

    minwidth = 320;
    minheight = 200;

    maxwidth = 368;
    maxheight = (scrdata_is_pal ? 281 : 241);

    if (viewmode == -1 || brush) {
        viewflags = viewmode;
        viewmode = 0;
        if (bmhd.bmh_PageWidth > maxwidth) viewmode |= HIRES;
        if (bmhd.bmh_PageHeight > maxheight) viewmode |= LACE;
        viewflags = 0;
    }

    if (!(ModeNotAvailable(viewmode))) extflag = 1;
    D(bug("extflag,viewmode(1) = %ld,%08lx\n", extflag, viewmode));
    if (config->viewbits & VIEWBITS_BESTMODEID) {
        ULONG newmode;

        if (!(ModeNotAvailable((newmode = BestModeID(
                                    BIDTAG_DesiredWidth, imagewidth, BIDTAG_DesiredHeight, imageheight, BIDTAG_Depth,
                                    depth, BIDTAG_SourceID, viewmode, BIDTAG_MonitorID,
                                    GetVPModeID(&Window->WScreen->ViewPort) & MONITOR_ID_MASK, TAG_END)))))
            viewmode = newmode;
        D(bug("extflag,viewmode(2) = %ld,%08lx\n", extflag, viewmode));
    }

    if ((handle = FindDisplayInfo(viewmode))) {
        if (!(a = GetDisplayInfoData(handle, dimbuf, DIMBUFSIZE, DTAG_NAME, 0))) {
            DisplayInfoHandle *temphandle;
            ULONG tempviewmode;

            tempviewmode = viewmode;
            tempviewmode &= ~(HAM_KEY | EXTRAHALFBRITE_KEY);

            if ((temphandle = FindDisplayInfo(tempviewmode)))
                a = GetDisplayInfoData(temphandle, dimbuf, DIMBUFSIZE, DTAG_NAME, 0);
        }
        if (a && (((struct NameInfo *)dimbuf)->Name)) {
            strcpy(iffscreenname, ((struct NameInfo *)dimbuf)->Name);
            if ((ptr = strchr(iffscreenname, ':'))) strcpy(iffscreenname, ptr + 1);
        }
        GetDisplayInfoData(handle, dimbuf, DIMBUFSIZE, DTAG_DIMS, 0);
        dimension = (struct DimensionInfo *)dimbuf;
        maxwidth = (dimension->StdOScan.MaxX - dimension->StdOScan.MinX) + 1;
        maxheight = (dimension->StdOScan.MaxY - dimension->StdOScan.MinY) + 1;
        PT("mode maxdepth/viewmode", dimension->MaxDepth, viewmode);
        if (depth > dimension->MaxDepth) {
            retcode = IFFERR_BADMODE;
            goto endiff;
        }
    }
    else
        extflag = 0;

    viewflags = 0;
    if ((viewmode & SUPER_KEY) == SUPER_KEY)
        viewflags |= SUPERHIRES | HIRES;
    else if (viewmode & HIRES_KEY)
        viewflags |= HIRES;
    if (viewmode & LORESLACE_KEY) viewflags |= LACE;
    if (viewmode & HAM_KEY) viewflags |= HAM;
    if (viewmode & EXTRAHALFBRITE_KEY) viewflags |= EXTRA_HALFBRITE;

    if (!extflag) {
        viewmode = viewflags;
        D(bug("extflag,viewmode(3) = %ld,%08lx\n", extflag, viewmode));
        viewmode &= 0x0000ffff;
        viewmode &= ~(SPRITES | GENLOCK_AUDIO | GENLOCK_VIDEO | VP_HIDE | DUALPF | PFBA | EXTENDED_MODE);
        viewflags = viewmode;
        D(bug("extflag,viewmode(4) = %ld,%08lx\n", extflag, viewmode));

        if (viewflags & HIRES) {
            maxwidth *= (viewflags & SUPERHIRES) ? 4 : 2;
            minwidth *= 2;
        }
    }

    if (screenwidth < minwidth)
        screenwidth = minwidth;
    else if (screenwidth > maxwidth)
        screenwidth = maxwidth;

    if (!extflag && viewflags & LACE) {
        maxheight *= 2;
        minheight *= 2;
    }
    if (screenheight < minheight)
        screenheight = minheight;
    else if (screenheight > maxheight)
        screenheight = maxheight;

    bitmapwidth = (imagewidth < screenwidth) ? screenwidth : imagewidth;
    bitmapheight = (imageheight < screenheight) ? screenheight : imageheight;

    if ((bitmapwidth > screenwidth) || (bitmapheight > screenheight)) scroll = 3;

    dotitle(&bmhd);

    if (isanim && anim.first_frame) {
        if (!(anim.frame_bm[0] =
                  AllocBitMap(bitmapwidth, bitmapheight, bmhd.bmh_Depth, BMF_DISPLAYABLE | BMF_CLEAR, NULL))) {
            retcode = IFFERR_NOMEM;
            goto endiff;
        }
        if (doublebuffer) {
            if ((anim.frame_bm[1] =
                     AllocBitMap(bitmapwidth, bitmapheight, bmhd.bmh_Depth, BMF_DISPLAYABLE | BMF_CLEAR, NULL))) {
                anim.initialframe_bm =
                    AllocBitMap(bitmapwidth, bitmapheight, bmhd.bmh_Depth, BMF_DISPLAYABLE | BMF_CLEAR, NULL);
#ifdef DO_DBUF
                if (/*system_version2>=OSVER_39 && */
                    (dbufinfo = AllocDBufInfo(ivp))) {
                    if (dbufport = LCreatePort(NULL, 0)) {
                        dbufinfo->dbi_SafeMessage.mn_ReplyPort = dbufport;
                        dbufinfo->dbi_SafeMessage.mn_Length = sizeof(struct Message);
                    }
                }
#endif
            }
        }
    }

    if (doublebuffer) {
        for (a = 0; a < 2; a++) {
            if (anim.frame_bm[a]) {
                if (!(iffbm[a] = LAllocRemember(&iffkey, sizeof(struct BitMap), MEMF_CLEAR))) {
                    retcode = IFFERR_NOMEMORY;
                    goto endiff;
                }
                CopyMem((char *)anim.frame_bm[a], (char *)iffbm[a], sizeof(struct BitMap));
            }
        }
    }
    else {
        if (!dt_ok) {
            iffbm[0] = AllocBitMap(bitmapwidth, bitmapheight, depth, BMF_DISPLAYABLE | BMF_CLEAR, NULL);

            if (iffbm[0] == NULL) {
                retcode = IFFERR_NOMEMORY;
                goto endiff;
            }
        }
    }

    PT("scr w/h", bitmapwidth, bitmapheight);
    PT("scr depth/viewmode", depth, viewmode);
    PT("pal numcolours/palette32", numcolours, palette32);
    PT("pal ctab8/ctab4", colourtable_8, colourtable_4);
    D(bug("extflag,viewmode(5) = %ld,%lx\n", extflag, viewmode));
    if (!(iffscreen = OpenScreenTags(NULL, SA_Width, bitmapwidth, SA_Height, bitmapheight, SA_Depth, depth,
                                     dt_ok ? SA_Type : SA_BitMap, dt_ok ? CUSTOMSCREEN : (Tag)iffbm[0], SA_Behind, TRUE,
                                     SA_DisplayID, viewmode, SA_AutoScroll, TRUE, SA_Overscan, OSCAN_MAX, SA_SharePens,
                                     TRUE, SA_ShowTitle, FALSE, SA_Colors32, (Tag)colourtable_8,
                                     TAG_END))) {
        retcode = IFFERR_NOSCREEN;
        goto endiff;
    }

    PT("screen opened depth/w", iffscreen->RastPort.BitMap->Depth, iffscreen->Width);
    ivp = &(iffscreen->ViewPort);
    if (!dt_ok) LoadRGB4(ivp, nullpalette, 1 << (depth > 8 ? 8 : depth));

    iffwin.Screen = iffscreen;
    iffwin.Width = iffscreen->Width;
    iffwin.Height = iffscreen->Height;

    if (!(iffwindow = OpenWindow(&iffwin))) {
        retcode = IFFERR_NOSCREEN;
        goto endiff;
    }

    if (dt_ok) {
        SetDTAttrs(dto, NULL, NULL, PDTA_Screen, (Tag)iffscreen, TAG_END);
        DoDTMethod(dto, iffwindow, NULL, DTM_PROCLAYOUT, NULL, 1);
        GetDTAttrs(dto, PDTA_DestBitMap, (Tag)&iffbm[0], TAG_END);
        D(bug("PDTA_DestBitMap: %08lx\n", iffbm[0]));
        if (!(iffbm[0])) {
            GetDTAttrs(dto, PDTA_BitMap, (Tag)&iffbm[0], TAG_END);
            D(bug("PDTA_BitMap: %08lx\n", iffbm[0]));
        }
        if (!(iffbm[0])) {
            retcode = IFFERR_NOMEMORY;
            goto endiff;
        }
        D(KDump(iffbm[0], sizeof(struct BitMap)));
        PT("dt bitmap ptr/depth", iffbm[0], iffbm[0]->Depth);
        PT("dt bitmap bpr/rows", iffbm[0]->BytesPerRow, iffbm[0]->Rows);
        BltBitMapRastPort(iffbm[0], 0, 0, iffwindow->RPort, 0, 0, bitmapwidth, bitmapheight, 0xC0);
    }

    setnullpointer(iffwindow);

    if (isanim && anim.first_frame) {
        anim.framenum = 1;
        anim.framedisp = 0;
        anim.current_frame = anim.first_frame;

        rletobuffer(bodyptr, bmhd.bmh_Width, bmhd.bmh_Height, anim.frame_bm[0], bmhd.bmh_Masking, bmhd.bmh_Compression);

        if (doublebuffer) {
            if (anim.frame_bm[1]) {
                BltBitMap(anim.frame_bm[0], 0, 0, anim.frame_bm[1], 0, 0, bmhd.bmh_Width, bmhd.bmh_Height, 0xc0, 0xff,
                          NULL);
                if (anim.initialframe_bm)
                    BltBitMap(anim.frame_bm[0], 0, 0, anim.initialframe_bm, 0, 0, bmhd.bmh_Width, bmhd.bmh_Height, 0xc0,
                              0xff, NULL);
                WaitBlit();
            }
        }
        else {
            anim.frameimage.LeftEdge = (bitmapwidth - bmhd.bmh_Width) / 2;
            anim.frameimage.TopEdge = (bitmapheight - bmhd.bmh_Height) / 2;
            doanimframe();
        }
    }
    else if (!dt_ok)
        readpic(&bmhd, bodyptr, iffbm[0]);

    if (numcolours > ivp->ColorMap->Count) numcolours = ivp->ColorMap->Count;

    if (!copperlist) {
        if (viewflags & HAM
#ifdef WITHPCHG
            || pchghead
#endif
        ) {
            if (palette32)
                LoadRGB32(ivp, colourtable_8);
            else
                LoadRGB4(ivp, colourtable_4, numcolours);
        }
    }
#ifdef WITHPCHG
    if (pchghead) {
        if (sham)
            PCHG_SetUserCopList(0, 0, ivp, pchghead, &pchghead[1], sham);
        else
            PCHG_ParsePCHG(pchghead, ivp);
    }
#endif
    ActivateWindow(iffwindow);
    ScreenToFront(iffscreen);

    if (copperlist) {
        struct View *view = ViewAddress();

        if ((copperheight >> 1) > scrdata_norm_height) view->DyOffset = 14 + (/*system_version2?*/ 8 /*:0*/);
        if (mp) LoadRGB4(ivp, colourlist, 4);
        if (!InitDHIRES(mp)) {}
    }
    else if ((depth <= 8) && !specialformat && !(viewflags & HAM)) {
        if (palette32)
            FadeRGB32(iffscreen, &colourtable_8[1], numcolours, 1, config->fadetime);
        else
            FadeRGB4(iffscreen, colourtable_4, numcolours, 1, config->fadetime);
    }

    if (currange) initcycle(ivp, colourtable_4, numcolours, cyclerange, currange);

    PT("before wait depth/specialformat", depth, specialformat);
    retcode = (WaitForMouseClick(scroll, iffwindow) ? -1 : 1);
    PT("after wait retcode", retcode, 0);

    if (checkcycling()) togglecycle();
    stopcycle();

    if (specialformat) {
        ScreenToBack(iffscreen);
        FreeVPortCopLists(ivp);
    }
    else if ((depth <= 8) && a != -3 && !(viewflags & HAM)) {
        if (palette32)
            FadeRGB32(iffscreen, &colourtable_8[1], numcolours, -1, config->fadetime);
        else
            FadeRGB4(iffscreen, colourtable_4, numcolours, -1, config->fadetime);
    }

endiff:
    PT("endiff retcode", retcode, 0);
#ifdef DO_DBUF
    FreeDBufInfo(dbufinfo);
    if (dbufport) LDeletePort(dbufport);
#endif
    ScreenToFront(blankscreen ? blankscreen : Window->WScreen);

    if (iffwindow) {
        CloseWindow(iffwindow);
        iffwindow = NULL;
    }
    if (iffscreen) {
        CloseScreen(iffscreen);
        iffscreen = NULL;
    }
    if (dt_ok) {
        DisposeDTObject(dto);
        dto = NULL;
    }
    else {
        for (a = 0; a < 2; a++) {
            FreeBitMap(iffbm[a]);
            FreeBitMap(anim.frame_bm[a]);
        }
        FreeBitMap(anim.initialframe_bm);
    }

    ActivateWindow(Window);
#ifdef WITHPCHG
    if (pchghead && sham) {
        FreeMem(pchghead, sizeof(struct PCHGHeader) + ((pchghead->LineCount + 31) / 32) * 4);
    }
#endif
    LFreeRemember(&iffkey);
    FreeVec(picbuffer);

    anim.first_frame = NULL;
    colourtable_8 = NULL;
    colourtable_4 = NULL;

    return (retcode);
}

/*
 * Decode a ByteRun1-compressed BODY (COMP = 1) or copy an uncompressed one into bitmap DEST (MASK = skip a mask
 * plane). ByteRun1: a control byte n >= 0 means "copy the next n+1 bytes", n < 0 means "repeat the next byte
 * -n+1 times".
 */
void rletobuffer(source, sourcewidth, sourceheight, dest, mask, comp)
unsigned char *source;
int sourcewidth, sourceheight;
struct BitMap *dest;
char mask, comp;
{
    struct RLEinfo picinfo;

    picinfo.sourceptr = source;
    picinfo.destplanes = dest->Planes;
    picinfo.imagebpr = ((sourcewidth + 15) / 16) * 2;
    picinfo.imageheight = sourceheight;
    picinfo.imagedepth = dest->Depth;
    picinfo.destbpr = dest->BytesPerRow;
    picinfo.destheight = dest->Rows;
    picinfo.destdepth = dest->Depth;
    picinfo.masking = mask;
    picinfo.compression = comp;
    picinfo.offset = 0;

    decoderle(&picinfo);
}

/* Decode the BODY data SOURCE into bitmap BMAP using the picture header BMHD. */
void readpic(bmhd, source, bmap)
struct BitMapHeader *bmhd;
unsigned char *source;
struct BitMap *bmap;
{
    int rowbytes, bmrbytes, rows;
    int byteoff = 0;
    struct RLEinfo picinfo;

    rowbytes = ((bmhd->bmh_Width + 15) / 16) * 2;
    bmrbytes = ((GetBitMapAttr(bmap, BMA_WIDTH) + 15) / 16) * 2;

    if ((rows = bmhd->bmh_Height) > bmap->Rows) rows = bmap->Rows;

    picinfo.sourceptr = source;
    picinfo.destplanes = bmap->Planes;
    picinfo.imagebpr = rowbytes;
    picinfo.imageheight = rows;
    picinfo.imagedepth = bmhd->bmh_Depth;
    picinfo.destbpr = bmrbytes;
    picinfo.destheight = bmap->Rows;
    picinfo.destdepth = bmap->Depth;
    picinfo.masking = bmhd->bmh_Masking;
    picinfo.compression = bmhd->bmh_Compression;
    picinfo.offset = byteoff;

    decoderle(&picinfo);
}

/* The ByteRun1 decoder itself, working on the state in RLEINFO (source, destination, counts). */
void decoderle(rleinfo)
struct RLEinfo *rleinfo;
{
    register char *source, *dest;
    register int copy, col;
    register char count;
    register int plane, row, bmoffset, planes;

    planes = rleinfo->imagedepth;
    if (rleinfo->masking == mskHasMask) ++planes;
    source = rleinfo->sourceptr;

    switch (rleinfo->compression) {
        case cmpByteRun1:
            bmoffset = rleinfo->offset;
            for (row = 0; row < rleinfo->imageheight; row++) {
                for (plane = 0; plane < planes; plane++) {
                    if (plane < rleinfo->destdepth && rleinfo->destplanes[plane])
                        dest = (char *)(rleinfo->destplanes[plane] + bmoffset);
                    else
                        dest = NULL;

                    for (col = 0; col < rleinfo->imagebpr;) {
                        if ((count = *source++) >= 0) {
                            copy = count + 1;
                            col += copy;
                            if (dest) {
                                while (copy--) *dest++ = *source++;
                            }
                            else
                                source += copy;
                        }
                        else if (count != -128) {
                            copy = 1 - count;
                            col += copy;
                            if (dest) {
                                while (copy--) *dest++ = *source;
                            }
                            ++source;
                        }
                    }
                }
                bmoffset += rleinfo->destbpr;
            }
            break;
        case cmpNone:
            bmoffset = rleinfo->offset;
            for (row = 0; row < rleinfo->imageheight; row++) {
                for (plane = 0; plane < planes; plane++) {
                    if (plane < rleinfo->destdepth)
                        CopyMem(source, (char *)rleinfo->destplanes[plane] + bmoffset, rleinfo->imagebpr);
                    source += rleinfo->imagebpr;
                }
                bmoffset += rleinfo->destbpr;
            }
            break;
    }
}

/*
 * Show the next frame of an ANIM: apply its delta to the hidden buffer, then swap the displayed and hidden
 * bitmaps (double buffering, so the user never sees half-drawn frames).
 */
void doanimframe()
{
    struct AnimFrame *frame;

    if (anim.last_frame) {
        frame = anim.last_frame;
        anim.last_frame = anim.last_frame->next;
    }
    else {
        frame = &anim.initial_frame;
        anim.last_frame = anim.first_frame;
    }

    if (frame->cmap) {
        build_palettes(frame->cmap, frame->cmapsize, colourtable_4, colourtable_8);
        if (palette32)
            LoadRGB32(ivp, colourtable_8);
        else
            LoadRGB4(ivp, colourtable_4, numcolours);
    }

    if (doublebuffer && iffbm[1]) {
#ifdef DO_DBUF
        if (dbufport) {
            ChangeVPBitMap(ivp, iffbm[anim.framedisp], dbufinfo);
            WaitPort(dbufport);
            GetMsg(dbufport);
        }
        else {
            iffscreen->RastPort.BitMap = iffbm[anim.framedisp];
            iffscreen->ViewPort.RasInfo->BitMap = iffbm[anim.framedisp];
            MakeScreen(iffscreen);
            RethinkDisplay();
        }
#else
        iffscreen->RastPort.BitMap = iffbm[anim.framedisp];
        iffscreen->ViewPort.RasInfo->BitMap = iffbm[anim.framedisp];
        MakeScreen(iffscreen);
        RethinkDisplay();
#endif
    }
    else {
        BltBitMap(anim.frame_bm[anim.framedisp], 0, 0, iffwindow->RPort->BitMap, anim.frameimage.LeftEdge,
                  anim.frameimage.TopEdge, bmhd.bmh_Width, bmhd.bmh_Height, 0xc0, 0xff, NULL);
        WaitBlit();
    }
    if (anim.frame_bm[1]) anim.framedisp = 1 - anim.framedisp;

    if (!anim.current_frame) {
        if (anim.frame_bm[1]) {
            if (anim.initialframe_bm) {
                BltBitMap(anim.initialframe_bm, 0, 0, anim.frame_bm[anim.framedisp], 0, 0, bmhd.bmh_Width,
                          bmhd.bmh_Height, 0xc0, 0xff, NULL);
                WaitBlit();
            }
            else
                rletobuffer(bodyptr, bmhd.bmh_Width, bmhd.bmh_Height, anim.frame_bm[anim.framedisp], bmhd.bmh_Masking,
                            bmhd.bmh_Compression);
        }
        if (got_dpan || anim.framenum == 0) {
            anim.current_frame = anim.first_frame;
            anim.last_frame = anim.first_frame;
            anim.framenum = 1;
        }
        else
            anim.framenum = 0;
    }

    if (anim.framenum > 0) {
        switch (anim.current_frame->animheader->ah_Operation) {
            case 0:
                if (anim.current_frame->delta)
                    rletobuffer(anim.current_frame->delta, bmhd.bmh_Width, bmhd.bmh_Height,
                                anim.frame_bm[anim.framedisp], bmhd.bmh_Masking, bmhd.bmh_Compression);
                break;
            case 5:
                doriff(anim.current_frame->delta, anim.frame_bm[anim.framedisp],
                       (anim.current_frame->animheader->ah_Flags & 2 || !anim.frame_bm[1]), bmhd.bmh_Width, 0);
                break;
            case 7:
                doriff7(anim.current_frame->delta, anim.frame_bm[anim.framedisp], bmhd.bmh_Width,
                        (anim.current_frame->animheader->ah_Flags & 1) ? 2 : 1);
                break;
            case 8:
                doriff(anim.current_frame->delta, anim.frame_bm[anim.framedisp], 1, bmhd.bmh_Width,
                       (anim.current_frame->animheader->ah_Flags & 1) ? 2 : 1);
                break;
        }
        ++anim.framenum;
        anim.current_frame = anim.current_frame->next;
    }
}

/* Apply an ANIM-5 delta (byte vertical delta; XOR = combine by XOR instead of setting) to bitmap IMAGE. */
void doriff(delta, image, xor, sourcewidth, size)
unsigned char *delta;
struct BitMap *image;
int xor, sourcewidth, size;
{
    int plane, *dptr;
    unsigned char *data;

    sourcewidth = ((sourcewidth + 15) / 16) * 2;

    if ((dptr = (int *)delta)) {
        for (plane = 0; plane < image->Depth; plane++) {
            if (dptr[plane]) {
                data = (unsigned char *)delta + dptr[plane];
                if (size == 0) {
                    if (xor)
                        decode_riff_xor(data, image->Planes[plane], image->BytesPerRow, sourcewidth);
                    else
                        decode_riff_set(data, image->Planes[plane], image->BytesPerRow, sourcewidth);
                }
                else if (size == 1)
                    decode_riff_short((USHORT *)data, image->Planes[plane], image->BytesPerRow, sourcewidth);
                else
                    decode_riff_long((ULONG *)data, image->Planes[plane], image->BytesPerRow, sourcewidth);
            }
        }
    }
}

/* Apply an ANIM-7 delta (word/long vertical delta with separate opcode lists) to bitmap IMAGE. */
void doriff7(delta, image, sourcewidth, size)
unsigned char *delta;
struct BitMap *image;
int sourcewidth, size;
{
    int plane, *dptr;
    unsigned char *data;
    unsigned char *opcode;

    sourcewidth = ((sourcewidth + 15) / 16) * 2;

    if ((dptr = (int *)delta)) {
        for (plane = 0; plane < image->Depth; plane++) {
            if (dptr[plane] && dptr[plane + 8]) {
                opcode = (unsigned char *)delta + dptr[plane];
                data = (unsigned char *)delta + dptr[plane + 8];
                if (size == 1)
                    decode_riff7_short((USHORT *)data, opcode, image->Planes[plane], image->BytesPerRow, sourcewidth);
                else
                    decode_riff7_long((ULONG *)data, opcode, image->Planes[plane], image->BytesPerRow, sourcewidth);
            }
        }
    }
}

/*
 * ANIM-5 decoding for one bit plane, XOR mode. The data is organised by COLUMNS: for each column a list of
 * "skip n rows / copy n bytes / repeat a byte n times" operations.
 */
void decode_riff_xor(delta, image, rowbytes, sourcebytes)
unsigned char *delta;
char *image;
int rowbytes, sourcebytes;
{
    int column, opcount;
    unsigned char *data, ch;

    for (column = 0; column < sourcebytes; column++) {
        data = image + column;
        opcount = *delta++;
        while (opcount--) {
            ch = *delta++;
            if (ch) {
                if (!(ch & 128))
                    data += rowbytes * ch;
                else {
                    ch &= 127;
                    while (ch--) {
                        *data ^= *delta++;
                        data += rowbytes;
                    }
                }
            }
            else {
                ch = *delta++;
                while (ch--) {
                    *data ^= *delta;
                    data += rowbytes;
                }
                ++delta;
            }
        }
    }
}

/* ANIM-5 decoding for one bit plane, normal (set) mode. */
void decode_riff_set(delta, image, rowbytes, sourcebytes)
unsigned char *delta;
char *image;
int rowbytes, sourcebytes;
{
    int column, opcount;
    unsigned char *data, ch;

    for (column = 0; column < sourcebytes; column++) {
        data = image + column;
        opcount = *delta++;
        while (opcount--) {
            ch = *delta++;
            if (ch) {
                if (!(ch & 128))
                    data += rowbytes * ch;
                else {
                    ch &= 127;
                    while (ch--) {
                        *data = *delta++;
                        data += rowbytes;
                    }
                }
            }
            else {
                ch = *delta++;
                while (ch--) {
                    *data = *delta;
                    data += rowbytes;
                }
                ++delta;
            }
        }
    }
}

/* ANIM-7 decoding for one plane, 16-bit data. */
void decode_riff_short(delta, image, rowbytes, sourcebytes)
USHORT *delta;
unsigned char *image;
int rowbytes, sourcebytes;
{
    int column, opcount;
    unsigned char *data;
    USHORT ch;

    sourcebytes /= 2;

    for (column = 0; column < sourcebytes; column++) {
        data = (unsigned char *)(image + (column * 2));
        opcount = *delta++;
        while (opcount--) {
            ch = *delta++;
            if (ch) {
                if (!(ch & 0x8000))
                    data += rowbytes * ch;
                else {
                    ch &= 0x7fff;
                    while (ch--) {
                        *(USHORT *)data = *delta++;
                        data += rowbytes;
                    }
                }
            }
            else {
                ch = *delta++;
                while (ch--) {
                    *(USHORT *)data = *delta;
                    data += rowbytes;
                }
                ++delta;
            }
        }
    }
}

/* ANIM-7 decoding for one plane, 32-bit data. */
void decode_riff_long(delta, image, rowbytes, sourcebytes)
ULONG *delta;
unsigned char *image;
int rowbytes, sourcebytes;
{
    int column, opcount;
    unsigned char *data;
    ULONG ch;

    sourcebytes /= 4;

    for (column = 0; column < sourcebytes; column++) {
        data = (unsigned char *)(image + (column * 4));
        opcount = *delta++;
        while (opcount--) {
            ch = *delta++;
            if (ch) {
                if (!(ch & 0x80000000))
                    data += rowbytes * ch;
                else {
                    ch &= 0x7fffffff;
                    while (ch--) {
                        *(ULONG *)data = *delta++;
                        data += rowbytes;
                    }
                }
            }
            else {
                ch = *delta++;
                while (ch--) {
                    *(ULONG *)data = *delta;
                    data += rowbytes;
                }
                ++delta;
            }
        }
    }
}

/* ANIM-7 decoding for one plane, 16-bit data with a separate opcode list. */
void decode_riff7_short(delta, opcode, image, rowbytes, sourcebytes)
USHORT *delta;
unsigned char *opcode;
unsigned char *image;
int rowbytes, sourcebytes;
{
    int column, opcount;
    unsigned char *data, ch;

    sourcebytes /= 2;

    for (column = 0; column < sourcebytes; column++) {
        data = (unsigned char *)(image + (column * 2));
        opcount = *opcode++;
        while (opcount--) {
            ch = *opcode++;
            if (ch) {
                if (!(ch & 0x80))
                    data += rowbytes * ch;
                else {
                    ch &= 0x7f;
                    while (ch--) {
                        *(USHORT *)data = *delta++;
                        data += rowbytes;
                    }
                }
            }
            else {
                ch = *opcode++;
                while (ch--) {
                    *(USHORT *)data = *delta;
                    data += rowbytes;
                }
                ++delta;
            }
        }
    }
}

/* ANIM-7 decoding for one plane, 32-bit data with a separate opcode list. */
void decode_riff7_long(delta, opcode, image, rowbytes, sourcebytes)
ULONG *delta;
unsigned char *opcode;
unsigned char *image;
int rowbytes, sourcebytes;
{
    int column, opcount;
    unsigned char *data, ch;

    sourcebytes /= 4;

    for (column = 0; column < sourcebytes; column++) {
        data = (unsigned char *)(image + (column * 4));
        opcount = *opcode++;
        while (opcount--) {
            ch = *opcode++;
            if (ch) {
                if (!(ch & 0x80))
                    data += rowbytes * ch;
                else {
                    ch &= 0x7f;
                    while (ch--) {
                        *(ULONG *)data = *delta++;
                        data += rowbytes;
                    }
                }
            }
            else {
                ch = *opcode++;
                while (ch--) {
                    *(ULONG *)data = *delta;
                    data += rowbytes;
                }
                ++delta;
            }
        }
    }
}

/*
 * Wait until the user clicks or presses a key in the picture window (also handles colour cycling and the info
 * display); TITS = show the screen title bar (original author's name).
 */
int WaitForMouseClick(tits, wind)
int tits;
struct Window *wind;
{
    struct IntuiMessage *msg;
    ULONG class;
    USHORT code, qual;
    int ticks, waitfor = 0, pon = 0, waitbits, retcode = 1, gottimer = 0, origspeed, startanim, delta;
    struct timerequest treq;

    while ((msg = (struct IntuiMessage *)GetMsg(wind->UserPort))) ReplyMsg((struct Message *)msg);
    if (!anim.first_frame && config->showdelay > 0) {
        waitfor = config->showdelay * 10;
        ticks = 0;
    }

    origspeed = anim.speed;

    waitbits = 1 << wind->UserPort->mp_SigBit;
    if (anim.first_frame) {
        if (!(OpenDevice(TIMERNAME, UNIT_VBLANK, &treq.tr_node, 0))) {
            treq.tr_node.io_Message.mn_ReplyPort = general_port;
            treq.tr_node.io_Command = TR_ADDREQUEST;
            treq.tr_node.io_Flags = 0;
            treq.tr_time.tv_secs = 0;
            treq.tr_time.tv_micro = 10;
            SendIO(&treq.tr_node);
            waitbits |= 1 << general_port->mp_SigBit;
            gottimer = 1;
        }
        if (!(startanim = (!(config->viewbits & VIEWBITS_PAUSEANIMS))) && doublebuffer) doanimframe();
    }

    FOREVER
    {
        if (anim.first_frame) {
            while (GetMsg(general_port));
            if (CheckIO(&treq.tr_node)) {
                WaitIO(&treq.tr_node);
                treq.tr_time.tv_secs = 0;
                treq.tr_time.tv_micro = anim.speed;
                SendIO(&treq.tr_node);
                if (startanim) doanimframe();
            }
        }
        while ((msg = (struct IntuiMessage *)GetMsg(wind->UserPort))) {
            class = msg->Class;
            code = msg->Code;
            qual = msg->Qualifier;
            ReplyMsg((struct Message *)msg);
            switch (class) {
                case IDCMP_INTUITICKS:
                    if (waitfor && (++ticks) >= waitfor) retcode = 0;
                    break;
                case IDCMP_RAWKEY:
                    if (code >= 0x50 && code <= 0x59) { // F1-F10
                        code -= 0x50;
                        anim.speed = (code * 10000) + 10;
                        break;
                    }
                    switch (code) {
                        case 0x0b: // -
                            if ((anim.speed += 10000) > 1000000) anim.speed = 1000000;
                            break;
                        case 0x0c: // =
                            if ((anim.speed -= 10000) < 10) anim.speed = 10;
                            break;
                        case 0x0d: // '\'
                            anim.speed = origspeed;
                            break;
                        case 0x21: // S
                            startanim = 1 - startanim;
                            break;
                        case 0x36: // N
                            if (anim.first_frame) {
                                startanim = 0;
                                doanimframe();
                            }
                            break;
                        case CURSOR_LEFT:
                        case NM_WHEEL_LEFT:
                        case 0x2d: // NUM-4
                        case CURSOR_RIGHT:
                        case NM_WHEEL_RIGHT:
                        case 0x2f: // NUM-6
                            if (tits != 3) break;
                            if (qual & IEQUALIFIER_CONTROL)
                                delta = bitmapwidth;
                            else if (qual & IEQUALIFIER_ANYSHIFT)
                                delta = screenwidth - 20;
                            else
                                delta = 2;
                            if (code == CURSOR_LEFT || code == 0x2d || code == NM_WHEEL_LEFT) delta = -delta;

                            MoveScreen(wind->WScreen, -delta, 0);
                            break;
                        case CURSOR_UP:
                        case NM_WHEEL_UP:
                        case 0x3e: // NUM-8
                        case CURSOR_DOWN:
                        case NM_WHEEL_DOWN:
                        case 0x1e: // NUM-2
                            if (tits != 3) break;
                            if (qual & IEQUALIFIER_CONTROL)
                                delta = bitmapheight;
                            else if (qual & IEQUALIFIER_ANYSHIFT)
                                delta = screenheight - 20;
                            else
                                delta = 2;
                            if (code == CURSOR_UP || code == NM_WHEEL_UP || code == 0x3e) {
                                delta = -delta;
                                if (wind->WScreen->TopEdge > delta) delta = wind->WScreen->TopEdge;
                            }
                            MoveScreen(wind->WScreen, 0, -delta);
                            break;
                        case 0x44: // ENTER
                            retcode = ((tits == 2) ? -2 : 0);
                            break;
                        case 0x45: // ESC
                            retcode = -1;
                            break;
                        case 0x10: // Q
                            if (!(qual & IEQUALIFIER_REPEAT)) retcode = 0;
                            break;
                        case 0x42: // TAB
                            if (tits & 1 && currange) togglecycle();
                            break;
                        case 0x5f: // HELP
                        case 0x19: // P
                        case 0x40: // SPACE
                            if (!(qual & IEQUALIFIER_REPEAT)) {
                                ModifyIDCMP(wind, (wind->IDCMPFlags & ~IDCMP_INACTIVEWINDOW) | IDCMP_ACTIVEWINDOW);
                                if (tits & 1)
                                    gfxprint(wind, &iffscreen->RastPort, 0, 0, bitmapwidth, bitmapheight, 1);
                                else
                                    gfxprint(wind, wind->RPort, 0, 0, wind->Width, wind->Height, 0);
                            }
                            break;
                        case 0x39: // .
                            if (pon)
                                setnullpointer(wind);
                            else
                                ClearPointer(wind);
                            pon ^= 1;
                            break;
                        case 0x1a: // [
                            if (colourtable_4 && !specialformat) LoadRGB4(ivp, colourtable_4, numcolours);
                            break;
                        case 0x1b: // ]
                            if (colourtable_8 && !specialformat) LoadRGB32(ivp, colourtable_8);
                            break;
                    }
                    break;
                case IDCMP_ACTIVEWINDOW:
                    ModifyIDCMP(wind, (wind->IDCMPFlags & ~IDCMP_ACTIVEWINDOW) | IDCMP_INACTIVEWINDOW);
                    break;
                case IDCMP_INACTIVEWINDOW:
                    if (IntuitionBase->ActiveScreen != wind->WScreen) {
                        retcode = -3;
                        break;
                    }
                    code = SELECTDOWN;
                case IDCMP_MOUSEBUTTONS:
                    if (code == SELECTDOWN)
                        retcode = 0;
                    else if (code == MENUDOWN)
                        retcode = -1;
                    break;
            }
            if (retcode != 1) break;
        }
        if (retcode != 1) break;
        Wait(waitbits);
    }
    if (anim.first_frame && gottimer) {
        if (!(CheckIO(&treq.tr_node))) AbortIO(&treq.tr_node);
        WaitIO(&treq.tr_node);
        CloseDevice(&treq.tr_node);
        while (GetMsg(general_port));
    }
    return (retcode);
}

/* Read NBYTES of the current IFF chunk into BUF (from the file or from memory). */
int chunkread(buf, nbytes)
void *buf;
ULONG nbytes;
{
    if (bufferpos + nbytes > buffersize) return (0);
    CopyMem((char *)&picbuffer[bufferpos], (char *)buf, nbytes);
    bufferpos += nbytes;
    return (1);
}

/* Text for the number of colours ("32 colours", "HAM", "EHB"...). */
void getcolstring(str)
char *str;
{
    if (viewflags & HAM || specialformat) {
        if (bmhd.bmh_Depth == 8)
            strcpy(str, "256K");
        else
            num_printf(str, "%ld", 4096);
    }
    else
        num_printf(str, "%ld", 1 << bmhd.bmh_Depth);
}

/* What gfxprint() shows about the picture: name (a text number), text and (classic window) the line's position. */
#define PRINFO_LINES 8
struct PrintInfo {
    int num;
    short name[PRINFO_LINES], y[PRINFO_LINES];
    char text[PRINFO_LINES][80];
};

/* Start a new line; returns the buffer for its text. */
static char *prinfo(struct PrintInfo *info, int name, int y)
{
    int a = info->num;

    if (a < PRINFO_LINES - 1) ++info->num;
    info->name[a] = name;
    info->y[a] = y;
    info->text[a][0] = 0;
    return (info->text[a]);
}

/* The settings of the print window. */
static char print_gads_sel[4], print_firsttime;

/* Read the settings of Preferences when a picture is printed for the first time. */
static void print_getprefs(void)
{
    struct Preferences prefs;

    if (print_firsttime) return;
    GetPrefs(&prefs, sizeof(struct Preferences));
    print_gads_sel[PRINT_ASPECT] = prefs.PrintAspect & 1;
    print_gads_sel[PRINT_IMAGE] = prefs.PrintImage & 1;
    print_gads_sel[PRINT_SHADE] = (prefs.PrintShade > 2) ? 0 : prefs.PrintShade;
    print_firsttime = 1;
}

/*
 * Print part X,Y,W,H of RAST (window WIND), with TITLE above it (NULL = none) and a form feed at the end. While it
 * prints, the user can abort in the classic window PWIN (gadget PRINT_ABORT) or in the ReAction window G.
 */
static void gfxdump(struct Window *wind, struct RastPort *rast, int x, int y, int w, int h, char *title, int formfeed,
                    struct Window *pwin, struct RaGui *g)
{
    union printerIO *print_request; /* IO request for Print operation */
    struct PrinterData *pd;
    struct Preferences *prefs;
    struct IntuiMessage *msg;
    struct Window *reqwin = g ? Window : pwin;
    ULONG sigs = g ? ra_abortsig(g) : 1 << pwin->UserPort->mp_SigBit;
    int abort = 0, stop;

    if (!(print_request = (union printerIO *)LCreateExtIO(general_port, sizeof(union printerIO)))) return;
    if (!(OpenDevice("printer.device", 0, (struct IORequest *)print_request, 0))) {
        pd = (struct PrinterData *)print_request->iodrp.io_Device;
        prefs = &pd->pd_Preferences;
        prefs->PrintAspect = print_gads_sel[PRINT_ASPECT];
        prefs->PrintImage = print_gads_sel[PRINT_IMAGE];
        prefs->PrintShade = print_gads_sel[PRINT_SHADE];
        prefs->PrintXOffset = 0;

        print_request->ios.io_Command = CMD_WRITE;
        print_request->ios.io_Data = "\033#1";
        print_request->ios.io_Length = -1;
        while (DoIO((struct IORequest *)print_request)) {
            reqoverride = reqwin;
            stop = !simplerequest(globstring[STR_ERROR_INITIALISING_PRINTER], globstring[STR_TRY_AGAIN], str_cancelstring,
                                  NULL);
            reqoverride = NULL;
            if (stop) goto closeprinter;
        }

        if (title) {
            print_request->ios.io_Command = CMD_WRITE;
            print_request->ios.io_Data = title;
            print_request->ios.io_Length = -1;
            if (DoIO((struct IORequest *)print_request)) goto closeprinter;
        }

        print_request->iodrp.io_Command = PRD_DUMPRPORT;
        print_request->iodrp.io_RastPort = rast;
        print_request->iodrp.io_ColorMap = wind->WScreen->ViewPort.ColorMap;
        print_request->iodrp.io_Modes = GetVPModeID(&(wind->WScreen->ViewPort));
        print_request->iodrp.io_SrcX = x;
        print_request->iodrp.io_SrcY = y;
        print_request->iodrp.io_SrcWidth = w;
        print_request->iodrp.io_SrcHeight = h;
        print_request->iodrp.io_Special = SPECIAL_FULLCOLS | SPECIAL_ASPECT | SPECIAL_NOFORMFEED;
        if (!print_gads_sel[PRINT_PLACE]) print_request->iodrp.io_Special |= SPECIAL_CENTER;

        SendIO((struct IORequest *)print_request);
        FOREVER
        {
            Wait(sigs | 1 << general_port->mp_SigBit);
            while (GetMsg(general_port));
            stop = 0;
            if (g)
                stop = ra_checkabort(g);
            else
                while ((msg = (struct IntuiMessage *)GetMsg(pwin->UserPort))) {
                    if (msg->Class == IDCMP_GADGETUP && ((struct Gadget *)msg->IAddress)->GadgetID == PRINT_ABORT) stop = 1;
                    ReplyMsg((struct Message *)msg);
                }
            if (stop) {
                reqoverride = reqwin;
                abort = simplerequest(globstring[STR_REALLY_ABORT_PRINT], globstring[STR_ABORT],
                                      globstring[STR_CONTINUE], NULL);
                reqoverride = NULL;
                if (abort) AbortIO((struct IORequest *)print_request);
            }
            if (abort || (CheckIO((struct IORequest *)print_request))) break;
        }
        WaitIO((struct IORequest *)print_request);
        if (!abort && formfeed) {
            print_request->ios.io_Command = CMD_WRITE;
            print_request->ios.io_Data = "\f";
            print_request->ios.io_Length = -1;
            DoIO((struct IORequest *)print_request);
        }
    closeprinter:
        CloseDevice((struct IORequest *)print_request);
    }
    else { /* (before: nothing happened) */
        reqoverride = reqwin;
        simplerequest(globstring[STR_CANT_OPEN_PRINTER], globstring[STR_CONTINUE], NULL);
        reqoverride = NULL;
    }
    LDeleteExtIO((struct IORequest *)print_request);
}

/* gfxprint() with ReAction windows on the screen of DOpus. Returns 0 if that is not possible. */
static int gfxprint_ra(struct Window *wind, struct RastPort *rast, int x, int y, int w, int h, struct PrintInfo *info,
                       char *title)
{
    static int formfeed = 1, withtitle;
    struct RaGui *g;
    char *names, *values;
    APTR save;
    int a, len = 1, ret;

    for (a = 0; a < info->num; a++) len += strlen(globstring[info->name[a]]) + 1 + 80;
    if (!(names = AllocVec(len * 2, MEMF_CLEAR))) return (0);
    values = names + len;
    for (a = 0; a < info->num; a++) {
        strcat(names, globstring[info->name[a]]);
        strcat(values, info->text[a]);
        if (a < info->num - 1) {
            strcat(names, "\n");
            strcat(values, "\n");
        }
    }
    ret = ra_printpicture(names, values, print_gads_sel, &formfeed, &withtitle);
    if (ret == 1) {
        g = ra_openabort(globstring[STR_RA_PRINTING], info->text[0], globstring[STR_ABORT_PRINT]);
        if (g) {
            save = main_proc->pr_WindowPtr;
            main_proc->pr_WindowPtr = (APTR)Window;
            gfxdump(wind, rast, x, y, w, h, withtitle ? title : NULL, formfeed, NULL, g);
            main_proc->pr_WindowPtr = save;
            ra_closeabort(g);
        }
    }
    FreeVec(names);
    if (ret == RA_FAILED) return (0);
    ScreenToFront(wind->WScreen);
    ActivateWindow(wind);
    return (1);
}

/*
 * Print the shown picture (window WIND, rastport RAST, area X,Y,W,H) on the printer through printer.device's
 * PRD_DUMPRPORT command (a graphic dump of a RastPort).
 */
void gfxprint(wind, rast, x, y, w, h, iff)
struct Window *wind;
struct RastPort *rast;
int x, y, w, h, iff;
{
    static struct NewScreen printscreen = {
        0,    0,    320, 0, 2, 0, 1, 0, CUSTOMSCREEN | SCREENQUIET | SCREENBEHIND | NS_EXTENDED, &screen_attr,
        NULL, NULL, NULL
    };
    static struct NewWindow printwin = { 0,
                                         0,
                                         320,
                                         0,
                                         0,
                                         0,
                                         IDCMP_GADGETUP | IDCMP_VANILLAKEY,
                                         WFLG_RMBTRAP | WFLG_BORDERLESS,
                                         NULL,
                                         NULL,
                                         NULL,
                                         NULL,
                                         NULL,
                                         0,
                                         0,
                                         0,
                                         0,
                                         CUSTOMSCREEN };
    static struct Image printcheckimage = { 7, 2, 13, 7, 1, NULL, 1, 0, NULL },
                        printnullcheckimage = { 7, 2, 13, 7, 1, NULL, 0, 0, NULL };
    static struct Gadget
        printgadgets[8] = { { &printgadgets[1], 142, 104, 123, 14, GFLG_GADGHCOMP, GACT_RELVERIFY, GTYP_BOOLGADGET,
                              NULL, NULL, NULL, GAD_CYCLE, NULL, PRINT_ASPECT, NULL },
                            { &printgadgets[2], 142, 120, 123, 14, GFLG_GADGHCOMP, GACT_RELVERIFY, GTYP_BOOLGADGET,
                              NULL, NULL, NULL, GAD_CYCLE, NULL, PRINT_IMAGE, NULL },
                            { &printgadgets[3], 142, 136, 123, 14, GFLG_GADGHCOMP, GACT_RELVERIFY, GTYP_BOOLGADGET,
                              NULL, NULL, NULL, GAD_CYCLE, NULL, PRINT_SHADE, NULL },
                            { &printgadgets[4], 142, 152, 123, 14, GFLG_GADGHCOMP, GACT_RELVERIFY, GTYP_BOOLGADGET,
                              NULL, NULL, NULL, GAD_CYCLE, NULL, PRINT_PLACE, NULL },
                            { &printgadgets[5], 18, 168, 26, 11, GFLG_GADGIMAGE | GFLG_GADGHIMAGE | GFLG_SELECTED,
                              GACT_RELVERIFY | GACT_TOGGLESELECT, GTYP_BOOLGADGET, (APTR)&printnullcheckimage,
                              (APTR)&printcheckimage, NULL, GAD_CHECK, NULL, PRINT_FORMFD, NULL },
                            { &printgadgets[6], 142, 168, 26, 11, GFLG_GADGIMAGE | GFLG_GADGHIMAGE,
                              GACT_RELVERIFY | GACT_TOGGLESELECT, GTYP_BOOLGADGET, (APTR)&printnullcheckimage,
                              (APTR)&printcheckimage, NULL, GAD_CHECK, NULL, PRINT_TITLE, NULL },
                            { &printgadgets[7], 20, 186, 100, 12, GFLG_GADGHCOMP, GACT_RELVERIFY, GTYP_BOOLGADGET, NULL,
                              NULL, NULL, 0, NULL, PRINT_OKAY, NULL },
                            { NULL, 196, 186, 100, 12, GFLG_GADGHCOMP, GACT_RELVERIFY, GTYP_BOOLGADGET, NULL, NULL,
                              NULL, 0, NULL, PRINT_CANCEL, NULL } },
        abortprintgad = { NULL, 60, 0,    200,         80,  GFLG_GADGHCOMP, GACT_RELVERIFY, GTYP_BOOLGADGET, NULL, NULL,
                          NULL, 0,  NULL, PRINT_ABORT, NULL };
    static char print_gads_max[4] = { 1, 1, 2, 1 };
    static USHORT basepalette[4] = { 0xaaa, 0x000, 0xfff, 0x679 };

    struct IntuiMessage *msg;
    struct Window *pwin;
    struct Screen *pscr;
    struct RastPort *prp;
    struct DOpusRemember *pkey = NULL;
    struct PrintInfo info;
    APTR save;
    ULONG class;
    USHORT code, gadgetid, qual;
    int a, goff, fnum;
    char buf[200], modes[140], *ptr, shortname[44], pactcode[6], cols[30], title[200];
    char *printgadtxt[9],
        *printabortgadtxt[2] = { NULL, NULL }, *print_aspect_txt[2], *print_image_txt[2], *print_shade_txt[3],
        *print_placement_txt[2],
        **print_gads_txt[4] = { print_aspect_txt, print_image_txt, print_shade_txt, print_placement_txt };

    info.num = 0;
    if (iff) {
        LStrnCpy(shortname, BaseName(picturename), 43);
        shortname[43] = 0;
        ptr = shortname;
        getcolstring(cols);
        strcpy(prinfo(&info, STR_FILE, 19), ptr);
        lsprintf(prinfo(&info, STR_IMAGE_SIZE, 35), "%ld x %ld", bmhd.bmh_Width, bmhd.bmh_Height);

        if (anim.first_frame) {
            if (anim.framenum < 2)
                fnum = 1;
            else
                fnum = anim.framenum - 1;
            num_printf(prinfo(&info, STR_NUM_FRAMES, 43), "%ld %s %ld @ %ld/sec", fnum, globstring[STR_OF],
                     anim.framecount + (1 - got_dpan), anim.framespersec);
            lsprintf(prinfo(&info, STR_ANIM_TYPE, 51), "ANIM Op %ld", anim.type);

            lsprintf(title, "IFF ANIM : %s   %s %ld %s %ld   %ld x %ld x %s\n\n", ptr, globstring[STR_FRAME], fnum,
                     globstring[STR_OF], anim.framecount + 1, bmhd.bmh_Width, bmhd.bmh_Height, cols);
        }
        else {
            lsprintf(prinfo(&info, STR_PAGE_SIZE, 43), "%ld x %ld", bmhd.bmh_PageWidth, bmhd.bmh_PageHeight);
            lsprintf(prinfo(&info, STR_SCREEN_SIZE, 51), "%ld x %ld", iffscreen->Width, iffscreen->Height);

            lsprintf(title, "IFF ILBM : %s   %ld x %ld x %s\n\n", ptr, bmhd.bmh_Width, bmhd.bmh_Height, cols);
        }
        lsprintf(prinfo(&info, STR_DEPTH, 67), "%ld", bmhd.bmh_Depth);
        strcpy(prinfo(&info, STR_COLOURS, 75), cols);

        getviewmodes(modes);
        modes[79] = 0;
        strcpy(prinfo(&info, STR_SCREEN_MODES, 83), modes);
    }
    else if (show_global_font) {
        char *fontname = shortname;

        LStrnCpy(fontname, show_global_font->tf_Message.mn_Node.ln_Name, 43);
        fontname[43] = 0;
        if ((ptr = strstri(fontname, ".font"))) *ptr = 0;

        strcpy(prinfo(&info, STR_FONT, 19), fontname);
        lsprintf(prinfo(&info, STR_FONT_SIZE, 35), "%ld", show_global_font->tf_YSize);
        lsprintf(prinfo(&info, STR_NUM_CHARS, 51), "%ld (%ld - %ld)",
                 (show_global_font->tf_HiChar - show_global_font->tf_LoChar) + 1, show_global_font->tf_LoChar,
                 show_global_font->tf_HiChar);

        ptr = prinfo(&info, STR_FONT_STYLE, 67);
        if ((show_global_font->tf_Style & 15) == 0)
            strcpy(ptr, "NORMAL");
        else {
            if (show_global_font->tf_Style & FSF_UNDERLINED) strcat(ptr, "ULINED ");
            if (show_global_font->tf_Style & FSF_BOLD) strcat(ptr, "BOLD ");
            if (show_global_font->tf_Style & FSF_ITALIC) strcat(ptr, "ITALIC ");
            if (show_global_font->tf_Style & FSF_EXTENDED) strcat(ptr, "EXTEND");
        }

        ptr = prinfo(&info, STR_FONT_FLAGS, 75);
        if (show_global_font->tf_Flags & FPF_TALLDOT) strcat(ptr, "TALL ");
        if (show_global_font->tf_Flags & FPF_WIDEDOT) strcat(ptr, "WIDE ");
        if (show_global_font->tf_Flags & FPF_PROPORTIONAL) strcat(ptr, "PROP");

        lsprintf(title, "Font : %s/%ld   %ld chars (%ld - %ld)\n\n", fontname, show_global_font->tf_YSize,
                 (show_global_font->tf_HiChar - show_global_font->tf_LoChar) + 1, show_global_font->tf_LoChar,
                 show_global_font->tf_HiChar);
    }
    else if (show_global_icon) {
        LStrnCpy(shortname, show_global_icon_name, 43);
        shortname[43] = 0;
        strcpy(prinfo(&info, STR_ICON, 27), shortname);
        strcpy(prinfo(&info, STR_ICON_TYPE, 43), icon_type_names[show_global_icon->do_Type - 1]);
        ptr = globstring[(show_global_icon->do_Gadget.Flags & GFLG_GADGHIMAGE) ? STR_YES : STR_NO];
        strcpy(prinfo(&info, STR_ICON_ALTERNATE, 59), ptr + (*ptr == '_')); /* (the text of a button) */
        if (show_global_icon->do_DefaultTool) {
            LStrnCpy(ptr = prinfo(&info, STR_ICON_DEFAULTTOOL, 75), show_global_icon->do_DefaultTool, 79);
            ptr[79] = 0;
        }
        lsprintf(title, "Workbench %s : %s\n\n", globstring[STR_ICON], shortname);
    }
    else
        title[0] = 0;

    print_getprefs();
    if (gfxprint_ra(wind, rast, x, y, w, h, &info, title)) return;

    if (scrdata_is_pal) {
        printscreen.Height = printwin.Height = 256;
        goff = 28;
    }
    else {
        printscreen.Height = printwin.Height = 200;
        goff = 0;
    }

    for (a = 0; a < 7; a++) {
        if (a == 5)
            printgadtxt[a] = globstring[STR_PRINTTITLE];
        else if (a == 6)
            printgadtxt[a] = globstring[STR_PRINT];
        else
            printgadtxt[a] = globstring[STR_ASPECT + a];
        if (a < 6) {
            pactcode[a] = getkeyshortcut(printgadtxt[a]);
        }
    }

    printgadtxt[7] = str_cancelstring;
    printgadtxt[8] = NULL;
    printabortgadtxt[0] = globstring[STR_ABORT_PRINT];
    for (a = 0; a < 2; a++) {
        print_aspect_txt[a] = globstring[STR_PORTRAIT + a];
        print_image_txt[a] = globstring[STR_POSITIVE + a];
        print_placement_txt[a] = globstring[STR_CENTER + a];
    }
    for (a = 0; a < 3; a++) print_shade_txt[a] = globstring[STR_BLACK_WHITE + a];

    /*if (system_version2 >= OSVER_39)*/
    {
        class = BestModeID(BIDTAG_NominalWidth, printscreen.Width, BIDTAG_NominalHeight, printscreen.Height,
                           BIDTAG_Depth, printscreen.Depth, BIDTAG_MonitorID,
                           GetVPModeID(&Window->WScreen->ViewPort) & MONITOR_ID_MASK, TAG_END);
        D(bug("Print screen ModeID: %lx\n", class));
        if (class == INVALID_ID) class = LORES_KEY;
    }
    if (!(pscr = OpenScreenTags(&printscreen, SA_DisplayID, class, SA_Pens, (Tag)scr_drawinfo, TAG_END))) return;
    LoadRGB4(&(pscr->ViewPort), basepalette, 4);
    printwin.Screen = pscr;
    if (!(pwin = OpenWindow(&printwin))) {
        CloseScreen(pscr);
        return;
    }
    prp = pwin->RPort;
    SetFont(prp, scr_font[FONT_GENERAL]);
    SetAPen(prp, 1);
    Do3DFrame(prp, 0, 4 + goff, 320, 88, globstring[STR_DESCRIPTION], 2, 1);
    Do3DFrame(prp, 0, 98 + goff, 320, 86, globstring[STR_PRINT_CONTROL], 2, 1);

    for (a = 0; a < info.num; a++) {
        lsprintf(buf, "%12s : %s", globstring[info.name[a]], info.text[a]);
        iffinfotxt(prp, buf, 7, info.y[a] + goff);
    }

    for (a = 0; a < 8; a++) printgadgets[a].TopEdge += goff;
    printcheckimage.ImageData = (USHORT *)DOpusBase->pdb_check;
    AddGadgetBorders(&pkey, printgadgets, 4, 2, 1);
    AddGadgetBorders(&pkey, &printgadgets[PRINT_OKAY], 2, 2, 1);
    AddGadgets(pwin, printgadgets, printgadtxt, 8, 2, 1, 1);

    for (a = 0; a < 4; a++) {
        DoCycleGadget(&printgadgets[a], pwin, print_gads_txt[a], print_gads_sel[a]);
    }

    ScreenToFront(pscr);
    ActivateWindow(pwin);
    save = main_proc->pr_WindowPtr;
    main_proc->pr_WindowPtr = (APTR)pwin;

    Wait(1 << pwin->UserPort->mp_SigBit);

    FOREVER
    {
        while ((msg = (struct IntuiMessage *)GetMsg(pwin->UserPort))) {
            class = msg->Class;
            code = msg->Code;
            qual = msg->Qualifier;
            if (class == IDCMP_GADGETUP) gadgetid = ((struct Gadget *)msg->IAddress)->GadgetID;
            ReplyMsg((struct Message *)msg);
            switch (class) {
                case IDCMP_VANILLAKEY:
                    if (qual & IEQUALIFIER_REPEAT) break;
                    code = ToLower(code);
                    for (a = 0; a < 6; a++) {
                        if (code == pactcode[a] /*|| code==ToUpper(pactcode[a])*/) {
                            if (a < 4) {
                                SelectGadget(pwin, &printgadgets[a]);
                                gadgetid = a;
                                goto docyclegads;
                            }
                            else if (a == 4) {
                                printgadgets[4].Flags ^= GFLG_SELECTED;
                                RefreshGList(&printgadgets[4], pwin, NULL, 1);
                            }
                            else if (a == 5) {
                                printgadgets[5].Flags ^= GFLG_SELECTED;
                                RefreshGList(&printgadgets[5], pwin, NULL, 1);
                            }
                        }
                    }
                    if (code == '\r' || code == getkeyshortcut(globstring[STR_PRINT])) {
                        SelectGadget(pwin, &printgadgets[6]);
                        goto doprint;
                    }
                    else if (code == '' || code == ' ' || code == getkeyshortcut(str_cancelstring)) {
                        SelectGadget(pwin, &printgadgets[7]);
                        goto endprint;
                    }
                    break;

                case IDCMP_GADGETUP:
                    if (gadgetid < PRINT_FORMFD) {
                    docyclegads:
                        if (qual & IEQUALIFIER_ANYSHIFT) {
                            if ((--print_gads_sel[gadgetid]) < 0) print_gads_sel[gadgetid] = print_gads_max[gadgetid];
                        }
                        else {
                            if ((++print_gads_sel[gadgetid]) > print_gads_max[gadgetid]) print_gads_sel[gadgetid] = 0;
                        }
                        DoCycleGadget(&printgadgets[gadgetid], pwin, print_gads_txt[gadgetid],
                                      print_gads_sel[gadgetid]);
                    }
                    else
                        switch (gadgetid) {
                            case PRINT_CANCEL: goto endprint;
                            case PRINT_OKAY: goto doprint;
                        }
                    break;
            }
        }
    }
doprint:
    RemoveGList(pwin, printgadgets, -1);
    SetAPen(prp, 0);
    RectFill(prp, 0, 0, 319, pwin->Height - 1);
    SetAPen(prp, 1);
    abortprintgad.TopEdge = (pwin->Height - 80) / 2;
    AddGadgetBorders(&pkey, &abortprintgad, 1, 2, 1);
    AddGadgets(pwin, &abortprintgad, printabortgadtxt, 1, 2, 1, 1);
    SetBusyPointer(pwin);
    gfxdump(wind, rast, x, y, w, h, (printgadgets[5].Flags & GFLG_SELECTED) ? title : NULL,
            printgadgets[4].Flags & GFLG_SELECTED, pwin, NULL);
endprint:
    for (a = 0; a < 8; a++) printgadgets[a].TopEdge -= goff;
    main_proc->pr_WindowPtr = save;
    ActivateWindow(wind);
    ScreenToBack(pscr);
    CloseWindow(pwin);
    CloseScreen(pscr);
    LFreeRemember(&pkey);
}

/* Set up a "double hires" display (on graphics hardware that supports it). */
int InitDHIRES(mp)
int mp;
{
    int line, creg, top, oscan, lace;
    struct UCopList *ucop;

    if (!(ucop = (struct UCopList *)AllocMem(sizeof(struct UCopList), MEMF_CLEAR))) return (0);

    lace = (viewflags & LACE) ? 1 : 0;
    top = copperheight;
    if (lace) top /= 2;

    if (mp) {
        if (screenwidth > 640)
            oscan = 14;
        else
            oscan = 16;
        CINIT(ucop, top * 13);
        for (line = 0; line < top; line++) {
            CWAIT(ucop, (line - 1) << lace, 112);
            for (creg = 4; creg < oscan; creg++) {
                CMove(ucop, (long *)(0xdff180 + (creg * 2)), copperlist[(line << (4 + lace)) + creg]);
                CBump(ucop);
            }
        }
    }
    else {
        CINIT(ucop, copperheight * 17);
        for (line = 0; line < copperheight; line++) {
            CWAIT(ucop, line - 1, 122);
            for (creg = 4; creg < 16; creg++) {
                CMove(ucop, (long *)(0xdff180 + (creg * 2)), copperlist[(line << 4) + creg]);
                CBump(ucop);
            }
        }
    }

    CEND(ucop);
    Forbid();
    ivp->UCopIns = ucop;
    Permit();
    RethinkDisplay();
    return (1);
}

/* Text describing the picture's display mode (Lores, Hires, Interlace, HAM, EHB...). */
void getviewmodes(modes)
char *modes;
{
    if (iffscreenname[0])
        strcpy(modes, iffscreenname);
    else {
        if (viewflags & SUPERHIRES) {
            strcpy(modes, "SUPERHIRES");
            if (bmhd.bmh_Width > 1280) strcat(modes, " OSCAN");
        }
        else if (viewflags & HIRES) {
            strcpy(modes, "HIRES");
            if (bmhd.bmh_Width > 640) strcat(modes, " OSCAN");
        }
        else {
            strcpy(modes, "LORES");
            if (bmhd.bmh_Width > 320) strcat(modes, " OSCAN");
        }
        if (viewflags & LACE) strcat(modes, " LACE");
    }
    if (copperlist) strcat(modes, " DHIRES");
#ifdef WITHPCHG
    else if (pchghead) {
        if (sham)
            strcat(modes, " SHAM");
        else
            strcat(modes, " PCHG");
    }
#endif
    else {
        if (viewflags & HAM)
            strcat(modes, " HAM");
        else if (viewflags & EXTRA_HALFBRITE)
            strcat(modes, " EHB");
    }
}

/* Draw a line of picture information at X,Y. */
void iffinfotxt(r, buf, x, y)
struct RastPort *r;
char *buf;
int x, y;
{
    int a, l;

    a = strlen(buf);
    l = (316 - x) / 8;
    Move(r, x, y);
    Text(r, buf, (a > l) ? l : a);
}

/*
 * Convert the IFF CMAP (8 bits per gun) into both palette formats: 4 bits per gun (LoadRGB4, OS 1.x/2.x) and 32
 * bits per gun (LoadRGB32, OS 3).
 */
void build_palettes(colourdata, coloursize, ctable4, ctable8)
unsigned char *colourdata;
int coloursize;
UWORD *ctable4;
ULONG *ctable8;
{
    int a, b;
    struct ColorRegister rgb;

    if (ctable8) {
        for (a = 0, b = 1; a < coloursize; a++, b++)
            ctable8[b] = ((colourdata[a] << 24) & 0xff000000) | ((colourdata[a] << 16) & 0x00ff0000) |
                         ((colourdata[a] << 8) & 0x0000ff00) | ((colourdata[a] & 0x000000ff));

        ctable8[0] = numcolours << 16;
        ctable8[(numcolours * 3) + 1] = 0;
    }

    if (ctable4) {
        for (a = 0; a < numcolours; a++) {
            rgb.red = *(colourdata++) >> 4;
            rgb.green = *(colourdata++) >> 4;
            rgb.blue = *(colourdata++) >> 4;
            ctable4[a] = (rgb.red << 8) + (rgb.green << 4) + rgb.blue;
        }
    }
}
