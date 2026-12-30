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
 * arbiter.c - the "arbiter" process, which starts DOpus's sub-processes
 *
 * Some DOpus jobs run as separate processes (for example the text viewer windows, view.c): they must have their
 * own stack and may use DOS. Creating a process from the program's own code is a bit tricky on the Amiga:
 * CreateNewProc() wants a "segment list" (the format LoadSeg() produces for a program file). A ProcessStart
 * structure fakes a one-segment list whose code is just a JMP instruction (opcode 0x4ef9) to the C function to
 * run.
 *
 * The arbiter is a small process that does the starting and keeps a list of the processes it started; when the
 * program quits it waits until all of them have finished (ARBITER_REMOVE), so that no process is left running
 * code that is about to be unloaded.
 */

#include "dopus.h"
#include "view.h"
#include <dos/dostags.h>

struct MsgPort *arbiter_reply_port;
struct MsgPort *arbiter_msg_port;
struct ProcessStart *arbiter_seglist;
struct Message arbiter_startup;

#ifdef __MORPHOS__
struct EmulLibEntry GATE_arbiter_process = { TRAP_LIB, 0, (void (*)(void))&arbiter_process };

struct TagItem arbiter_tags[] = { { NP_Entry, (Tag)&GATE_arbiter_process },
                                  { NP_Name, (Tag) "dopus_arbiter" },
                                  { NP_Priority, 0 },
                                  { NP_StackSize, 4000 },
                                  { TAG_END } };
#endif

/*
 * Create and start the arbiter process. Its startup message tells it where to reply when it ends. NP_Seglist
 * expects a BPTR, hence the ">> 2" (AMIGA-PRIMER section 5).
 */
int install_arbiter()
{
    if (!(arbiter_reply_port = LCreatePort(NULL, 0)) ||
        !(arbiter_seglist = AllocMem(sizeof(struct ProcessStart), MEMF_CLEAR | MEMF_PUBLIC)))
        return (0);

    arbiter_seglist->ps_NextSeg = NULL;
    arbiter_seglist->ps_JMP = 0x4ef9;
    arbiter_seglist->ps_EntryPoint = (void *)arbiter_process;

    arbiter_startup.mn_Node.ln_Type = NT_MESSAGE;
    arbiter_startup.mn_Node.ln_Pri = 0;
    arbiter_startup.mn_ReplyPort = arbiter_reply_port;
    arbiter_startup.mn_Length = (UWORD)sizeof(struct ArbiterMessage);

    {
        /* 4.22: test the process, not the address of its port (never NULL: a failed start crashed here) */
        struct Process *proc;

#ifdef __MORPHOS__
        proc = CreateNewProc(arbiter_tags);
#else
        proc = CreateNewProcTags(NP_Name, (Tag) "dopus_arbiter", NP_Priority, 0, NP_Seglist, (long)arbiter_seglist >> 2,
                                 NP_StackSize, 4000, NP_FreeSeglist, FALSE, TAG_END);
#endif
        if (!proc) return (0);
        arbiter_msg_port = &proc->pr_MsgPort;
    }
    PutMsg(arbiter_msg_port, &arbiter_startup);
    return (1);
}

/* Ask the arbiter to finish (it waits for all launched processes) and wait for its final reply. */
void remove_arbiter()
{
    if (arbiter_msg_port) {
        arbiter_command(ARBITER_REMOVE, NULL, 0);
        WaitPort(arbiter_reply_port);
        GetMsg(arbiter_reply_port);
    }

    if (arbiter_seglist) FreeMem(arbiter_seglist, sizeof(struct ProcessStart));
    if (arbiter_reply_port) LDeletePort(arbiter_reply_port);
}

/*
 * Send one command to the arbiter and wait for the answer. A private reply port is built on the stack by
 * copying arbiter_reply_port (same signal bit, empty message list): a cheap trick to get a separate queue for
 * this one reply.
 */
