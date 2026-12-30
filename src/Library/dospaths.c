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

/* dospaths.c - path and lock helpers (dopus.library) */

#include "dopuslib.h"

struct PathList2 {
    struct PathList2 *last;
    char path[FILEBUF_SIZE];
};

/* Create, change or remove (DIR = NULL) the assign NAME: (AssignLock()). */
int __saveds DoAssign(register char *name __asm("a0"), register char *dir __asm("a1"))
{
    BPTR lock;
    char /*buf[FILEBUF_SIZE],*/ nname[FILEBUF_SIZE];
    int len, found /*=ASSIGN_NODEV*/;

    LStrCpy(nname, name);
    if (len = strlen(nname) == 0) return (ASSIGN_NODEV);
    if (nname[len - 1] == ':') nname[len - 1] = 0;
    found = AssignLock(nname, NULL) ? ASSIGN_OK : ASSIGN_NODEV;

    if (!dir || !dir[0]) return (found);

    if (lock = Lock(dir, ACCESS_READ)) {
        if (AssignLock(nname, lock)) return (ASSIGN_OK);
        return (ASSIGN_NODEV);
    }
    return (ASSIGN_NODEV);
}

/* Pointer to the last component of PATH (the file name), like dos.library's FilePart(). */
char *__saveds DoBaseName(register char *path __asm("a0"))
{
    return FilePart(path);
}

/* The full path of LOCK as text (NameFromLock()), with a trailing '/' for directories. Returns its length. */
int __saveds DoPathName(register BPTR lock __asm("a0"), register char *buf __asm("a1"), register int len __asm("d0"))
{
    struct PathList2 *list = NULL, *temp, *first = NULL;
    struct FileInfoBlock __aligned finfo;
    BPTR templock;
    struct DOpusRemember *key = NULL;
    int a, it;

    buf[0] = it = 0;
    do {
        Examine(lock, &finfo);
        if (!(temp = (struct PathList2 *)DoAllocRemember(&key, sizeof(struct PathList2), MEMF_CLEAR))) break;
        if (!first) first = temp;
        temp->last = list;
        list = temp;
        LStrCpy(list->path, finfo.fib_FileName);
        templock = lock;
        lock = ParentDir(lock);
        if (it) UnLock(templock);
        ++it;
    } while (lock);
    a = 0;
    while (list) {
        DoStrConcat(buf, list->path, len);
        if (a == 0)
            DoStrConcat(buf, ":", len);
        else if (list->last)
            DoStrConcat(buf, "/", len);
        list = list->last;
        ++a;
    }
    DoFreeRemember(&key);
    return ((int)strlen(buf));
}

/*
 * Append FILE to PATH (AddPart()) - a '/' is added between them when needed; FILE = NULL just makes sure PATH
 * ends with ':' or '/'.
 */
int __saveds DoTackOn(register char *path __asm("a0"), register char *file __asm("a1"), register int len __asm("d0"))
{
    int a;

    a = strlen(path) - 1;
    if (a >= 0 && path[a] != ':' && path[a] != '/') DoStrConcat(path, "/", len);
    if (file) DoStrConcat(path, file, len);
    return ((int)strlen(path));
}

/* Do two locks point to the same object (SameLock())? Returns LOCK_SAME, LOCK_SAME_VOLUME or LOCK_DIFFERENT. */
int __saveds DoCompareLock(register BPTR l1 __asm("a0"), register BPTR l2 __asm("a1"))
{
    return SameLock(l1, l2);
}

struct PathList {
    BPTR nextPath;
    BPTR pathLock;
};

const static char *pathlists[7] = { "Workbench",  "Initial CLI", "Shell Process", "New CLI",
                                    "AmigaShell", "New_WShell",  "Background CLI" };

/*
 * Find command NAME in the Shell's command search path (the list of directories in the CLI structure); BUF
 * receives the full path.
 */
int __saveds DoSearchPathList(register char *name __asm("a0"),
                              register char *buf __asm("a1"),
                              register int len __asm("d0"))
{
    struct Process *proc, *myproc;
    struct CommandLineInterface *cli;
    struct PathList *wext;
    BPTR lock, lock1;
    APTR wsave;
    int a, pass = 0;

    myproc = (struct Process *)FindTask(0);
    wsave = myproc->pr_WindowPtr;
    myproc->pr_WindowPtr = (APTR)-1;

    if (lock = Lock(name, ACCESS_READ)) {
        UnLock(lock);
        myproc->pr_WindowPtr = wsave;
        LStrCpy(buf, name);
        return (1);
    }

    Forbid();
    proc = myproc;
    for (a = 0; a < 8; a++) {
        if (proc) {
            if ((cli = (struct CommandLineInterface *)BADDR(proc->pr_CLI))) {
                for (wext = (struct PathList *)BADDR(cli->cli_CommandDir); wext;
                     wext = (struct PathList *)BADDR(wext->nextPath)) {
                    if ((lock1 = DupLock(wext->pathLock))) {
                        DoPathName(lock1, buf, len);
                        UnLock(lock1);
                        DoTackOn(buf, name, len);
                        if ((lock = Lock(buf, ACCESS_READ))) {
                            pass = 1;
                            UnLock(lock);
                            break;
                        }
                    }
                }
            }
        }
        if (pass) break;
        if (a < 7) proc = (struct Process *)FindTask(pathlists[a]);
    }
    Permit();
    myproc->pr_WindowPtr = wsave;
    return (pass);
}

/*
 * Does NAME exist? Returns its DOS entry type: > 0 directory, < 0 file (SIZE, if given, receives its size), 0 = does
 * not exist. Error requesters ("Please insert volume...") are switched off during the check.
 */
int __saveds DoCheckExist(register char *name __asm("a0"), register int *size __asm("a1"))
{
    int a = 0;
    BPTR lock;
    struct Process *myproc;
    APTR wsave;

    //D(bug("CheckExist(%s)\n",name);Delay(50);)
    myproc = (struct Process *)FindTask(NULL);
    wsave = myproc->pr_WindowPtr;
    myproc->pr_WindowPtr = (APTR)-1;
    if ((lock = Lock(name, ACCESS_READ))) {
        struct FileInfoBlock __aligned fib;

        Examine(lock, &fib);

        if (size) *size = fib.fib_Size;

        a = fib.fib_DirEntryType;

        UnLock(lock);
    }
    myproc->pr_WindowPtr = wsave;

    return (a);
}
