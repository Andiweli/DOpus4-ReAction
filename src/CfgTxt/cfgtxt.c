/*

CfgTxt - Directory Opus 4 configuration as editable text (native AmigaOS tool; the Python version is tools/cfgtxt.py, same text format).

    CfgTxt DUMP   DirectoryOpus.CFG  DirectoryOpus.cfgtxt      binary -> text
    CfgTxt BUILD  DirectoryOpus.cfgtxt  NewDirectoryOpus.CFG   text -> binary
    CfgTxt VERIFY DirectoryOpus.CFG                            dump, build from the dump, dump again, compare the two texts

The work is done by cfgcore.c (also linked into ConfigOpus: Configure menu -> "Open text..." / "Save text...").

*/

#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/rdargs.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cfgcore.h"

/* Read a whole file into memory. */
static UBYTE *read_file(const char *name, long *len)
{
    BPTR fh;
    long size;
    UBYTE *buf;

    if (!(fh = Open((STRPTR)name, MODE_OLDFILE))) {
        printf("CfgTxt: cannot open %s\n", name);
        exit(10);
    }
    Seek(fh, 0, OFFSET_END);
    size = Seek(fh, 0, OFFSET_BEGINNING);
    buf = (UBYTE *)cfgcore_alloc(size + 2);
    if (Read(fh, buf, size) != size) {
        puts("CfgTxt: read error");
        exit(10);
    }
    Close(fh);
    *len = size;
    return buf;
}
/* Write a block of memory to a file. */
static void write_file(const char *name, const void *data, long len)
{
    BPTR fh;
    if (!(fh = Open((STRPTR)name, MODE_NEWFILE))) {
        printf("CfgTxt: cannot create %s\n", name);
        exit(10);
    }
    if (Write(fh, (APTR)data, len) != len) {
        puts("CfgTxt: write error");
        Close(fh);
        exit(10);
    }
    Close(fh);
}

/*
 * CfgTxt DUMP (binary configuration -> text), BUILD (text -> binary) and VERIFY (dump, build again and compare
 * - proves the text format loses nothing).
 */
int main(void)
{
    static const char tmpl[] = "COMMAND/A,FROM/A,TO";
    LONG args[3] = { 0, 0, 0 };
    struct RDArgs *rda;
    char *cmd, *from, *to;
    long len;
    struct CfgBuf out = { NULL, 0, 0 };
    int rc = 0;

    if (!(rda = ReadArgs((STRPTR)tmpl, args, NULL))) {
        puts("usage: CfgTxt DUMP   in.CFG  out.cfgtxt\n       CfgTxt BUILD  in.cfgtxt  out.CFG\n       CfgTxt VERIFY "
             "in.CFG");
        return 10;
    }
    cmd = (char *)args[0];
    from = (char *)args[1];
    to = (char *)args[2];
    if (!stricmp(cmd, "DUMP") && to) {
        UBYTE *data = read_file(from, &len);
        if (!cfgcore_dump(data, len, &out)) {
            printf("CfgTxt: %s\n", cfgcore_error());
            rc = 10;
        }
        else {
            write_file(to, out.p, out.len);
            printf("CfgTxt: %ld bytes of text written to %s\n", out.len, to);
        }
    }
    else if (!stricmp(cmd, "BUILD") && to) {
        char *text = (char *)read_file(from, &len);
        if (!cfgcore_build(text, &out)) {
            printf("CfgTxt: %s - nothing written\n", cfgcore_error());
            rc = 10;
        }
        else {
            write_file(to, out.p, out.len);
            printf("CfgTxt: %ld bytes written to %s\n", out.len, to);
        }
    }
    else if (!stricmp(cmd, "VERIFY")) {
        UBYTE *data = read_file(from, &len);
        struct CfgBuf a = { NULL, 0, 0 }, bin = { NULL, 0, 0 }, b = { NULL, 0, 0 };
        char *copy;
        if (!cfgcore_dump(data, len, &a)) {
            printf("CfgTxt: %s\n", cfgcore_error());
            rc = 10;
        }
        else {
            copy = (char *)cfgcore_alloc(a.len + 2);
            memcpy(copy, a.p, a.len);
            if (!cfgcore_build(copy, &bin)) {
                printf("CfgTxt: VERIFY failed: the dumped text does not build: %s\n", cfgcore_error());
                rc = 10;
            }
            else if (!cfgcore_dump((UBYTE *)bin.p, bin.len, &b)) {
                printf("CfgTxt: VERIFY failed: the rebuilt file does not read: %s\n", cfgcore_error());
                rc = 10;
            }
            else if (a.len == b.len && !memcmp(a.p, b.p, a.len))
                printf("CfgTxt: VERIFY OK (%ld bytes of text, dump -> build -> dump identical)\n", a.len);
            else {
                long i = 0;
                while (i < a.len && i < b.len && a.p[i] == b.p[i]) i++;
                printf("CfgTxt: VERIFY FAILED at text byte %ld\n", i);
                rc = 10;
            }
        }
    }
    else {
        puts("CfgTxt: unknown command or missing TO");
        rc = 10;
    }
    FreeArgs(rda);
    cfgcore_free();
    return rc;
}
