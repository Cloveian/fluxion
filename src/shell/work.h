#ifndef FLUXION_WORK_H
#define FLUXION_WORK_H

/* the steps page on screen. what it shows is core/work.h */

#include "core/work.h"

bool work_act(action_t a); /* false if it means nothing here */
/* everything under the status bar */
void work_draw(void);

#endif
