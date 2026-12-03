#ifndef FLUXION_WORK_H
#define FLUXION_WORK_H

/* the steps page on screen. what it shows is core/work.h */

#include "core/work.h"
#include "render/layout.h"

typedef struct {
    box_t *b;
    bool move; /* the line between two, drawn in the accent */
    int level; /* 1 for working under a main line */
} work_line_t;

/* the lines showing now as boxes for the caller to keep and free, the page closed. how many */
int work_take(work_line_t *out, int max);

bool work_act(action_t a); /* false if it means nothing here */
/* everything under the status bar */
void work_draw(void);

#endif
