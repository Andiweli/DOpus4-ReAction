/*
 * cfgra.h - ReAction windows of ConfigOpus: what racfg.c (framework) and the ra*.c files with the pages share.
 * GPL, see ../ra/ra.h.
 *
 * With cfg_ra = 1 the classic window "Window" is an invisible point on the screen. Each ReAction window that is open
 * takes its place in the variable Window (cra_open(), cra_end()), so that requesters, file requesters and busy()
 * always belong to the window on top; the one below is blocked meanwhile.
 *
 * A page is a function that returns 1 (okay), 0 (cancel) or RA_FAILED: then nothing has been changed, and ConfigOpus
 * goes on with its classic windows. Pages read their gadgets only when Okay is clicked.
 */
#ifndef CFGRA_H
#define CFGRA_H

#define RA_MAXOBJ   420
#define RA_MAXMEM   400
#define RA_MAXLISTS 40
#define RA_MAXKEYS  48
#include "../ra/radlg.h"

/* IDs of the buttons that many windows have; the page's own ones start at ID_USER. */
enum { ID_OKAY = 1, ID_CANCEL, ID_DEFAULT, ID_LOAD, ID_LISTGAD, ID_USER = 20 };

/* A list of tags that is made step by step. */
#define CRA_MAXTAGS 60
struct CraTags {
    struct TagItem t[CRA_MAXTAGS + 1];
    int n;
};

/* A table of ConfigGadgets as ReAction gadgets. */
struct CraTable {
    struct ConfigGadget *tab;
    Object **gad;     /* gadget of each line; radio buttons: a chooser at the first one */
    char **strings;   /* buffers of the string gadgets, in the order of the table */
    int idbase;       /* line A has the ID idbase + A */
};

/* A row of buttons in the colours of the program. */
struct CraColours {
    Object *gad[16];
    int num, id, sel;
};

extern int cfg_ra;

/* racfg.c */
int cra_start(void);
struct RaGui *cra_begin(ULONG classes);
int cra_open(struct RaGui *g, char *title, Object *root);
void cra_end(struct RaGui *g);
int cra_event(struct RaGui *g, int *id, int *code);
void cra_busy(int on);
void cra_tag(struct CraTags *t, ULONG tag, ULONG data);
Object *cra_layout(struct RaGui *g, struct CraTags *t);
Object *cra_filler(struct RaGui *g);
Object *cra_group(struct RaGui *g, char *title, Object *body);
Object *cra_labelled(struct RaGui *g, char *label, Object *gad);
Object *cra_first(struct RaGui *g, int id, int text);
Object *cra_root(struct RaGui *g, Object *body, int flags);
#define CRAF_LOAD 1 /* with "Default" and "Open..." */
#define CRAF_FIX  2 /* the body does not grow with the window */
int cra_width(struct RaGui *g, char *text);
char *cra_plain(struct RaGui *g, char *text);
Object *cra_table(struct RaGui *g, struct CraTable *t, struct ConfigGadget *tab, int idbase, int flag, int flag2,
                  char **strings);
void cra_tableread(struct CraTable *t, char *flag, char *flag2);
int cra_readflags(struct CraTable *t, int value, int old);
int cra_tablereq(struct RaGui *g, struct CraTable *t, int id, Object *page);
int cra_browse(struct RaGui *g, Object *page, Object *gad, char *defdir, int dir, int size);
Object *cra_subpages(struct RaGui *g, char **names, Object **pages, const char *order, int num, int current,
                     Object **list, Object **page);
Object *cra_colours(struct RaGui *g, struct CraColours *c, int id, int sel);
void cra_setcolour(struct RaGui *g, struct CraColours *c, int sel, Object *page);
int cra_colourevent(struct RaGui *g, struct CraColours *c, int id, Object *page);
int cra_pen(int colour);
int cra_capturekey(char *text, USHORT *code, USHORT *qual);
void cra_info(struct RaGui *g, Object *box, char *text);
char *cra_nodots(char *text);
int cra_list(char *title, char **items, char *marks, int *item, int lines);
void cra_help(char *page, char *sub);
int cra_mainloop(void);

/* rapages.c */
int ra_operation(void);
int ra_system(void);

/* options.c, keyspage.c, fcolpage.c */
int ra_keys(void);
/* parts of the windows "System" and "File types" */
Object *opts_page(struct RaGui *g, struct CraTable *tab, int id);
int opts_take(struct CraTable *tab);
void opts_undo(void);
Object *fcol_page(struct RaGui *g);
void fcol_shown(Object *page);
int fcol_event(int id);
void fcol_okay(void);
void fcol_closed(int okay);

/* rascreen.c */
int ra_screen(void);

/* rafunc.c */
int ra_editfunction(struct dopusfunction *func, int type, APTR data);
int ra_editfileclass(struct fileclass *cl, int new);
int ra_funcrequester(int type, char *buf, char *title);

/* rabuttons.c */
int ra_buttons(void);
int ra_menus(void);
int ra_drives(void);

/* ralists.c */
int ra_filetypes(void);
int ra_hotkeys(void);

#endif
