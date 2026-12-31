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
 * main.c - start-up and screen/window set-up of Directory Opus
 *
 * What happens when you start DirectoryOpus:
 *
 * - main() checks the OS version and the stack, opens dopus.library (DOpus's own shared library, see
 *   src/Library) and then the system libraries (see AMIGA-PRIMER section 2).
 * - It reads the arguments. A program started from a Shell gets argc/argv as usual; a program started
 *   from Workbench gets argc == 0 and argv is really a pointer to a "struct WBStartup" message that lists the
 *   icons the user clicked. Options then come from the icon's "tool types" (KEY=value lines stored in the .info file).
 * - It reads the configuration file (DirectoryOpus.CFG), creates the message ports it needs (ARexx, AppWindow,
 *   file-change notification...) and starts helper tasks (the hotkey task, the "arbiter" process).
 * - SetUp() calculates the whole window layout from the configured fonts and sizes, opens the screen and/or the
 *   window and draws everything.
 * - Finally doidcmp() (doidcmp.c) runs the event loop until the user quits. quit() (main20.c) undoes everything.
 *
 * Amiga concepts used here: OpenLibrary/CloseLibrary, the Process structure (pr_WindowPtr, pr_CIS/pr_COS),
 * public screens (LockPubScreen), OpenScreen/OpenWindow with "New..." structures, fonts
 * (OpenFont/OpenDiskFont), display database (FindDisplayInfo), palettes (LoadRGB32), and Bobs (blitter objects)
 * for dragging files.
 */

#include "dopus.h"
#include <setjmp.h>
#include <proto/screennotify.h>
#include <proto/sysinfo.h>
#include <proto/locale.h>
#include <proto/multiuser.h>
#define _NO_PPCINLINE

#ifdef DEBUG
extern USHORT __chip uniconifydata[2][20];
extern USHORT __chip appicon_data[];
#endif

static BOOL staybehindWB;

extern BOOL useAHI;

static struct EasyStruct alert_es = { sizeof(struct EasyStruct), 0, "Directory Opus alert", 0, "Abort" };

/*
 * SAS/C hooks: the C library would check for Ctrl-C itself and stop the program. DOpus handles Ctrl-C (or
 * rather ignores it) on its own, so both functions are replaced by empty ones.
 */
int CXBRK(void)
{
    return (0);
} /* Disable Lattice CTRL/C handling */
void chkabort(void)
{
    return;
}

extern char dopuslib_report[400];
extern char *version;

/* ---- startup helpers, split out of main() for readability (behaviour unchanged) ----
   The check/open helpers return 0 = OK, 5 = fatal (an alert has already been shown). */

/* Kickstart 3.0+ is required; sets system_version2. */
/*
 * SysBase->LibNode.lib_Version is the version of exec.library = the Kickstart version (39 = OS 3.0, 40 = OS
 * 3.1). DisplayAlert() shows the red/yellow "alert box" at the top of the screen: it works even when no window
 * can be opened.
 */
static int startup_check_os(void)
{
#ifndef __MORPHOS__
    /* Verify useable OS version */
    if (SysBase->LibNode.lib_Version >= 40)
        system_version2 = OSVER_40;
    else if (SysBase->LibNode.lib_Version == 39)
        system_version2 = OSVER_39;
    else {
        IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 0);
        DisplayAlert(RECOVERY_ALERT, "\0\0\xf              You need Kickstart 3.0 or above to run Directory Opus!\0",
                     26);
        CloseLibrary((struct Library *)IntuitionBase);

        return 5;
    }
#endif
    return 0;
}

/* At least 16 KB of stack is required (the detach code in support/mydetach.c provides it). */
/*
 * Every Amiga program runs with a fixed-size stack chosen by whoever started it (Shell "Stack" command, icon
 * setting). It never grows: when it is too small, local variables overwrite other memory and the machine
 * crashes later at some unrelated place. That is why the size is checked before anything else runs.
 */
static int startup_check_stack(void)
{
    /* 4.21: the stack really in use (after main()'s own stack switch; pr_StackSize is the icon's value) */
    if ((ULONG)main_proc->pr_Task.tc_SPUpper - (ULONG)main_proc->pr_Task.tc_SPLower < 16384) {
        IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 36);
        alert_es.es_TextFormat = "You need at least 16384 bytes of stack to run Directory Opus!";
        EasyRequestArgs(NULL, &alert_es, NULL, NULL);
        CloseLibrary((struct Library *)IntuitionBase);

        return 5;
    }

    return 0;
}

/* Find and open dopus.library: candidates are tried in order, a too-old revision is closed and skipped. */
static int startup_open_dopuslib(void)
{
    /* Attempt to open the DOPUS.LIBRARY. Look first in default search path, and
       then look for it on the distribution disk. If we can't find it display an
       appropriate alert and exit */

    /* build copy: the original chain ended with an unconditional "DOpusBase = NULL;" (debug leftover in the SVN
       snapshot) so the library was never accepted. Also: look NEXT TO THE PROGRAM first, so a stale dopus.library
       in LIBS: (or already in memory) cannot shadow the one we ship; a candidate whose revision is too old is
       closed and the next one is tried. */
    {
        /*
         * "PROGDIR:" is an assign that always means "the directory this program was started from". Plain
         * "dopus.library" means: already in memory, or in LIBS:. OpenLibrary() fails if the library's VERSION
         * is lower than asked for; the REVISION (the number after the dot) has to be checked by hand, which the
         * loop does.
         */
        static const char *const dopuslib_paths[] = { "PROGDIR:libs/dopus.library", "PROGDIR:dopus.library",
                                                      "dopus.library", "DOpus:libs/dopus.library", NULL };
        int dl;

        DOpusBase = NULL;
        dopuslib_report[0] = 0;
        for (dl = 0; dopuslib_paths[dl]; dl++) {
            struct DOpusBase *cand = (struct DOpusBase *)OpenLibrary((char *)dopuslib_paths[dl], DOPUSLIB_VERSION);
            if (cand) {
                sprintf(dopuslib_report + strlen(dopuslib_report), "\n%s: v%ld.%ld", dopuslib_paths[dl],
                        (long)cand->LibNode.lib_Version, (long)cand->LibNode.lib_Revision);
                if (cand->LibNode.lib_Revision >= DOPUSLIB_REVISION) {
                    DOpusBase = cand;
                    break;
                }
                CloseLibrary((struct Library *)cand);
            }
            else
                sprintf(dopuslib_report + strlen(dopuslib_report), "\n%s: not found / too old", dopuslib_paths[dl]);
        }
    }
    if (!DOpusBase || (DOpusBase->LibNode.lib_Revision < DOPUSLIB_REVISION)) {
        IntuitionBase = (struct IntuitionBase *)OpenLibrary("intuition.library", 36);

        alert_es.es_TextFormat = "You need dopus.library v%ld.%ld or later to use Directory Opus!\n(%s)\nTried:%s";
        EasyRequest(NULL, &alert_es, NULL, DOPUSLIB_VERSION, DOPUSLIB_REVISION, version + 6, dopuslib_report);
        CloseLibrary((struct Library *)DOpusBase);
        CloseLibrary((struct Library *)IntuitionBase);

        return 5;
    }

    return 0;
}

/* Open the system and optional third-party libraries (everything except dopus.library is optional at run time). */
static void startup_open_libraries(void)
{
    /*
     * pr_WindowPtr decides where DOS shows its "Please insert volume..." requesters. -1 = never show them (a
     * missing optional library is not worth a requester); the old value is restored at the end.
     */
    windowptr_save = main_proc->pr_WindowPtr;
    main_proc->pr_WindowPtr = (APTR)-1;

    /* Initialise and open the other libraries that we need or want */

    /*
     * dopus.library has already opened graphics, intuition and layers; their bases are simply borrowed from it.
     */
    GfxBase = DOpusBase->GfxBase;
    IntuitionBase = DOpusBase->IntuitionBase;
    LayersBase = DOpusBase->LayersBase;
#ifdef __SASC
    DOSBase = (struct DosLibrary *)OpenLibrary("dos.library", 39);
#endif
    DiskfontBase = OpenLibrary("diskfont.library", 0);
    IconBase = OpenLibrary("icon.library", 0);
    WorkbenchBase = OpenLibrary("workbench.library", 37);
    CxBase = OpenLibrary("commodities.library", 37);
    RexxSysBase = (struct RxsLib *)OpenLibrary("rexxsyslib.library", 0);
    UtilityBase = (struct UtilityBase *)OpenLibrary("utility.library", 37);
    CyberGfxBase = OpenLibrary("cybergraphics.library", 40);
    PopupMenuBase = (struct PopupMenuBase *)OpenLibrary("popupmenu.library", 9);

    /*
     * FindName() walks the list of libraries that are already loaded. That list belongs to the system and may
     * change at any time when another task opens or expunges a library, so task switching is stopped (Forbid)
     * while we look at it. accounts.library / multiuser.library are only opened if the multi-user system is
     * really running: they would otherwise be loaded from disk for nothing.
     */
    Forbid();
    if (FindName(&SysBase->LibList, "services.library")) {
        if ((AccountsBase = OpenLibrary("accounts.library", 0))) {
            user_info = AllocUserInfo();
            group_info = AllocGroupInfo();
        }
    }
    if (FindName(&SysBase->LibList, "multiuser.library")) {
        if ((muBase = (struct muBase *)OpenLibrary("multiuser.library", 39))) {
            mu_userinfo = muAllocUserInfo();
            mu_groupinfo = muAllocGroupInfo();
        }
    }
    Permit();

    MUSICBase = (struct MusicBase *)open_dopus_library("inovamusic.library", 0);
    ScreenNotifyBase = OpenLibrary("screennotify.library", 0);
    LocaleBase = OpenLibrary("locale.library", 38);
    DataTypesBase = OpenLibrary("datatypes.library", 39);
    AmigaGuideBase = OpenLibrary("amigaguide.library", 39);
    GadToolsBase = OpenLibrary("gadtools.library", 39);

    /* Restore window pointer now that we've got our libraries */

    main_proc->pr_WindowPtr = windowptr_save;
}

/*
 * 4.21: own stack when started with too little. A Shell start gets __stack (data.c) from the detach code, but a
 * Workbench start runs on the icon's stack size: 4096 when there is no icon or it says nothing, and DOpus refused
 * to start. Now main() allocates __stack bytes, switches to them with exec's StackSwap() and runs the real
 * program (dopus_main) there. Everything used between the two StackSwap() calls is static: the locals of main()
 * live on the old stack. quit() ends with exit(), which would leave the task on the old stack with the new
 * stack's bounds; while switched it longjmp()s back here instead, so the switch back and the free always happen.
 */
