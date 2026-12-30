/*

Directory Opus 4 - ConfigOpus: Configure -> "Save text..." / "Open text..."  (added in 4.17pre19.b*, not part of the original sources)

The whole configuration as an editable text file (see CfgTxt/cfgcore.c and CfgTxt.guide-style notes in the CFGTXT package).  Both directions go through
a temporary binary file in T: so the library's own SaveConfig()/ReadConfig() do the binary part.

*/

#include "config.h"
#include "../CfgTxt/cfgcore.h"

static char tmpname[] = "T:DOpus_cfgtxt.tmp";
char cfg_forcepath[256]; /* doload(def==2) loads this file without asking */

/* Read a whole file into memory (SIZE receives its length). */
static UBYTE *slurp(path, len)
char *path;
long *len;
{
    BPTR fh;
    long size;
    UBYTE *buf;

    *len = 0;
    if (!(fh = Open(path, MODE_OLDFILE))) return (NULL);
    Seek(fh, 0, OFFSET_END);
    size = Seek(fh, 0, OFFSET_BEGINNING);
    if ((buf = (UBYTE *)cfgcore_alloc(size + 2)) && Read(fh, buf, size) == size)
        *len = size;
    else
        buf = NULL;
    Close(fh);
    return (buf);
}

/* Write a block of memory to a file. */
static int spit(path, data, len)
char *path;
char *data;
long len;
{
    BPTR fh;
    int ok;

    if (!(fh = Open(path, MODE_NEWFILE))) return (0);
    ok = (Write(fh, data, len) == len);
    Close(fh);
    return (ok);
}

/* Show an error of the text conversion. */
static void textcfg_error(why)
char *why;
{
    char buf[256];

    lsprintf(buf, "%s %s", cfg_string[STR_TEXTCFG_FAILED], why);
    request(buf);
}

/* Configure -> Save text...: dump the configuration as it is now (unapplied page edits included) */
/* Configure -> Save text...: write the whole configuration as an editable text file (cfgcore). */
void do_save_text()
{
    long len;
    UBYTE *data;
    struct CfgBuf text;
    char name[256], *dot;

    busy();
    fixcstuff(&cstuff);
    if (!SaveConfig(tmpname, &cstuff)) {
        unbusy();
        textcfg_error("cannot write the temporary file in T:");
        return;
    }
    text.p = NULL;
    text.len = text.cap = 0;
    if (!(data = slurp(tmpname, &len)) || !cfgcore_dump(data, len, &text)) {
        textcfg_error((char *)cfgcore_error());
        DeleteFile(tmpname);
        cfgcore_free();
        unbusy();
        return;
    }
    DeleteFile(tmpname);
    strcpy(name, configname);
    if ((dot = strstri(name, ".CFG"))) *dot = 0;
    StrConcat(name, ".cfgtxt", 256);
    makefilebuffer(name);
    filereq.flags = DFRF_SAVE;
    filereq.title = cfg_string[STR_ENTER_CONFIGURATION_FILENAME];
    filereq.window = Window;
    unbusy();
    if (FileRequest(&filereq)) {
        strcpy(name, dirbuf);
        TackOn(name, filebuf, 256);
        busy();
        if (!spit(name, text.p, text.len)) textcfg_error("cannot write the text file");
        unbusy();
    }
    cfgcore_free();
}

/* Configure -> Open text...: build a binary configuration from a text file and load it like "Open" does (the main level, i.e. the whole config) */
/* Configure -> Open text...: read a configuration text file back into the configuration. */
void do_open_text()
{
    long len;
    UBYTE *textdata;
    struct CfgBuf bin;
    char name[256], oldname[256];
    int loaded;

    makefilebuffer(configname);
    filereq.flags = 0;
    filereq.title = cfg_string[STR_SELECT_CONFIGURATION_TO_LOAD];
    filereq.window = Window;
    if (!FileRequest(&filereq)) return;
    strcpy(name, dirbuf);
    TackOn(name, filebuf, 256);
    busy();
    if (!(textdata = slurp(name, &len))) {
        unbusy();
        textcfg_error("cannot read the text file");
        cfgcore_free();
        return;
    }
    bin.p = NULL;
    bin.len = bin.cap = 0;
    if (!cfgcore_build((char *)textdata, &bin)) {
        unbusy();
        textcfg_error((char *)cfgcore_error());
        cfgcore_free();
        return;
    }
    if (!spit(tmpname, bin.p, bin.len)) {
        unbusy();
        textcfg_error("cannot write the temporary file in T:");
        cfgcore_free();
        return;
    }
    cfgcore_free();
    strcpy(oldname, configname);
    strcpy(cfg_forcepath, tmpname);
    unbusy();
    loaded = doload(CFG_MAINMENU, 2);
    cfg_forcepath[0] = 0;
    DeleteFile(tmpname);
    strcpy(configname, oldname); /* the text is not a config file: Save keeps writing the real one */
    if (loaded) {
        busy();
        readhelp();
        unbusy();
        close_screen();
        open_screen();
        configmsg(CONFIG_NEW_HOTKEY);
        lchanged = 1;
    }
}
