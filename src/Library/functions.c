/*
; Directory Opus 4
; Original GPL release version 4.12
; Copyright 1993-2000 Jonathan Potter
; 
; This program is free software; you can redistribute it and/or
; modify it under the terms of the GNU General Public License
; as published by the Free Software Foundation; either version 2
; of the License, or (at your option) any later version.
; 
; This program is distributed in the hope that it will be useful,
; but WITHOUT ANY WARRANTY; without even the implied warranty of
; MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
; GNU General Public License for more details.
; 
; You should have received a copy of the GNU General Public License
; along with this program; if not, write to the Free Software
; Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
; 
; All users of Directory Opus 4 (including versions distributed
; under the GPL) are entitled to upgrade to the latest version of
; Directory Opus version 5 at a reduced price. Please see
; http://www.gpsoft.com.au for more information.
; 
; The release of Directory Opus 4 under the GPL in NO WAY affects
; the existing commercial status of Directory Opus 5.
*/

/*
 * functions.c - small utilities: Workbench screen info, random numbers, string helpers, sprintf (dopus.library)
 */
#define PROTO_DOPUS_H
#include "dopuslib.h"

extern ULONG RangeSeed;

/* Copy the Workbench screen's structure into SCREEN (to learn its size, fonts, borders). */
void __saveds GetWBScreen(register struct Screen *screen __asm("a0"))
{
    struct Screen *scr;

    D(bug("GetWBScreen()\n"); /*Delay(50);*/)
    if (scr = LockPubScreen(NULL /*"Workbench"*/)) {
        CopyMem(scr, screen, sizeof(struct Screen));
        UnlockPubScreen(NULL, scr);
    }
}

/* Seed DOpus's random number generator (Random()); used by the Encrypt function (main5.c). */
void __saveds Seed(register int seed __asm("d0"))
{
    D(bug("Seed()\n"); /*Delay(50);*/)
    RangeSeed = FastRand(seed);
}

UWORD /*__saveds*/ Random(register UWORD limit __asm("d0"))
{
    D(bug("Random()\n"); /*Delay(50);*/)
    return RangeRand(limit + 1);
}

void /*__saveds*/ BtoCStr(register BSTR bstr __asm("a0"), register char *cstr __asm("a1"), register int len __asm("d0"))
{
    char *c = (char *)(bstr << 2);
    short i = 0;

    len--;
    i = *((UBYTE *)c);
    c++;
    if (i < len) len = i;
    for (i = 0; i < len; i++) *(cstr++) = *(c++);
    *cstr = 0;
}

/* Exchange SIZE bytes between SRC and DST. */
void SwapMem(register char *src __asm("a0"), register char *dst __asm("a1"), register int size __asm("d0"))
{
    register char tmp;

    //D(bug("SwapMem()\n");/*Delay(50);*/)
    for (; size; size--) {
        tmp = *dst;
        *dst++ = *src;
        *src++ = tmp;
    }
}

/* Helper for RawDoFmt(): store one character (register arguments, as RawDoFmt calls it). */
void stuffChar(register char c __asm("d0"), register char *buf __asm("a3"))
{
    //    move.b d0,(a3)+
    asm("moveb %d0,%a3@+");
    //      *buf++ = c;
    //    rts
}

#include <stdarg.h>
#include <clib/alib_stdio_protos.h>

/* sprintf() through exec's RawDoFmt(). Remember: %ld for 32-bit values, %d is 16 bits. */
void __saveds __stdargs LSprintf(char *buf, char *fmt, ...)
{
    va_list args;

    //D(bug("LSprintf()\n");/*Delay(50);*/)
    va_start(args, fmt);
    //    movem.l a2/a3/a6,-(sp)
    //    move.l 4*4(sp),a3
    //    move.l 5*4(sp),a0
    //    lea.l 6*4(sp),a1
    //    lea.l stuffChar(pc),a2
    //    move.l 4,a6
    //    jsr _LVORawDoFmt(a6)
    RawDoFmt(fmt, args, stuffChar, buf);
    va_end(args);
    //    movem.l (sp)+,a2/a3/a6
    //    rts
}

/* Upper case of C, aware of Latin-1 accented letters (via utility.library's ToUpper()). */
unsigned char __saveds LToUpper(register unsigned char c __asm("d0"))
{
    //D(bug("LToUpper()\n");/*Delay(50);*/)
    return ToUpper(c);
}