static int dopus_main(int argc, char *argv[]);

extern unsigned long __stack; /* data.c */
static struct StackSwapStruct stk_swap;
static APTR stk_mem;
static int stk_argc, stk_rc;
static char **stk_argv;
jmp_buf stk_quit;
int stk_swapped;

int main(int argc, char *argv[])
{
    struct Task *me = FindTask(NULL);

    if ((ULONG)me->tc_SPUpper - (ULONG)me->tc_SPLower >= __stack || !(stk_mem = AllocVec(__stack, MEMF_ANY)))
        return dopus_main(argc, argv);
    stk_swap.stk_Lower = stk_mem;
    stk_swap.stk_Upper = (ULONG)stk_mem + __stack;
    stk_swap.stk_Pointer = (APTR)stk_swap.stk_Upper;
    stk_argc = argc;
    stk_argv = argv;
    StackSwap(&stk_swap);
    stk_swapped = 1;
    if (!setjmp(stk_quit)) stk_rc = dopus_main(stk_argc, stk_argv);
    stk_swapped = 0;
    StackSwap(&stk_swap);
    FreeVec(stk_mem);
    return stk_rc;
}

/*
 * The program's entry point: see the overview at the top of this file. The order matters: dopus.library first
 * (everything else uses it), configuration before the window (the layout depends on it), event loop last.
 */
static int __attribute__((noinline)) dopus_main(int argc, char *argv[])
{
    int a, in, iconstart, sup, ck, nsee;
    struct WBStartup *WBmsg;
    struct WBArg *p;
    const char **toolarray;
    char *s, *startdir = NULL, buf[32];
    /* Startup checks; each shows its own alert on failure */
    if (startup_check_os()) return 5;
    main_proc = (struct Process *)FindTask(NULL); /* our Process; used by the stack check and for pr_WindowPtr */
    if (startup_check_stack()) return 5;
    if (startup_open_dopuslib()) return 5;

    /* Libraries (also hides error requesters while they open) */
    startup_open_libraries();

    /* Initialise various data */

    if ((str_last_rexx_result = AllocVec(256, MEMF_ANY)))
        str_last_rexx_result[0] = 0;
    else
        quit();
    scrdata_is_pal = getpal();

    iconstart = in = 0;
    strcpy(str_config_basename, "DirectoryOpus");
    ck = 1;

    /*
     * argc > 0: started from a Shell, options are "-x" switches. argc == 0: started from Workbench (see file
     * header).
     */
    if (argc /*>=1*/) {
        if (IconBase) user_appicon = GetDiskObject(argv[0]);

        for (a = 1; a < argc; a++) {
            if (argv[a][0] == '-') {
                switch (argv[a][1]) {
                    case 'i': iconstart = 1; break;
                    case 'b': iconstart = 2; break;
                    case 'c':
                        LStrnCpy(str_config_basename, &argv[a][2], 256);
                        config_explicit = 1;
                        break;
                    case 'g': ck = 0; break;
#ifdef _USE_SMALL_Q
                    case 'q': status_flags |= STATUS_IANSCRAP; break;
#endif
#ifdef _USE_CAPITAL_Q
                    case 'Q': status_flags |= STATUS_IANSCRAP2; break;
#endif
                    case 'x': xfdMasterBase = (struct xfdMasterBase *)OpenLibrary("xfdmaster.library", 38); break;
                    case 'X': xadMasterBase = (struct xadMasterBase *)OpenLibrary("xadmaster.library", 4); break;
                    case 'B': staybehindWB = TRUE;
                }
            }
            else
                startdir = argv[a];
        }
    }
    else if (/*argc==0 && */ IconBase) {
        /*
         * Workbench start: argv is really the WBStartup message. sm_ArgList[0] is the program's own icon,
         * entries 1.. are icons that were shift-clicked together with it (used here as the start directory).
         */
        WBmsg = (struct WBStartup *)argv;
        p = WBmsg->sm_ArgList;
        if ((user_appicon = /*dobj=*/GetDiskObject(p->wa_Name))) {
            toolarray = (const char **)user_appicon /*dobj*/->do_ToolTypes;
            if ((s = (char *)FindToolType(toolarray, "ICONSTART"))) iconstart = atoi(s);
            if ((s = (char *)FindToolType(toolarray, "BUTTONSTART"))) iconstart = atoi(s) ? 2 : iconstart;
            if ((s = (char *)FindToolType(toolarray, "CONFIGFILE"))) {
                LStrnCpy(str_config_basename, s, 256);
                config_explicit = 1;
            }
            if ((s = (char *)FindToolType(toolarray, "CHECK"))) ck = atoi(s);
            if (FindToolType(toolarray, "USEAHI")) useAHI = TRUE;
            if (FindToolType(toolarray, "FORCEOPENXFD"))
                xfdMasterBase = (struct xfdMasterBase *)OpenLibrary("xfdmaster.library", 38);
            if (FindToolType(toolarray, "FORCEOPENXAD"))
                xadMasterBase = (struct xadMasterBase *)OpenLibrary("xadmaster.library", 4);
            if (FindToolType(toolarray, "BEHINDWB")) staybehindWB = TRUE;
            if (FindToolType(toolarray, "USESYSINFO")) {
                D(bug("Opening sysinfo.library v2..."));
                if ((SysInfoBase = OpenLibrary(SYSINFONAME, 2L))) {
                    D(bug("success\n"));
                    if ((sysinfo = InitSysInfo())) {
                        D(bug("InitSysInfo() successful\n"));
                        if (!(sysinfo->cpu_usage_implemented & CPU_USAGEF_LASTSEC_IMPLEMENTED)) {
                            D(bug("CPU_USAGEF_LASTSEC not implemented! Falling back to standard CPU meter\n"));
                            FreeSysInfo(sysinfo);
                            sysinfo = NULL;
                            CloseLibrary(SysInfoBase);
                        }
                    }
                    CloseLibrary(SysInfoBase);
                }
                else
                    D(bug("FAILED!\n"));
            }
        }
        if (WBmsg->sm_NumArgs > 1)
            for (a = 1; a < WBmsg->sm_NumArgs; a++) {
                p = &(WBmsg->sm_ArgList[a]);
                NameFromLock(p->wa_Lock, buf, 32);
                startdir = buf;
            }
    }
    /* 4.22: an icon of its own for the iconified program: Iconified.info next to DirectoryOpus */
    if (IconBase) {
        struct DiskObject *own;

        if ((own = GetDiskObject("PROGDIR:Iconified"))) {
            if (user_appicon) FreeDiskObject(user_appicon);
            user_appicon = own;
        }
    }
    if (user_appicon) {
        user_appicon->do_CurrentX = NO_ICON_POSITION;
        user_appicon->do_CurrentY = NO_ICON_POSITION;
    }

    old_pr_cis = main_proc->pr_CIS;
    old_pr_cos = main_proc->pr_COS;
    old_pr_consoletask = main_proc->pr_ConsoleTask;

    /*
     * Programs started from Workbench have no console. Anything DOpus (or a program it starts) prints would go
     * nowhere or even crash, so standard input/output (pr_CIS/pr_COS) are pointed at NIL:, the Amiga's "null
     * device".
     */
    nil_file_handle = Open("NIL:", MODE_NEWFILE);
    main_proc->pr_CIS = nil_file_handle;
    main_proc->pr_COS = nil_file_handle;
    main_proc->pr_ConsoleTask = (APTR)((struct FileHandle *)BADDR(nil_file_handle))->fh_Type;

    if ((s = strstri(BaseName(str_config_basename), ".CFG"))) *s = 0;

    allocstrings();

    nullpalette = (UWORD *)astring(sizeof(UWORD) * 256);

    scrdata_norm_width = GfxBase->NormalDisplayColumns;
    scrdata_norm_height = GfxBase->NormalDisplayRows;

    //  main_proc->pr_WindowPtr = (APTR)-1; //HUX done at top already

    FindSystemFile("DOpusRT", str_dopusrt_path, 256, SYSFILE_COMMAND);

    config = (struct Config *)astring(sizeof(struct Config));

    /* Initialized in data.c */
    read_configuration(0);

    if (startdir) LStrnCpy(config->autodirs[0], startdir, 69);

    initlistermenu();

    /*
     * Message ports for the different kinds of messages DOpus receives (AMIGA-PRIMER section 3). The ARexx port
     * is public and gets a unique name: DOPUS.1 for the first copy of the program, DOPUS.2 for a second one,
     * and so on.
     */
    if (!(install_arbiter()) || !(count_port = LCreatePort(NULL, 0)) || !(general_port = LCreatePort(NULL, 0)) ||
        !(snm_port = LCreatePort(NULL, 0)) ||
        !(arexx_port = CreateUniquePort("DOPUS", str_arexx_portname, &system_dopus_runcount)))
        quit();

    strcpy(str_title, "DOpus4");
    if (system_dopus_runcount) lsprintf(str_title + 6, " (%ld)", (long)system_dopus_runcount + 1);

    rexx_signalbit = 1 << arexx_port->mp_SigBit;

    if (WorkbenchBase) {
        if (!(appmsg_port = LCreatePort(0, 0))) quit();
    }
    for (a = 0; a < 2; a++) {
        if ((dos_notify_req[a] = LAllocRemember(&general_key, sizeof(struct NotifyRequest), MEMF_ANY | MEMF_CLEAR)))
            dos_notify_req[a]->nr_Name = dos_notify_names[a];
    }
    /* Without commodities.library the hotkey is caught through the input.device directly (old method). */
    if (!CxBase) {
        if (!(input_req = (struct IOStdReq *)LCreateExtIO(general_port, sizeof(struct IOStdReq)))) quit();
        if ((OpenDevice("input.device", 0, (struct IORequest *)input_req, 0)) != 0) {
            LDeleteExtIO((struct IORequest *)input_req);
            input_req = NULL;
            quit();
        }
    }
    ramdisk_lock = Lock("RAM:", ACCESS_READ);

    strcpy(str_select_pattern[0], "*");
    strcpy(str_select_pattern[3], "*");
    {
        struct DOpusDateTime dt;

        DateStamp(&dt.dat_Stamp);
        initdatetime(&dt, str_select_pattern[1], NULL, 1);
    }

    init_menus();

    /*
     * "dopus_hotkeez" is the name of the hotkey task of a DOpus that is already running: so this is a second
     * start. "Bring to front" simulates the hotkey press (AddIEvents) so that the running copy pops up, then
     * this copy quits.
     */
    if (ck && (FindTask("dopus_hotkeez"))) {
        status_iconified = 1;
        switch (simplerequest(globstring[STR_DOPUS_ALREADY_RUNNING], globstring[STR_RUN], str_cancelstring,
                              globstring[STR_BRING_TO_FRONT], NULL)) // HUX
        {
            case 2: {
                if (CxBase) {
                    struct InputEvent ie;

                    memset(&ie, 0, sizeof(ie));
                    ie.ie_NextEvent = NULL;
                    ie.ie_Class = IECLASS_RAWKEY;
                    ie.ie_Code = config->hotkeycode;
                    ie.ie_Qualifier = config->hotkeyqual;
                    AddIEvents(&ie);
                }
            }
            case 0: quit(); break;
            default: status_iconified = 0;
        }
    }
    hotkey_task = NULL;

    /* 4.22: only now, not before the question above: while a requester is open nobody reads snm_port */
    if (ScreenNotifyBase) snm_handle = AddWorkbenchClient(snm_port, 0);

    data_colorclock = (scrdata_is_pal ? 3546895 : 3579545);

    setup_externals();

    setupchangestate();

    do_remember_config(remember_data);

    /*
     * Directory entries are allocated from a memory pool: many small blocks taken from 16 KB "puddles", all
     * freed at once.
     */
    if (!(dir_memory_pool = LibCreatePool(MEMF_ANY | MEMF_CLEAR, 16384, 1024))) quit();

    allocdirbuffers(config->bufcount);

    for (a = 0; a < 2; a++) horiz_propimage[a].Width = 65;

    hotkey_task =
        /*
         * The hotkey task (tasks.c) watches the keyboard for the global hotkey even while DOpus is iconified.
         * It runs at a priority one higher than the main program so that it reacts at once. 4096 = its stack
         * size in bytes.
         */
        (struct Task *)CreateTask("dopus_hotkeez", config->priority + 1, hotkeytaskcode, 4096); // JRZ: was 2048

    if (iconstart) SetUp(-1);

    sup = nsee = 0;
    if (config->autodirs[0][0] || config->autodirs[1][0]) {
        if (!iconstart) {
            sup = 1;
            SetUp(1);
            busy();
        }
        nsee = 1;
        for (a = 0; a < 2; a++) {
            if (config->autodirs[a][0]) {
                strcpy(str_pathbuffer[a], config->autodirs[a]);
                checkdir(str_pathbuffer[a], (sup) ? &path_strgadget[a] : NULL);
                strcpy(dopus_curwin[a]->directory, str_pathbuffer[a]);
                getdir(dopus_curwin[a], a, 0);
            }
        }
    }
    if (iconstart) {
        status_configuring = 0;
        iconify(sup + 1, iconstart - 1, 0);
    }
    else if (!sup)
        SetUp(1);
    if (nsee) {
        for (a = 0; a < 2; a++) {
            seename(a);
            checkdir(str_pathbuffer[a], &path_strgadget[a]);
            fixhorizprop(a);
        }
    }
    if (!iconstart) unbusy();

    /* The event loop. It only returns through quit(), which ends the program. */
    doidcmp();
    return 0;
}

