#ifndef FLUXION_CORE_PAGE_H
#define FLUXION_CORE_PAGE_H

/*
    full screen pages over the main screen: the catalog, the mode menu, the
    stored names (drawn in shell/page.c). a page is a titled list, each row has
    a label, maybe a value on the right (a setting's state, the keys that type it) and a help
    text that shows under the list for the highlighted row.

    pages stack, so one can open another (mode -> a submenu) and [clear] goes
    back one. the app hands its keys to page_act() while one is open.
*/

#include <stdbool.h>
#include "input/actions.h"

typedef struct {
    const char *title;
    int count;
    const char *(*label)(int i);
    const char *(*value)(int i); /* NULL for none, on the page or for a row */
    const char *(*help)(int i); /* same */
    bool (*pick)(int i); /* [enter], true closes the page */
    bool (*header)(int i); /* section title rows the cursor hops over, NULL if none */
    const char *const *softkeys; /* five names for a bar along the bottom, NULL for no bar */
    int (*jump)(int k); /* soft key k (0-4) pressed, the row to go to or -1 */
    bool (*adjust)(int i, int dir); /* left / right (-1, 1) on a row, true when it took it. NULL pages page a screen at a time */
    bool (*turn)(int dir); /* left / right (-1, 1) at page level, true when it moved to another page of its own (it calls page_reset) */
    bool (*more)(int i); /* shift / alpha right on a row, true when it took it */
} page_t;

void page_open(const page_t *page);
void page_close(void);
void page_reset(void); /* cursor and scroll back to the top, for a page that changed what it lists */
bool page_is_open(void);

/* a letter jumps to the next row starting with it. false if it means nothing here */
bool page_act(action_t a);
const char *const *page_softkeys(void); /* the open one's, NULL if it has none */

/* for whoever draws it: the open page, its cursor row and the first row showing. the drawer moves top to keep the cursor in view and says how many rows fit (paging) */
const page_t *page_current(void);
int page_sel(void);
int page_top(void);
void page_set_top(int top);
void page_set_shown(int rows);
bool page_is_header(int i);

#endif
