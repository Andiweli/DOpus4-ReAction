/*
 Directory Opus 4
 Original GPL release version 4.12
 Copyright 1993-2000 Jonathan Potter

 This program is free software you can redistribute it and/or
 modify it under the terms of the GNU General Public License
 as published by the Free Software Foundation either version 2
 of the License, or (at your option) any later version.

 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with this program if not, write to the Free Software
 Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

 All users of Directory Opus 4 (including versions distributed
 under the GPL) are entitled to upgrade to the latest version of
 Directory Opus version 5 at a reduced price. Please see
 http://www.gpsoft.com.au for more information.

 The release of Directory Opus 4 under the GPL in NO WAY affects
 the existing commercial status of Directory Opus 5.
*/

/*
 * dopuslib.c - how dopus.library becomes an Amiga shared library
 *
 * A shared library is an executable file (in LIBS:) that the OS loads once and shares between all programs that
 * open it. What OpenLibrary("dopus.library") does with this file:
 *
 * 1. LoadSeg() loads the file. exec then searches it for a RESIDENT structure ("romtag", below): a marker word
 * (RTC_MATCHWORD = 0x4AFC, the ILLEGAL instruction, so it can never be mistaken for normal code) followed by
 * the library's name, version and its init function. 2. exec calls the init function Lib_Init() (with no
 * automatic set-up, flags = 0). It builds the library base with MakeLibrary(): a block of memory whose NEGATIVE
 * side is the jump table made from functable[] (every entry becomes a "JMP address" 6 bytes long - function n
 * is at base - 6*(n+1)), and whose positive side is struct DOpusBase. AddLibrary() puts it into the system's
 * library list. 3. Every OpenLibrary() calls Lib_Open() (counts users), every CloseLibrary() Lib_Close(). When
 * memory is low exec calls Lib_Expunge(): if nobody has the library open it removes itself and returns its
 * segment list so it can be unloaded; otherwise it sets LIBF_DELEXP ("expunge when the last user closes").
 *
 * The first four jump table entries (Open, Close, Expunge, reserved) are the same for every library; DOpus's
 * own functions follow in a fixed order - a program compiled against version 22 calls "base - offset", so the
 * order may never change: new functions are only added at the end.
 *
 * All library functions take their arguments in registers (__asm("d0") etc.) and are __saveds: they run in the
 * CALLER's task, so they must set up their own a4 register to reach the library's global variables.
 */

#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/dos.h>
#include <proto/layers.h>
#include <proto/utility.h>
#include <proto/mathieeesingbas.h>

#include <exec/resident.h>
#include <exec/initializers.h>
#include <intuition/intuition.h>
#include <graphics/layers.h>
#include <utility/utility.h>

#include "dopuslib.h"

struct ExecBase *SysBase = NULL;
struct DOpusBase *DOpusBase = NULL;
struct IntuitionBase *IntuitionBase = NULL;
struct GfxBase *GfxBase = NULL;
struct DosLibrary *DOSBase = NULL;
struct UtilityBase *UtilityBase = NULL;
extern struct Library *MathIeeeSingBasBase; /* build copy: libnix's soft-float helpers read this name */


#ifdef LIBTRACE
/* debug aid: append {code, extra} to OUT:dopus_lib_init.log (opened/closed per call, safe from any process) */
/*
 * Debug helper (compiled only with -DLIBTRACE): appends a step code to OUT:dopus_lib_init.log. The library
 * cannot use the program's debug output, it runs inside other programs.
 */
static void libmark(ULONG code, ULONG extra)
{
    struct Library *dos = OpenLibrary("dos.library", 36);
    if (dos) {
        struct Library *DOSBase_save = dos;
        BPTR fh;
        {
            struct Library *DOSBase = DOSBase_save;
            fh = Open("OUT:dopus_lib_init.log", MODE_READWRITE);
            if (fh) {
                ULONG r[2];
                r[0] = code;
                r[1] = extra;
                Seek(fh, 0, OFFSET_END);
                Write(fh, r, 8);
                Close(fh);
            }
        }
        CloseLibrary(dos);
    }
}
#define MARK(c, e) libmark(c, e)
#else
#define MARK(c, e)
#endif