/*
 * Calculate the whole layout and open the screen and main window.
 *
 * TIT says what to do afterwards: -1 = only calculate (start iconified), 1 = open and greet with "Welcome", 2 =
 * "Welcome back" (after un-iconifying), 0 = re-layout an open window (e.g. after a font change).
 *
 * The layout is computed from the bottom up: clock bar height, status bar, disk name bars, path string gadgets,
 * sliders, button rows... What is left in the middle is the lister area. If the configured fonts make it too
 * small, the number of button rows is reduced, then smaller fonts are tried (the "tryfonts" loop), and as a
 * last resort the program falls back to a 640x200/256 screen with topaz 8.
 */
int SetUp(tit)
int tit;
{
    int y, a, b, c, count = 0, lim = 48, num, other_offset;
    struct Screen scrbuf, *pubscr = NULL;
    struct DimensionInfo dims;
    DisplayInfoHandle *handle;
    struct dopusgadgetbanks *bank;
    struct RastPort testrastport;

    removewindowgadgets(Window);

    SetTaskPri((struct Task *)main_proc, config->priority);
    if (hotkey_task) SetTaskPri(hotkey_task, config->priority + 1);
    status_configuring = -1;
    status_iconified = 0;

    main_scr.ViewModes = HIRES;
    config->screenmode = checkscreenmode(config->screenmode);

    main_win.Flags = WFLG_NW_EXTENDED | WFLG_NEWLOOKMENUS;
    mainwindow_tags[0].ti_Tag = TAG_SKIP;
#ifdef _USE_CAPITAL_Q
    if (status_flags & STATUS_IANSCRAP2) {
        mainwindow_tags[2].ti_Tag = TAG_SKIP;
    }
#endif
    /*
     * A "public screen" is a screen other programs may open windows on (Workbench is one). LockPubScreen()
     * makes sure it cannot close while we use it; every Lock needs an UnlockPubScreen() - see the end of this
     * function.
     */
    if (config->screenmode == MODE_PUBLICSCREEN && /*system_version2 &&*/
        (pubscr = LockPubScreen(config->pubscreen_name))) {
        CopyMem((char *)pubscr, (char *)&scrbuf, sizeof(struct Screen));
    }
    else {
        GetWBScreen(&scrbuf);
        if (config->screenmode == MODE_PUBLICSCREEN) config->screenmode = MODE_WORKBENCHUSE;
    }

    setup_draw_info();

    if (config->screenmode == MODE_WORKBENCHUSE || config->screenmode == MODE_PUBLICSCREEN)
        status_publicscreen = 1;
    else {
        status_publicscreen = 0;
        if (config->screenmode == MODE_WORKBENCHCLONE) {
            mainscreen_tags[SCREENTAGS_DISPLAYID].ti_Data = clone_screen(NULL, &main_scr);
        }
        else {
            /*
             * The display database knows every screen mode (PAL, NTSC, Productivity, graphics card modes...).
             * The "text overscan" rectangle (TxtOScan) is the normal visible size of a mode.
             */
            if ((handle = FindDisplayInfo(config->screenmode)) &&
                (GetDisplayInfoData(handle, (UBYTE *)&dims, sizeof(struct DimensionInfo), DTAG_DIMS, 0))) {
                mainscreen_tags[SCREENTAGS_DISPLAYID].ti_Data = (ULONG)config->screenmode;
                if (config->screenflags & SCRFLAGS_DEFWIDTH)
                    main_scr.Width = (dims.TxtOScan.MaxX - dims.TxtOScan.MinX) + 1;
                else
                    main_scr.Width = config->scrw;
                if (config->screenflags & SCRFLAGS_DEFHEIGHT)
                    main_scr.Height = (dims.TxtOScan.MaxY - dims.TxtOScan.MinY) + 1;
                else
                    main_scr.Height = config->scrh;
            }
            else {
                main_scr.Width = scrbuf.Width;
                main_scr.Height = scrbuf.Height;
                main_scr.ViewModes = scrbuf.ViewPort.Modes;
            }
        }
    }

    if (config->scrdepth < 2) config->scrdepth = 2;
    main_scr.Depth = config->scrdepth;

    if (config->gadgetrows < 0 || config->gadgetrows > 6) config->gadgetrows = 6;
    scr_gadget_rows = config->gadgetrows;
    if (data_gadgetrow_offset + scr_gadget_rows > 6) data_gadgetrow_offset = 0;

/*
 * Font loop: count says how many times the layout did not fit. Each try halves the large font sizes; on the 4th
 * try all fonts become topaz 8, on the 5th the program gives up.
 */
tryfonts:
    if (count == 5) {
        status_iconified = 1;
        simplerequest(globstring[STR_UNABLE_TO_OPEN_WINDOW], globstring[STR_CONTINUE], NULL);
        status_iconified = 0;
        quit();
    }
    else if (count == 4) {
        for (a = 0; a < NUMFONTS; a++) {
            if (config->fontsizes[a] > 8) {
                strcpy(config->fontbufs[a], "topaz.font");
                config->fontsizes[a] = 8;
            }
        }
    }
    else if (count) {
        if (Window) busy();
        for (a = 0; a < NUMFONTS; a++) {
            if (config->fontsizes[a] > lim) config->fontsizes[a] /= 2;
        }
        lim /= 2;
    }

    config->fontsizes[0] = 8;
    for (a = 0; a < FONT_LAST; a++) {
        freefont(a);
        if (a == FONT_HEADING && !(config->lookflags & LOOK_HEADFONT)) {
            strcpy(config->fontbufs[a], config->fontbufs[FONT_DIRS]);
            config->fontsizes[a] = config->fontsizes[FONT_DIRS];
            config->fontbold[a >> 3] &= ~(1 << (a & 7));
            if (FONTBOLD(config, FONT_DIRS)) config->fontbold[a >> 3] |= 1 << (a & 7);
        }
        b = config->fontsizes[a];
        scr_font[a] = getfont(config->fontbufs[a], &b, (a == FONT_GENERAL) || (a == FONT_TEXT));
        config->fontsizes[a] = b;
        if (FONTBOLD(config, a)) scr_font[a] = bold_open(scr_font[a]);
    }

    if (Window && count) unbusy();

    scrdata_font_xsize = scr_font[FONT_DIRS]->tf_XSize;
    scrdata_font_ysize = scr_font[FONT_DIRS]->tf_YSize;
    scrdata_font_baseline = scr_font[FONT_DIRS]->tf_Baseline;
    grid_setup(status_publicscreen ? scrbuf.Height : main_scr.Height);
    scrdata_font_ysize += grid_top + grid_bottom;
    scrdata_font_baseline += grid_top;

    /* a bold font has a name of its own */
    screen_attr.ta_Name = (STRPTR)(FONTBOLD(config, FONT_GENERAL) ? scr_font[FONT_GENERAL]->tf_Message.mn_Node.ln_Name :
                                                                    config->fontbufs[FONT_GENERAL]);
    menu_attr.ta_Name = (STRPTR)(FONTBOLD(config, FONT_MENUS) ? scr_font[FONT_MENUS]->tf_Message.mn_Node.ln_Name :
                                                                config->fontbufs[FONT_MENUS]);
    menu_attr.ta_YSize = config->fontsizes[FONT_MENUS];
    main_screen_attr.ta_Name = (STRPTR)(FONTBOLD(config, FONT_SCREEN) ? scr_font[FONT_SCREEN]->tf_Message.mn_Node.ln_Name :
                                                                        config->fontbufs[FONT_SCREEN]);
    main_screen_attr.ta_YSize = config->fontsizes[FONT_SCREEN];

    if (tit > -1) {
        if (config->screenmode == MODE_WORKBENCHUSE)
            main_win.Type = WBENCHSCREEN;
        else if (pubscr) {
            main_win.Type = PUBLICSCREEN;
            mainwindow_tags[0].ti_Tag = WA_PubScreen;
            mainwindow_tags[0].ti_Data = (ULONG)pubscr;
        }
        else {
            main_win.Type = CUSTOMSCREEN;

            main_scr.LeftEdge = (GfxBase->NormalDisplayColumns - main_scr.Width) / 2;
            if (main_scr.LeftEdge < 0) main_scr.LeftEdge = 0;
            main_scr.TopEdge = 0;
            if (config->screenflags & SCRFLAGS_HALFHEIGHT) {
                if (main_scr.Height < 400)
                    config->screenflags &= ~SCRFLAGS_HALFHEIGHT;
                else {
                    main_scr.Height /= 2;
                    main_scr.TopEdge = main_scr.Height;
                }
            }

            if (!MainScreen) {
                /*
                 * SA_SysFont is stronger than the font in main_scr: without the tag, the one chosen by the user is used.
                 * Topaz 8 is what the configuration contains if nothing has been chosen.
                 */
                mainscreen_tags[SCREENTAGS_SYSFONT].ti_Tag =
                    (config->fontsizes[FONT_SCREEN] == 8 && !FONTBOLD(config, FONT_SCREEN) &&
                     !stricmp(config->fontbufs[FONT_SCREEN], "topaz.font")) ? SA_SysFont : TAG_IGNORE;
                if (!(MainScreen = (struct Screen *)OpenScreen((struct NewScreen *)&main_scr))) {
                    status_iconified = 1;
                    simplerequest(globstring[STR_UNABLE_TO_OPEN_WINDOW], globstring[STR_CONTINUE], NULL);
                    status_iconified = 0;
                    if (config->screenmode == HIRES_KEY && config->scrw == 640 &&
                        config->scrh == 200 + (scrdata_is_pal * 56) && config->screenflags == 0 &&
                        config->scrdepth == 2)
                        quit();
                    config->screenmode = HIRES_KEY;
                    config->scrw = 640;
                    config->scrh = 200 + (scrdata_is_pal * 56);
                    config->scrdepth = 2;
                    config->screenflags = 0;
                    if (pubscr) UnlockPubScreen(NULL, pubscr);
                    return (SetUp(tit));
                }
                load_palette(MainScreen, config->new_palette);

                main_win.Screen = MainScreen;
                /*if (system_version2)*/ PubScreenStatus(MainScreen, 0);
#ifdef _USE_CAPITAL_Q
                if (status_flags & STATUS_IANSCRAP2) ShowTitle(MainScreen, FALSE);
#endif
                CopyMem((char *)MainScreen, (char *)&scrbuf, sizeof(struct Screen));
            }
        }
    }

    if (config->generalscreenflags & SCR_GENERAL_WINBORDERS && MainScreen) status_publicscreen = 1;

    /* Free lines above and below the text of the buttons (twice as much for status and clock); not on low screens */

    scrdata_textpad = (scrbuf.Height < 300) ? 0 : 1;

    /* Screen clock bar */

    scrdata_clock_height = scr_font[FONT_CLOCK]->tf_YSize + 2 + scrdata_textpad * 4;
    if (scrdata_clock_height < 10) scrdata_clock_height = 10;

    /* Status bar */

    if (config->generalscreenflags & SCR_GENERAL_TITLESTATUS)
        scrdata_status_height = 0;
    else
        scrdata_status_height = scr_font[FONT_STATUS]->tf_YSize + (scrdata_textpad ? 6 : 3);

    /* Disk name bars */

    scrdata_diskname_pad = 3; /* free lines above and below the disk name */
    scrdata_diskname_height = scr_font[FONT_NAMES]->tf_YSize + 2 + scrdata_diskname_pad * 2;

    /* String gadgets */

    scrdata_string_height = config->stringheight;
    if (scrdata_string_height < scr_font[FONT_STRING]->tf_YSize)
        scrdata_string_height = scr_font[FONT_STRING]->tf_YSize;

    /* The rows with the horizontal sliders and with the path fields. Those of ReAction are alike, with equal arrows. */

    scrdata_path_height = scrdata_string_height;
    scrdata_sliderheight = config->sliderheight;
    scrdata_arrowsize[1] = config->arrowsize[1];
    scrdata_arrowsize[2] = config->arrowsize[2];
    if ((a = scrollers_height(MainScreen ? MainScreen : pubscr, scrdata_path_height))) {
        scrdata_path_height = scrdata_sliderheight = a;
        scrdata_arrowsize[1] = scrdata_arrowsize[2] = scrollers_arrow(a);
    }

    /* Calculate window borders */

    if (status_publicscreen) {
        if (MainScreen) {
            scrdata_xoffset = MainScreen->WBorLeft;
            scrdata_yoffset = MainScreen->WBorTop + MainScreen->Font->ta_YSize + 1;
        }
        else {
            scrdata_xoffset = scrbuf.WBorLeft;
            scrdata_yoffset = scrbuf.WBorTop + scrbuf.Font->ta_YSize + 1;
        }
    }
    else {
        scrdata_xoffset = 0;
#ifdef _USE_CAPITAL_Q
        if (status_flags & STATUS_IANSCRAP2)
            scrdata_yoffset = 0;
        else
#endif
            if (MainScreen)
            scrdata_yoffset = MainScreen->BarHeight + 1;
        else
            scrdata_yoffset = GfxBase->DefaultFont->tf_YSize + 3;
    }

    /* Calculcate minimum window width and height */

    scr_min_width = (config->sliderwidth + 8) * 2 + (scrdata_arrowsize[1] + scrdata_arrowsize[2]) * 4;
    if (scr_gadget_rows) scr_min_width += 8 * (scr_font[FONT_GADGETS]->tf_XSize * 2);
    scr_min_width += scrdata_font_xsize * 8;

    scr_min_height = ((status_publicscreen) ? scrdata_yoffset : 0) + scrdata_status_height + (scrdata_diskname_height - scrdata_diskname_pad * 2) +
                     (config->arrowsize[0] * 3) + scrdata_sliderheight + scrdata_path_height + scrdata_clock_height +
                     (scr_font[FONT_GADGETS]->tf_YSize * 2) + 20 + scrdata_textpad * 4;

    if (main_scr.Width < scr_min_width) main_scr.Width = scr_min_width;
    if (main_scr.Height < scr_min_height) main_scr.Height = scr_min_height;
    if (Window)
        WindowLimits(Window, scr_min_width, scr_min_height, -1, -1);
    else {
        main_win.MinWidth = scr_min_width;
        main_win.MinHeight = scr_min_height;
    }

    /* Get window size */

    if (status_publicscreen)
        main_win.Width = config->scr_winw;
    else
        main_win.Width = config->scrw;
    if (config->screenflags & SCRFLAGS_DEFWIDTH || main_win.Width < 0) main_win.Width = scrbuf.Width;
    if (main_win.Width > scrbuf.Width) main_win.Width = scrbuf.Width;

    if (status_publicscreen)
        main_win.Height = config->scr_winh;
    else
        main_win.Height = main_scr.Height;
    if (config->screenflags & SCRFLAGS_DEFHEIGHT || main_win.Height < 0) {
        main_win.Height = scrbuf.Height;
        if (status_publicscreen) {
            config->scr_winy = scrbuf.BarHeight + 1;
            main_win.Height -= config->scr_winy;
        }
    }
    if (main_win.Height > scrbuf.Height) main_win.Height = scrbuf.Height;

    /* If window is already open use it's dimensions (this is a mess actually) */
    if (Window) {
        main_win.Width = Window->Width;
        main_win.Height = Window->Height;
    }

    /* Adjust for window borders */

    if (status_publicscreen) {
        scrdata_width = main_win.Width - scrdata_xoffset - scrbuf.WBorRight;
        scrdata_height = main_win.Height - scrdata_yoffset - scrbuf.WBorBottom;
    }
    else {
        scrdata_width = main_scr.Width - scrdata_xoffset;
        scrdata_height = main_scr.Height - scrdata_yoffset;
    }

    /* Screen clock bar */

    scrdata_clock_width = scrdata_width - ((config->generalscreenflags & SCR_GENERAL_TINYGADS) ? 115 : 1);
    scrdata_clock_xpos = scrdata_xoffset + 2;
    scrdata_clock_ypos = (scrdata_yoffset + scrdata_height + 1) - scrdata_clock_height + 1;

    /* Disk name bars */

    scrdata_diskname_ypos = scrdata_status_height + 1 + scrdata_yoffset;

    /* Fuck knows */

    scrdata_scr_height = scrdata_height;
    scrdata_gadget_height = scr_font[FONT_GADGETS]->tf_YSize + 2 + scrdata_textpad * 2;

    kb_init(); /* key bindings + options file (keys.c); lister.header is needed here */
    colhead_height = kb_opt_lister_header ? scr_font[FONT_HEADING]->tf_YSize + 4 : 0; /* columns.c */
    drivebar_plan(scrdata_width, scrdata_height);

    /*
     * FOREVER is a macro from intuition/intuition.h: "for(;;)", an endless loop left with break. The loop
     * removes button rows until the lister area is big enough.
     */
    FOREVER
    {
        other_offset = (scrdata_diskname_ypos - scrdata_yoffset) + scrdata_diskname_height + scrdata_path_height +
                       scrdata_sliderheight + ((scr_gadget_rows + drivebar_rows) * scrdata_gadget_height) +
                       scrdata_clock_height + 9 +
                       colhead_height;

        colhead_ypos = scrdata_diskname_ypos + scrdata_diskname_height - 1;
        scrdata_dispwin_ypos = scrdata_diskname_ypos + scrdata_diskname_height + colhead_height;

        scrdata_dispwin_height = scrdata_vert_height = scrdata_scr_height - other_offset; /*+scrdata_yoffset;*/

        if (((config->arrowsize[0] * 2) + 8 + scrdata_font_ysize) > scrdata_dispwin_height ||
            (other_offset > scrdata_scr_height - (scrdata_sliderheight + 32))) {
            if (drivebar_rows > 1)
                drivebar_setrows(drivebar_rows - 1);
            else if (scrdata_diskname_pad) { /* a very low screen: first a lower disk name bar... */
                scrdata_diskname_height -= scrdata_diskname_pad * 2;
                scrdata_diskname_pad = 0;
            }
            else if (colhead_height)
                colhead_height = 0; /* ...then rather no headings than fewer buttons */
            else if (scr_gadget_rows == 6)
                scr_gadget_rows = 3;
            else if (scr_gadget_rows > 0)
                --scr_gadget_rows;
            else if (drivebar_rows)
                drivebar_setrows(0);
            else {
                ++count;
                goto tryfonts;
            }
            continue;
        }
        else
            break;
    }

    /* without the horizontal sliders the lists go down to the path fields; the buttons in the middle stay where they are */
    if (!HBARS_ON) scrdata_dispwin_height += scrdata_sliderheight + 4;

    scrdata_dispwin_lines = scrdata_dispwin_height / scrdata_font_ysize;
    scrdata_dirwin_height = scrdata_dispwin_lines * scrdata_font_ysize;
    scrdata_dirwin_bottom = scrdata_yoffset + (scrdata_scr_height - scrdata_path_height - scrdata_sliderheight -
                                               ((scr_gadget_rows + drivebar_rows) * scrdata_gadget_height) -
                                               scrdata_clock_height - 32);

    drivebar_ypos = scrdata_dirwin_bottom + 33 + scrdata_path_height + scrdata_sliderheight;
    scrdata_gadget_ypos = drivebar_ypos + drivebar_rows * scrdata_gadget_height;

    scrdata_prop_height = scrdata_vert_height - ((config->arrowsize[0] + 2) * 2);

    scrdata_gadget_width = scrdata_width / 8;
    scrdata_drive_width = 0;
    /*
     * A RastPort that is not connected to any bitmap: it is only used to measure text (TextLength) with a given
     * font before the window exists.
     */
    InitRastPort(&testrastport);
    SetFont(&testrastport, scr_font[FONT_GADGETS]);
    for (a = 0; a < USEDRIVECOUNT && !drivebar_rows; a++) { /* (if not below the listers) */
        if ((b = TextLength(&testrastport, config->drive[a].name, strlen(config->drive[a].name))) > scrdata_drive_width)
            scrdata_drive_width = b;
    }
    if (scrdata_drive_width > 0) {
        /* a blank before and after the longest name (buttontext()); the column can be a bit wider than the others */
        scrdata_drive_width += 4 + 2 * TextLength(&testrastport, " ", 1);
        if (scrdata_drive_width > scrdata_width / 7) scrdata_drive_width = scrdata_width / 7;
        scrdata_gadget_width = (scrdata_width - scrdata_drive_width) / 7;
        scrdata_drive_width = scrdata_width - (scrdata_gadget_width * 7);
    }
    else {
        scrdata_drive_width = 0;
        scrdata_gadget_width = scrdata_width / 7;
    }

    SetFont(&testrastport, scr_font[FONT_DIRS]);
    getprotdatelengths(&testrastport);
    col_setup(); /* columns.c */

    string_extend.Font = scr_font[FONT_STRING];
    if (config->stringfgcol == config->stringbgcol) ++config->stringfgcol;
    if (config->stringselfgcol == config->stringselbgcol) ++config->stringselfgcol;
    init_path_edithook(); /* Esc in the path gadgets */
    path_stringinfo[0].Extension = &string_extend;
    path_stringinfo[1].Extension = &string_extend;

    if (scr_gadget_rows) {
        bank = dopus_firstgadbank;
        for (num = 0; bank; num++) bank = bank->next;
        scr_gadget_bank_count = (num * 6) / scr_gadget_rows;
    }
    else
        scr_gadget_bank_count = 0;

    if (config->generalscreenflags & SCR_GENERAL_GADSLIDERS && scr_gadget_rows) {
        int slider_width = 0;

        if (scrdata_drive_width) slider_width += 16;
        if (scr_gadget_bank_count > 1) slider_width += 16;

        scrdata_gadget_width = ((scrdata_width - slider_width - scrdata_drive_width) / 7);
        a = scrdata_width - ((scrdata_gadget_width * 7) + scrdata_drive_width);

        if (scrdata_drive_width) {
            if (scr_gadget_bank_count > 1) {
                drive_propgad.Width = gadget_propgad.Width = (a / 2) - 8;
                if (a % 2) ++gadget_propgad.Width;
            }
            else {
                drive_propgad.Width = a - 8;
                if (drive_propgad.Width > 8) {
                    scrdata_drive_width += drive_propgad.Width - 8;
                    drive_propgad.Width = 8;
                }
            }
        }
        else
            gadget_propgad.Width = a - 8;
    }

    /* Neither the column of drives nor a slider takes the pixels that are left over: some buttons are a pixel wider. */
    scrdata_gadget_extra = 0;
    if (!scrdata_drive_width && !(config->generalscreenflags & SCR_GENERAL_GADSLIDERS && scr_gadget_bank_count > 1))
        scrdata_gadget_extra = scrdata_width - scrdata_gadget_width * 7;

    scrdata_gadget_offset =
        (scrdata_width - ((scrdata_gadget_width * 7) + scrdata_gadget_extra + scrdata_drive_width)) / 2;
    if (config->generalscreenflags & SCR_GENERAL_GADSLIDERS && scr_gadget_rows) {
        if (scr_gadget_bank_count > 1)
            scrdata_gadget_offset -= gadget_propgad.Width + 8;
        else if (scrdata_drive_width)
            scrdata_gadget_offset -= drive_propgad.Width + 8;
    }
    if (scrdata_gadget_offset > scrdata_width) scrdata_gadget_offset = 0;

    scrdata_gadget_offset += scrdata_xoffset;
    scrdata_gadget_xpos = scrdata_gadget_offset + scrdata_drive_width;

    if (config->generalscreenflags & SCR_GENERAL_NEWLOOKPROP /*&& system_version2*/) {
        status_flags |= STATUS_NEWLOOK;
        for (a = 0; a < 2; a++) {
            vert_propinfo[a].Flags = AUTOKNOB | PROPNEWLOOK | FREEVERT | PROPBORDERLESS;
            horiz_propinfo[a].Flags = AUTOKNOB | PROPNEWLOOK | FREEHORIZ | PROPBORDERLESS;
        }
        drive_propinfo.Flags |= AUTOKNOB | PROPNEWLOOK | FREEVERT | PROPBORDERLESS;
        gadget_propinfo.Flags |= AUTOKNOB | PROPNEWLOOK | FREEVERT | PROPBORDERLESS;
    }
    else {
        status_flags &= ~STATUS_NEWLOOK;
        for (a = 0; a < 2; a++) {
            vert_propinfo[a].Flags = FREEVERT | PROPBORDERLESS;
            horiz_propinfo[a].Flags = FREEHORIZ | PROPBORDERLESS;
        }
        drive_propinfo.Flags = FREEVERT | PROPBORDERLESS;
        gadget_propinfo.Flags = FREEVERT | PROPBORDERLESS;
    }

    if (config->generalscreenflags & SCR_GENERAL_GADSLIDERS && scr_gadget_rows) {
        if (scrdata_drive_width > 0) {
            scrdata_gadget_xpos += drive_propgad.Width + 8;

            drive_propgad.LeftEdge = scrdata_gadget_offset + scrdata_drive_width + 4;
            drive_propgad.TopEdge = scrdata_gadget_ypos + 1;
            drive_propgad.Height = scr_gadget_rows * scrdata_gadget_height - 4;
            drive_propimage.Width = drive_propgad.Width;
            drive_propimage.Height = drive_propgad.Height;
            FixSliderBody(NULL, &drive_propgad, USEDRIVECOUNT, scr_gadget_rows, 0);
        }

        if (scr_gadget_bank_count > 1) {
            gadget_propgad.LeftEdge = scrdata_gadget_xpos + (scrdata_gadget_width * 7) + 4;
            gadget_propgad.TopEdge = scrdata_gadget_ypos + 1;
            gadget_propgad.Height = scr_gadget_rows * scrdata_gadget_height - 4;
            gadget_propimage.Width = gadget_propgad.Width;
            gadget_propimage.Height = gadget_propgad.Height;
            FixSliderBody(NULL, &gadget_propgad, scr_gadget_bank_count, 1, 0);
        }

        if (status_flags & STATUS_NEWLOOK) gadget_propimage.Height = 0;
    }

    if (tit > -1) {
        layoutcenter(config->windowdelta);

        if (config->generalscreenflags & SCR_GENERAL_TINYGADS) {
            for (a = 0; a < 6; a++) {
                screen_gadgets[SCRGAD_TINYHELP + a].LeftEdge = scrdata_clock_xpos + scrdata_clock_width + (a * 19) - 1;
                screen_gadgets[SCRGAD_TINYHELP + a].TopEdge = scrdata_clock_ypos - 2;
                screen_gadgets[SCRGAD_TINYHELP + a].Height = scrdata_clock_height;
            }
            screen_gadgets[SCRGAD_TINYHELP].Flags &= ~GFLG_SELECTED;
            screen_gadgets[SCRGAD_TINYAREXX].NextGadget = &screen_gadgets[SCRGAD_TINYHELP];
        }
        else
            screen_gadgets[SCRGAD_TINYAREXX].NextGadget = &screen_gadgets[SCRGAD_MOVELEFT1];

        for (y = 0; y < 2; y++) {
            fixhlen(y);
            vert_propimage[y].LeftEdge = horiz_propimage[y].LeftEdge = 0;
            vert_propimage[y].TopEdge = horiz_propimage[y].TopEdge = 0;
            vert_propimage[y].Width = config->sliderwidth;
            vert_propimage[y].Height = 0;
            horiz_propimage[y].Height = scrdata_sliderheight;
            vert_propimage[y].ImageData = horiz_propimage[y].ImageData = NULL;
            vert_propimage[y].PlanePick = horiz_propimage[y].PlanePick = 0;
            vert_propimage[y].NextImage = horiz_propimage[y].NextImage = NULL;
            FixSliderBody(NULL, &horiz_propgad[y], dopus_curwin[y]->hlen, scrdata_dispwin_nchars[y], 0);
        }

        if (status_publicscreen) {
            if (MainScreen) {
                main_win.LeftEdge = config->scr_winx;
                main_win.TopEdge = config->scr_winy;
            }
            else {
                main_win.LeftEdge = config->wbwinx;
                main_win.TopEdge = config->wbwiny;
            }
            if (main_win.LeftEdge + main_win.Width > scrbuf.Width) main_win.LeftEdge = scrbuf.Width - main_win.Width;
            if (main_win.TopEdge + main_win.Height > scrbuf.Height) main_win.TopEdge = scrbuf.Height - main_win.Height;
            if (main_win.LeftEdge < 0) main_win.LeftEdge = 0;
            if (main_win.TopEdge < 0) main_win.TopEdge = 0;
            main_win.Flags |= WFLG_ACTIVATE | WFLG_RMBTRAP | WFLG_DRAGBAR | WFLG_DEPTHGADGET | WFLG_CLOSEGADGET;
            main_win.Title = str_title;
        }
        else {
            main_win.LeftEdge = 0;
            main_win.TopEdge = 0;
            main_win.Flags |= WFLG_ACTIVATE | WFLG_BACKDROP | WFLG_RMBTRAP | WFLG_BORDERLESS;
            main_win.Title = NULL;
        }

        if (!Window) {
            /*
             * OpenWindow() takes a "NewWindow" description (position, size, flags, IDCMP events wanted).
             * main_win is a "ExtNewWindow": WFLG_NW_EXTENDED says that a tag list with newer options follows
             * (mainwindow_tags).
             */
            if (!(Window = OpenWindow((struct NewWindow *)&main_win))) {
                if (MainScreen) ScreenToFront(MainScreen);
                simplerequest(globstring[STR_UNABLE_TO_OPEN_WINDOW], globstring[STR_CONTINUE], NULL);
                if (config->screenmode == HIRES_KEY && config->scr_winw == 640 &&
                    config->scr_winh == 200 + (scrdata_is_pal * 56) && config->scrdepth == 2 &&
                    config->screenflags == 0)
                    quit();
                config->screenmode = HIRES_KEY;
                config->scr_winw = 640;
                config->scr_winh = 200 + (scrdata_is_pal * 56);
                config->scrdepth = 2;
                config->screenflags = 0;
                if (MainScreen) CloseScreen(MainScreen);
                MainScreen = NULL;
                if (pubscr) UnlockPubScreen(NULL, pubscr);
                return (SetUp(tit));
            }
            main_win.Width = Window->Width;
            main_win.Height = Window->Height;
            if (pubscr) ScreenToFront(pubscr);
            get_colour_table();
        }
        else {
            RefreshWindowFrame(Window);
            SetAPen(main_rp, 0);
            rectfill(main_rp, scrdata_xoffset, scrdata_yoffset, scrdata_width, scrdata_height);
        }

        main_rp = Window->RPort;
        /*
         * "GELs" (graphic elements) = the graphics.library animation system. DOpus uses one Bob (blitter
         * object) to show the file names that are being dragged with the mouse.
         */
        main_rp->GelsInfo = &drag_gelsinfo;
        InitGels(&drag_dummy_sprite1, &drag_dummy_sprite2, &drag_gelsinfo);

        string_extend.Pens[0] = screen_pens[config->stringfgcol].pen;
        string_extend.Pens[1] = screen_pens[config->stringbgcol].pen;
        string_extend.ActivePens[0] = screen_pens[config->stringselfgcol].pen;
        string_extend.ActivePens[1] = screen_pens[config->stringselbgcol].pen;

        drive_propimage.PlaneOnOff = screen_pens[config->slidercol].pen;
        gadget_propimage.PlaneOnOff = screen_pens[config->slidercol].pen;
        drive_propgad.MutualExclude = screen_pens[config->sliderbgcol].pen;
        gadget_propgad.MutualExclude = screen_pens[config->sliderbgcol].pen;

        for (y = 0; y < 2; y++) {
            vert_propimage[y].PlaneOnOff = screen_pens[config->slidercol].pen;
            horiz_propimage[y].PlaneOnOff = screen_pens[config->slidercol].pen;
            vert_propimage[y].NextImage = horiz_propimage[y].NextImage = NULL;
            vert_propgad[y].MutualExclude = screen_pens[config->sliderbgcol].pen;
            horiz_propgad[y].MutualExclude = screen_pens[config->sliderbgcol].pen;
        }

        if (status_publicscreen) {
            if (WorkbenchBase && !dopus_appwindow)
                /*
                 * An AppWindow accepts icons dropped from Workbench: Workbench sends an AppMessage to
                 * appmsg_port.
                 */
                dopus_appwindow = AddAppWindowA(APPWINID, 0, Window, appmsg_port, NULL);

            SetWindowTitles(Window, (char *)-1, str_title);
            screen_gadgets[SCRGAD_LEFTPARENT].Width = Window->BorderLeft + 2;
            screen_gadgets[SCRGAD_RIGHTPARENT].Width = Window->BorderRight + 2;

            size_gadgets[0].LeftEdge = Window->Width - Window->BorderRight - 1;
            size_gadgets[0].TopEdge = Window->Height - 16;
            size_gadgets[0].Width = Window->BorderRight + 1;
            size_gadgets[0].Height = 17;

            size_gadgets[1].LeftEdge = Window->Width - 32;
            size_gadgets[1].TopEdge = Window->Height - Window->BorderBottom - 1;
            size_gadgets[1].Width = 33;
            size_gadgets[1].Height = Window->BorderBottom + 1;
        }
        else {
            screen_gadgets[SCRGAD_LEFTPARENT].Width = 2;
            screen_gadgets[SCRGAD_RIGHTPARENT].Width = 2;
        }

        if ((Window->WScreen->Width / Window->WScreen->Height) == 1)
            status_flags |= STATUS_SQUAREPIXEL;
        else
            status_flags &= ~STATUS_SQUAREPIXEL;

        if (config->generalflags & GENERAL_DRAG) allocdragbuffers();

        b = (scrdata_dispwin_height - scrdata_dirwin_height) / 2;
        if (b < 0) b = 0;

        if (scrdata_dispwin_lines < 5)
            c = scrdata_font_ysize / 2;
        else if (scrdata_dispwin_lines < 9)
            c = scrdata_font_ysize * 2;
        else
            c = scrdata_font_ysize * 3;

        for (a = 0; a < 2; a++) {
            scrdata_dirwin_ypos[a] = scrdata_dispwin_ypos + b;
            /*
             * Each lister gets its own copy of the window's RastPort, so it can keep its own font and draw mode
             * set.
             */
            CopyMem((char *)main_rp, (char *)&dir_rp[a], sizeof(struct RastPort));
            SetFont(&dir_rp[a], scr_font[FONT_DIRS]);
            SetDrMd(&dir_rp[a], JAM2);

            scr_scroll_borders[a].MinX =
                scrdata_dirwin_xpos[a] + (((scrdata_dispwin_nchars[a] / 2) - 6) /**scrdata_font_xsize*/);
            scr_scroll_borders[a].MaxX =
                scrdata_dirwin_xpos[a] + (((scrdata_dispwin_nchars[a] / 2) + 6) /**scrdata_font_xsize*/);
            scr_scroll_borders[a].MinY =
                scrdata_dirwin_ypos[a] + (((scrdata_dispwin_lines / 2) * scrdata_font_ysize) - c);
            scr_scroll_borders[a].MaxY =
                scrdata_dirwin_ypos[a] + (((scrdata_dispwin_lines / 2) * scrdata_font_ysize) + c);
        }

        if (scrdata_status_height > 0)
            scrdata_status_width = scrdata_width - 4;
        else {
            struct Gadget *gad;
            int min = 0, max = 0;

            if (status_publicscreen) {
                gad = Window->FirstGadget;

                while (gad) {
                    if (gad->GadgetType & GTYP_SYSGADGET && gad->TopEdge == 0) {
                        if (gad->LeftEdge < 0) {
                            if (gad->LeftEdge < min) min = gad->LeftEdge;
                        }
                        else if (gad->LeftEdge + gad->Width > max)
                            max = gad->LeftEdge + gad->Width;
                    }
                    gad = gad->NextGadget;
                }

                scrdata_status_width = Window->Width - max + min - 8 - Window->WScreen->BarHBorder;
            }
            else {
                gad = MainScreen->FirstGadget;

                while (gad) {
                    if (gad->LeftEdge < min) min = gad->LeftEdge;
                    gad = gad->NextGadget;
                }

                scrdata_status_width = MainScreen->Width + min - 8 - MainScreen->BarHBorder;
            }
        }

        scrdata_status_xpos = 2 + scrdata_xoffset;
        scrdata_status_ypos = 1 + scrdata_yoffset;

        if (MainScreen && !staybehindWB) ScreenToFront(MainScreen);
        /*
         * DOS requesters ("Volume is write protected"...) now appear on DOpus's own screen, or not at all if
         * the user switched them off.
         */
        main_proc->pr_WindowPtr = (config->errorflags & ERROR_ENABLE_DOS) ? Window : (APTR)-1L;

        layout_menus();

        setupdisplay(1);

        initclock();
    }

    status_iconified = 0;
    if (str_config_missing[0]) {
        /* -c / CONFIGFILE named a file that does not exist: say which one is used instead */
        char msg[600];

        lsprintf(msg, globstring[STR_CONFIG_GIVEN_MISSING], str_config_missing, str_config_file);
        dostatustext(msg);
    }
    else if (tit == 1)
        dostatustext(globstring[STR_WELCOME_TO_DOPUS]);
    else if (tit == 2)
        dostatustext(globstring[STR_WELCOME_BACK_TO_DOPUS]);
    if (tit > -1 && !(status_flags & STATUS_DONEREXX)) {
        status_flags |= STATUS_DONEREXX;
        rexx_command(config->startupscript, NULL);
    }
    status_configuring = 0;

    if (pubscr) UnlockPubScreen(NULL, pubscr);
    return (1);
}

