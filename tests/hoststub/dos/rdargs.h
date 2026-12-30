/* host-test stub: lets src/Checksum/checksum.c compile on Linux (its main() is not used there) */
typedef long LONG; typedef unsigned char *STRPTR; struct RDArgs { int x; };
struct RDArgs *ReadArgs(STRPTR t,LONG *a,struct RDArgs *r); void FreeArgs(struct RDArgs *r);
