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
 * main.c - ConfigOpus: start-up, the two user interface layouts, configuration exchange with DirectoryOpus,
 * undo
 *
 * ConfigOpus is a separate program (a "module", see Program/launchexternal.c). DirectoryOpus starts it with the
 * number of its own copy as argument; ConfigOpus then finds DirectoryOpus's config port ("dopus4_config<n>")
 * and fetches the configuration from it (getconfig(): the message carries POINTERS to DirectoryOpus's own data
 * - both programs share memory, there is no protection on the Amiga). When the user is done, giveconfig() hands
 * the changed configuration back. Started on its own (from a Shell) it reads/writes DirectoryOpus.CFG directly.
 *
 * Each configuration page is a function with its own event loop: dooperationconfig() (main1.c),
 * dosystemconfig(), dogadgetconfig() (main2.c, buttons), domenuconfig(), dodriveconfig() (main4.c),
 * dofiletypeconfig() (main5.c), dohotkeysconfig() (main8.c), doscreenconfig() (screen.c), dooptionsconfig()
 * (options.c), dokeysconfig() (keyspage.c). Two layouts choose between the pages: the classic one (a main
 * screen with a button per page, classic_loop()) and the menu layout (no main screen, a Pages menu,
 * menu_loop()); see ENV:DirectoryOpus_ConfigUI.
 *
 * Undo: before a page changes anything, makeundo() copies the parts of the configuration it may change; Cancel
 * calls doundo() to put the copy back.
 */

#include "config.h"
#include "cfgra.h"

#define LIB_VER 22
#define LIB_REV 20

int CXBRK(void);
void chkabort(void);

/* SAS/C Ctrl-C hooks disabled (as in the main program). */
int CXBRK(void)
{
    return (0);
} /* Disable Lattice CTRL/C handling */
void chkabort(void)
{
    return;
}

int onworkbench = 0;

/* Main screen: gadget numbers of the second column (the first one: CFG_GADGET..CFG_CANCEL) */
#define MAINGAD_OPTIONS 11
#define MAINGAD_KEYS    12
#define MAINGAD_FCOL    13

static int cfg_noask; /* the close gadget has already asked what to do with the changes */
static struct ConfigUndo *g_undo;
static char g_oldconfigname[256];

/* Mode-dependent static data: which labels/tables/menu links exist in the classic and in the menu layout. */
/* Adjust the page lists and menus for the chosen layout (some pages are merged in the menu layout). */
static void apply_ui_mode()
{
    sys_merged = !cfg_classic; /* menu layout: Show pattern is part of the Modules page */
    systemgads[SYS_SHOWPATTERN] = sys_merged ? "" : cfg_string[STR_SYSTEM_AMIGADOS + 5];
    systemgadgets[SYS_MODULES] = sys_merged ? sys_modulesgadgets : NULL;
    screengadgets[SCREEN_SLIDERS] =
        sys_merged ? "" : cfg_string[STR_SCREEN_SLIDERS]; /* Sliders: merged into the Arrows page */
    screengadgets[SCREEN_ARROWS] = sys_merged ? cfg_string[STR_SCREEN_ARROWSLIDERS] : cfg_string[STR_COLOR_ARROWS];
    scrtext[0].IText = screengadgets[SCREEN_ARROWS];
    neatstuffmenu.NextMenu = PAGESNEXT;
    classmenu.NextMenu = PAGESNEXT;
    switchtext.IText = cfg_classic ? cfg_string[STR_UI_MENUS] : cfg_string[STR_UI_CLASSIC];
    /* items: 0 Default 1 Open 2 bar 3 Save 4 Save as 5 Open text 6 Save text 7 bar 8 layout switch 9 bar 10 Use 11 Cancel */
    projectitems[4].NextItem =
        cfg_classic ? &projectitems[6]
                    : &projectitems[5]; /* classic: no "Open text..." (needs the menu layout's page handling) */
    projectitems[8].NextItem =
        cfg_classic ? NULL
                    : &projectitems[9]; /* classic: the Configure menu ends with the layout switch (no Use/Cancel) */
    opentexttext.IText = cfg_string[STR_MENU_OPENTEXT];
    savetexttext.IText = cfg_string[STR_MENU_SAVETEXT];
}

/* Page number of entry A of the Pages menu. */
static int page_of_item(a)
int a;
{
    if (a == PAGES_TOP - 3) return (CFG_OPTIONS);
    if (a == PAGES_TOP - 2) return (CFG_KEYS);
    return ((a == PAGES_TOP - 1) ? CFG_FCOL : a);
}

/* ---- the menu layout: no main screen (see comments in the loop) ---- */
/*
 * The menu layout: open the last used page, run its loop; when the page returns (Okay/Cancel/another page
 * chosen in the Pages menu) open the next one, until the user chooses Use/Save/Cancel or switches the layout.
 */
static void menu_loop()
{
    int page = CFG_GADGET, sub = -1, r, act;
    char pagebuf[16];

    if (GetVar("DirectoryOpus_ConfigPage", pagebuf, sizeof(pagebuf), GVF_GLOBAL_ONLY) > 0) {
        int p = atoi(pagebuf);
        char *dot = strchr(pagebuf, '.');
        if ((p >= 0 && p <= 7) || p == CFG_OPTIONS || p == CFG_KEYS || p == CFG_FCOL) {
            page = p;
            if (dot) sub = atoi(dot + 1);
        }
    }
    FOREVER
    {
        r = 0;
        cfg_noask = 0;
        cfg_cursub = sub;
        remember_page(page, sub);
        curoperation = page;
        ClearMenuStrip(Window); /* the Pages menu leaves out the page that is about to open */
        rebuild_pages_menu(page);
        projectmenu.NextMenu = PAGESNEXT;
        FSSetMenuStrip(Window, &projectmenu);
        pagehash_valid = 0; /* taken at the first message poll of the page */
        cfg_subclick = sub; /* the page opens, then this side button is clicked */
        if (sub >= 0) Signal(FindTask(NULL), 1L << Window->UserPort->mp_SigBit);
        switch (page) {
            case CFG_DRIVE: r = dodriveconfig(); break;
            case CFG_FILETYPE: r = dofiletypeconfig(); break;
            case CFG_GADGET: r = dogadgetconfig(); break;
            case CFG_HOTKEYS: r = dohotkeysconfig(); break;
            case CFG_MENU: r = domenuconfig(); break;
            case CFG_OPERATION: r = dooperationconfig(); break;
            case CFG_SCREEN: r = doscreenconfig(); break;
            case CFG_SYSTEM: r = dosystemconfig(); break;
            case CFG_OPTIONS: r = dooptionsconfig(); break;
            case CFG_KEYS: r = dokeysconfig(); break;
            case CFG_FCOL: r = dofcolconfig(); break;
        }
        curoperation = -1;
        x_off = x_base;
        cfg_subclick = -1;
        /* after a Save (lchanged == 2) only a new edit counts as "changed" again */
        if (r && (lchanged != 2 || cfg_hash_main() != cfg_clean_hash)) lchanged = 1;
        if (cfg_goto == -1) {
            sub = cfg_cursub;
            if (!r) continue; /* reopen the same page and sub-page */
            cfg_goto = CFG_OKAY; /* the page's own Okay = Use. (4.22 reopened the page: there seemed to be no way out) */
            cfg_gosub = sub;
        }
        act = cfg_goto;
        sub = cfg_gosub; /* a menu jump */
        cfg_goto = cfg_gosub = -1;
        if (act == CFG_SWITCH) return; /* switch the layout */
        if (act == CFG_OPENTEXT) {
            do_open_text();
            sub = cfg_cursub;
            continue;
        } /* load a text configuration, then reopen this page */
        if ((act >= 0 && act <= 7) || act == CFG_OPTIONS || act == CFG_KEYS || act == CFG_FCOL) {
            page = act;
            continue;
        } /* open that page (and sub-page) */
        sub = cfg_cursub;
        /* act is CFG_OKAY (Use) or CFG_CANCEL (the page has been applied / rolled back already) */
        if ((act == CFG_CANCEL || !cmdport) && !cfg_noask && cfg_unsaved() && /* edited and not saved */
            !do_request(cfg_string[STR_EXIT_WITHOUT_SAVING], cfg_string[STR_OKAY_TO_QUIT], cfg_string[STR_CANCEL]))
            continue; /* declined: back to the same page */
        if (act == CFG_CANCEL) {
            doundo(g_undo, UNDO_ALL);
            strcpy(configname, g_oldconfigname);
            lchanged = changed = 0;
        }
        doundo(g_undo, 0);
        quit();
    }
}

/* ---- the classic layout: the main screen with a button per page; each page has its side buttons, Okay / Cancel return to the main screen ---- */
/* The classic layout: the main screen with one button per page; each button runs that page's loop. */
static void classic_loop()
{
    ULONG class;
    USHORT code, gadgetid;
    int num;

    showconfigscreen(CFG_MAINMENU);
    FOREVER
    {
        if (cfg_goto == CFG_SWITCH) {
            cfg_goto = -1;
            return;
        } /* Configure -> Menu layout */
        Wait(1 << Window->UserPort->mp_SigBit);
        while (IMsg = getintuimsg()) {
            class = IMsg->Class;
            code = IMsg->Code;
            if (class == GADGETUP || class == GADGETDOWN) gadgetid = ((struct Gadget *)IMsg->IAddress)->GadgetID;
            ReplyMsg((struct Message *)IMsg);
            switch (class) {
                case MENUPICK:
                    if (code == MENUNULL) break;
                    switch ((num = ITEMNUM(code))) {
                        case 0:
                        case 1:
                            if (lchanged && !request(cfg_string[STR_REALLY_DISCARD_CONFIG])) break;
                            if (doload(CFG_MAINMENU, num)) {
                                busy();
                                readhelp();
                                unbusy();
                                close_screen();
                                open_screen();
                                configmsg(CONFIG_NEW_HOTKEY);
                                if (cfg_goto != CFG_SWITCH) showconfigscreen(CFG_MAINMENU);
                            }
                            break;
                    }
                    break;
                case GADGETUP:
                    curoperation = gadgetid;
                    pagehash_valid = 0; /* for the Apply/Discard question of the layout switch */
                    switch (gadgetid) {
                        case CFG_DRIVE:
                            if (dodriveconfig()) lchanged = 1;
                            if (cfg_goto != CFG_SWITCH) showconfigscreen(CFG_MAINMENU);
                            break;
                        case CFG_FILETYPE:
                            if (dofiletypeconfig()) lchanged = 1;
                            if (cfg_goto != CFG_SWITCH) showconfigscreen(CFG_MAINMENU);
                            break;
                        case CFG_GADGET:
                            if (dogadgetconfig()) lchanged = 1;
                            if (cfg_goto != CFG_SWITCH) showconfigscreen(CFG_MAINMENU);
                            break;
                        case CFG_HOTKEYS:
                            if (dohotkeysconfig()) lchanged = 1;
                            if (cfg_goto != CFG_SWITCH) showconfigscreen(CFG_MAINMENU);
                            break;
                        case CFG_MENU:
                            if (domenuconfig()) lchanged = 1;
                            if (cfg_goto != CFG_SWITCH) showconfigscreen(CFG_MAINMENU);
                            break;
                        case CFG_OPERATION:
                            if (dooperationconfig()) lchanged = 1;
                            if (cfg_goto != CFG_SWITCH) showconfigscreen(CFG_MAINMENU);
                            break;
                        case CFG_SCREEN:
                            if (doscreenconfig()) lchanged = 1;
                            if (cfg_goto != CFG_SWITCH) showconfigscreen(CFG_MAINMENU);
                            break;
                        case CFG_SYSTEM:
                            if (dosystemconfig()) lchanged = 1;
                            if (cfg_goto != CFG_SWITCH) showconfigscreen(CFG_MAINMENU);
                            break;
                        case MAINGAD_OPTIONS:
                            curoperation = CFG_OPTIONS;
                            if (dooptionsconfig()) lchanged = 1;
                            if (cfg_goto != CFG_SWITCH) showconfigscreen(CFG_MAINMENU);
                            break;
                        case MAINGAD_KEYS:
                            curoperation = CFG_KEYS;
                            if (dokeysconfig()) lchanged = 1;
                            if (cfg_goto != CFG_SWITCH) showconfigscreen(CFG_MAINMENU);
                            break;
                        case MAINGAD_FCOL:
                            curoperation = CFG_FCOL;
                            if (dofcolconfig()) lchanged = 1;
                            if (cfg_goto != CFG_SWITCH) showconfigscreen(CFG_MAINMENU);
                            break;
                        case CFG_SAVE:
                            dosave(0);
                            lchanged = 2;
                            quit();
                            break;
                        case CFG_OKAY:
                        case CFG_CANCEL:
                            if ((gadgetid == CFG_CANCEL || !cmdport) && cfg_unsaved() &&
                                !do_request(cfg_string[STR_EXIT_WITHOUT_SAVING], cfg_string[STR_OKAY_TO_QUIT],
                                            cfg_string[STR_CANCEL]))
                                break;
                            if (gadgetid == CFG_CANCEL) {
                                doundo(g_undo, UNDO_ALL);
                                strcpy(configname, g_oldconfigname);
                                lchanged = changed = 0;
                            }
                            doundo(g_undo, 0);
                            quit();
                    }
                    curoperation = -1;
            }
        }
        if (cfg_goto == CFG_SWITCH) {
            cfg_goto = -1;
            return;
        }
    }
}


