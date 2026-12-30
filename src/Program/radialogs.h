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
int ra_about(char *program, char *licence);
int ra_diskinfo(short *heads, char **values, int used, int (*changed)(void));
int ra_columns(char **names, int count, ULONG *shown);
int ra_printpicture(char *names, char *values, char *sel, int *formfeed, int *title);

struct RaGui;
struct RaGui *ra_openabort(char *title, char *text, char *abort);
ULONG ra_abortsig(struct RaGui *g);
int ra_checkabort(struct RaGui *g);
void ra_closeabort(struct RaGui *g);

struct MsgPort *ra_progressport(int command);
void ra_progressquit(void);
