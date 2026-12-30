/* radialogs.h - ReAction versions of the requesters (radialogs.c) and of the progress window (raprogress.c) */

#ifndef RA_FAILED
#define RA_FAILED ((int)0x80000001) /* use the classic requester */
#endif

int ra_getrenamedata(char *src, char *dst);
int ra_getselectdata(char **buffer, int *base, int *type);
int ra_getprotectdata(int *prot, int *mask);
int ra_getmakelinkdata(char *namebuf, char *destbuf, int *type);
int ra_get_search_data(char *buffer, int *flagptr, struct Window *window);
int ra_choosedir(char **table, char *buf);
int ra_versioninfo(char *program, char *system, char *configfile);

struct MsgPort *ra_progressport(int command);
void ra_progressquit(void);