/*
 * ConfigOpus's entry point: open dopus.library (it needs the same configuration code as DirectoryOpus), get the
 * configuration, open the window, run the chosen layout's loop, give the configuration back.
 */
main(argc, argv)
int argc;
char *argv[];
{
    ULONG class;
    USHORT gadgetid, code;
    int num, a;
    char portname[50], rportname[50], oldconfigname[256] /*,oldlanguage[30]*/;
    struct WBStartup *wbmsg;
    struct ConfigUndo *undo;

#ifdef DEBUG
    if (sizeof(struct Config) != CONFIG_STRUCTURE_SIZE) {
        kprintf("invalid config size - %ld - should be %ld\n", sizeof(struct Config), CONFIG_STRUCTURE_SIZE);
        return (0);
    }
#endif

    if (!(DOpusBase = (struct DOpusBase *)OpenLibrary("dopus.library", LIB_VER)) &&
        !(DOpusBase = (struct DOpusBase *)OpenLibrary("dopus:libs/dopus.library", LIB_VER)))
        return (0);

    if (DOpusBase->LibNode.lib_Revision < LIB_REV) {
        CloseLibrary((struct Library *)DOpusBase);
        return (0);
    }

    GfxBase = DOpusBase->GfxBase;
    LayersBase = (struct Library *)DOpusBase->LayersBase;
    IntuitionBase = DOpusBase->IntuitionBase;

    DiskfontBase = OpenLibrary("diskfont.library", 0);
    WorkbenchBase = OpenLibrary("workbench.library", 37);
    IconBase = OpenLibrary("icon.library", 0);

    network = 0;

    Forbid();
    if (FindName(&SysBase->LibList, "services.library") || (FindName(&SysBase->LibList, "multiuser.library"))) {
        network = 1;
        formatgads[8 /* HUX: was 7 */].NextGadget = &formatgads[9 /* HUX: was 8 */];
    }
    Permit();

    if (SysBase->LibNode.lib_Version >= 40)
        version2 = OSVER_40;
    else /*if (SysBase->LibNode.lib_Version==39)*/
        version2 = OSVER_39;
    if (!(GfxBase->ChipRevBits0 & GFXF_AA_ALICE)) {
        systemgadgets[SYS_VIEWPLAY][4].type = CTYPE_SKIP;
    }

    /* ExAll() */

    if (version2 < OSVER_40) {
        systemgadgets[SYS_DIRECTORIES][11].type = CTYPE_SKIP;
    }
    /* Initialized in data.c */
    free_colour_table(NULL);

    help_ok = 1;

    currenthelpname[0] = 0;

    if (!(FindSystemFile("DirectoryOpus.CFG", configname, 256, SYSFILE_DATA))) {
        if (CheckExist("DOpus:S", NULL))
            strcpy(configname, "DOpus:S/DirectoryOpus.CFG");
        else
            strcpy(configname, "s:DirectoryOpus.CFG");
    }

    if (!(FindSystemFile("DirectoryOpus.CLA", classname, 256, SYSFILE_DATA))) classname[0] = 0;

    if (argc) {
        dropboxicon = GetDiskObject(argv[0]);
    }
    else {
        wbmsg = (struct WBStartup *)argv;

        dropboxicon = GetDiskObject(wbmsg->sm_ArgList->wa_Name);

        if (wbmsg->sm_NumArgs > 1) {
            num = atoi(wbmsg->sm_ArgList[1].wa_Name);
            lsprintf(portname, "dopus4_config_port%ld", num);
            if (!(conport = LCreatePort(portname, 20))) quit();
            lsprintf(rportname, "dopus4_config_reply%ld", num);
            Forbid();
            if (!(cmdport = FindPort(rportname))) {
                LDeletePort(conport);
                conport = NULL;
            }
            Permit();
        }
    }
    if (!dropboxicon) dropboxicon = &dropboxobj;

    myproc = (struct Process *)FindTask(0);
    wsave = myproc->pr_WindowPtr;
    myproc->pr_WindowPtr = (APTR)-1;

    for (a = 0; a < 13; a++)
        if (!(functypelist[a] = LAllocRemember(&mainkey, 40, MEMF_CLEAR))) quit();
    functypelist[13] = NULL;

    if (!cmdport && !(config = (struct Config *)AllocMem(sizeof(struct Config), MEMF_CLEAR))) quit();
    getconfig();
    strcpy(oldconfigname, configname);

    appport = LCreatePort(NULL, 0);

    read_strings();
    load_clips();
    readhelp();
    { /* the layout: ENV variable DirectoryOpus_ConfigUI = classic | menu (default classic, the main screen of 4.16) */
        char uibuf[16];
        cfg_classic =
            !(GetVar("DirectoryOpus_ConfigUI", uibuf, sizeof(uibuf), GVF_GLOBAL_ONLY) > 0 && !stricmp(uibuf, "menu"));
        if (GetVar("DirectoryOpus_ConfigShift", uibuf, sizeof(uibuf), GVF_GLOBAL_ONLY) >
            0) { /* how far the pages move left: 0..100 */
            int v = atoi(uibuf);
            if (v >= 0 && v <= 100) cfg_shift = v;
        }
        apply_ui_mode();
    }

    if (config->scrdepth < 2) config->scrdepth += 2;

    if (cfg_classic) cfg_ra = cra_start(); /* ReAction windows, unless the menu layout was chosen */
    open_screen();

    cfg_clean_hash = cfg_hash_main(); /* the configuration as DirectoryOpus (or the file) gave it */
    undo = makeundo(UNDO_ALL);
    giveconfig();
    g_undo = undo;
    strcpy(g_oldconfigname, oldconfigname);
    if (cfg_ra) {
        switch (cra_mainloop()) {
            case ID_CANCEL:
                doundo(g_undo, UNDO_ALL);
                strcpy(configname, g_oldconfigname);
                lchanged = changed = 0; /* fall through */
            case ID_OKAY:
                doundo(g_undo, 0);
                quit();
        }
        cfg_ra = 0; /* ReAction failed (memory, screen too small): go on with the classic windows */
        close_screen();
        open_screen();
    }
    FOREVER
    {
        if (cfg_classic)
            classic_loop();
        else
            menu_loop();            /* each returns only when the layout is to be switched */
        cfg_classic = !cfg_classic; /* Configure -> Classic layout / Menu layout */
        SetVar("DirectoryOpus_ConfigUI", cfg_classic ? "classic" : "menu", -1, GVF_GLOBAL_ONLY | GVF_SAVE_VAR);
        ClearMenuStrip(Window);
        apply_ui_mode();
        projectmenu.NextMenu = PAGESNEXT;
        FSSetMenuStrip(Window, &projectmenu);
        /* the pages re-create their gadgets when they open, so nothing else to rebuild */
    }
    return 0;
}

/* remember the page for the next start (ENV: and ENVARC:); 100 = none (main screen) */
/*
 * Store the current page (and sub-page) in ENV:DirectoryOpus_ConfigPage so ConfigOpus reopens there next time.
 */
void remember_page(page, sub)
int page, sub;
{
    char buf[16];
    if (sub >= 0)
        lsprintf(buf, "%ld.%ld", (long)page, (long)sub);
    else
        lsprintf(buf, "%ld", (long)page);
    SetVar("DirectoryOpus_ConfigPage", buf, -1, GVF_GLOBAL_ONLY | GVF_SAVE_VAR);
}

/* Close everything and end ConfigOpus (telling DirectoryOpus if it was started by it). */
void quit()
{
    if (Window && !cfg_ra) SetBusyPointer(Window);
    if (cmdport) {
        giveconfig();
        configmsg(CONFIG_ALL_DONE);
    }
    else {
        fixcstuff(&cstuff);
        FreeConfig(&cstuff);
        if (config) FreeMem(config, sizeof(struct Config));
    }
    if (myproc) myproc->pr_WindowPtr = wsave;
    if (firstclip) save_clips();
    if (Screen && !onworkbench) ScreenToBack(Screen);
    close_screen();
    FreeStringFile(&stringdata);
    if (conport) LDeletePort(conport);
    if (appport) LDeletePort(appport);
    if (tfont) CloseFont(tfont);
    if (dropboxicon != &dropboxobj) FreeDiskObject(dropboxicon);
    LFreeRemember(&mainkey);
    LFreeRemember(&clipkey);
    LFreeRemember(&gadgetkey);
    LFreeRemember(&tickkey);
    LFreeRemember(&fontkey);
    LFreeRemember(&helpkey);
    LFreeRemember(&buttonkey);
    if (DiskfontBase) CloseLibrary(DiskfontBase);
    if (WorkbenchBase) CloseLibrary(WorkbenchBase);
    if (IconBase) CloseLibrary(IconBase);
    if (muBase) CloseLibrary((struct Library *)muBase);
    CloseLibrary((struct Library *)DOpusBase);
    _exit(0);
}

/* Fetch the configuration from DirectoryOpus (see the file header), or read the file if started alone. */
void getconfig()
{
    struct configconfig *cfg;

    if (cmdport) {
        configmsg(CONFIG_GET_CONFIG);
        cfg = (struct configconfig *)msg.buffer;
        config = cfg->config;
        firsttype = cfg->firsttype;
        firstbank = cfg->firstbank;
        firsthotkey = cfg->firsthotkey;
        typekey = cfg->typekey;
        changed = cfg->changed;
        strcpy(configname, cfg->configname);
        StrConcat(configname, ".CFG", 256);
        strcpy(loadnamebuf, configname);
        Screen = cfg->Screen;
        D(bug("getconfig: Screen = %lx\n", Screen));
    }
    else
        readconfig();
}

/* Hand the (changed) configuration back to DirectoryOpus. */
void giveconfig()
{
    struct configconfig cfg;
    char *ptr;

    if (cmdport) {
        cfg.config = config;
        cfg.firsttype = firsttype;
        cfg.firstbank = firstbank;
        cfg.firsthotkey = firsthotkey;
        cfg.typekey = typekey;
        /* lchanged == 1 only counts if the contents really differ (browsing pages is not a change) */
        cfg.changed = (((lchanged && (lchanged != 1 || cfg_unsaved())) || changed) ? 1 : 0);
        if (lchanged == 2) cfg.changed = 2;
        strcpy(cfg.configname, configname);
        if (ptr = strstri(cfg.configname, ".CFG")) *ptr = 0;
        cfg.Window = Window;
        cfg.Screen = Screen;
        msg.buffer = (char *)&cfg;
        configmsg(CONFIG_HERES_CONFIG);
    }
}

/* Read DirectoryOpus.CFG (or use the defaults). */
void readconfig()
{
    fixcstuff(&cstuff);
    if ((ReadConfig(configname, &cstuff)) != 1) DefaultConfig(&cstuff);
    strcpy(loadnamebuf, configname);
    cstufffix(&cstuff);
}

