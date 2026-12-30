/* ufont - spike for UTF-8 text on AmigaOS 3: a bitmap Unicode font plus a UText()/UTextLength() renderer.
   See ufont.c.  This is the userland prototype of what a graphics.library Text() patch would later do. */
#ifndef UFONT_H
#define UFONT_H
#include <exec/types.h>
#include <graphics/rastport.h>
#include <exec/semaphores.h>

struct UGlyph { ULONG cp; UBYTE rows[8]; };

struct UFont {
    ULONG count;
    UWORD w,h;                      /* cell size, 8x8 in the spike */
    struct UGlyph *glyphs;          /* sorted by cp (inside blob) */
    UBYTE *blob;
    ULONG blobsize;
    struct UGlyph *latin1[256];     /* direct table for U+0000..U+00FF */
    struct UGlyph *missing;         /* shown for code points the font lacks */
};

struct UFont *ufont_load(const char *path);
void ufont_free(struct UFont *f);
/* decode one UTF-8 sequence; an invalid byte yields that byte as a Latin-1 code point (old Amiga names). Returns length used. */
int ufont_decode(const unsigned char *s, int avail, ULONG *cp);
/* number of cells the text occupies */
int UTextLength(struct UFont *f, const char *s, int len);
/* draw like graphics Text(): at the RastPort pen position, honours APen/BPen/DrawMode, advances the pen */
void UText(struct UFont *f, struct RastPort *rp, const char *s, int len);
/* how many bytes of S fit into PIXELS pixels (whole characters only) */
int UTextFit(struct UFont *f, const char *s, int len, int pixels);
struct UGlyph *ufont_lookup(struct UFont *f, ULONG cp);
extern struct SignalSemaphore ufont_sem;
int ufont_chipbuf_init(void);
void ufont_chipbuf_free(void);
#endif