/*
 * Draw everything inside the main window: frame, sliders, buttons, drive gadgets and both listers. ALL = 1 on a
 * full redraw (also redraws the buttons).
 */
void setupdisplay(all)
int all;
{
    int a;

    scrollers_make();
    drawscreen();
    for (a = 0; a < 2; a++) {
        if (HBARS_ON && !scrollers_on() && config->generalscreenflags & SCR_GENERAL_NEWLOOKPROP /*&& system_version2*/)
            RefreshGList(horiz_propgad, Window, NULL, 2);
        fixhorizprop(a);
        if (!all && !scrollers_on()) doposhprop(a);
    }
    setupgadgets();
    if (scrollers_on()) {
        for (a = 0; a < 2; a++) {
            fixhorizprop(a);
            if (!all) doposhprop(a);
        }
    }
    drawgadgets((all) ? 1 : -1, 0);
    drivebar_show();
    fix_rmb_gadgets();
    if (config->generalscreenflags & SCR_GENERAL_TINYGADS)
        dolittlegads(&screen_gadgets[SCRGAD_TINYFILTER], &globstring[STR_TINY_BUTTONS][6], 1);

    if (scr_gadget_rows) {
        if (config->generalscreenflags & SCR_GENERAL_GADSLIDERS) {
            if (scrdata_drive_width) {
                FixSliderPot(NULL, &drive_propgad, data_drive_offset, USEDRIVECOUNT, scr_gadget_rows, 0);
                ShowSlider(Window, &drive_propgad);
            }
            if (scr_gadget_bank_count > 1) {
                fixgadgetprop();
                ShowSlider(Window, &gadget_propgad);
            }
        }
        data_drive_offset -= scr_gadget_rows;
        nextdrives();
    }

    for (a = 0; a < 2; a++) {
        refreshwindow(a, 3);
        doposprop(a);
    }
}