/* Send command COMMAND to DirectoryOpus's config port and wait for the reply. */
void configmsg(command)
int command;
{
    if (cmdport) {
        msg.msg.mn_Node.ln_Type = NT_MESSAGE;
        msg.msg.mn_ReplyPort = conport;
        msg.msg.mn_Length = (UWORD)sizeof(struct dopusconfigmsg);
        msg.command = command;
        PutMsg(cmdport, (struct Message *)&msg);
        WaitPort(conport);
        GetMsg(conport);
    }
}

/* Fill a ConfigStuff with pointers to ConfigOpus's configuration data (for dopus.library calls). */
void fixcstuff(cstuff)
struct ConfigStuff *cstuff;
{
    cstuff->config = config;
    cstuff->typekey = typekey;
    cstuff->firsttype = firsttype;
    cstuff->firstbank = firstbank;
    cstuff->curbank = curbank;
    cstuff->firsthotkey = firsthotkey;
    if (!Screen && Window && !cfg_ra) {
        config->config_x = Window->LeftEdge;
        config->config_y = Window->TopEdge;
    }
}

/* Copy the pointers back from a ConfigStuff. */
void cstufffix(cstuff)
struct ConfigStuff *cstuff;
{
    config = cstuff->config;
    typekey = cstuff->typekey;
    firsttype = cstuff->firsttype;
    firstbank = cstuff->firstbank;
    curbank = cstuff->curbank;
    firsthotkey = cstuff->firsthotkey;
}

/* Remove the current page's gadgets and clear its area (before another page is shown). */
void cleanconfigscreen()
{
    struct Gadget *gad;
    struct Message *msg;

    FOREVER
    {
        gad = Window->FirstGadget;
        while (gad) {
            if (!(gad->GadgetType & GTYP_SYSGADGET)) {
                RemoveGList(Window, gad, 1);
                break;
            }
            gad = gad->NextGadget;
        }
        if (!gad) break;
    }

    x_off = x_base;
    SetDrMd(rp, JAM2);
    SetAPen(rp, screen_pens[0].pen);
    RectFill(rp, x_off, y_off, x_bot, y_bot);

    SetBPen(rp, screen_pens[1].pen);
    SetBPen(rp, screen_pens[0].pen);

    LFreeRemember(&gadgetkey);
    /* 4.21: the side gadgets (maingad) were just freed; clear_content() (via removetickgads) read the Okay button's
       position from them (MuGuardianAngel: read of freed memory on every page change) */
    maingad = NULL;
    side_okay = side_cancel = -1;
    removetickgads();

    while (msg = GetMsg(Window->UserPort)) ReplyMsg(msg);
}

/* Show the frame of page SCR: title, its side buttons (classic) or Okay button (menu layout). */
void showconfigscreen(scr)
int scr;
{
    cleanconfigscreen();

    switch (scr) {
        case CFG_MAINMENU:
            doscreentitle(cfg_string[STR_CONFIGURATION_MAIN_SCREEN]);
            initsidegads(mainmenugads, 0, 1);
            break;

        case CFG_KEYS:
            initsidegads(optionsgads, 0, 1);
            doscreentitle(cfg_string[STR_KEYS_SCREEN]);
            break;

        case CFG_FCOL:
            initsidegads(optionsgads, 0, 1);
            doscreentitle(cfg_string[STR_FCOL_SCREEN]);
            break;

        case CFG_OPTIONS:
            initsidegads(optionsgads, 0, 1);
            doscreentitle(cfg_string[STR_OPTIONS_SCREEN]);
            break;

        case CFG_OPERATION:
            initsidegads(operationgads, 1, 1);
            doscreentitle(cfg_string[STR_OPERATION_SCREEN]);
            break;

        case CFG_GADGET:
            if (gadgads) {
                AddGadgets(Window, gadgads, NULL, 84, screen_pens[config->gadgettopcol].pen,
                           screen_pens[config->gadgetbotcol].pen, 1);
            }
            initsidegads(gadgetgads, 0, 0);
            maingad[GAD_COPYGADGET].Activation |= GACT_TOGGLESELECT;
            maingad[GAD_SWAPGADGET].Activation |= GACT_TOGGLESELECT;
            maingad[GAD_DELETEGADGET].Activation |= GACT_TOGGLESELECT;
            SetAPen(rp, screen_pens[1].pen);
            UScoreText(rp, cfg_string[STR_LEFT_MOUSE_BUTTON], x_off + 38, y_off + 71, -1);
            BltTemplate((char *)uparrow_data, 0, 2, rp, x_off + 179, y_off + 66, 12, 6);
            UScoreText(rp, cfg_string[STR_RIGHT_MOUSE_BUTTON], x_off + 454, y_off + 75, -1);
            BltTemplate((char *)downarrow_data, 0, 2, rp, x_off + 437, y_off + 70, 12, 6);

        case CFG_MENU:
            if (scr == CFG_MENU) {
                if (menugads) AddGList(Window, menugads, -1, MENUCOUNT + 5 - (HIDDENLINES * 5), NULL);
                initsidegads(menugadgets, 1, 0);
                maingad[MENU_OKAY].Activation &= ~GACT_TOGGLESELECT;
                maingad[MENU_CANCEL].Activation &= ~GACT_TOGGLESELECT;
                AddGList(Window, menuslidergads, -1, 3, NULL);
                AddGadgets(Window, &menuslidergads[1], NULL, 2, screen_pens[config->gadgettopcol].pen,
                           screen_pens[config->gadgetbotcol].pen, 0);
                do3dbox(x_off + 612, y_off + 21, 12, 144 - HIDDENLINES * 8);
                DoArrow(rp, x_off + 612, y_off + 119, 12, 6, screen_pens[config->arrowfg].pen,
                        screen_pens[config->arrowbg].pen, 0);
                DoArrow(rp, x_off + 612, y_off + 127, 12, 6, screen_pens[config->arrowfg].pen,
                        screen_pens[config->arrowbg].pen, 1);
                menusliderimage.PlaneOnOff = config->slidercol;
                FixSliderBody(Window, &menuslidergads[0], 20, 20 - HIDDENLINES, 0);
                FixSliderPot(Window, &menuslidergads[0], 0, 20, 20 - HIDDENLINES, 2);
                do_menuscreen_title(STR_MENU_SCREEN);
            }

        case CFG_DRIVE:
            if (scr == CFG_DRIVE) {
                if (drivegads) AddGList(Window, drivegads, -1, DRIVECOUNT, NULL);
                initsidegads(drivegadgets, 1, 0);
                maingad[DRIVE_GETDRIVES].Activation &= ~GACT_TOGGLESELECT;
                maingad[DRIVE_OKAY].Activation &= ~GACT_TOGGLESELECT;
                maingad[DRIVE_CANCEL].Activation &= ~GACT_TOGGLESELECT;
                do_menuscreen_title(STR_DRIVE_SCREEN);
            }
            dogadgetinfo(NULL);
            break;

        case CFG_FILETYPE:
            initsidegads(filetypeactiongadgets, 1, 0);
            maingad[FILETYPE_NEW].Activation &= ~GACT_TOGGLESELECT;
            maingad[FILETYPE_OKAY].Activation &= ~GACT_TOGGLESELECT;
            maingad[FILETYPE_CANCEL].Activation &= ~GACT_TOGGLESELECT;
            doscreentitle(cfg_string[STR_FILETYPE_SCREEN]);
            setuplist(&filetypeactionlist, 12, 14);
            filetypeactionlist.itemselected = -1;
            AddListView(&filetypeactionlist, 1);
            dogadgetinfo(NULL);
            break;

        case CFG_SCREEN:
            initsidegads(screengadgets, 1, 1);
            doscreentitle(cfg_string[STR_SCREEN_SCREEN]);
            break;

        case CFG_SYSTEM:
            initsidegads(systemgads, 1, 1);
            doscreentitle(cfg_string[STR_SYSTEM_SCREEN]);
            break;

        case CFG_HOTKEYS:
            initsidegads(hotkeysgadgets, 1, 0);
            maingad[HOTKEYS_NEWHOTKEY].Activation &= ~GACT_TOGGLESELECT;
            maingad[HOTKEYS_OKAY].Activation &= ~GACT_TOGGLESELECT;
            maingad[HOTKEYS_CANCEL].Activation &= ~GACT_TOGGLESELECT;
            doscreentitle(cfg_string[STR_HOTKEYS_SCREEN]);
            setuplist(&hotkeyslist, 12, 14);
            hotkeyslist.itemselected = -1;
            hotkeyslist.items = NULL;
            hotkeyslist.topitem = 0;
            AddListView(&hotkeyslist, 1);
            dogadgetinfo(NULL);
            break;
    }
    if (scr == CFG_MAINMENU)
        strcpy(currenthelpname, cfg_string[STR_MAIN_MENU]);
    else if (scr == CFG_OPTIONS) /* 4.21: the Options/Keys pages (20, 22) read past the 14 entries of mainmenugads[] */
        strcpy(currenthelpname, cfg_string[STR_OPTIONS_SCREEN]);
    else if (scr == CFG_KEYS)
        strcpy(currenthelpname, cfg_string[STR_KEYS_SCREEN]);
    else if (scr == CFG_FCOL)
        strcpy(currenthelpname, cfg_string[STR_FCOL_SCREEN]);
    else if (scr >= 0 && scr < 13 && mainmenugads[scr])
        strcpy(currenthelpname, mainmenugads[scr]);
    else
        currenthelpname[0] = 0;
}

/*
 * Create the column of page/sub-page buttons at the side (GADS = texts; TOGGLE = they stay pressed; VERT =
 * column).
 */
void initsidegads(gads, toggle, vert)
char **gads;
int toggle, vert;
{
    int num, a, x, y, x1, ac, dn, gnum, rnum, w, h, okayid = -1, cancelid = -1, subgroup;
    struct Gadget *gadbuf;

    if (!gads) return;

    for (num = 0, rnum = 0;; rnum++) {
        if (!gads[rnum]) break;
        if (gads[rnum][0]) ++num;
    }

    if (!(gadbuf = LAllocRemember(&gadgetkey, sizeof(struct Gadget) * num, MEMF_CLEAR))) quit();
    subgroup = !cfg_classic && (gads == operationgads || gads == screengadgets ||
                                gads == systemgads); /* sub-pages are reached through the Pages menu now */

    h = 12;
    if (vert) {
        x = x_base + 8;
        y = y_off + 4;
        w = 112;
    }
    else {
        dn = rnum / 5;
        if (dn * 5 == rnum) --dn;
        ac = rnum - dn * 5;
        w = 104;
        x1 = x = ((Window->Width - (ac * (w + 12))) / 2) - 2;
        y = y_off + 172 - (dn * (h + 2));
    }
    gnum = 0;
    for (a = 0; a < rnum; a++) {
        if (gads[a][0]) {
            gadbuf[gnum].NextGadget = (gnum < num - 1) ? &gadbuf[gnum + 1] : NULL;
            gadbuf[gnum].LeftEdge = x;
            gadbuf[gnum].TopEdge = y;
            gadbuf[gnum].Width = w;
            gadbuf[gnum].Height = h;
            gadbuf[gnum].Flags = GFLG_GADGHCOMP;
            gadbuf[gnum].Activation = GACT_RELVERIFY;
            if (toggle) gadbuf[gnum].Activation |= GACT_TOGGLESELECT;
            gadbuf[gnum].GadgetType = GTYP_BOOLGADGET;
            gadbuf[gnum].GadgetID = gnum;
            { /* Okay stays (= apply the page, stay on it). Cancel and the sub-page buttons are hidden: the gadgets still exist (their
                   indices are the IDs the page code uses, and the Pages menu "clicks" them), but are moved far out of the window. */
                int isokay = (cfg_string[STR_OKAY] && !strcmp(gads[a], cfg_string[STR_OKAY]));
                int iscancel = (cfg_string[STR_CANCEL] && !strcmp(gads[a], cfg_string[STR_CANCEL]));
                if (isokay) okayid = gnum;
                if (iscancel) cancelid = gnum;
                if (!cfg_classic && ((iscancel && gads != editfuncgads) || (subgroup && !isokay)))
                    gadbuf[gnum].LeftEdge = -4000; /* the function editor keeps its Cancel: it is not a page */
            }
            ++gnum;
        }
        if (vert) {
            y += (h + 2);
            if (gads == mainmenugads && a == 12) { /* main screen: the rest goes into a second column */
                x += w + 16;
                y = y_off + 4;
            }
        }
        else {
            x += (w + 16);
            if (x > (Window->Width - 10 - w)) {
                x = x1;
                y += (h + 2);
            }
        }
    }
    SetAPen(rp, screen_pens[1].pen);
    AddGadgetBorders(&gadgetkey, gadbuf, gnum, screen_pens[config->gadgettopcol].pen,
                     screen_pens[config->gadgetbotcol].pen);
    AddGadgets(Window, gadbuf, gads, num, screen_pens[config->gadgettopcol].pen, screen_pens[config->gadgetbotcol].pen,
               1);
    maingad = gadbuf;
    side_okay = okayid;
    side_cancel = cancelid;
    side_count = gnum;
}

