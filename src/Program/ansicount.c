/* Directory Opus 4 - line counting for the viewer's ANSI mode, in C.
   Replaces the assembler version (assembly.asm, now _ansicountlines_old): that one kept its tab size in a variable inside the CODE hunk
   (self-modifying data) and hung on the first real use, when the viewer colouring (view.c, hilite) started using the ANSI mode.
   Same algorithm: counts the lines of the (ANSI) text and inserts the line breaks of the word wrap into the buffer. */

#include "dopus.h"
#include "view.h"

/*
 * Count the lines of an ANSI text for the viewer, skipping escape sequences (ESC [ ... letter) which take no
 * space on screen. C replacement for the assembler version (see the comment above).
 */
int ansicountlines(struct ViewData *vd)
{
    signed char *p = (signed char *)vd->view_text_buffer, *lastspace = NULL;
    long size = vd->view_file_size, mll = vd->view_max_line_length, tabsize = vd->view_tab_size;
    long lines = 0, col = 0, tabskip = tabsize, limit = mll - 10;
    int inesc = 0;

    for (; size > 0; p++, size--) {
        signed char c = *p;

        if (!(c >= ' ' || c < 0 || c == '\t' || c == '\n' || c == 27)) {
            *p = c = ' ';
        } /* control characters are shown as spaces */
        else if (c == 27) {
            inesc = 1;
            continue;
        }
        else if (inesc) { /* inside ESC [ digits ; letter : not shown, not counted */
            if (!(c == ';' || c == '[' || (c >= '0' && c <= '9'))) inesc = 0;
            continue;
        }

        if (c == '\t') {
            col += tabskip;
            tabskip = tabsize;
        }
        else {
            col++;
            if (--tabskip <= 0) tabskip = tabsize;
        }

        if (col >= mll) { /* word wrap */
            if (lastspace && (p - lastspace) < limit) {
                size += (p - lastspace);
                p = lastspace;
            }
            *p = '\n';
            lines++;
            col = 0;
            inesc = 0;
            tabskip = tabsize;
            lastspace = NULL;
        }
        else if (c == '\n') {
            lastspace = NULL;
            lines++;
            col = 0;
            inesc = 0;
            tabskip = tabsize;
        }

        if (*p == ' ' || *p == '\t') lastspace = p;
    }
    return (int)lines;
}