/*
 * Draw the static parts of the window: the 3D frames around the listers, string gadgets and sliders, the scroll
 * arrows, status bar and clock bar. do3dbox() draws the light/dark bevel lines that make a rectangle look
 * raised.
 */
void drawscreen()
{
    int a;

    SetDrMd(main_rp, JAM1);

    dolittlegads(&screen_gadgets[SCRGAD_TINYBUFFERLIST], globstring[STR_TINY_BUTTONS],
                 config->generalscreenflags & SCR_GENERAL_TINYGADS ? 10 : 4);

    /* Directory Windows */

    for (a = 0; a < 2; a++) {
        SetAPen(main_rp, screen_pens[config->filesbg].pen);
        rectfill(main_rp, scrdata_dispwin_xpos[a] + 2, scrdata_dispwin_ypos, scrdata_dispwin_width[a],
                 scrdata_dispwin_height);
        do3dbox(main_rp, scrdata_dispwin_xpos[a] + 2, scrdata_dispwin_ypos, scrdata_dispwin_width[a],
                scrdata_dispwin_height);
        do3dbox(main_rp, scrdata_diskname_xpos[a] + 2, scrdata_diskname_ypos, scrdata_diskname_width[a],
                scrdata_diskname_height - 2);
    }

    /* Sliders/String gadgets */

    for (a = 0; a < 2; a++) {
        if (!scrollers_on()) {
            do3dbox(main_rp, vert_propgad[a].LeftEdge - 2, vert_propgad[a].TopEdge - 1, config->sliderwidth + 4,
                    scrdata_prop_height + 2);
            if (HBARS_ON)
                do3dbox(main_rp, horiz_propgad[a].LeftEdge - 2, horiz_propgad[a].TopEdge - 1, horiz_propgad[a].Width + 4,
                        scrdata_sliderheight + 2);
        }
        path_margins(a, 0);
        Do3DStringBox(main_rp, path_strgadget[a].LeftEdge, scrdata_dirwin_bottom + 30 + scrdata_sliderheight,
                      path_strgadget[a].Width, scrdata_path_height, screen_pens[config->gadgettopcol].pen,
                      screen_pens[config->gadgetbotcol].pen);
    }

    /* Arrows */

    if (!scrollers_on()) {
        doarrowgadgets(&screen_gadgets[SCRGAD_MOVEUP1], 0);
        doarrowgadgets(&screen_gadgets[SCRGAD_MOVEDOWN1], 1);
        if (!arrow_hidden(SCRGAD_MOVELEFT1)) {
            doarrowgadgets(&screen_gadgets[SCRGAD_MOVELEFT1], 3);
            doarrowgadgets(&screen_gadgets[SCRGAD_MOVERIGHT1], 2);
        }
        if (!arrow_hidden(SCRGAD_BUFFERLEFT1)) {
            doarrowgadgets(&screen_gadgets[SCRGAD_BUFFERLEFT1], 3);
            doarrowgadgets(&screen_gadgets[SCRGAD_BUFFERRIGHT1], 2);
        }
    }

    /* Status bar */

    if (scrdata_status_height > 0) {
        do3dbox(main_rp, scrdata_status_xpos, scrdata_status_ypos, scrdata_status_width, scrdata_status_height - 2);
        SetAPen(main_rp, screen_pens[config->statusbg].pen);
        rectfill(main_rp, scrdata_status_xpos, scrdata_status_ypos, scrdata_status_width, scrdata_status_height - 2);
    }

    /* Clock bar */

    if (!clock_task) {
        SetAPen(main_rp, screen_pens[config->clockbg].pen);
        rectfill(main_rp, scrdata_clock_xpos, scrdata_clock_ypos, scrdata_clock_width - 3, scrdata_clock_height - 2);
        do3dbox(main_rp, scrdata_clock_xpos, scrdata_clock_ypos - 1, scrdata_clock_width - 3, scrdata_clock_height - 2);
    }

    doactive(0, 0);

    SetAPen(main_rp, screen_pens[1].pen);
}