/*
 * Create a page made of check boxes, radio buttons, string and number gadgets from a ConfigGadget table (GADS),
 * reading their state from the configuration flag byte(s) FLAG/FLAG2. Most option pages are built this way.
 */
void inittickgads(gads, flag, flag2)
struct ConfigGadget *gads;
int flag, flag2;
{
    int num, a, y, gad, last, lasty, dy, xp, yp, fl, b;
    char **namearray;
    struct StringInfo *sinfo;

    removetickgads();
    if (!gads) return;
    if (!cfg_classic && (curoperation == CFG_OPERATION || curoperation == CFG_SYSTEM || curoperation == CFG_SCREEN))
        x_off =
            x_base -
            CFG_SHIFT; /* menu layout: no side button column, so these sub-pages move left (undone by removetickgads) */

    num = 0;
    for (a = 0;; a++) {
        if (!gads[a].type) break;
        if (gads[a].type != CTYPE_TEXT && gads[a].type != CTYPE_SKIP) ++num;
    }

    if (!num) return;

    if (!(tickgad = LAllocRemember(&tickkey, sizeof(struct Gadget) * num, MEMF_CLEAR)) ||
        !(namearray = LAllocRemember(&tickkey, num * 4, MEMF_CLEAR)))
        return;

    y = y_off + 46;
    lasty = y;
    gad = 0;
    dy = 0;

    SetAPen(rp, screen_pens[1].pen);

    for (a = 0;; a++) {
        if (!gads[a].type) break;
        if (gads[a].type == CTYPE_SKIP) continue;
        switch (gads[a].type) {
            case CTYPE_MOVE:
                y = y_off + (gads[a].x - 12);
                dy = 0;
                break;
            case CTYPE_MOVEREL: dy = gads[a].x; break;
            case CTYPE_TEXT:
                if (gads[a].x < 0)
                    xp = x_off + 158;
                else
                    xp = x_off + (gads[a].x - 2);
                if (gads[a].y < 0) {
                    yp = y + 8;
                    dy = 13;
                }
                else {
                    yp = y_off + (gads[a].y - 12);
                    if (gads[a].value == 1) {
                        y = yp - 8;
                        dy = 13;
                    }
                    else
                        dy = 0;
                }
                if (gads[a].nameentry > -1) UScoreText(rp, cfg_string[gads[a].nameentry], xp, yp, -1);
                break;
            case CTYPE_GAD:
            case CTYPE_RAD:
            case CTYPE_MRAD:
                if (gads[a].nameentry > -1)
                    namearray[gad] = cfg_string[gads[a].nameentry];
                else
                    namearray[gad] = (char *)-1;
                tickgad[gad].NextGadget = (gad < num - 1) ? &tickgad[gad + 1] : NULL;
                if (gads[a].type == CTYPE_GAD) {
                    if (gads[a].w < 0)
                        tickgad[gad].Width = 26;
                    else
                        tickgad[gad].Width = gads[a].w;
                    if (gads[a].h < 0)
                        tickgad[gad].Height = 11;
                    else
                        tickgad[gad].Height = gads[a].h;
                    tickgad[gad].GadgetRender = checkoffimage;
                    tickgad[gad].SelectRender = checkonimage;
                    tickgad[gad].MutualExclude = GAD_CHECK;
                    if (gads[a].x < 0)
                        xp = x_off + 156;
                    else
                        xp = x_off + (gads[a].x - 2);
                    if (gads[a].y < 0) {
                        yp = y;
                        dy = 13;
                    }
                    else {
                        yp = y_off + (gads[a].y - 12);
                        dy = 0;
                    }
                    tickgad[gad].Activation = RELVERIFY | TOGGLESELECT;
                }
                else {
                    if (gads[a].w < 0)
                        tickgad[gad].Width = 15;
                    else
                        tickgad[gad].Width = gads[a].w;
                    if (gads[a].h < 0)
                        tickgad[gad].Height = 7;
                    else
                        tickgad[gad].Height = gads[a].h;
                    tickgad[gad].GadgetRender = (APTR)buttonoffimage;
                    tickgad[gad].SelectRender = (APTR)buttononimage;
                    tickgad[gad].MutualExclude = GAD_RADIO;
                    if (gads[a].x < 0)
                        xp = x_off + 158;
                    else
                        xp = x_off + (gads[a].x - 2);
                    if (gads[a].y < 0) {
                        yp = y;
                        dy = 10;
                    }
                    else {
                        yp = y_off + (gads[a].y - 12);
                        dy = 0;
                    }
                    tickgad[gad].Activation = GADGIMMEDIATE | TOGGLESELECT;
                }
                tickgad[gad].LeftEdge = xp;
                tickgad[gad].TopEdge = yp;
                tickgad[gad].Flags = GADGIMAGE | GADGHIMAGE;
                if (gads[a].value == 0)
                    fl = flag;
                else if (gads[a].value == 1)
                    fl = flag2;
                if (gads[a].type == CTYPE_MRAD) {
                    b = gads[a].mutualex & (~gads[a].bit);
                    if (!(fl & b)) tickgad[gad].Flags |= SELECTED;
                }
                else if (gads[a].type == CTYPE_RAD && (fl & (gads[a].mutualex | gads[a].bit)) != gads[a].bit)
                    ; /* BIT can be several bits */
                else if (fl && fl & gads[a].bit)
                    tickgad[gad].Flags |= SELECTED;
                tickgad[gad].GadgetType = BOOLGADGET;
                tickgad[gad].GadgetID = GAD_BASE + (gads[a].value * 4000) + gads[a].bit;
                tickgad[gad].UserData = (APTR)&gads[a];
                gads[a].gad = &tickgad[gad];
                last = gads[a].type;
                ++gad;
                break;
            case CTYPE_STR:
                if (gads[a].y == -2)
                    y = lasty;
                else {
                    if (last == CTYPE_GAD || gads[a].type == CTYPE_RAD || gads[a].type == CTYPE_MRAD) ++y;
                    ++y;
                }
                if (gads[a].bit & 4 || gads[a].nameentry == -1)
                    namearray[gad] = (char *)-1;
                else
                    namearray[gad] = cfg_string[gads[a].nameentry];
                tickgad[gad].NextGadget = (gad < num - 1) ? &tickgad[gad + 1] : NULL;
                if (gads[a].bit & 4) {
                    if (gads[a].x < 0)
                        xp = x_off + 338;
                    else
                        xp = x_off + (gads[a].x - 2);
                    if (gads[a].y < 0) {
                        yp = y;
                        dy = 13;
                    }
                    else {
                        yp = y_off + (gads[a].y - 12);
                        dy = 0;
                    }
                }
                else {
                    if (gads[a].x < 0)
                        xp = x_off + 306;
                    else
                        xp = x_off + (gads[a].x - 2);
                    if (gads[a].y < 0) {
                        yp = y;
                        dy = 13;
                    }
                    else {
                        yp = y_off + (gads[a].y - 12);
                        dy = 0;
                    }
                }
                if (gads[a].w < 0) {
                    tickgad[gad].Width = Window->Width - xp - 30;
                    if (gads[a].bit & 4) tickgad[gad].Width -= 2;
                }
                else
                    tickgad[gad].Width = gads[a].w;
                if (gads[a].h < 0)
                    tickgad[gad].Height = 8;
                else
                    tickgad[gad].Height = gads[a].h;
                tickgad[gad].LeftEdge = xp;
                tickgad[gad].TopEdge = yp;
                tickgad[gad].Flags = GFLG_GADGHCOMP | GFLG_STRINGEXTEND | GFLG_TABCYCLE;
                tickgad[gad].Activation = GACT_RELVERIFY | GACT_TOGGLESELECT;
                if (gads[a].bit & 1) tickgad[gad].Activation |= GACT_LONGINT;
                if (gads[a].bit & 4) {
                    tickgad[gad].MutualExclude = 1;
                    ++y;
                }
                tickgad[gad].GadgetType = GTYP_STRGADGET;
                if (sinfo = (struct StringInfo *)LAllocRemember(&tickkey, sizeof(struct StringInfo), MEMF_CLEAR)) {
                    sinfo->Buffer = (STRPTR)LAllocRemember(&tickkey, gads[a].mutualex, MEMF_CLEAR);
                    sinfo->MaxChars = gads[a].mutualex;
                    sinfo->Extension = &stringex;
                }
                tickgad[gad].SpecialInfo = (APTR)sinfo;
                tickgad[gad].GadgetID = STRING_BASE + gad;
                tickgad[gad].UserData = (APTR)&gads[a];
                gads[a].gad = &tickgad[gad];
                last = gads[a].type;
                ++gad;
                break;
            case CTYPE_REQ:
                y = lasty;
                if (gads[a].x < 0)
                    xp = x_off + 302;
                else
                    xp = x_off + (gads[a].x - 2);
                if (gads[a].y < 0) {
                    yp = y - 4;
                    dy = 13;
                }
                else {
                    yp = y_off + (gads[a].y - 12);
                    dy = 0;
                }
                if (gads[a].nameentry > -1)
                    namearray[gad] = cfg_string[gads[a].nameentry];
                else
                    namearray[gad] = (char *)-1;
                tickgad[gad].NextGadget = (gad < num - 1) ? &tickgad[gad + 1] : NULL;
                tickgad[gad].LeftEdge = xp;
                tickgad[gad].TopEdge = yp;
                if (gads[a].w < 0)
                    tickgad[gad].Width = 28;
                else
                    tickgad[gad].Width = gads[a].w;
                if (gads[a].h < 0)
                    tickgad[gad].Height = 14;
                else
                    tickgad[gad].Height = gads[a].h;
                tickgad[gad].Flags = GADGHCOMP;
                tickgad[gad].Activation = RELVERIFY;
                tickgad[gad].GadgetType = BOOLGADGET;
                tickgad[gad].GadgetID = REQ_BASE + gad;
                tickgad[gad].MutualExclude = GAD_GLASS;
                tickgad[gad].UserData = (APTR)&gads[a];
                AddGadgetBorders(&tickkey, &tickgad[gad], 1, screen_pens[config->gadgettopcol].pen,
                                 screen_pens[config->gadgetbotcol].pen);
                doglassimage(&tickgad[gad]);
                gads[a].gad = &tickgad[gad - 1];
                last = gads[a].type;
                ++gad;
                break;
        }
        lasty = y;
        y += dy;
    }
    AddGadgets(Window, tickgad, namearray, num, screen_pens[config->gadgettopcol].pen,
               screen_pens[config->gadgetbotcol].pen, 1);
    tickcount = num;
}

/* Remove the gadgets made by inittickgads(). */
void removetickgads()
{
    if (tickgad && tickcount) {
        RemoveGList(Window, tickgad, tickcount);
        tickgad = NULL;
        tickcount = 0;
    }
    LFreeRemember(&tickkey);
    x_off = x_base; /* a sub-page may have shifted the content left: back to the normal origin */
    clear_content();
}

/* Clear the content area of a page.  Classic layout: everything right of the side button column.  Menu layout: the whole width, but the
   "Okay" button (drawn straight into the window when it was created, so it cannot be refreshed) is left alone: four rectangles around it. */
