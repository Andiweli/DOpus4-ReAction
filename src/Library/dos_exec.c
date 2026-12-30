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
 * dos_exec.c - DOS packets, remember lists, I/O requests and message ports (dopus.library)
 *
 * Remember lists (AMIGA-PRIMER section 4): every allocation gets a small DOpusRemember header in front of it,
 * linked into a chain whose start is kept in a "key" variable. DoFreeRemember() frees the whole chain in one
 * call - the reason DOpus seldom has memory leaks despite thousands of allocations.
 */

#include "dopuslib.h"

/*
 * Send a DOS packet (ACTION code + up to 7 arguments) to a file system process PORT and wait for the answer:
 * the low-level way to talk to a file system (AMIGA-PRIMER section 5). Returns the primary result.
 */
int __saveds DoSendPacket(register struct MsgPort *port __asm("a0"),
                          register int action __asm("d0"),
                          register ULONG *args __asm("a1"),
                          register int nargs __asm("d1"))
{
    struct StandardPacket *packet;
    struct MsgPort *repport;
    struct Process *myproc;
    int count, res1 = 0;
    ULONG *pargs;

    if (packet = AllocMem(sizeof(struct StandardPacket), MEMF_PUBLIC | MEMF_CLEAR)) {
        if (repport = CreatePort(NULL, 0)) {
            packet->sp_Msg.mn_Node.ln_Name = (char *)&(packet->sp_Pkt);
            packet->sp_Pkt.dp_Link = &(packet->sp_Msg);
            packet->sp_Pkt.dp_Port = repport;
            packet->sp_Pkt.dp_Type = action;

            pargs = (ULONG *)&(packet->sp_Pkt.dp_Arg1);
            if (nargs > 7) nargs = 7;
            for (count = 0; count < nargs; count++) pargs[count] = args[count];

            PutMsg(port, (struct Message *)packet);
            WaitPort(repport);
            GetMsg(repport);

            res1 = packet->sp_Pkt.dp_Res1;

            if (myproc = (struct Process *)FindTask(NULL)) myproc->pr_Result2 = packet->sp_Pkt.dp_Res2;

            DeletePort(repport);
        }
        FreeMem(packet, sizeof(struct StandardPacket));
    }
    return res1;
}

struct DOpusPool {
    APTR fast;
    APTR chip;
};

/*
 * Allocate SIZE bytes of memory TYPE (MEMF_xxx) and add them to remember list KEY. Returns NULL if out of
 * memory.
 */
APTR __saveds DoAllocRemember(register struct DOpusRemember **key __asm("a0"),
                              register ULONG size __asm("d0"),
                              register ULONG type __asm("d1"))
{
    APTR *pool;
    ULONG *mem;

    if (*key == NULL) {
        *key = AllocMem(sizeof(struct DOpusPool), MEMF_ANY | MEMF_CLEAR);
        if (*key == NULL) return (0);
    }
    if (type & MEMF_CHIP)
        pool = &((struct DOpusPool *)*key)->chip;
    else
        pool = &((struct DOpusPool *)*key)->fast;

    if (*pool == NULL) *pool = CreatePool(type | MEMF_CLEAR, 1024, 1024);
    size += sizeof(ULONG);
    if (*pool)
        if (mem = AllocPooled(*pool, size)) {
            mem[0] = size;
            return (mem + 1);
        }
    return 0;
}

/* Free every block on remember list KEY and set it to NULL. */
void __saveds DoFreeRemember(register struct DOpusRemember **key __asm("a0"))
{
    struct DOpusPool *pool = (struct DOpusPool *)(*key);
    if (*key) {
        if (pool->fast) DeletePool(pool->fast);
        if (pool->chip) DeletePool(pool->chip);
        FreeMem(*key, sizeof(struct DOpusPool));
        *key = NULL;
    }
}

/* Free a single block (POINTER) from remember list KEY. */
void __saveds DoFreeRemEntry(register struct DOpusRemember **key __asm("a0"), register char *pointer __asm("a1"))
{
    struct DOpusPool *pool;
    ULONG *ptr = (ULONG *)pointer;

    if ((*key) == NULL) return;
    if (TypeOfMem(pointer) & MEMF_CHIP)
        pool = ((struct DOpusPool *)(*key))->chip;
    else
        pool = ((struct DOpusPool *)(*key))->fast;

    FreePooled(pool, ptr - 1, *(ptr - 1));
}

/* Create an I/O request of SIZE bytes for a device, replying to PORT (CreateIORequest()). */
struct IORequest *__saveds DoCreateExtIO(register struct MsgPort *port __asm("a0"), register int size __asm("d0"))
{
    D(bug("LCreateExtIO()\n") /*;Delay(50)*/;)
    return CreateExtIO(port, size);
}

/* Free an I/O request made by DoCreateExtIO(). */
void __saveds DoDeleteExtIO(register struct IORequest *extio __asm("a0"))
{
    D(bug("LDeleteExtIO()\n"); /*Delay(50);*/)
    DeleteExtIO(extio);
}

/*
 * Create a message port; with NAME it is made public (AddPort()) so other programs can find it with FindPort().
 */
struct MsgPort *__saveds DoCreatePort(register char *name __asm("a0"), register int pri __asm("d0"))
{
    D(bug("LCreatePort()\n"); /*Delay(50);*/)
    return CreatePort(name, pri);
}

/* Remove (if public) and free a message port. Any messages still in it must have been answered before. */
void __saveds DoDeletePort(register struct MsgPort *port __asm("a0"))
{
    D(bug("LDeletePort()\n"); /*Delay(50);*/)
    DeletePort(port);
}
