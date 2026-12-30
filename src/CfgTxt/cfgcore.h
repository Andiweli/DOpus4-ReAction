/* cfgcore: Directory Opus 4 configuration (binary DirectoryOpus.CFG, version 10022) <-> text.  See cfgcore.c. */
#ifndef CFGCORE_H
#define CFGCORE_H
struct CfgBuf {
    char *p;
    long len, cap;
}; /* result buffer (memory belongs to the core: valid until cfgcore_free()) */
int cfgcore_dump(const UBYTE *data, long len, struct CfgBuf *out); /* 1 = ok; binary -> text */
int cfgcore_build(char *text, struct CfgBuf *out);                 /* 1 = ok; text -> binary (TEXT is modified) */
const char *cfgcore_error(void);                                   /* why the last call failed */
void *cfgcore_alloc(long size);                                    /* zeroed memory that cfgcore_free() releases */
void cfgcore_free(void);
#endif