/* Clear the page area (but not the Okay button in the menu layout). */
void clear_content()
{
    SetAPen(rp, screen_pens[0].pen);
    if (cfg_classic || side_okay < 0 || !maingad || maingad[side_okay].LeftEdge < 0) {
        RectFill(rp, x_base + 122, y_off + 1, x_bot, y_bot);
        return;
    }
    {
        /* exactly the gadget: its border is inside it, and a margin would keep leftovers of the last page */
        int ox = maingad[side_okay].LeftEdge, oy = maingad[side_okay].TopEdge;
        int ow = maingad[side_okay].Width, oh = maingad[side_okay].Height;

        RectFill(rp, x_base, y_off + 1, x_bot, oy - 1); /* above */
        RectFill(rp, x_base, oy, ox - 1, oy + oh - 1);  /* left of it */
        RectFill(rp, ox + ow, oy, x_bot, oy + oh - 1);  /* right of it */
        RectFill(rp, x_base, oy + oh, x_bot, y_bot);    /* below */
    }
}

/* A gadget made by inittickgads() was clicked: update the configuration flag(s) it stands for. */
processtickgad(gads, flag, sel, num)
struct ConfigGadget *gads;
int flag, sel, num;
{
    int a, ref = 0, hitgad = -1;
    struct Gadget *gad;

    for (a = 0;; a++) {
        if (!gads[a].type) break;
        if (num == -1 || gads[a].value == num) {
            if (gads[a].type == CTYPE_GAD || gads[a].type == CTYPE_RAD || gads[a].type == CTYPE_MRAD) {
                if (gads[a].bit == sel) {
                    hitgad = a;
                    break;
                }
            }
        }
    }

    flag = 0;
    for (a = 0;; a++) {
        if (!gads[a].type) break;
        if (num == -1 || gads[a].value == num) {
            gad = gads[a].gad;
            if (gads[a].type == CTYPE_GAD || gads[a].type == CTYPE_RAD || gads[a].type == CTYPE_MRAD) {
                if (a == hitgad) {
                    if (!(gad->Flags & SELECTED) && gads[a].mutualex & sel) {
                        gad->Flags |= SELECTED;
                        ref = 1;
                    }
                }
                else {
                    if (gad->Flags & SELECTED) {
                        if (gads[a].type == CTYPE_MRAD) {
                            if (gads[a].mutualex & sel) {
                                gad->Flags &= ~SELECTED;
                                ref = 1;
                            }
                        }
                        else if (gads[hitgad].mutualex & gads[a].bit) {
                            gad->Flags &= ~SELECTED;
                            ref = 1;
                        }
                    }
                }
                if (gads[a].type != CTYPE_MRAD && gad->Flags & SELECTED) flag |= gads[a].bit;
            }
            else if (gads[a].type == CTYPE_STR) {
                if (gads[a].buffer) {
                    if (gads[a].bit & 2) CheckHexGad(gad, Window, 0, 0xff);
                    strcpy(gads[a].buffer, (char *)((struct StringInfo *)gad->SpecialInfo)->Buffer);
                }
            }
        }
    }
    if (ref) RefreshGList(tickgad, Window, NULL, tickcount);
    return (flag);
}

/* Save the parts of the configuration that the current page can change (TYPE says which), for doundo(). */
struct ConfigUndo *makeundo(type)
int type;
{
    struct ConfigUndo *undo;
    struct DOpusRemember *key;
    struct dopusgadgetbanks *bank, *newbank, *curbank;
    struct dopushotkey *hotkey, *newhotkey, *curhotkey;
    int a;

    key = NULL;
    if (!(undo = LAllocRemember(&key, sizeof(struct ConfigUndo), MEMF_CLEAR))) return (0);
    if (type & UNDO_MAIN) undo->config = (struct Config *)getcopy((char *)config, sizeof(struct Config), &key);
    if (type & UNDO_GADGET) {
        bank = firstbank;
        curbank = NULL;
        while (bank) {
            if (newbank = (struct dopusgadgetbanks *)getcopy((char *)bank, sizeof(struct dopusgadgetbanks), &key)) {
                newbank->next = NULL;
                copygadgets(bank, newbank, &key);
                if (curbank)
                    curbank->next = newbank;
                else
                    undo->firstbank = newbank;
                curbank = newbank;
            }
            bank = bank->next;
        }
    }
    if (type & UNDO_MENU && (undo->menu = (struct newdopusfunction *)getcopy(
                                 (char *)config->menu, sizeof(struct newdopusfunction) * MENUCOUNT, &key))) {
        for (a = 0; a < MENUCOUNT; a++) {
            undo->menu[a].name = getcopy(config->menu[a].name, -1, &key);
            undo->menu[a].function = getcopy(config->menu[a].function, -1, &key);
        }
        for (a = 0; a < 5; a++) strcpy(undo->menutit[a], config->menutit[a]);
    }
    if (type & UNDO_DRIVE && (undo->drive = (struct dopusfunction *)getcopy(
                                  (char *)config->drive, sizeof(struct dopusfunction) * DRIVECOUNT, &key))) {
        for (a = 0; a < DRIVECOUNT; a++) undo->drive[a].function = getcopy(config->drive[a].function, -1, &key);
    }
    if (type & UNDO_FILETYPE) copyfiletypes(firsttype, &undo->firsttype, &key);
    if (type & UNDO_HOTKEYS) {
        hotkey = firsthotkey;
        curhotkey = NULL;
        while (hotkey) {
            if (newhotkey = (struct dopushotkey *)getcopy((char *)hotkey, sizeof(struct dopushotkey), &key)) {
                newhotkey->func.function = getcopy(hotkey->func.function, -1, &key);
                newhotkey->next = NULL;
                if (curhotkey)
                    curhotkey->next = newhotkey;
                else
                    undo->firsthotkey = newhotkey;
                curhotkey = newhotkey;
            }
            hotkey = hotkey->next;
        }
    }
    undo->key = key;
    return (undo);
}

/* Copy all buttons of bank BANK1 into BANK2 (strings duplicated in KEY's memory). */
void copygadgets(bank1, bank2, key)
struct dopusgadgetbanks *bank1, *bank2;
struct DOpusRemember **key;
{
    int a;

    for (a = 0; a < 84; a++) {
        bank2->gadgets[a].name = getcopy(bank1->gadgets[a].name, -1, key);
        bank2->gadgets[a].function = getcopy(bank1->gadgets[a].function, -1, key);
    }
}

/* Copy the whole file type list. */
void copyfiletypes(oldfirst, newfirst, key)
struct dopusfiletype *oldfirst, **newfirst;
struct DOpusRemember **key;
{
    struct dopusfiletype *type, *newtype, *curtype = NULL;
    int a;

    type = oldfirst;
    *newfirst = NULL;
    while (type) {
        if (newtype = (struct dopusfiletype *)getcopy((char *)type, sizeof(struct dopusfiletype), key)) {
            for (a = 0; a < FILETYPE_FUNCNUM; a++) newtype->function[a] = getcopy(type->function[a], -1, key);
            newtype->recognition = getcopy(type->recognition, -1, key);
            newtype->iconpath = getcopy(type->iconpath, -1, key);
            if (curtype)
                curtype->next = newtype;
            else
                *newfirst = newtype;
            curtype = newtype;
            curtype->next = NULL;
        }
        type = type->next;
    }
}

/* Restore the configuration from UNDO (Cancel), or just free the undo data (TYPE 0). */
void doundo(undo, type)
struct ConfigUndo *undo;
int type;
{
    struct DOpusRemember *key;
    struct dopusgadgetbanks *bank, *curbank, *newbank;
    struct dopushotkey *hotkey, *curhotkey, *newhotkey;
    int a;

    if (!undo) return;
    if (!type) {
        key = undo->key;
        LFreeRemember(&key);
    }
    else {
        if (type & UNDO_MENU) {
            for (a = 0; a < MENUCOUNT; a++) freenewfunction(&config->menu[a]);
        }
        if (type & UNDO_DRIVE)
            for (a = 0; a < DRIVECOUNT; a++) freefunction(&config->drive[a]);
        if (type & UNDO_MAIN && undo->config) copyconfigonly(undo->config, config);
        if (type & UNDO_GADGET) {
            freegadgets(firstbank);
            firstbank = NULL;
            bank = undo->firstbank;
            curbank = NULL;
            while (bank) {
                if (newbank = (struct dopusgadgetbanks *)getcopy((char *)bank, sizeof(struct dopusgadgetbanks), NULL)) {
                    newbank->next = NULL;
                    copygadgets(bank, newbank, NULL);
                    if (curbank)
                        curbank->next = newbank;
                    else
                        firstbank = newbank;
                    curbank = newbank;
                }
                bank = bank->next;
            }
        }
        if (type & UNDO_MENU && undo->menu) {
            CopyMem((char *)undo->menu, (char *)config->menu, sizeof(struct newdopusfunction) * MENUCOUNT);
            for (a = 0; a < MENUCOUNT; a++) {
                config->menu[a].name = getcopy(undo->menu[a].name, -1, NULL);
                config->menu[a].function = getcopy(undo->menu[a].function, -1, NULL);
            }
            for (a = 0; a < 5; a++) strcpy(config->menutit[a], undo->menutit[a]);
        }
        if (type & UNDO_DRIVE && undo->drive) {
            CopyMem((char *)undo->drive, (char *)config->drive, sizeof(struct dopusfunction) * DRIVECOUNT);
            for (a = 0; a < DRIVECOUNT; a++) config->drive[a].function = getcopy(undo->drive[a].function, -1, NULL);
        }
        if (type & UNDO_FILETYPE) {
            LFreeRemember(&typekey);
            firsttype = NULL;
            copyfiletypes(undo->firsttype, &firsttype, &typekey);
        }
        if (type & UNDO_HOTKEYS) {
            hotkey = firsthotkey;
            while (hotkey) {
                curhotkey = hotkey->next;
                freestring(hotkey->func.function);
                FreeMem(hotkey, sizeof(struct dopushotkey));
                hotkey = curhotkey;
            }
            firsthotkey = NULL;
            curhotkey = NULL;
            hotkey = undo->firsthotkey;
            while (hotkey) {
                if (newhotkey = (struct dopushotkey *)getcopy((char *)hotkey, sizeof(struct dopushotkey), NULL)) {
                    newhotkey->func.function = getcopy(hotkey->func.function, -1, NULL);
                    newhotkey->next = NULL;
                    if (curhotkey)
                        curhotkey->next = newhotkey;
                    else
                        firsthotkey = newhotkey;
                    curhotkey = newhotkey;
                }
                hotkey = hotkey->next;
            }
        }
    }
}

/* Free a chain of button banks. */
void freegadgets(first)
struct dopusgadgetbanks *first;
{
    struct dopusgadgetbanks *temp;

    while (first) {
        temp = first->next;
        freegadgetbank(first, 1);
        first = temp;
    }
}

/* Free the strings of one bank (and the bank itself if FREE). */
void freegadgetbank(bank, free)
struct dopusgadgetbanks *bank;
int free;
{
    int a;

    if (bank) {
        for (a = 0; a < GADCOUNT; a++) {
            freestring(bank->gadgets[a].name);
            freestring(bank->gadgets[a].function);
        }
        if (free) FreeMem(bank, sizeof(struct dopusgadgetbanks));
    }
}

/* Free the function string of a drive/hotkey function. */
void freefunction(func)
struct dopusfunction *func;
{
    freestring(func->function);
    func->function = NULL;
}

/* Free name and function strings of a button/menu function. */
void freenewfunction(func)
struct newdopusfunction *func;
{
    freestring(func->name);
    func->name = NULL;
    freestring(func->function);
    func->function = NULL;
}

/* Allocate a copy of SIZE bytes of OBJECT in KEY's memory. */
char *getcopy(object, size, key)
char *object;
int size;
struct DOpusRemember **key;
{
    char *newobject;

    if (!object) return (NULL);
    if (size == -1) size = strlen(object) + 1;
    if (key)
        newobject = (char *)LAllocRemember(key, size, MEMF_CLEAR);
    else
        newobject = AllocMem(size, MEMF_CLEAR);
    if (newobject) CopyMem((char *)object, (char *)newobject, size);
    return (newobject);
}