__saveds struct DOpusBase *Lib_Init(register BPTR seglist __asm("a0"),
                                    register struct ExecBase *sysbase __asm("a6"),
                                    register struct DOpusBase *dopusbase __asm("d0"));
struct DOpusBase *Lib_Open(struct DOpusBase *libbase __asm("a6"));
BPTR Lib_Close(struct DOpusBase *libbase __asm("a6"));
__saveds BPTR Lib_Expunge(struct DOpusBase *libbase __asm("a6"));
int Lib_Ext(void);

extern __chip USHORT pdb_cycletop[];
extern __chip USHORT pdb_cyclebot[];
extern __chip USHORT pdb_check[];

extern const char dopusname[];
extern const char idstring[];
extern const struct DefaultString default_strings[];

#define DOPUSNAME "dopus.library"
#define VERSION   22
#define REVISION  24

/* The reserved fourth jump table entry: must exist and return 0. */
int Lib_Ext(void)
{
    return 0;
}
/* build copy: nothing references 'romtag' by name, so a modern GCC discards it and the library cannot be loaded. */
/* The romtag exec looks for (step 1 in the file header). rt_Init = Lib_Init, flags 0 = call it directly. */
__attribute__((used)) static const struct Resident romtag = {
    RTC_MATCHWORD, &romtag, (APTR)(&romtag + 1) /*endcode*/, 0, VERSION, NT_LIBRARY, 0, dopusname, idstring, Lib_Init
};

const char dopusname[] = DOPUSNAME;
const char idstring[] = "$VER: " DOPUSNAME " 22.24 (" __DATE__ ") made under GPL license by Jacek Rzeuski\r\n";

/* The jump table, in LVO order (see the file header): this order IS the library's interface. */
static const APTR functable[] = { Lib_Open,
                                  Lib_Close,
                                  Lib_Expunge,
                                  Lib_Ext,
                                  DoFileRequest,
                                  Do3DBox,
                                  Do3DStringBox,
                                  Do3DCycleBox,
                                  DoDoArrow,
                                  LSprintf,
                                  DoCreateExtIO,
                                  DoCreatePort,
                                  DoDeleteExtIO,
                                  DoDeletePort,
                                  LToUpper,
                                  LToLower,
                                  LStrCat,
                                  LStrnCat,
                                  LStrCpy,
                                  LStrnCpy,
                                  LStrCmp,
                                  LStrnCmp,
                                  LStrCmpI,
                                  LStrnCmpI,
                                  DoStrCombine,
                                  DoStrConcat,
                                  LParsePattern,
                                  LMatchPattern,
                                  LParsePatternI,
                                  LMatchPatternI,
                                  BtoCStr,
                                  DoAssign,
                                  DoBaseName,
                                  DoCompareLock,
                                  DoPathName,
                                  DoSendPacket,
                                  DoTackOn,
                                  DoStampToStr,
                                  DoStrToStamp,
                                  DoAddListView,
                                  DoListViewIDCMP,
                                  DoRefreshListView,
                                  DoRemoveListView,
                                  DrawCheckMark,
                                  DoFixSliderBody,
                                  DoFixSliderPot,
                                  DoGetSliderPos,
                                  DoAllocRemember,
                                  DoFreeRemember,
                                  DoSetBusyPointer,
                                  GetWBScreen,
                                  DoSearchPathList,
                                  DoCheckExist,
                                  DoCompareDate,
                                  Seed,
                                  Random,
                                  StrToUpper,
                                  StrToLower,
                                  DoRawkeyToStr,
                                  DoDoRMBGadget,
                                  DoAddGadgets,
                                  ActivateStrGad,
                                  RefreshStrGad,
                                  DoCheckNumGad,
                                  DoCheckHexGad,
                                  DoAtoh,
                                  HiliteGad,
                                  DoDoSimpleRequest,
                                  DoReadConfig,
                                  DoSaveConfig,
                                  DoDefaultConfig,
                                  DoGetDevices,
                                  DoAssignGadget,
                                  DoAssignMenu,
                                  DoFindSystemFile,
                                  DoDo3DFrame,
                                  DoFreeConfig,
                                  DoDoCycleGadget,
                                  DoUScoreText,
                                  DisableGadget,
                                  EnableGadget,
                                  GhostGadget,
                                  DoDrawRadioButton,
                                  DoGetButtonImage,
                                  DoShowSlider,
                                  DoCheckConfig,
                                  DoGetCheckImage,
                                  R_OpenRequester,
                                  R_CloseRequester,
                                  R_AddRequesterObject,
                                  R_RefreshRequesterObject,
                                  R_ObjectText,
                                  DoDoGlassImage,
                                  DoDecode_RLE,
                                  DoReadStringFile,
                                  DoFreeStringFile,
                                  DoFreeRemEntry,
                                  DoAddGadgetBorders,
                                  DoCreateGadgetBorders,
                                  DoSelectGadget,
                                  DoFSSetMenuStrip,
                                  (APTR)-1L };