int arbiter_command(command, data, flags)
int command;
APTR data;
int flags;
{
    struct ArbiterMessage arbiter_msg;
    struct MsgPort command_port;

    CopyMem((char *)arbiter_reply_port, (char *)&command_port, sizeof(struct MsgPort));
    NewList(&command_port.mp_MsgList);

    arbiter_msg.msg.mn_Node.ln_Type = NT_MESSAGE;
    arbiter_msg.msg.mn_Node.ln_Pri = 0;
    arbiter_msg.msg.mn_ReplyPort = &command_port;
    arbiter_msg.msg.mn_Length = (UWORD)sizeof(struct ArbiterMessage);
    arbiter_msg.command = command;
    arbiter_msg.data = data;
    arbiter_msg.flags = flags;
    PutMsg(arbiter_msg_port, (struct Message *)&arbiter_msg);
    WaitPort(&command_port);
    GetMsg(&command_port);

    D(bug("arbiter_command() returned %ld\n", arbiter_msg.command));
    return (arbiter_msg.command);
}

struct LaunchList {
    struct LaunchList *next;
    struct ProcessStart *seglist;
    struct ArbiterMessage launch_msg;
    struct ArbiterMessage *reply_msg;
    struct DOpusRemember *memory;
};

/*
 * The arbiter process itself. It loops: start processes on ARBITER_LAUNCH (optionally replying only when the
 * new process has ended, ARB_WAIT), collect their end messages on replyport, and on ARBITER_REMOVE finish once
 * no launched process is left. It replies to its startup message inside Forbid() so that the main program
 * cannot free its code before it has really ended.
 */