/* Build a string from several parts (variable arguments ended by NULL). */
void makestring(char *buf, ...)
{
    va_list ap;
    char *ptr;
    struct Gadget *gad, *first = NULL;
    struct ConfigGadget *cgad;

    if (!tickgad) return;
    gad = tickgad;

    va_start(ap, buf);
    while (buf && gad) {
        if (gad->GadgetType == STRGADGET) {
            cgad = (struct ConfigGadget *)gad->UserData;
            cgad->buffer = buf;
            ptr = (char *)((struct StringInfo *)gad->SpecialInfo)->Buffer;
            strcpy(ptr, buf);
            RefreshStrGad(gad, Window);
            if (!first) first = gad;
            buf = (char *)va_arg(ap, char *);
        }
        gad = gad->NextGadget;
    }
    if (first) ActivateStrGad(first, Window);
}

/* Ask for a line of text in a requester (BUF, LEN characters). */
getstring(text, buf, len, num)
char *text, *buf;
int len, num;
{
    struct DOpusSimpleRequest req;
    char *gads[3];
    static int rets[2] = { 1, 0 };
    int a;

    gads[0] = cfg_string[STR_OKAY];
    gads[1] = cfg_string[STR_CANCEL];
    gads[2] = NULL;

    req.text = text;
    req.gads = gads;
    req.rets = rets;
    req.hi = screen_pens[config->gadgettopcol].pen;
    req.lo = screen_pens[config->gadgetbotcol].pen;
    req.fg = screen_pens[config->requestfg].pen;
    req.bg = screen_pens[config->requestbg].pen;
    req.strbuf = buf;
    req.strlen = len;
    req.flags = num | SRF_BORDERS | SRF_RECESSHI | SRF_EXTEND;
    req.value = (int)&stringex;
    req.font = NULL;
    req.title = "ConfigOpus";
    busy();
    a = DoSimpleRequest(Window, &req);
    unbusy();
    return (a);
}

/* Requester with TEXT and OK/Cancel; returns 1 for OK. */
request(text)
char *text;
{
    return (do_request(text, cfg_string[STR_OKAY], cfg_string[STR_CANCEL]));
}

/* Requester with TEXT and the buttons POS/NEG. */
do_request(text, pos, neg)
char *text, *pos, *neg;
{
    struct DOpusSimpleRequest req;
    char *gads[3];
    static int rets[2] = { 1, 0 };
    int a;

    gads[0] = pos;
    gads[1] = neg;
    gads[2] = NULL;

    req.text = text;
    req.gads = gads;
    req.rets = rets;
    req.hi = screen_pens[config->gadgettopcol].pen;
    req.lo = screen_pens[config->gadgetbotcol].pen;
    req.fg = screen_pens[config->requestfg].pen;
    req.bg = screen_pens[config->requestbg].pen;
    req.strbuf = NULL;
    req.flags = SRF_BORDERS | SRF_RECESSHI;
    req.font = NULL;
    req.title = "ConfigOpus";
    busy();
    a = DoSimpleRequest(Window, &req);
    unbusy();
    return (a);
}

/* Draw the magnifying glass image on a "file requester" button. */
void doglassimage(gad)
struct Gadget *gad;
{
    int a, o;

    o = rp->FgPen;
    SetDrMd(rp, JAM1);
    SetAPen(rp, screen_pens[config->gadgetbotcol].pen);
    for (a = 0; a < 2; a++) {
        BltTemplate((char *)glass_data[a], 0, 4, rp, gad->LeftEdge + 4, gad->TopEdge + 2, 20, 9);
        SetAPen(rp, screen_pens[config->gadgettopcol].pen);
    }
    SetDrMd(rp, JAM2);
    SetAPen(rp, o);
}

/* Free a string allocated with its exact length + 1. */
void freestring(str)
char *str;
{
    if (str) FreeMem(str, strlen(str) + 1);
}

static char lasttitle[80];

#ifndef DOPUS_BUILDID
#define DOPUS_BUILDID "?"
#endif
/* Show STR in ConfigOpus's window title (plus the build id). */
void doscreentitle(str)
char *str;
{
    static char titlebuf[400]; /* SetWindowTitles keeps the pointer */

    if (str && str != (char *)-1) strcpy(lasttitle, str);
    /* the build id: so a screenshot shows which ConfigOpus produced it; the file: where Save writes to */
    lsprintf(titlebuf, "%s   [b%s]   %s", lasttitle, DOPUS_BUILDID, configname);
    SetWindowTitles(Window, titlebuf, (char *)-1);
}

/* Pages menu support ------------------------------------------------------------------------------------------------------
   Every configuration page is a blocking function with its own event loop, so a menu pick cannot simply "switch" pages.
   * A pick of another PAGE is turned (in getintuimsg(), which all loops read their messages through) into a click on the "Okay" side
     gadget of the page that is showing; the wanted page (and sub-page) is remembered in cfg_goto/cfg_gosub, and while it is pending and
     the loops come round again with no real message, fake Okay clicks (no reply port) are injected until the main loop is reached,
     which then opens the wanted page and clicks its sub-page button (cfg_subclick).
   * A pick of a SUB-PAGE of the page that is already showing is a click on that side button.
   * Use / Cancel (Configure menu) are the same chain, ending in the main loop's quit code. */
static int gadget_attached(g)
struct Gadget *g;
{
    struct Gadget *p;
    for (p = Window->FirstGadget; p; p = p->NextGadget)
        if (p == g) return (1);
    return (0);
}

/* The "Pages" menu lists every page except the one that is showing: relink its items. Call with the menu strip cleared. CURRENT = page number
   (0..4 are in the menu; anything else leaves all five). */
/* Rebuild the Pages menu without the page that is currently open. */
void rebuild_pages_menu(current)
int current;
{
    struct MenuItem *prev = NULL;
    int a;

    pagesmenu.FirstItem = NULL;
    for (a = 0; a < PAGES_TOP; a++) {
        if (page_of_item(a) == current) continue;
        pagesitems[a].NextItem = NULL;
        if (prev)
            prev->NextItem = &pagesitems[a];
        else
            pagesmenu.FirstItem = &pagesitems[a];
        prev = &pagesitems[a];
    }
}

/* FNV hash over everything a page can edit: the config structure, the button banks, the filetypes and the hotkeys.  Taken when a page opens
   and compared when it is left through the Pages menu, to know whether there is anything unapplied to ask about. */
/* FNV-1a hash step over N bytes (a quick fingerprint of the configuration). */
static ULONG hash_bytes(h, p, n)
ULONG h;
UBYTE *p;
int n;
{
    while (n-- > 0) h = (h * 16777619UL) ^ *p++;
    return (h);
}

/* Hash step over a C string (its bytes and the 0), or a marker for a NULL pointer. */
static ULONG hash_str(h, str)
ULONG h;
char *str;
{
    if (!str) return (hash_bytes(h, (UBYTE *)"\xff", 1));
    return (hash_bytes(h, (UBYTE *)str, strlen(str) + 1));
}

/* One button/drive/hotkey function: its fixed fields, then the text its function pointer points to. */
static ULONG hash_func(h, f)
ULONG h;
struct dopusfunction *f;
{
    h = hash_bytes(h, (UBYTE *)f, offsetof(struct dopusfunction, function));
    return (hash_str(h, f->function));
}

/*
 * A fingerprint of the configuration contents (the .CFG part): the Config structure, the button banks, the
 * filetypes and the hotkeys. Strings are hashed by CONTENT, not by pointer: editing a button allocates a new
 * copy of its text (getcopy()), which may land at the old address (same pointer, new text) or at a new one
 * (new pointer, same text after Cancel/undo) - hashing the pointer would miss the first and see a change in
 * the second.
 */
ULONG cfg_hash_main()
{
    ULONG h = 2166136261UL;
    struct dopusgadgetbanks *bank;
    struct dopusfiletype *type;
    struct dopushotkey *hk;
    int a;

    /* Config: everything up to menu[], the menu entries (name + function texts), the drives, then the rest */
    h = hash_bytes(h, (UBYTE *)config, offsetof(struct Config, menu));
    for (a = 0; a < MENUCOUNT; a++) {
        h = hash_str(h, config->menu[a].name);
        h = hash_bytes(h, (UBYTE *)&config->menu[a].pad2,
                       offsetof(struct newdopusfunction, function) - offsetof(struct newdopusfunction, pad2));
        h = hash_str(h, config->menu[a].function);
    }
    h = hash_bytes(h, (UBYTE *)config + offsetof(struct Config, menu) + sizeof(config->menu),
                   offsetof(struct Config, drive) - (offsetof(struct Config, menu) + sizeof(config->menu)));
    for (a = 0; a < DRIVECOUNT; a++) h = hash_func(h, &config->drive[a]);
    h = hash_bytes(h, (UBYTE *)config + offsetof(struct Config, drive) + sizeof(config->drive),
                   sizeof(struct Config) - (offsetof(struct Config, drive) + sizeof(config->drive)));

    for (bank = firstbank; bank; bank = bank->next)
        for (a = 0; a < GADCOUNT; a++) h = hash_func(h, &bank->gadgets[a]);
    for (type = firsttype; type; type = type->next) {
        h = hash_bytes(h, (UBYTE *)type->type,
                       offsetof(struct dopusfiletype, recognition) - offsetof(struct dopusfiletype, type));
        h = hash_str(h, (char *)type->recognition);
        for (a = 0; a < FILETYPE_FUNCNUM; a++) h = hash_str(h, type->function[a]);
        h = hash_str(h, type->iconpath);
    }
    for (hk = firsthotkey; hk; hk = hk->next) {
        h = hash_bytes(h, (UBYTE *)&hk->code, offsetof(struct dopushotkey, func) - offsetof(struct dopushotkey, code));
        h = hash_func(h, &hk->func);
    }
    return (h);
}

/* cfg_hash_main() of the configuration as loaded or last saved: the "unsaved changes?" questions compare with it. */
ULONG cfg_clean_hash;

/*
 * 1 = there are changes that are not in the .CFG file. lchanged alone is not enough: it is set whenever a page
 * is left with Okay, also when nothing was edited (in the menu layout every page switch is such an Okay).
 */
int cfg_unsaved()
{
    return (lchanged == 1 && cfg_hash_main() != cfg_clean_hash);
}

/*
 * Called after a page or sub-page has set itself up. Some set-ups write normalised values into the config
 * (e.g. the Screen mode page forces "default width/height" for Workbench clone modes and limits the depth).
 * BEFORE / BEFORE_MAIN are cfg_hash() / cfg_hash_main() from just before the set-up. If there were no user
 * edits until then, the new state becomes the reference, so the adjustment alone does not count as a change
 * (neither for the page's Apply/Discard question nor for "exit without saving").
 */
void cfg_setup_adjusted(before, before_main)
ULONG before, before_main;
{
    if (pagehash_valid && pagehash == before) pagehash = cfg_hash();
    if (before_main == cfg_clean_hash) cfg_clean_hash = cfg_hash_main();
}

/*
 * A fingerprint of everything a page can edit: the .CFG contents plus the Options and Keys pages' own state
 * (those two save DirectoryOpus.opts themselves). Compared before/after a page to know whether something changed.
 */
ULONG cfg_hash()
{
    ULONG h = cfg_hash_main();

    h = hash_bytes(h, (UBYTE *)&opt_state, sizeof(opt_state)); /* the Options page's own state */
    h = hash_bytes(h, (UBYTE *)keys_ovbuf, sizeof(keys_ovbuf));
    h = hash_bytes(h, (UBYTE *)keys_ovset, sizeof(keys_ovset)); /* ... and the Keys page's */
    h = hash_bytes(h, (UBYTE *)&keys_nrun, sizeof(keys_nrun));
    h = hash_bytes(h, (UBYTE *)keys_runs, keys_nrun * sizeof(struct keys_run));
    h = hash_bytes(h, (UBYTE *)fcol_rules, sizeof(fcol_rules)); /* ... and the File colours page's */
    return (h);
}