struct StringData stringdata = { default_strings, STR_STRING_COUNT, NULL, NULL, 0, STRING_VERSION, NULL, NULL };

/* Close the libraries dopus.library opened itself (on failure in Lib_Init or when it is expunged). */
__regargs void cleanup(struct DOpusBase *DOpusBase)
{
    DoFreeStringFile(&stringdata);
    CloseLibrary((struct Library *)DOpusBase->DOSBase);
    CloseLibrary((struct Library *)DOpusBase->IntuitionBase);
    CloseLibrary((struct Library *)DOpusBase->GfxBase);
    CloseLibrary((struct Library *)DOpusBase->LayersBase);
    CloseLibrary((struct Library *)UtilityBase);
    CloseLibrary(MathIeeeSingBasBase);
}

/*
 * Initialise the library (step 2 in the file header). Opens the system libraries it needs (OS 3.0 = version 39)
 * and its string catalog. Returns the base, or NULL (then OpenLibrary() fails).
 */
__saveds struct DOpusBase *Lib_Init(register BPTR seglist __asm("a0"),
                                    register struct ExecBase *sysbase __asm("a6"),
                                    register struct DOpusBase *dopusbase __asm("d0"))
{
    SysBase = sysbase;
    MARK(0x10, (ULONG)dopusbase);
    if (dopusbase == NULL) {
        if (DOpusBase = (struct DOpusBase *)MakeLibrary(functable, NULL, NULL, sizeof(struct DOpusBase), NULL)) {
            DOpusBase->LibNode.lib_Node.ln_Type = NT_LIBRARY;
            DOpusBase->LibNode.lib_Node.ln_Name = dopusname;
            DOpusBase->LibNode.lib_Flags = LIBF_CHANGED | LIBF_SUMUSED;
            DOpusBase->LibNode.lib_Version = VERSION;
            DOpusBase->LibNode.lib_Revision = REVISION;
            DOpusBase->LibNode.lib_IdString = idstring;

            AddLibrary((struct Library *)DOpusBase);
            MARK(0x11, (ULONG)DOpusBase);
        }
    }
    else
        DOpusBase = dopusbase;

    if (DOpusBase) {
        DOpusBase->SegList = seglist;

        DOpusBase->ExecBase = SysBase;
        DOSBase = DOpusBase->DOSBase = (struct DosLibrary *)OpenLibrary(DOSNAME, 39);
        IntuitionBase = DOpusBase->IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 39);
        GfxBase = DOpusBase->GfxBase = (struct GfxBase *)OpenLibrary(GRAPHICSNAME, 39);
        /*LayersBase = */ DOpusBase->LayersBase = (struct LayersBase *)OpenLibrary("layers.library", 39);
        UtilityBase = (struct UtilityBase *)OpenLibrary(UTILITYNAME, 39);
        MathIeeeSingBasBase = OpenLibrary("mathieeesingbas.library", 0);
        MARK(0x12, ((DOSBase != 0) << 0) | ((IntuitionBase != 0) << 1) | ((GfxBase != 0) << 2) |
                       ((DOpusBase->LayersBase != 0) << 3) | ((UtilityBase != 0) << 4) |
                       ((MathIeeeSingBasBase != 0) << 5));

        DOpusBase->pdb_cycletop = pdb_cycletop;
        DOpusBase->pdb_cyclebot = pdb_cyclebot;
        DOpusBase->pdb_check = pdb_check;
        DOpusBase->pdb_Flags = 0;
        MARK(0x13, 0);
        if (DoReadStringFile(&stringdata, "dopus4_lib.catalog")) {
            MARK(0x14, 0);
            string_table = stringdata.string_table;
            initstrings();
        }
        else {
            MARK(0x1F, 0);
            cleanup(DOpusBase);
            DOpusBase = NULL;
        }
    }
    MARK(0x15, (ULONG)DOpusBase);
    return DOpusBase;
}