void __saveds arbiter_process()
{
    struct Process *my_process;
    struct Message *my_startup_message;
    struct ArbiterMessage *arb_msg, *remove_msg = NULL;
    struct LaunchList *first_launch = NULL, *launch, *launchpos;
    struct MsgPort *replyport;
    char ret, remove = 0;
    int wait_mask;

    my_process = (struct Process *)FindTask(NULL);
    my_process->pr_WindowPtr = (APTR)-1;
    WaitPort(&my_process->pr_MsgPort);
    my_startup_message = GetMsg(&my_process->pr_MsgPort);

    wait_mask = 1 << my_process->pr_MsgPort.mp_SigBit;

    if ((replyport = LCreatePort(NULL, 0))) wait_mask |= 1 << replyport->mp_SigBit;

    FOREVER
    {
        if (replyport) {
            while ((arb_msg = (struct ArbiterMessage *)GetMsg(replyport))) {
                launch = first_launch;
                launchpos = NULL;
                while (launch) {
                    if (arb_msg == &launch->launch_msg) {
                        if (launchpos)
                            launchpos->next = launch->next;
                        else
                            first_launch = launch->next;
                        if (launch->reply_msg) {
                            launch->reply_msg->command = arb_msg->command;
                            ReplyMsg((struct Message *)launch->reply_msg);
                        }
                        LFreeRemember(&launch->memory);
                        FreeMem(launch, sizeof(struct LaunchList));
                        break;
                    }
                    launchpos = launch;
                    launch = launch->next;
                }
            }
            if (remove_msg && !first_launch) {
                ReplyMsg((struct Message *)remove_msg);
                break;
            }
        }
        while ((arb_msg = (struct ArbiterMessage *)GetMsg(&my_process->pr_MsgPort))) {
            ret = 0;
            switch (arb_msg->command) {
                case ARBITER_REMOVE:
                    if (first_launch) {
                        /*
                         * Processes still running (e.g. viewers left open when quitting): keep the message and
                         * reply it only when the last one has ended (top of the loop). arb_msg = NULL stops the
                         * reply at the end of this switch. The original had this line commented out, so the
                         * message was replied at once AND again later: arbiter_command() had returned by then
                         * and the message lived in its dead stack frame, so the second ReplyMsg() wrote into
                         * freed stack and queued garbage on a garbage port -> Guru (e.g. #80000004) when the
                         * last viewer was closed after quitting DOpus.
                         */
                        remove_msg = arb_msg;
                        arb_msg = NULL;
                    }
                    else
                        remove = 1;
                    break;
                case ARBITER_LAUNCH:
                    if (replyport && (launch = AllocMem(sizeof(struct LaunchList), MEMF_CLEAR))) {
                        struct ArbiterLaunch *arb_launch;
                        struct Process *proc;

                        arb_launch = (struct ArbiterLaunch *)arb_msg->data;

                        launch->memory = arb_launch->launch_memory;

                        if ((launch->seglist = LAllocRemember(&launch->memory, sizeof(struct ProcessStart),
                                                              MEMF_PUBLIC | MEMF_CLEAR))) {
#ifdef __MORPHOS__
                            struct EmulLibEntry GATE_arbiterlaunch_process = { TRAP_LIB, 0,
                                                                               (void (*)(void))&arbiter_process };
#endif

                            launch->seglist->ps_JMP = 0x4ef9;
                            launch->seglist->ps_EntryPoint = arb_launch->launch_code;

                            launch->launch_msg.msg.mn_Node.ln_Type = NT_MESSAGE;
                            launch->launch_msg.msg.mn_ReplyPort = replyport;
                            launch->launch_msg.msg.mn_Length = sizeof(struct ArbiterMessage);

                            launch->launch_msg.command = arb_msg->command;
                            launch->launch_msg.data = arb_launch->data;
                            launch->launch_msg.flags = arb_msg->flags;

                            D(bug("ARBITER_LAUNCH: %s, flags: %lx\n", arb_launch->launch_name, arb_msg->flags));
                            /*
                             * 4.22: no NP_CloseInput/NP_CloseOutput FALSE any more: dos opens NIL: twice for the
                             * process, and nobody closed them (112 bytes lost with every viewer).
                             */
                            /* 4.22: test the process, not the address of its port (that is never NULL) */
                            proc =
#ifdef __MORPHOS__
                                CreateNewProcTags(NP_Name, (Tag)arb_launch->launch_name, NP_Priority, 0, NP_Entry,
                                                  (Tag)&GATE_arbiterlaunch_process, NP_StackSize, 16384, NP_FreeSeglist,
                                                  FALSE, TAG_END);
#else
                                CreateNewProcTags(NP_Name, (Tag)arb_launch->launch_name, NP_Priority, 0, NP_Seglist,
                                                  (long)launch->seglist >> 2, NP_StackSize, 16384, NP_FreeSeglist, FALSE,
                                                  TAG_END);
#endif
                            if (proc) {
                                PutMsg(&proc->pr_MsgPort, (struct Message *)&launch->launch_msg);
                                if (arb_msg->flags & ARB_WAIT) {
                                    launch->reply_msg = arb_msg;
                                    arb_msg = NULL;
                                }
                                else
                                    ret = 1;

                                /*
                                 * Only a process that really started goes into the list: its end message
                                 * arrives on replyport and removes it again (see the top of the loop).
                                 */
                                if ((launchpos = first_launch))
                                    for (; launchpos->next; launchpos = launchpos->next);
                                if (launchpos)
                                    launchpos->next = launch;
                                else
                                    first_launch = launch;
                                launch = NULL;
                            }
                        }
                        /*
                         * Still set = the process could not be started (no memory for the segment, or
                         * CreateNewProc() failed). The caller has handed its memory over to us, so free it
                         * together with the entry. The original code freed it with the size of a ProcessStart
                         * instead of a LaunchList, left it linked in the list, and on a CreateNewProc() failure
                         * kept a dead entry that made ARBITER_REMOVE (quit) wait forever.
                         */
                        if (launch) {
                            LFreeRemember(&launch->memory);
                            FreeMem(launch, sizeof(struct LaunchList));
                        }
                    }
                    break;
            }
            if (arb_msg) {
                arb_msg->command = ret;
                ReplyMsg((struct Message *)arb_msg);
            }
        }
        if (remove) break;
        Wait(wait_mask);
    }

    if (replyport) LDeletePort(replyport);
    Forbid();
    ReplyMsg(my_startup_message);
    return;
}