/*
 * Open a font by name and size. OpenFont() only finds fonts that are already in memory (e.g. topaz 8 in ROM);
 * OpenDiskFont() (diskfont.library) loads them from FONTS:. NOPROP = proportional fonts not allowed (the
 * listers and the text viewer need every character to have the same width). Falls back to topaz 8, which is
 * always available. SIZE is updated to the size really opened.
 */
struct TextFont *getfont(font, size, noprop)
char *font;
int *size, noprop;
{
    struct TextFont *tf;
    static struct TextAttr sfont = { NULL, 0, 0, 0 /*FPF_DESIGNED*/ };

    sfont.ta_Name = (STRPTR)font;
    sfont.ta_YSize = *size;
    if ((tf = OpenFont(&sfont)) && tf->tf_YSize == sfont.ta_YSize && (!(tf->tf_Flags & FPF_PROPORTIONAL) || !noprop))
        return (tf);
    if (!DiskfontBase || !(tf = OpenDiskFont(&sfont))) {
        if ((tf = OpenFont(&sfont))) *size = tf->tf_YSize;
    }
    if (!tf || (tf->tf_Flags & FPF_PROPORTIONAL && noprop)) {
        if (tf) CloseFont(tf);
        strcpy(font, "topaz.font");
        *size = 8;
        sfont.ta_YSize = 8;
        tf = OpenDiskFont(&sfont);
    }
    return (tf);
}

