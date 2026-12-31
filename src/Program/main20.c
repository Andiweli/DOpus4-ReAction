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
 * main20.c - shutting the program down
 *
 * On the Amiga a program must give back EVERYTHING it took: the OS does not track a program's resources and
 * does not clean up after it (AMIGA-PRIMER section 4). quit() therefore undoes main() step by step, roughly in
 * reverse order: stop the helper tasks, close devices and ports, close the window and screen, free memory,
 * unload modules, close every library, and only then exit.
 */

#include "dopus.h"
#include "radialogs.h"
#include <setjmp.h>

extern jmp_buf stk_quit; /* main.c: set while DOpus runs on its own stack */
extern int stk_swapped;
#include <proto/inovamusic.h>
#include <proto/screennotify.h>
#include <proto/sysinfo.h>
#include <proto/locale.h>
#include <proto/multiuser.h>
#define NO_INLINE_STDARG
#include <proto/pm.h>

/*
 * End the program, freeing everything (see the file header). Called from many places, also on fatal errors
 * during start-up, so every step checks whether its resource was really allocated.
 */
void quit()
{
    int a;

    remclock();
    removehotkeys();
    endnotifies();
    if (input_req) {
        CloseDevice((struct IORequest *)input_req);
        LDeleteExtIO((struct IORequest *)input_req);
    }

    if (snm_port) {
        struct Message *msg;
        int tries = 50;

        /*
         * RemWorkbenchClient() fails while screennotify.library has a message out to us that we have not replied.
         * 4.22: so reply what is waiting before every try (nobody else reads the port any more). The old loop only
         * waited: a message that arrived while a requester was open, e.g. the "already running" question, made
         * quit() hang for ever. Delay(10) = 1/5 second; after 10 seconds give up and leave the port allocated,
         * because the library may still send to it (PA_IGNORE: without signalling our task, which is gone then).
         */
        if (ScreenNotifyBase && snm_handle) {
            FOREVER
            {
                while ((msg = GetMsg(snm_port))) ReplyMsg(msg);
                if (RemWorkbenchClient(snm_handle)) {
                    snm_handle = NULL;
                    break;
                }
                if (!--tries) break;
                Delay(10);
            }
        }
        if (snm_handle)
            snm_port->mp_Flags = PA_IGNORE;
        else {
            while ((msg = GetMsg(snm_port))) ReplyMsg(msg);
            LDeletePort(snm_port);
        }
        snm_port = NULL;
    }
    CloseLibrary(ScreenNotifyBase);

    close_rexx_port();

    main_proc->pr_WindowPtr = windowptr_save;
    closedisplay();

    remove_arbiter();

    allocdirbuffers(0);
    D(bug("Freeing special dirs\n"));
    for (a = 0; a < 2; a++) {
        freedir(dopus_specialwin[a], -1);
        if (completion[a].memory) LFreeRemember(&completion[a].memory); // HUX
    }
    if (dir_memory_pool) LibDeletePool(dir_memory_pool);
    for (a = 0; a < NUMFONTS; a++) freefont(a);
    freedynamiccfg();
    freehelp();
    LFreeRemember(&general_key);
    LFreeRemember(&border_key);
    drivebar_free();
    LFreeRemember(&menu_key);
    FreeStringFile(&stringdata);

    /*
     * ConfigOpus and the modules (DOpus_Disk, DOpus_Print, DOpus_Icon) are loaded with LoadSeg() - "load an
     * executable file into memory without running it" - and may stay resident between uses. UnLoadSeg() frees
     * that code.
     */
    if (configopus_segment) UnLoadSeg(configopus_segment);
    for (a = 0; a < 3; a++) {
        if (external_mod_segment[a]) UnLoadSeg(external_mod_segment[a]);
    }

    if (user_appicon) FreeDiskObject(user_appicon); // HUX

    if (nil_file_handle) Close(nil_file_handle);
    UnLock(ramdisk_lock);
    if (func_reselection.reselection_list)
        FreeMem(func_reselection.reselection_list, func_reselection.reselection_size);
    if (count_port) LDeletePort(count_port);
    scrollers_watch(0);
    if (arexx_port) LDeletePort(arexx_port);
    if (general_port) LDeletePort(general_port);
    if (appmsg_port) LDeletePort(appmsg_port);

    if (sortmenu) PM_FreePopupMenu(sortmenu);
    kb_free(); /* run-line functions of DirectoryOpus.opts, keymap.library */
    /*if (IconBase)*/ CloseLibrary(IconBase);
    /*if (DiskfontBase)*/ CloseLibrary(DiskfontBase);
    /*if (WorkbenchBase)*/ CloseLibrary(WorkbenchBase);
    /*if (CxBase)*/ CloseLibrary(CxBase);
    /*if (RexxSysBase)*/ CloseLibrary((struct Library *)RexxSysBase);
    /*if (UtilityBase)*/ CloseLibrary((struct Library *)UtilityBase);
    CloseLibrary(CyberGfxBase);
    CLOSE_PM_LIB;
    CloseLibrary((struct Library *)xfdMasterBase);
    CloseLibrary((struct Library *)xadMasterBase);
    if (sysinfo) {
        FreeSysInfo(sysinfo);
        CloseLibrary(SysInfoBase);
    }
    if (AccountsBase) {
        if (user_info) FreeUserInfo(user_info);
        if (group_info) FreeGroupInfo(group_info);
        CloseLibrary(AccountsBase);
    }
    if (muBase) {
        if (mu_userinfo) muFreeUserInfo(mu_userinfo);
        if (mu_groupinfo) muFreeGroupInfo(mu_groupinfo);
        CloseLibrary((struct Library *)muBase);
    }
    if (MUSICBase) {
        FlushModule();
        CloseLibrary((struct Library *)MUSICBase);
    }
    CloseLocale(locale);
    CloseLibrary(LocaleBase);
    CloseLibrary(DataTypesBase);
    CloseLibrary(AmigaGuideBase);
    CloseLibrary(GadToolsBase);

    /*if (DOpusBase)*/ CloseLibrary((struct Library *)DOpusBase);

    /* Give the Shell its own input/output back (main() replaced them with NIL:). */
    main_proc->pr_CIS = old_pr_cis;
    main_proc->pr_COS = old_pr_cos;
    main_proc->pr_ConsoleTask = old_pr_consoletask;

#ifdef __SASC_60
    __exit(0);
#else
    if (stk_swapped) longjmp(stk_quit, 1); /* back to main(): it switches to the original stack, then exits */
    exit(0);
#endif
}

