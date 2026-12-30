OPTIONAL: Unicode text for Directory Opus (and any program that draws text through graphics.library Text/TextLength/TextFit)

 1. Shell:  unicodefont          (leave the window open; CTRL-C removes everything again; "unicodefont NOPATCH" = font only)
 2. ConfigOpus -> Fonts: choose "unicode.font" size 8 as the lister font; save, restart Directory Opus.
 Names (and anything else drawn in that font) may now be UTF-8: Latin-1/Ext-A, Greek, Cyrillic, symbols and arrows are shown;
 CJK/emoji = empty boxes (8x8 font).  Programs that do their own text drawing (editors like CED, Workbench icon labels) do not benefit.
 Keep unicodefont and unscii8.uf8 together.  The patch is system-wide while it runs: save your work first; a reboot removes it.
 Without the font, Directory Opus has the lister popup menu item "UTF-8 file names" (shows UTF-8 names as Latin-1).
 The Shell (console.device) cannot show UTF-8 names properly, with or without the font: letters that contain a byte
 0x80-0x9F (e.g. c/e with caron) are control codes for the console and garble the line.
 Font: Unscii-8 by Viznut (public domain).