/*
 * Allocate the global string buffers and gadget arrays once at start-up. They live on the general_key remember
 * list (see astring()) and are freed together when the program ends.
 */
void allocstrings()
{
    int a;

    for (a = 0; a < 16; a++) rexx_args[a] = astring(256);
    str_arexx_command = astring(256);
    for (a = 0; a < 4; a++) str_select_pattern[a] = astring(80);
    for (a = 0; a < 2; a++) {
        rexx_pathbuffer[a] = astring(256);
        dopus_specialwin[a] = (struct DirectoryWindow *)astring(sizeof(struct DirectoryWindow));
    }
    menu_menuitem = (struct MenuItem *)astring(MENUCOUNT * sizeof(struct MenuItem));
    menu_itemnames = astring(MENUCOUNT * MAXMENULENGTH);
    menu_intuitext = (struct IntuiText *)astring(MENUCOUNT * 2 * sizeof(struct IntuiText));
    main_gadgets = (struct Gadget *)astring((GADCOUNT / 2) * sizeof(struct Gadget));
    drive_gadgets = (struct Gadget *)astring(6 * sizeof(struct Gadget));
    str_space_string = astring(MAXDISPLAYLENGTH);
    for (a = 0; a < MAXDISPLAYLENGTH - 1; a++) str_space_string[a] = ' ';
    str_last_statustext = astring(512);
    remember_data = (struct RememberData *)astring(sizeof(struct RememberData));
}

/*
 * Allocate LEN bytes of zeroed memory on the general remember list. There is no error path: without this memory
 * the program cannot run, so it quits.
 */
char *astring(len)
int len;
{
    char *foo;

    if (!(foo = LAllocRemember(&general_key, len, MEMF_CLEAR))) quit();
    return (foo);
}

/*
 * Prepare the Bob used for dragging files: two bitmaps in Chip RAM (AllocRaster always allocates Chip RAM,
 * because the blitter draws them) - one for the image, one to save what is under it. A bitmap is a set of "bit
 * planes": with depth 3 there are 3 planes and a pixel's colour number is made of one bit from each plane.
 */
void allocdragbuffers()
{
    int a, w;

    freedragbuffers();
    drag_sprite.Depth = Window->WScreen->RastPort.BitMap->Depth;

    a = 35;
    w = (gettextlength(scr_font[FONT_DIRS], str_space_string, &a, 0) + 15);
    a = (scrdata_dispwin_width[0] > scrdata_dispwin_width[1]) ? scrdata_dispwin_width[0] : scrdata_dispwin_width[1];
    if (w > a) w = a;
    drag_sprite.Width = w / 16;
    drag_sprite.Height = scr_font[FONT_DIRS]->tf_YSize;

    if (!(drag_bob_buffer = AllocRaster(drag_sprite.Width * 16, drag_sprite.Height * drag_sprite.Depth))) return;
    if (!(drag_bob_savebuffer = AllocRaster(drag_sprite.Width * 16, drag_sprite.Height * drag_sprite.Depth))) {
        freedragbuffers();
        return;
    }

    InitBitMap(&drag_bob_bitmap, drag_sprite.Depth, drag_sprite.Width * 16, drag_sprite.Height);
    for (a = 0; a < drag_sprite.Depth; a++) {
        drag_bob_bitmap.Planes[a] = drag_bob_buffer + (RASSIZE(drag_sprite.Width * 16, drag_sprite.Height) * a);
    }
    for (; a < 8; a++) drag_bob_bitmap.Planes[a] = NULL;

    InitRastPort(&drag_bob_rastport);
    drag_bob_rastport.BitMap = &drag_bob_bitmap;
    SetFont(&drag_bob_rastport, scr_font[FONT_DIRS]);
    SetDrMd(&drag_bob_rastport, JAM1);
    drag_sprite.ImageData = (WORD *)drag_bob_buffer;
    drag_sprite.PlanePick = (1 << drag_sprite.Depth) - 1;
    drag_bob.SaveBuffer = (WORD *)drag_bob_savebuffer;
}

