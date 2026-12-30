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
 * main1.c - reading and saving the configuration file
 *
 * The configuration lives in DirectoryOpus.CFG: a binary file whose layout is the "struct Config"
 * (include/dopus/ config.h) followed by the variable-length parts (button banks, file types, hotkeys).
 * dopus.library does the actual reading/writing (ReadConfig(), SaveConfig()) so that DirectoryOpus and
 * ConfigOpus share the same code. A "ConfigStuff" structure carries pointers to all those parts between the
 * program and the library.
 */

#include "dopus.h"

/*
 * Turn a path relative to the current directory ("DirectoryOpus.CFG") into a full one ("Work:DOpus/
 * DirectoryOpus.CFG"), so the Version requester can show exactly which file is used and saving keeps going to
 * it even if the current directory changes. NameFromLock() gives the full name of a locked object.
 */
void make_absolute_path(path)
char *path;
{
    char full[256];
    BPTR lock;

    if (!path[0] || strchr(path, ':')) return;
    if ((lock = Lock(path, ACCESS_READ))) {
        if (NameFromLock(lock, full, 256)) strcpy(path, full);
        UnLock(lock);
    }
    else if ((lock = Lock("", ACCESS_READ))) { /* the file does not exist (yet): current directory + name */
        if (NameFromLock(lock, full, 256) && AddPart(full, path, 256)) strcpy(path, full);
        UnLock(lock);
    }
}

/* Read configuration file FILE (or set the defaults if that fails). Returns 1 if the file was read. */
int readsetup(file)
char *file;
{
    struct ConfigStuff cstuff;
    char *s;
    int a;

    strcpy(str_config_file, file);
    make_absolute_path(str_config_file);
    strcpy(str_config_basename, str_config_file);
    if ((s = strstri(BaseName(str_config_basename), ".CFG"))) *s = 0;

    fixcstuff(&cstuff);
    if ((a = ReadConfig(str_config_file, &cstuff)) != 1) DefaultConfig(&cstuff);
    cstufffix(&cstuff);
    config_from_file = (a == 1);

    if (a == 1) {
        dopus_curgadbank = dopus_firstgadbank;
        data_gadgetrow_offset = data_drive_offset = 0;
        CheckConfig(&cstuff);
    }
    config_changed = 0;
    return (a);
}

/*
 * Save the configuration to PATH (NULL = the file it was loaded from), including the current window position.
 */
int savesetup(char *path)
{
    struct ConfigStuff cstuff;
    int a;

    fixcstuff(&cstuff);
    if (!status_iconified && status_publicscreen && Window) {
        if (MainScreen) {
            config->scr_winx = Window->LeftEdge;
            config->scr_winy = Window->TopEdge;
        }
        else {
            config->wbwinx = Window->LeftEdge;
            config->wbwiny = Window->TopEdge;
        }
    }
    a = SaveConfig(path ? path : str_config_file, &cstuff);
    cstufffix(&cstuff);
    if (a) config_changed = 0;
    return (a);
}

/* Set the built-in default configuration. */
void getdefaultconfig()
{
    struct ConfigStuff cstuff;

    fixcstuff(&cstuff);
    DefaultConfig(&cstuff);
    cstufffix(&cstuff);
    config_changed = 0;
    config_from_file = 0;
}

/* Fill a ConfigStuff with pointers to DOpus's global configuration data (before calling the library). */
void fixcstuff(cstuff)
struct ConfigStuff *cstuff;
{
    cstuff->config = config;
    cstuff->typekey = filetype_key;
    cstuff->firsttype = dopus_firsttype;
    cstuff->firstbank = dopus_firstgadbank;
    cstuff->curbank = dopus_curgadbank;
    cstuff->firsthotkey = dopus_firsthotkey;
}

/* Copy the (possibly changed) pointers from a ConfigStuff back to the globals (after calling the library). */
void cstufffix(cstuff)
struct ConfigStuff *cstuff;
{
    config = cstuff->config;
    filetype_key = cstuff->typekey;
    dopus_firsttype = cstuff->firsttype;
    dopus_firstgadbank = cstuff->firstbank;
    dopus_curgadbank = cstuff->curbank;
    dopus_firsthotkey = cstuff->firsthotkey;
}