/* three buttons: Apply = 1, Discard = 2, Stay = 0 */
/* Requester with three buttons; returns 1, 2 or 0. */
static int do_request3(text, a, b, c)
char *text, *a, *b, *c;
{
    struct DOpusSimpleRequest req;
    char *gads[4];
    static int rets[3] = { 1, 2, 0 };
    int r;

    gads[0] = a;
    gads[1] = b;
    gads[2] = c;
    gads[3] = NULL;
    req.text = text;
    req.gads = gads;
    req.rets = rets;
    req.hi = screen_pens[config->gadgettopcol].pen;
    req.lo = screen_pens[config->gadgetbotcol].pen;
    req.fg = screen_pens[config->requestfg].pen;
    req.bg = screen_pens[config->requestbg].pen;
    req.strbuf = NULL;
    req.flags = SRF_BORDERS | SRF_RECESSHI;
    req.font = NULL;
    req.title = "ConfigOpus";
    busy();
    r = DoSimpleRequest(Window, &req);
    unbusy();
    return (r);
}

/* turn a Pages / Configure menu pick into a gadget click.  PAGE: 0..7 = a page, CFG_OKAY / CFG_CANCEL = Use / Cancel (Configure menu); SUB = sub-page
   or -1.  Leaving a page through the menu follows these rules: a page's own Okay = apply the page and stay; leaving WITHOUT Okay = Cancel, i.e. the
   page's edits are rolled back - so if something has changed (hash differs) we ask Apply / Discard / Stay first.  Apply = click Okay, Discard = click
   the (hidden) Cancel gadget, then the chain goes on to the target.  Returns 0 if the pick must be ignored. */
/* A page was chosen in the Pages menu while another page has unapplied changes: ask Apply / Discard / Stay. */
static int cfg_pickpage(msg, page, sub)
struct IntuiMessage *msg;
int page, sub;
{
    int want = 1, click; /* 1 = Okay, 2 = Cancel */

    if (curoperation == -1) { /* the classic main screen is showing */
        if (page == CFG_SWITCH) {
            cfg_goto = CFG_SWITCH;
            Signal(FindTask(NULL), 1L << Window->UserPort->mp_SigBit);
        }
        return (0); /* every other pick: nothing to do there */
    }

    if (page == curoperation) { /* same page: a sub-page */
        if (sub < 0 || !maingad || sub >= side_count || sub == cfg_cursub || (maingad[sub].Flags & SELECTED) ||
            !gadget_attached(&maingad[sub]))
            return (0);
        select_gadget(&maingad[sub], 1); /* what Intuition's toggle would have shown */
        cfg_cursub = sub;
        remember_page(page, sub);
        msg->Class = IDCMP_GADGETUP;
        msg->Code = 0;
        msg->IAddress = (APTR)&maingad[sub];
        return (1);
    }
    if (page == CFG_CANCEL)
        want = 2; /* Configure -> Cancel: roll this page back, then quit */
    else if (page != CFG_OKAY && pagehash_valid && cfg_hash() != pagehash) { /* leaving a page with unapplied changes */
        int r = do_request3(cfg_string[STR_PAGE_UNAPPLIED], cfg_string[STR_PAGE_APPLY], cfg_string[STR_PAGE_DISCARD],
                            cfg_string[STR_PAGE_STAY]);
        if (r == 0) return (0); /* Stay */
        want = (r == 2) ? 2 : 1;
    }
    click = (want == 2) ? side_cancel : side_okay;
    if (click < 0 || !maingad || !gadget_attached(&maingad[click])) return (0);
    cfg_goto = page;
    cfg_gosub = sub;
    cfg_inject = 8;
    cfg_clickwant = want;
    msg->Class = IDCMP_GADGETUP;
    msg->Code = 0;
    msg->IAddress = (APTR)&maingad[click];
    return (1);
}

/*
 * The window's close gadget. Turns MSG into a click like cfg_pickpage(); returns 0 if there is nothing to do.
 * Classic layout: the same as Cancel of the page (or of the main screen).
 * Menu layout: leave ConfigOpus; if something was changed, ask Use / Discard / Stay first.
 */
static int cfg_close(msg)
struct IntuiMessage *msg;
{
    int page = CFG_OKAY, r;

    if (cfg_classic || curoperation == -1) {
        if (side_cancel < 0 || !maingad || !gadget_attached(&maingad[side_cancel])) return (0);
        msg->Class = IDCMP_GADGETUP;
        msg->Code = 0;
        msg->IAddress = (APTR)&maingad[side_cancel];
        return (1);
    }
    cfg_noask = 0;
    if (cfg_unsaved() || (pagehash_valid && cfg_hash() != pagehash)) {
        if (cmdport)
            r = do_request3(cfg_string[STR_CLOSE_CHANGED], cfg_string[STR_USE], cfg_string[STR_PAGE_DISCARD],
                            cfg_string[STR_PAGE_STAY]);
        else
            r = request(cfg_string[STR_EXIT_WITHOUT_SAVING]) ? 2 : 0; /* started alone: nobody to give them to */
        if (!r) return (0);
        if (r == 2) {
            page = CFG_CANCEL;
            cfg_noask = 1;
        }
    }
    r = cfg_pickpage(msg, page, -1);
    if (!r) cfg_noask = 0;
    return (r);
}

/* Get the next window message; menu choices that switch pages are handled here so every page loop gets them. */
struct IntuiMessage *getintuimsg()
{
    struct IntuiMessage *msg;
    struct MenuItem *item;
    int a;
    char buf[10], c;

    if (!pagehash_valid && Window && config) {
        pagehash = cfg_hash();
        pagehash_valid = 1;
    } /* the state the page opened with (before the first edit) */
    if (!(msg = (struct IntuiMessage *)GetMsg(Window->UserPort))) {
        if (cfg_subclick >= 0 && cfg_goto == -1) { /* a page was just opened on a sub-page: click its side button */
            int sc = cfg_subclick;
            cfg_subclick = -1;
            if (maingad && sc < side_count && !(maingad[sc].Flags & SELECTED) && gadget_attached(&maingad[sc])) {
                select_gadget(&maingad[sc], 1);
                memset(&cfg_fakemsg, 0, sizeof(cfg_fakemsg));
                cfg_fakemsg.Class = IDCMP_GADGETUP;
                cfg_fakemsg.IAddress = (APTR)&maingad[sc];
                return (&cfg_fakemsg);
            }
        }
        if (cfg_goto != -1 && curoperation != -1) { /* a page jump is pending: click Okay again on this level */
            int cid = (cfg_clickwant == 2) ? side_cancel : side_okay;
            if (cfg_inject > 0 && cid >= 0 && maingad && gadget_attached(&maingad[cid])) {
                --cfg_inject;
                memset(&cfg_fakemsg, 0, sizeof(cfg_fakemsg));
                cfg_fakemsg.Class = IDCMP_GADGETUP;
                cfg_fakemsg.IAddress = (APTR)&maingad[cid];
                Signal(FindTask(NULL), 1L << Window->UserPort->mp_SigBit);
                return (&cfg_fakemsg);
            }
            cfg_goto = -1; /* cannot continue (no Okay gadget here): drop the jump */
        }
        return (NULL);
    }
    {
        if (msg->Class == IDCMP_RAWKEY) {
            D(bug("RAWKEY code: %lx\n", msg->Code));
            if (msg->Code == 0x5f && help_ok) {
                doconfighelp();
                ReplyMsg((struct Message *)msg);
                msg = NULL;
            }
            else if (msg->Qualifier & IEQUALIFIER_RCOMMAND && Window->MenuStrip) {
                if (!(msg->Code & 0x80)) {
                    RawkeyToStr(msg->Code, 0, NULL, buf, 10);
                    c = LToUpper(buf[0]);
                    item = Window->MenuStrip->FirstItem;
                    a = 0;
                    while (item) {
                        if (item->Command && c == item->Command) {
                            msg->Class = MENUPICK;
                            msg->Code = a << 5;
                            break;
                        }
                        item = item->NextItem;
                        ++a;
                    }
                }
            }
        }
        else if (msg->Class == IDCMP_CLOSEWINDOW) {
            if (!cfg_close(msg)) {
                ReplyMsg((struct Message *)msg);
                msg = NULL;
            }
        }
        else if (msg->Class == IDCMP_MENUPICK) {
            struct MenuItem *pick =
                (msg->Code != MENUNULL && Window->MenuStrip) ? ItemAddress(Window->MenuStrip, msg->Code) : NULL;
            int page = -1, sub = -1;

            doscreentitle((char *)-1);
            if (pick) { /* which Pages item is it? */
                if (pick >= &pagesitems[0] && pick <= &pagesitems[PAGES_TOP - 1]) {
                    page = page_of_item((int)(pick - &pagesitems[0]));
                }
                else if (pick >= &opsitems[0] && pick <= &opsitems[SUB_OP - 1]) {
                    page = CFG_OPERATION;
                    sub = (int)(pick - &opsitems[0]);
                }
                else if (pick >= &scritems[0] && pick <= &scritems[SUB_SCR - 1]) {
                    page = CFG_SCREEN;
                    sub = (int)(pick - &scritems[0]);
                }
                else if (pick >= &sysitems[0] && pick <= &sysitems[SUB_SYS - 1]) {
                    page = CFG_SYSTEM;
                    sub = (int)(pick - &sysitems[0]);
                }
                else if (pick == &projectitems[8])
                    page = CFG_SWITCH; /* Configure -> classic / menu layout */
                else if (pick == &projectitems[10])
                    page = CFG_OKAY; /* Configure -> Use */
                else if (pick == &projectitems[11])
                    page = CFG_CANCEL; /* Configure -> Cancel */
                else if (pick == &projectitems[5])
                    page = CFG_OPENTEXT; /* Configure -> Open text... (the page is left first) */
            }
            if (pick == &projectitems[6]) {
                do_save_text();
                ReplyMsg((struct Message *)msg);
                msg = NULL;
            } /* Configure -> Save text... */
            else if (page >=
                     0) { /* a page jump (also Operation/Screen/System itself = their first sub-page is NOT forced) */
                if (!cfg_pickpage(msg, page, sub)) {
                    ReplyMsg((struct Message *)msg);
                    msg = NULL;
                }
            }
            else if (Window->MenuStrip == &projectmenu && MENUNUM(msg->Code) == 0) {
                int was = (lchanged || changed);
                a = 0;
                switch (ITEMNUM(msg->Code)) {
                    case 3:
                        dosave(0);
                        a = 1;
                        break;
                    case 4:
                        dosave(1);
                        a = 1;
                        break;
                }
                if (a && was && !lchanged && !changed)
                    lchanged = 2; /* saved: Use afterwards still tells Directory Opus "config changed" */
                if (a) {
                    ReplyMsg((struct Message *)msg);
                    msg = NULL;
                }
            }
        }
        else if (msg->Class == IDCMP_MOUSEMOVE && Window->MenuStrip) {
            if (msg->MouseY > Window->BorderTop && msg->MouseY < Window->Height && msg->MouseX >= 0 &&
                msg->MouseX < Window->Width)
                Window->Flags |= RMBTRAP;
            else
                Window->Flags &= ~RMBTRAP;
        }
    }
    return (msg);
}

/* Open font FONT in SIZE (from disk if needed); FLAGS = fixed-width only. */
struct TextFont *getfont(font, size, flags)
char *font;
int *size, flags;
{
    BPTR lock;
    struct TextFont *tf;
    static struct TextAttr sfont = { NULL, 0, 0, 0 };

    sfont.ta_Name = (STRPTR)font;
    sfont.ta_YSize = *size;
    if ((tf = OpenFont(&sfont)) && tf->tf_YSize == sfont.ta_YSize &&
        (!(tf->tf_Flags & FPF_PROPORTIONAL) || flags != FFLAG_NOPROP))
        return (tf);
    if (tf) CloseFont(tf);
    if (!(lock = Lock("FONTS:", ACCESS_READ))) {
        strcpy(font, "topaz.font");
        *size = 8;
        sfont.ta_YSize = 8;
        return ((OpenFont(&sfont)));
    }
    UnLock(lock);
    if (!DiskfontBase || !(tf = OpenDiskFont(&sfont))) {
        if ((tf = OpenFont(&sfont))) *size = tf->tf_YSize;
    }
    if (!tf || (!tf && flags != FFLAG_8ONLY) || (tf && flags == FFLAG_NOPROP && tf->tf_Flags & FPF_PROPORTIONAL)) {
        if (tf) CloseFont(tf);
        strcpy(font, "topaz.font");
        *size = 8;
        sfont.ta_YSize = 8;
        tf = OpenFont(&sfont);
    }
    return (tf);
}