/*
 * Open a screen for a sub-process (e.g. a viewer that should not share DOpus's screen) as a clone of DOpus's
 * screen: same mode, size, font and pens. All the memory it needs comes from the caller's remember list MEMKEY.
 */
struct Screen *open_subprocess_screen(title, font, memkey, pens, pubname)
char *title, *pubname;
struct TextFont *font;
struct DOpusRemember **memkey;
short *pens;
{
    struct ExtNewScreen newscreen;
    struct TagItem *screentags;
    struct TextAttr *screenattr;
    struct Screen *screen;
    UWORD *screen_drawinfo;

    if (!(screenattr = LAllocRemember(memkey, sizeof(struct TextAttr), MEMF_CLEAR)) ||
        !(screentags = LAllocRemember(memkey, sizeof(struct TagItem) * 6, MEMF_CLEAR)) ||
        !(screen_drawinfo = LAllocRemember(memkey, sizeof(scr_drawinfo), 0)))
        return (NULL);

    CopyMem((char *)scr_drawinfo, (char *)screen_drawinfo, sizeof(scr_drawinfo));

    if (pens) {
        screen_drawinfo[DETAILPEN] = pens[ARB_PEN_DETAIL];
        screen_drawinfo[BLOCKPEN] = pens[ARB_PEN_BLOCK];
    }

    screentags[0].ti_Tag = SA_DisplayID;
    screentags[0].ti_Data = clone_screen(MainScreen, &newscreen);
    screentags[1].ti_Tag = SA_Pens;
    screentags[1].ti_Data = (ULONG)screen_drawinfo;
    screentags[2].ti_Tag = SA_AutoScroll;
    screentags[2].ti_Data = TRUE;
    screentags[3].ti_Tag = SA_Interleaved;
    screentags[3].ti_Data = TRUE;
    /* window.class of some systems opens its windows only on public screens */
    screentags[4].ti_Tag = pubname ? SA_PubName : TAG_IGNORE;
    screentags[4].ti_Data = (ULONG)pubname;
    screentags[5].ti_Tag = TAG_END;
    screentags[5].ti_Data = 0;

    /*  if (system_version2)*/ {
        struct DimensionInfo dimbuf;
        int width, height;

        if ((GetDisplayInfoData(NULL, (char *)&dimbuf, sizeof(struct DimensionInfo), DTAG_DIMS,
                                screentags[0].ti_Data))) {
            width = (dimbuf.TxtOScan.MaxX - dimbuf.TxtOScan.MinX) + 1;
            height = (dimbuf.TxtOScan.MaxY - dimbuf.TxtOScan.MinY) + 1;
            if (newscreen.Width > width) newscreen.Width = width;
            if (newscreen.Height > height) newscreen.Height = height;
        }
    }

    screenattr->ta_Name = font->tf_Message.mn_Node.ln_Name;
    screenattr->ta_YSize = font->tf_YSize;

    newscreen.LeftEdge = 0;
    newscreen.TopEdge = 0;
    if (pens) {
        newscreen.DetailPen = pens[ARB_PEN_DETAIL];
        newscreen.BlockPen = pens[ARB_PEN_BLOCK];
    }
    else {
        newscreen.DetailPen = 0;
        newscreen.BlockPen = 1;
    }
    newscreen.Type = CUSTOMSCREEN | NS_EXTENDED;
    newscreen.Font = screenattr;
    newscreen.DefaultTitle = title;
    newscreen.Gadgets = NULL;
    newscreen.Extension = screentags;
    newscreen.Depth = config->scrdepth;

    if (!(screen = OpenScreen((struct NewScreen *)&newscreen))) {
        if (!pubname) return (NULL);
        pubname = NULL; /* perhaps the name is in use */
        screentags[4].ti_Tag = TAG_IGNORE;
        if (!(screen = OpenScreen((struct NewScreen *)&newscreen))) return (NULL);
    }
    if (pubname) PubScreenStatus(screen, 0);
    load_palette(screen, config->new_palette);
    return (screen);
}