/* Free the drag Bob bitmaps (FreeRaster needs the same width/height that were allocated). */
void freedragbuffers()
{
    if (drag_bob_buffer) FreeRaster(drag_bob_buffer, drag_sprite.Width * 16, drag_sprite.Height * drag_sprite.Depth);
    if (drag_bob_savebuffer)
        FreeRaster(drag_bob_savebuffer, drag_sprite.Width * 16, drag_sprite.Height * drag_sprite.Depth);
    drag_bob_buffer = drag_bob_savebuffer = NULL;
}

/*
 * Set the screen colours. LoadRGB32() takes a table: first word = number of colours << 16, then 3 ULONGs (red,
 * green, blue as 32-bit fractions) per colour, ended by 0. Only the first 16 colours are DOpus's; the rest is
 * left alone.
 */
void load_palette(screen, palette)
struct Screen *screen;
ULONG *palette;
{
    ULONG backup_palette[98];
    int numcols;

    numcols = 1 << ((screen->RastPort.BitMap->Depth > 4) ? 4 : screen->RastPort.BitMap->Depth);
    if (numcols > 32) numcols = 32;

    CopyMem((char *)palette, (char *)&backup_palette[1], numcols * 3 * sizeof(ULONG));
    backup_palette[0] = numcols << 16;
    backup_palette[(numcols * 3) + 1] = 0;

    LoadRGB32(&screen->ViewPort, backup_palette);
}

/* Read the screen colours back (the opposite of load_palette). */
void get_palette(screen, palette)
struct Screen *screen;
ULONG *palette;
{
    int numcols;

    numcols = 1 << ((screen->RastPort.BitMap->Depth > 4) ? 4 : screen->RastPort.BitMap->Depth);

    GetRGB32(screen->ViewPort.ColorMap, 0, numcols, palette);
}

char dopuslib_report[400];

/*
 * Open a library from the normal places (LIBS:) or, failing that, from DOpus's own directories
 * (FindSystemFile).
 */
struct Library *open_dopus_library(name, ver)
char *name;
int ver;
{
    char buf[80];
    struct Library *lib;

    if ((lib = OpenLibrary(name, ver))) return (lib);
    FindSystemFile(name, buf, 80, SYSFILE_LIBRARY);
    return (OpenLibrary(buf, ver));
}

/*
 * Load the configuration file (or the built-in defaults if there is none or DEF is set), take the language from
 * the Locale preferences, then load the help and string (catalog) files for that language.
 */
void read_configuration(def)
int def;
{
    char buf[256];

    freedynamiccfg();
    get_config_file(buf, ".CFG");
    if (def || !(readsetup(buf))) {
        getdefaultconfig();
    }
    if (LocaleBase) {
        int i;

        if ((locale = OpenLocale(NULL))) {
            for (i = 0; locale->loc_LanguageName && (locale->loc_LanguageName[i] != '.'); i++)
                config->language[i] = locale->loc_LanguageName[i];
            config->language[i] = 0;
        }
    }
    read_data_files(1);
}

/*
 * Load the help file (DO_language.HLP or DirectoryOpus.HLP) and the translated strings (dopus4.catalog). FB =
 * fall back to the English file if the language file does not exist.
 */
void read_data_files(fb)
int fb;
{
    char buf[256];

    if (get_data_file(buf, "HLP", fb))
        readhelp(buf);
    else if (get_data_file(buf, "guide", fb))
        readhelp(NULL);

    readstrings("dopus4.catalog");
}

/*
 * Find a data file "DO_<language>.<suffix>", or "DirectoryOpus.<suffix>" (if FB). The path is written to BUF.
 */
int get_data_file(buf, suff, fb)
char *buf, *suff;
int fb;
{
    char temp[40];

    lsprintf(temp, "DO_%s.%s", config->language, suff);
    if (!config->language[0] || !(FindSystemFile(temp, buf, 256, SYSFILE_DATA))) {
        if (!fb) {
            buf[0] = 0;
            return (0);
        }
        lsprintf(temp, "DirectoryOpus.%s", suff);
        FindSystemFile(temp, buf, 256, SYSFILE_DATA);
    }
    return (1);
}

/*
 * Find the configuration file: as given with -c / CONFIGFILE, else in DOpus's data directories, else PROGDIR:S
 * or S:. The name may be given with or without the suffix ("-cWork:my" and "-cWork:my.CFG" both work).
 * If a name was given explicitly but neither it nor a file of that name in the data directories exists, the
 * standard DirectoryOpus file is used instead and the given name is kept in str_config_missing, so that
 * startup can say so (a mistyped name would otherwise silently load a different configuration).
 */
void get_config_file(buf, suff)
char *buf, *suff;
{
    char given[256], temp[256], *base;
    int len = strlen(str_config_basename), sl = strlen(suff);

    if (len >= sl && !stricmp(str_config_basename + len - sl, suff))
        LStrnCpy(given, str_config_basename, 255);
    else
        StrCombine(given, str_config_basename, suff, 256);
    str_config_missing[0] = 0;
    if (CheckExist(given, NULL) < 0) {
        strcpy(buf, given);
        return;
    }
    strcpy(temp, (base = BaseName(given)) ? base : given);
    if (!(FindSystemFile(temp, buf, 256, SYSFILE_DATA))) {
        StrCombine(temp, "DirectoryOpus", suff, 256);
        if (!(FindSystemFile(temp, buf, 256, SYSFILE_DATA))) {
            if (CheckExist("PROGDIR:S", NULL))
                StrCombine(buf, "PROGDIR:S/DirectoryOpus", suff, 256);
            else
                StrCombine(buf, "S:DirectoryOpus", suff, 256);
        }
        if (config_explicit && stricmp(temp, base ? base : given)) strcpy(str_config_missing, given);
    }
}

/* Brightness (0-255) of colour PEN of the configured palette. */
static int pen_brightness(pen)
int pen;
{
    ULONG *c = &config->new_palette[(pen & 15) * 3];

    return ((299 * (int)(c[0] >> 24) + 587 * (int)(c[1] >> 24) + 114 * (int)(c[2] >> 24)) / 1000);
}

/*
 * Light text on a dark background (a dark theme): let the text pen number TEXT (DrawInfo) be that one of colours 0-2
 * that is easiest to read on pen number BACK. The system's own choice is made for dark text on a light background.
 */
static void fit_text_pen(text, back)
int text, back;
{
    int a, d, b = pen_brightness(scr_drawinfo[back]), best = -1;

    if (pen_brightness(1) <= pen_brightness(0)) return;
    for (a = 0; a < 3; a++)
        if ((d = abs(pen_brightness(a) - b)) > best) {
            best = d;
            scr_drawinfo[text] = a;
        }
}

/*
 * Copy the Workbench screen's "DrawInfo" pens. DrawInfo tells which pen is used for what (text, shine = light
 * edge, shadow = dark edge, fill...). DOpus takes them over but uses its own configured colours for the 3D
 * edges.
 */
void setup_draw_info()
{
    int a, b;
    struct DrawInfo *drinfo;
    struct Screen *wbscreen;

    mainscreen_tags[SCREENTAGS_DISPLAYID].ti_Data = 0;
    if ((wbscreen = LockPubScreen(NULL))) {
        drinfo = GetScreenDrawInfo(wbscreen);
        b = drinfo->dri_NumPens;
        if (b > NUMDRIPENS) b = NUMDRIPENS;
        for (a = 0; a < b; a++) scr_drawinfo[a] = drinfo->dri_Pens[a];
        FreeScreenDrawInfo(wbscreen, drinfo);
        UnlockPubScreen(NULL, wbscreen);
    }
    scr_drawinfo[SHINEPEN] = config->gadgettopcol;
    scr_drawinfo[SHADOWPEN] = config->gadgetbotcol;
    scr_drawinfo[NUMDRIPENS] = (USHORT)~0;
    fit_text_pen(FILLTEXTPEN, FILLPEN);     /* title bar of the active window */
    fit_text_pen(BARDETAILPEN, BARBLOCKPEN); /* screen title and menus */
}

/*
 * Open xfdmaster.library (decrunching of packed files) only if it is already in memory. FindName() checks the
 * list of loaded libraries; since it is already loaded, OpenLibrary() will not need the disk and may run inside
 * Forbid().
 */
struct Library *OpenXFDlib(void)
{
    if (xfdMasterBase == NULL) {
        Forbid();
        if (FindName(&SysBase->LibList, "xfdmaster.library")) {
            xfdMasterBase = (struct xfdMasterBase *)OpenLibrary("xfdmaster.library", 38);
            if (((struct Library *)xfdMasterBase)->lib_Version < 38) {
                CloseLibrary((struct Library *)xfdMasterBase);
                xfdMasterBase = NULL;
            }
        }
        Permit();
    }
    return (struct Library *)xfdMasterBase;
}

/*
 * Open xadmaster.library (archives: lha, zip, tar...) only if it is already in memory - same pattern as
 * OpenXFDlib(). Started with -X or the FORCEOPENXAD tool type, it is opened (and loaded) at start-up instead.
 * (OpenLibrary() with version 4 already refuses older versions.)
 */
struct Library *OpenXADlib(void)
{
    if (xadMasterBase == NULL) {
        Forbid();
        if (FindName(&SysBase->LibList, "xadmaster.library"))
            xadMasterBase = (struct xadMasterBase *)OpenLibrary("xadmaster.library", 4);
        Permit();
    }
    return (struct Library *)xadMasterBase;
}

/*
 * Like OpenXADlib(), but load xadmaster.library from disk if it is not in memory yet: for the cases where the
 * user clearly wants to look into a file (a path that is a file or lies inside an archive, a double-click on an
 * archive). Once opened it stays open until DOpus quits; if it is not installed, loading is tried only once.
 */
struct Library *LoadXADlib(void)
{
    static int tried;

    if (!OpenXADlib() && !tried) {
        tried = 1;
        xadMasterBase = (struct xadMasterBase *)OpenLibrary("xadmaster.library", 4);
    }
    return (struct Library *)xadMasterBase;
}
/* Our own atoi(): the program is linked without the full C library, dos.library's StrToLong() does the work. */
int atoi(const char *str)
{
    LONG ret;

    StrToLong((STRPTR)str, &ret);

    return ret;
}