/* Set NUM colours from 4-bit-per-gun palette PAL (converted to LoadRGB32 format). */
void loadrgb4(scr, pal, num)
struct Screen *scr;
USHORT *pal;
int num;
{
    int a, b;
    ULONG *data;

    if (data = AllocMem(num * 3 * sizeof(ULONG), 0)) {
        for (a = 0, b = 0; a < num; a++) {
            data[b++] = (((pal[a] >> 8) & 0xf) << 28) | 0x0fffffff;
            data[b++] = (((pal[a] >> 4) & 0xf) << 28) | 0x0fffffff;
            data[b++] = ((pal[a] & 0xf) << 28) | 0x0fffffff;
        }
        load_palette(scr, data, num);
        FreeMem(data, num * 3 * sizeof(ULONG));
    }
}

/* Set the screen colours (or keep them for later if there is no screen yet). */
void load_palette(screen, palette, numcols)
struct Screen *screen;
ULONG *palette;
{
    if (!screen) {
        /*if (version2>=OSVER_39)*/ {
            int a, b;

            for (a = 0, b = 0; a < numcols; a++) {
                SetRGB32(&Window->WScreen->ViewPort, screen_pens[a].pen, palette[b++], palette[b++], palette[b++]);
            }
        }
    }
    else /*if (version2>=OSVER_39)*/ {
        ULONG *backup_palette;

        if (backup_palette = AllocMem(((numcols * 3) + 2) * sizeof(ULONG), MEMF_CLEAR)) {
            CopyMem((char *)palette, (char *)&backup_palette[1], (numcols * 3) * sizeof(ULONG));
            backup_palette[0] = numcols << 16;
            backup_palette[(numcols * 3) + 1] = 0;
            LoadRGB32(&screen->ViewPort, backup_palette);
            FreeMem(backup_palette, ((numcols * 3) + 2) * sizeof(ULONG));
        }
    }
}

/* Read the screen colours. */
void get_palette(screen, palette, numcols)
struct Screen *screen;
ULONG *palette;
int numcols;
{
    if (!screen) {
        /*if (version2>=OSVER_39)*/ {
            int a, b;

            for (a = 0, b = 0; a < numcols; a++, b += 3) {
                GetRGB32(Window->WScreen->ViewPort.ColorMap, screen_pens[a].pen, 1, &palette[b]);
            }
        }
    }
    else /*if (version2>=OSVER_39)*/ {
        GetRGB32(screen->ViewPort.ColorMap, 0, numcols, palette);
    }
}

/*
 * Open ConfigOpus's window: on DirectoryOpus's screen if possible, else on its own screen with DirectoryOpus's
 * mode.
 */
void open_screen()
{
    if (!Window) {
        int a;
        struct Screen *wbscreen = NULL, *usescreen;
        char *psname = NULL;
        int usedopusscr = 0;

        onworkbench = 0;
        if (tfont) CloseFont(tfont);
        a = 8;
        tfont = getfont(config->fontbufs[0], &a, FFLAG_8ONLY);
        strcpy(sfont.ta_Name, tfont->tf_Message.mn_Node.ln_Name);

        if (Screen) {
            struct List *psl;
            struct PubScreenNode *psn;

            if (psl = LockPubScreenList()) {
                for (psn = (struct PubScreenNode *)psl->lh_Head; psn->psn_Node.ln_Succ;
                     psn = (struct PubScreenNode *)psn->psn_Node.ln_Succ) {
                    D(bug("PubScreen name: %s\n", psn->psn_Node.ln_Name));
                    if (psn->psn_Screen == Screen) {
                        psname = psn->psn_Node.ln_Name;
                        break;
                    }
                }
                UnlockPubScreenList();
            }
        }
        /* 4.17 final: if DirectoryOpus runs on its own PRIVATE screen (not in the public screen list) and that screen
           is big enough, open on it instead of falling back to Workbench or a new screen of our own. The pens are the
           identity pens (like on our own screen) and the screen already carries the DOpus palette. */
        if (Screen && !psname && Screen->Height > Screen->WBorTop + Screen->Font->ta_YSize + 189 &&
            Screen->Width >= configwin.Width) {
            usescreen = Screen;
            usedopusscr = 1;
            onworkbench = 1; /* shared screen: do not send it to back / do not close pens */
            configscr.Depth = Screen->RastPort.BitMap->Depth;
        }
        else if (1) {
            /*if (version2>=OSVER_39)*/ {
                if (wbscreen = LockPubScreen(psname)) {
                    if (wbscreen->Height > wbscreen->WBorTop + wbscreen->Font->ta_YSize + 189) {
                        int pen, num;
                        struct ColorMap *cm;

                        cm = wbscreen->ViewPort.ColorMap;
                        num = 1 << ((config->scrdepth > 4) ? 4 : config->scrdepth);

                        for (pen = 0; pen < num; pen++) {
                            screen_pens[pen].red = config->new_palette[(pen * 3)];
                            screen_pens[pen].green = config->new_palette[(pen * 3) + 1];
                            screen_pens[pen].blue = config->new_palette[(pen * 3) + 2];
                            if ((screen_pens[pen].pen = ObtainPen(cm, -1, screen_pens[pen].red, screen_pens[pen].green,
                                                                  screen_pens[pen].blue, PEN_EXCLUSIVE)) ==
                                (unsigned char)-1)
                                break;
                            screen_pens[pen].alloc = 1;
                        }

                        if (pen < num)
                            free_colour_table(cm);
                        else
                            onworkbench = 1;
                    }
                }
            }
        }

        if (!usedopusscr) configscr.Depth = config->scrdepth;
        if (cfg_ra && configscr.Height < 256) configscr.Height = 256; /* the ReAction windows are higher */
        if (!onworkbench) {
            /*if (version2 >= OSVER_39)*/ {
                /* 4.21: the new screen must be visible where the user is looking. Reference = the public screen
                   locked above; DOpus makes its own screen private while configuring (checkwindowquit()), so that
                   lock fails and DOpus's screen itself is used; last resort the default public screen. Without a
                   reference BestModeID() picked a native mode, which an RTG-only display (A4000T + graphics card)
                   shows as a black screen. Native reference: best mode on the same monitor (as before); RTG
                   reference: its own mode ID (an RTG mode has no "same monitor" in BestModeID's sense). */
                struct Screen *refscr = wbscreen ? wbscreen : Screen, *defscr = NULL;
                ULONG refmode = INVALID_ID;

                if (!refscr) refscr = defscr = LockPubScreen(NULL);
                if (refscr) refmode = GetVPModeID(&refscr->ViewPort);
                if (defscr) UnlockPubScreen(NULL, defscr);
                if (refmode != INVALID_ID && refmode >= 0x00100000 && !ModeNotAvailable(refmode))
                    scr_taglist[1].ti_Data = refmode;
                else
                    scr_taglist[1].ti_Data = BestModeID( //BIDTAG_NominalWidth, configscr.Width,
                        BIDTAG_DesiredWidth, configscr.Width,
                        BIDTAG_DesiredHeight, configscr.Height, BIDTAG_Depth, configscr.Depth,
                        refmode != INVALID_ID ? BIDTAG_MonitorID : TAG_IGNORE, refmode & MONITOR_ID_MASK, TAG_END);
                D(bug("ConfigOpus refscr: %lx\tRefMode: %lx\tModeID: %lx\n", refscr, refmode, scr_taglist[1].ti_Data));
                if (scr_taglist[1].ti_Data == INVALID_ID) scr_taglist[1].ti_Data = HIRES_KEY;
            }
            theme_fit_title();
            /* a public screen: not every version of window.class opens a window on a private one */
            scr_taglist[2].ti_Tag = cfg_ra ? SA_PubName : TAG_IGNORE;
            while (!(Screen = OpenScreen((struct NewScreen *)&configscr))) {
                if (scr_taglist[2].ti_Tag != TAG_IGNORE) { /* perhaps the name is in use */
                    scr_taglist[2].ti_Tag = TAG_IGNORE;
                    continue;
                }
                if (configscr.Depth <= 2) quit();
                --configscr.Depth;
            }
            /* a system font or title bar higher than usual: the window would not fit, so make the screen higher */
            if (Screen->Height < Screen->WBorTop + Screen->Font->ta_YSize + 189) {
                configscr.Height = Screen->WBorTop + Screen->Font->ta_YSize + 189;
                CloseScreen(Screen);
                if (!(Screen = OpenScreen((struct NewScreen *)&configscr))) quit();
            }
            if (scr_taglist[2].ti_Tag == SA_PubName) PubScreenStatus(Screen, 0);
            ShowTitle(Screen, FALSE);
            usescreen = Screen;
        }
        else if (!usedopusscr)
            usescreen = wbscreen;

        vp = &usescreen->ViewPort;
        config->scrdepth = configscr.Depth;
        screen_depth = configscr.Depth;

        configwin.Screen = usescreen;
        configwin.Height = usescreen->WBorTop + usescreen->Font->ta_YSize + 189;

        configwin.LeftEdge = (usescreen->Width - configwin.Width) >> 1;
        configwin.TopEdge = ((usescreen->Height - configwin.Height - (usescreen->Font->ta_YSize + 1)) >> 1) +
                            usescreen->Font->ta_YSize + 1;

        if (!Screen) {
            if (config->config_x > -1) configwin.LeftEdge = config->config_x;
            if (config->config_y > -1) configwin.TopEdge = config->config_y;
        }

        if (configwin.Width + configwin.LeftEdge > usescreen->Width)
            configwin.LeftEdge = usescreen->Width - configwin.Width;

        if (configwin.Height + configwin.TopEdge > usescreen->Height)
            configwin.TopEdge = usescreen->Height - configwin.Height;

        if (cfg_ra) { /* only a point: see cfgra.h */
            struct NewWindow small = configwin;

            small.LeftEdge = small.TopEdge = 0;
            small.Width = small.Height = 1;
            small.Flags = WFLG_BORDERLESS | WFLG_BACKDROP | WFLG_NOCAREREFRESH;
            small.IDCMPFlags = 0;
            if (!(Window = OpenWindow(&small))) quit();
        }
        else if (!(Window = OpenWindow(&configwin)))
            quit();

        if (!Screen) SetWindowTitles(Window, (char *)-1, configscr.DefaultTitle);

        rp = Window->RPort;
        projectmenu.NextMenu = PAGESNEXT;
        if (!cfg_ra) FSSetMenuStrip(Window, &projectmenu);

        x_off = x_base = Window->BorderLeft;
        y_off = Window->BorderTop;
        x_bot = Window->Width - Window->BorderRight - 1;
        y_bot = Window->Height - Window->BorderBottom - 1;

        if (tfont) SetFont(rp, tfont);
        if (wbscreen) UnlockPubScreen(NULL, wbscreen);
    }

    load_palette(Screen, config->new_palette, 1 << ((screen_depth > 4) ? 4 : screen_depth));

    doradiobuttons();
    fix_gadget_positions();
    if (Screen || cmdport) ScreenToFront(Window->WScreen);
}

/* Close ConfigOpus's window (and its screen) and release its pens. */
void close_screen()
{
    free_colour_table((Window) ? Window->WScreen->ViewPort.ColorMap : NULL);
    if (Window) {
        if (Window->MenuStrip) ClearMenuStrip(Window);
        CloseWindow(Window);
        Window = NULL;
    }
    if (Screen) {
        CloseScreen(Screen);
        Screen = NULL;
    }
    onworkbench = 0;
}

/* Release the pens obtained for the colour pages. */
void free_colour_table(cm)
struct ColorMap *cm;
{
    int a;

    if (/*version2>=OSVER_39 &&*/ cm) {
        for (a = 0; a < 16; a++) {
            if (screen_pens[a].alloc) ReleasePen(cm, screen_pens[a].pen);
        }
    }

    for (a = 0; a < 16; a++) {
        screen_pens[a].pen = a;
        screen_pens[a].alloc = 0;
    }
}

/* The shortcut letter of a gadget text (the character after '_'). */
unsigned char getkeyshortcut(const char *str)
{
    char *c;

    if (c = strchr(str, '_'))
        return LToLower(c[1]);
    else
        return 0;
}
