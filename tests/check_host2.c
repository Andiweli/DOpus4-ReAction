#define HOST
#define main amiga_main
#include "../src/Checksum/checksum.c"
#undef main
int main(int c,char **v) { return do_check(v[1],0); }
struct RDArgs *ReadArgs(STRPTR t,LONG *a,struct RDArgs *r) { return 0; } void FreeArgs(struct RDArgs *r) {}