/* Stop the clock task (it ends itself when it receives TASK_QUIT). */
void remclock()
{
    if (clockmsg_port) {
        dotaskmsg(clockmsg_port, TASK_QUIT, 0, 0, NULL, 0);
        /*DeleteTask(clock_task);*/ clock_task = NULL;
    }
}

/*
 * Stop the hotkey task: send TASK_QUIT, which makes it clean up and then wait forever (Wait(0)); then
 * DeleteTask() removes it. A task may never be removed while it still owns resources, hence this two-step
 * dance.
 */
void removehotkeys()
{
    ra_progressquit();
    if (hotkeymsg_port) {
        dotaskmsg(hotkeymsg_port, TASK_QUIT, 0, 0, NULL, 0);
        DeleteTask(hotkey_task);
        hotkey_task = NULL;
    }
}

/* Close one of the configured fonts (scr_font[]); OpenFont() and CloseFont() must always come in pairs. */
void freefont(num)
int num;
{
    if (scr_font[num]) CloseFont(scr_font[num]);
    bold_purge();
    scr_font[num] = NULL;
}

/* Free the help texts read from DirectoryOpus.HLP. */
void freehelp()
{
    LFreeRemember(&help_key);
    dopus_firsthelp = NULL;
}

/*
 * Free the dynamically allocated parts of the configuration (button banks, file types, hotkeys) through
 * dopus.library's FreeConfig(). fixcstuff()/cstufffix() copy between DOpus's globals and the ConfigStuff
 * structure the library works with.
 */