/* OpenLibrary() came here: one more user. Clearing LIBF_DELEXP cancels a pending expunge. */
/*__saveds*/ struct DOpusBase *Lib_Open(struct DOpusBase *libbase __asm("a6"))
{
    libbase->LibNode.lib_OpenCnt++;
    libbase->Flags &= ~LIBF_DELEXP;
    return libbase;
}

/*
 * CloseLibrary() came here: one user less; if an expunge was requested and nobody uses the library, do it now.
 */
/*__saveds*/ BPTR Lib_Close(struct DOpusBase *libbase __asm("a6"))
{
    libbase->LibNode.lib_OpenCnt--;
    if ((!(libbase->LibNode.lib_OpenCnt)) && (libbase->Flags & LIBF_DELEXP)) return Lib_Expunge(libbase);
    return NULL;
}

/*
 * Remove the library from memory if no one uses it (step 3 in the file header). Returns the segment list for
 * UnLoadSeg(), or NULL if it has to stay.
 */
__saveds BPTR Lib_Expunge(struct DOpusBase *libbase __asm("a6"))
{
    if (libbase->LibNode.lib_OpenCnt) {
        libbase->Flags |= LIBF_DELEXP;
        return NULL;
    }
    else {
        BPTR seglist = libbase->SegList;

        Remove((struct Node *)libbase);

        cleanup(libbase);

        FreeMem((APTR)((ULONG)libbase - libbase->LibNode.lib_NegSize),
                libbase->LibNode.lib_NegSize + libbase->LibNode.lib_PosSize);
        return seglist;
    }
}

/*
;DoObjectText:
;    movem.l a2-a6/d2-d7,-(sp)
;    move.l d4,-(sp)
;    move.l a1,-(sp)
;    move.l d3,-(sp)
;    move.l d2,-(sp)
;    move.l d1,-(sp)
;    move.l d0,-(sp)
;    move.l a0,-(sp)
;    jsr _R_ObjectText
;    add.l #28,sp
;    movem.l (sp)+,a2-a6/d2-d7
;    rts

;FixSliderBody:
;    movem.l a2-a6/d2-d7,-(sp)
;    move.l d2,-(sp)
;    move.l d1,-(sp)
;    move.l d0,-(sp)
;    move.l a1,-(sp)
;    move.l a0,-(sp)
;    jsr _DoFixSliderBody
;    add.l #20,sp
;    movem.l (sp)+,a2-a6/d2-d7
;    rts

;FixSliderPot:
;    movem.l a2-a6/d2-d7,-(sp)
;    move.l d3,-(sp)
;    move.l d2,-(sp)
;    move.l d1,-(sp)
;    move.l d0,-(sp)
;    move.l a1,-(sp)
;    move.l a0,-(sp)
;    jsr _DoFixSliderPot
;    add.l #24,sp
;    movem.l (sp)+,a2-a6/d2-d7
;    rts

;GetSliderPos:
;    movem.l a2-a6/d2-d7,-(sp)
;    move.l d1,-(sp)
;    move.l d0,-(sp)
;    move.l a0,-(sp)
;    jsr _DoGetSliderPos
;    add.l #12,sp
;    movem.l (sp)+,a2-a6/d2-d7
;    rts

    END
*/
