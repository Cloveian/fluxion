#ifndef FLUXION_HISTORY_VIEW_H
#define FLUXION_HISTORY_VIEW_H

#include "render/layout.h"

/* what the history entries look like on screen. the core keeps rows, the boxes are drawn here (when an entry comes in) and kept by its id */

/* the boxes of history[i], NULL if it has none. out NULL means a message instead. a calculator draws them from the rows each time (entry_drop after) cuz its heap is ~16 KB */
box_t *entry_in(int i);
box_t *entry_out(int i);
void entry_drop(int i);

#endif