void freedynamiccfg()
{
    struct ConfigStuff cstuff;

    fixcstuff(&cstuff);
    FreeConfig(&cstuff);
    cstufffix(&cstuff);
}

/*
 * Before closing DOpus's own screen: other programs may have opened windows on it (it is a public screen).
 * Making the screen private (PSNF_PRIVATE) stops new ones; if foreign windows exist the user is asked whether
 * to close them. CloseScreen() fails as long as any window is still open on the screen.
 */
int checkwindowquit()
{
    struct Window *wind, *temp;

    if (!MainScreen) return (1);
    if ((PubScreenStatus(MainScreen, PSNF_PRIVATE) & PSNF_PRIVATE) == 0) {
        busy();
        if (!(simplerequest(globstring[STR_ALIEN_WINDOWS], globstring[STR_CLOSE], str_cancelstring, NULL))) {
            unbusy();
            PubScreenStatus(MainScreen, 0);
            return (0);
        }
        for (wind = MainScreen->FirstWindow; wind;) {
            temp = wind->NextWindow;
            if (wind != Window) CloseWindow(wind);
            wind = temp;
        }
        unbusy();
    }
    return (1);
}

/*
 * Send a command to one of DOpus's helper tasks (clock, hotkey/progress) and wait for the answer. The message
 * lives on our stack - that is only safe because we wait until the task has replied to it. The loop "while
 * (GetMsg(...) != &taskmsg)" skips other replies that may arrive at general_port first.
 */
void dotaskmsg(port, command, value, total, data, flag)
struct MsgPort *port;
int command, value, total;
char *data;
int flag;
{
    if (port) {
        struct dopustaskmsg taskmsg;
        struct MsgPort *raport;

        /* the progress window is a ReAction window with its own process if possible (raprogress.c) */
        if (port == hotkeymsg_port && (raport = ra_progressport(command))) port = raport;

        taskmsg.msg.mn_Node.ln_Type = NT_MESSAGE;
        taskmsg.msg.mn_ReplyPort = general_port;
        taskmsg.msg.mn_Length = (UWORD)sizeof(struct dopustaskmsg);
        taskmsg.command = command;
        taskmsg.value = value;
        taskmsg.total = total;
        taskmsg.data = data;
        taskmsg.flag = flag;
        Forbid();
        PutMsg(port, (struct Message *)&taskmsg);
        Permit();
        /*
         * Wait for OUR message (Jacek Rzeuski 31.03.2000: "to avoid on-copy-exit crashes"). 4.22: WaitPort() inside
         * the loop. When another message came first, the old loop spun without waiting until ours arrived - and at
         * a higher priority than the helper task that answers it never did.
         */
        do WaitPort(general_port);
        while (GetMsg(general_port) != (struct Message *)&taskmsg);
    }
}

/*
 * Close the main window and DOpus's own screen (or the iconified state). A screen cannot close while windows
 * are open on it, so the loop retries every second (Delay(50) = 50 ticks) after telling the user.
 */
void closedisplay()
{
    if (status_iconified)
        cleanupiconify();
    else {
        if (MainScreen) ScreenToBack(MainScreen);
        freedragbuffers();
        Forbid();
        if (Window) {
            if (Window->MenuStrip) ClearMenuStrip(Window);
            if (WorkbenchBase && dopus_appwindow) {
                RemoveAppWindow(dopus_appwindow);
                dopus_appwindow = NULL;
            }
            free_colour_table();
            scrollers_free();
            CloseWindow(Window);
            Window = NULL;
        }
        if (MainScreen) {
            if (!CloseScreen(MainScreen)) {
                simplerequest(globstring[STR_CANNOT_CLOSE_SCREEN], str_okaystring, NULL);
                while (!(CloseScreen(MainScreen))) Delay(50);
            }
            MainScreen = NULL;
        }
        Permit();
    }
}
