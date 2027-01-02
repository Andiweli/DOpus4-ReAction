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
 * about.c - the About requester, version information and the version string
 *
 * "$VER: name version (date)" is the Amiga convention for version strings: the Shell's Version command finds
 * this text inside any file. DOpus's build id (".b" + git hash, from DOPUS_BUILDID) is part of it.
 */

#include "dopus.h"
#include "radialogs.h"

#define DOPUS_VERSION "4"
#define DOPUS_REV     "31" /* of this edition; it is based on DOpus4NG 4.22 */
/* Build id: ".b" + short git commit hash of the sources (+ "+" if uncommitted changes), given by the build scripts as
   -DDOPUS_BUILDID="9fa4c". Shown e.g. as "v4.20.b9fa4c" in the Version requester. */
#ifdef DOPUS_BUILDID
#define DOPUS_BUILDSTR ".b" DOPUS_BUILDID
#else
#define DOPUS_BUILDSTR ""
#endif
#define DOPUS_BETAREV DOPUS_BUILDSTR

#define DOPUS_REVISION DOPUS_REV

#ifdef __MORPHOS__
#endif

char *version = "$VER: Directory Opus " DOPUS_VERSION "." DOPUS_REVISION DOPUS_BETAREV " (" __DATE__ ")";

/* Show the About requester (this edition, then version, build id and authors of Directory Opus, licence). */
void about()
{
    char buf[1400], *licence;

    lsprintf(buf, globstring[STR_ABOUT_EDITION], "DOpus4-ReAction " DOPUS_VERSION "." DOPUS_REVISION, "Andreas St\374rmer");
    strcat(buf, "\n\n");
    lsprintf(buf + strlen(buf), globstring[STR_ABOUT], "Directory Opus " DOPUS_VERSION "." DOPUS_REVISION DOPUS_BETAREV,
             "Jacek Rzeuski\nCopyright 1993-2000 Jonathan Potter");
    /* the ReAction window has a frame of its own for the licence: the text behind the second empty line */
    if ((licence = strstr(buf, "\n\n")) && (licence = strstr(licence + 2, "\n\n"))) {
        *licence = 0;
        if (ra_about(buf, licence + 2) != RA_FAILED) return;
        *licence = '\n';
    }
    simplerequest(buf, globstring[STR_CONTINUE], NULL);
}
#ifndef __MORPHOS__
#include "stabs.h"

static char *clihelp = "%s by %s\n\n"
                       "Usage: DirectoryOpus [?/-opt1] [-opt2] ... [optN] [dir]\n\n"
                       "\twhere:\n\n"
                       "?\tThis help\n"
                       "-optX\tis one or more of:\n\n"
                       "\t-i  Start iconified\n"
                       "\t-b  Start iconified to buttons\n"
                       "\t-c  Load configuration from file, ie. -cENV:DO.CFG\n"
                       "\t-g  Do not check for other copies running\n" /*
           "\t-q  ???\n"\
           "\t-Q  ???\n"\
*/
                       "\t-x  Forces opening xfdmaster.library (XPK support)\n"
                       "\t-X  Forces opening xadmaster.library (XAD support)\n"
                       "\t-B  Prevents from popping up the screen\n"
                       "dir\tDirectory to display in left lister on startup\n\n";
static char *rdatemplate = "?=HELP/S";

extern struct WBStart *_WBenchMsg;
extern void *__SaveSP;

/*
 * Print the command line template when started with "?" from a Shell. ADD2INIT registers it to run
 * automatically before main() (a libnix constructor), priority -75.
 */
void printtemplate(void)
{
    /* Construct the version string from the #defined version numbers */

    strcpy(str_version_string, DOPUS_VERSION "." DOPUS_REVISION DOPUS_BETAREV);

    if (!_WBenchMsg) {
        struct RDArgs *rda;
        ULONG rda_res = 0;
        struct Library *DOSBase = OpenLibrary("dos.library", 37);

        if ((rda = ReadArgs(rdatemplate, &rda_res, NULL))) {
            if (rda_res)
                Printf(clihelp, (LONG) "Directory Opus " DOPUS_VERSION "." DOPUS_REVISION DOPUS_BETAREV,
                       (LONG) "Jacek Rzeuski\nCopyright 1993-2000 Jonathan Potter");
            FreeArgs(rda);
        }
        CloseLibrary(DOSBase);
        if (rda_res) asm("movel %0,sp;move.l #0,%d0;rts" ::"r"(__SaveSP) : "sp"); // quits immediately
    }
}

ADD2INIT(printtemplate, -75); /* between cpucheck and detach functions */
#endif
char *comp_date = __DATE__, *comp_time = __TIME__;

/* Date and time of the compilation in the date format of the configuration; BUF gets up to 60 characters. */
static void builddate(char *buf)
{
    static char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec", name[4];
    struct DOpusDateTime dt;
    char date[30], time[30];
    int y = atoi(comp_date + 7), m, d = atoi(comp_date + 4), a;

    strncpy(name, comp_date, 3);
    m = (strstr(months, name) - months) / 3 + 1;
    /* days since 1978: March is the first month of a counted year, so that the leap day is its last one */
    a = (m < 3) ? y - 1 : y;
    dt.dat_Stamp.ds_Days = a * 365 + a / 4 - a / 100 + a / 400 + ((m + 9) % 12 * 153 + 2) / 5 + d - 1 - 722390;
    dt.dat_Stamp.ds_Minute = atoi(comp_time) * 60 + atoi(comp_time + 3);
    dt.dat_Stamp.ds_Tick = 0;
    initdatetime(&dt, date, time, 0);
    lsprintf(buf, "%s  %s", date, time);
}


