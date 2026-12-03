#ifndef FLUXION_PAGE_H
#define FLUXION_PAGE_H

#include "core/page.h"

/* everything under the status bar, down to the bottom of the screen */
void page_draw(void);

/* the row of the list page under a click, where the last draw put them. false off the rows */
bool page_row_at(int x, int y, int *row);

#endif
