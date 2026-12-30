/*

Directory Opus 4 - real file sizes above 4 GB (added in 4.17pre19.b*, not part of the original sources)

The classic FileInfoBlock / ExAll size is 32 bit.  File systems that hold bigger files cannot report them there; WinUAE's directory file
system, for instance, answers fib_Size = 0xFFFFFFFF ("at least 4 GB").  MorphOS defined an extended examine for this:
packet ACTION_EXAMINE_OBJECT64 (26408), same arguments as ACTION_EXAMINE_OBJECT (lock, FileInfoBlock), which additionally stores the
64 bit size in the FileInfoBlock's reserved area (bytes 228..231 = high long, 232..235 = low long).  WinUAE implements it; handlers
that do not know the packet simply answer "action not known", and we then keep the 32 bit value.

bigfilesize() is only called for entries whose 32 bit size is exactly 0xFFFFFFFF, so normal listings cost nothing extra.

*/

#include "dopus.h"

#define ACTION_EXAMINE_OBJECT64 26408
#define FIB_SIZE64_HI           228
#define FIB_SIZE64_LO           232

/* Returns the 64 bit size of the file (or directory) PATH, or -1 if the file system cannot tell. */
/*
 * The real size of file PATH when it is 4 GB or more (see the comment above). Returns -1 if the file system
 * cannot tell.
 */
long long bigfilesize(path)
char *path;
{
    BPTR lock;
    struct FileInfoBlock *fib;
    struct MsgPort *port;
    long long size = -1;
    LONG res;

    if (!path || !path[0]) return (-1);
    if (!(lock = Lock(path, ACCESS_READ))) return (-1);
    if (!(fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL))) {
        UnLock(lock);
        return (-1);
    }
    port = ((struct FileLock *)BADDR(lock))->fl_Task;
    if (port) {
        memset(((UBYTE *)fib) + FIB_SIZE64_HI, 0, 8);
        res = DoPkt(port, ACTION_EXAMINE_OBJECT64, (LONG)lock, (LONG)MKBADDR(fib), 0, 0, 0);
        if (res) {
            ULONG hi = *(ULONG *)(((UBYTE *)fib) + FIB_SIZE64_HI), lo = *(ULONG *)(((UBYTE *)fib) + FIB_SIZE64_LO);
            long long v = ((long long)hi << 32) | lo;
            if (v >= 0xFFFFFFFFLL) size = v; /* only trust an answer that is really bigger than the 32 bit field */
        }
    }
    FreeDosObject(DOS_FIB, fib);
    UnLock(lock);
    return (size);
}

/* Size of an examined FILE entry as an unsigned 64 bit value: the 32 bit field as unsigned, and the real size if it is saturated. */
/* The size of PATH as a 64-bit number: FIBSIZE itself unless it is the saturated value 0xFFFFFFFF. */
long long fibsize64(path, fibsize)
char *path;
LONG fibsize;
{
    long long big;

    if ((ULONG)fibsize == 0xFFFFFFFFUL && (big = bigfilesize(path)) >= 0) return (big);
    return ((long long)(ULONG)fibsize);
}