/* Show the version requester (program, library and module versions). */
void give_version_info()
{
    char buf[1100];
    char prog_ver_buf[20], lib_ver_buf[20], kick_ver_buf[20], wb_ver_buf[20], proc_buf[10], coproc_buf[10], gfx_buf[10];
    UWORD ver, rev;
    char sysbuf[160], confbuf[900], *chips;
    int proc, fpu;

    chips = (GfxBase->ChipRevBits0 & GFXF_AA_ALICE) ? "AGA" : ((GfxBase->ChipRevBits0 & GFXF_HR_AGNUS) ? "ECS" : "OCS");
    lsprintf(prog_ver_buf, "v%s", str_version_string);
    lsprintf(lib_ver_buf, "v%ld.%ld", DOpusBase->LibNode.lib_Version, DOpusBase->LibNode.lib_Revision);

    if (/*DOSBase->dl_lib.lib_Version<36 ||*/ (GetVar("Kickstart", &kick_ver_buf[1], 19, GVF_GLOBAL_ONLY)) < 1) {
        char *ptr3;
        ULONG ptr, *ptr2;

        ptr2 = (ULONG *)0xffffec;
        ptr = 0x1000000 - (*ptr2);
        ptr3 = (char *)ptr + 12;
        ptr2 = (ULONG *)ptr3;
        ptr = *ptr2;

        ver = ptr >> 16;
        rev = ptr & 0xFFFF; //(((1<<32)-(1<<16))-1);

        lsprintf(kick_ver_buf, "v%ld.%ld", ver, rev);
    }
    else
        kick_ver_buf[0] = 'v';

    if (/*DOSBase->dl_lib.lib_Version<36 ||*/ (GetVar("Workbench", &wb_ver_buf[1], 19, GVF_GLOBAL_ONLY)) < 1) {
        struct Library *VersionBase;

        if ((VersionBase = OpenLibrary("version.library", 0))) {
            ver = VersionBase->lib_Version;
            rev = VersionBase->lib_Revision;
            CloseLibrary(VersionBase);
        }
        else
            ver = rev = 0;

        lsprintf(wb_ver_buf, "v%ld.%ld", ver, rev);
    }
    else
        wb_ver_buf[0] = 'v';

    if (SysBase->AttnFlags & AFF_68010) {
        if (SysBase->AttnFlags & AFF_68020) {
            if (SysBase->AttnFlags & AFF_68030) {
                if (SysBase->AttnFlags & AFF_68040) {
                    if (SysBase->AttnFlags & AFF_68060) {
                        proc = 60;
                    }
                    else
                        proc = 40;
                }
                else
                    proc = 30;
            }
            else
                proc = 20;
        }
        else
            proc = 10;
    }
    else
        proc = 0;

    lsprintf(proc_buf, "68%03ld", proc);

    fpu = 0;
    if (SysBase->AttnFlags & AFF_68881) {
        fpu = 881;
        if (SysBase->AttnFlags & AFF_68882) {
            fpu = 882;
            if (SysBase->AttnFlags & AFF_FPU40) {
                fpu = 40;
                if (SysBase->AttnFlags & AFF_68060) fpu = 60;
            }
        }
    }
    lsprintf(coproc_buf, fpu ? "68%03ld" : globstring[STR_PROTECT_NONE], fpu);

    if (FindName(&SysBase->LibList, "rtg.library"))
        strcpy(gfx_buf, "P96");
    else if (FindName(&SysBase->LibList, "cybergraphics.library"))
        strcpy(gfx_buf, "CGX");
    else
        strcpy(gfx_buf, globstring[STR_GFX_NATIVE]);

    /* the ReAction window: a table; the same text for the classic requester follows below */
    lsprintf(buf, "%s\n%s\n", prog_ver_buf, lib_ver_buf);
    builddate(buf + strlen(buf));
    lsprintf(buf + strlen(buf), "\n%s", str_arexx_portname);
    lsprintf(sysbuf, "%s\n%s\n%s\n%s\n%s\n%s", kick_ver_buf, wb_ver_buf, proc_buf, coproc_buf, chips, gfx_buf);
    lsprintf(confbuf, "%s%s%s", str_config_file, config_from_file ? "" : "\n", config_from_file ? "" : globstring[STR_VER_NOCONFIG]);
    if (str_config_missing[0]) {
        StrConcat(confbuf, "\n", sizeof(confbuf));
        lsprintf(confbuf + strlen(confbuf), globstring[STR_CONFIG_GIVEN_MISSING], str_config_missing, str_config_file);
    }
    if (ra_versioninfo(buf, sysbuf, confbuf) != RA_FAILED) return;

    lsprintf(buf, globstring[STR_VERSION_CONTENTS], globstring[STR_VERSION_HEADER], prog_ver_buf, lib_ver_buf,
             comp_time, comp_date, str_arexx_portname, kick_ver_buf, wb_ver_buf, proc_buf, coproc_buf,
             chips, gfx_buf);

    /* Which configuration file is in use: it is looked for in the current directory first (see get_config_file()),
       so starting DOpus from another drawer can silently pick up a different one. */
    StrConcat(buf, "\n\n", sizeof(buf));
    lsprintf(buf + strlen(buf), globstring[config_from_file ? STR_CONFIG_LOADED : STR_CONFIG_DEFAULTS],
             str_config_file);
    if (str_config_missing[0]) {
        StrConcat(buf, "\n", sizeof(buf));
        lsprintf(buf + strlen(buf), globstring[STR_CONFIG_GIVEN_MISSING], str_config_missing, str_config_file);
    }

    simplerequest(buf, globstring[STR_CONTINUE], NULL);
}