/* Lower case of C (Latin-1 aware). */
unsigned char __saveds LToLower(register unsigned char c __asm("d0"))
{
    //D(bug("LToLower()\n");/*Delay(50);*/)
    return ToLower(c);
}

/* Copy SRC to DST in upper case. */
void __saveds StrToUpper(register unsigned char *src __asm("a0"), register unsigned char *dst __asm("a1"))
{
    //D(bug("LStrToUpper()\n");/*Delay(50);*/)
    while ((*dst++ = ToUpper(*src++)));
}

/* Copy SRC to DST in lower case. */
void __saveds StrToLower(register unsigned char *src __asm("a0"), register unsigned char *dst __asm("a1"))
{
    //D(bug("LStrToLower()\n");/*Delay(50);*/)
    while ((*dst++ = ToLower(*src++)));
}

void /*__saveds*/ LStrnCat(register char *s1 __asm("a0"), register char *s2 __asm("a1"), register int len __asm("d0"))

{
    D(bug("LStrnCat()\n"); /*Delay(50);*/)
    while (*s1++);
    for (s1--; len; len--) {
        *s1++ = *s2++;
        if (!(*s2)) break;
    }
    *s1 = 0;
}

void /*__saveds*/ LStrCat(register char *s1 __asm("a0"), register char *s2 __asm("a1"))

{
    D(bug("LStrCat()\n"); /*Delay(50);*/)
    LStrnCat(s1, s2, 0xffff);
}

void /*__saveds*/ LStrCpy(register char *dst __asm("a0"), register char *src __asm("a1"))

{
    while ((*dst++ = *src++));

}

void /*__saveds*/ LStrnCpy(register char *dst __asm("a0"), register char *src __asm("a1"), register int len __asm("d0"))

{
    char c;

    //D(bug("LStrnCpy()\n");Delay(50);)
    while (len-- >= 0) {
        c = *src++;

        *dst++ = c;
        if (!c) break;
    }
    *(--dst) = 0;
}

/*
 * Compare at most LEN characters of S1 and S2 ignoring case (fixed in 4.17 final: compared one character too
 * many).
 */
int __saveds LStrnCmpI(register char *s1 __asm("a0"), register char *s2 __asm("a1"), register int len __asm("d0"))

{
    register int c1, c2;
    //D(bug("LStrnCmpI()\n");/*Delay(50);*/)

    /* 22.22: compare at most LEN characters (the old loop compared LEN+1, so a prefix test such as
       LStrnCmpI(name,"Read",4) also looked at the 5th character and failed); compare as unsigned characters
       (the old signed 'char' difference gave the wrong sign for characters >= 0x80). */
    while (len-- > 0) {
        c1 = ToUpper(*(unsigned char *)s1++);
        c2 = ToUpper(*(unsigned char *)s2++);

        if (c1 != c2) return (c1 > c2) ? 1 : -1;
        if (c1 == 0) break;
    }
    return 0;
}

int /*__saveds*/ LStrCmpI(register char *s1 __asm("a0"), register char *s2 __asm("a1"))

{
    //D(bug("LStrCmpI()\n");/*Delay(50);*/)
    return LStrnCmpI(s1, s2, 0x7fff);
}

int /*__saveds*/ LStrnCmp(register char *s1 __asm("a0"), register char *s2 __asm("a1"), register int len __asm("d0"))

{
    register int c1, c2;

    //D(bug("LStrnCmp()\n");/*Delay(50);*/)
    /* same off-by-one and signed-char problems as LStrnCmpI */
    while (len-- > 0) {
        c1 = *(unsigned char *)s1++;
        c2 = *(unsigned char *)s2++;

        if (c1 != c2) return (c1 > c2) ? 1 : -1;
        if (c1 == 0) break;
    }
    return 0;
}

int /*__saveds*/ LStrCmp(register char *s1 __asm("a0"), register char *s2 __asm("a1"))

{
    //D(bug("LStrCmp()\n");/*Delay(50);*/)
    return LStrnCmp(s1, s2, 0x7fff);
}

int atoi(const char *str)
{
    LONG i;

    //D(bug("atoi()\n");Delay(50);)
    StrToLong(str, &i);

    return i;
}
