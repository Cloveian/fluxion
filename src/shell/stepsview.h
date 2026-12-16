#ifndef FLUXION_STEPSVIEW_H
#define FLUXION_STEPSVIEW_H

#include <stdbool.h>
#include "device/screen.h"

/* the desktop's steps under an answer in the history, the same lines the steps page shows */

#if defined(SCREEN_RESIZABLE) && !defined(FLX_NO_STEPS)
/* the steps of the highlighted entry (the last one) under its answer, or gone again when they're up. says why on core.status when there are none */
void stepsview_toggle(void);
/* the steps are showing under entry i */
bool stepsview_on(int i);
/* how far up they take an entry's rows */
int stepsview_height(int i);
/* draws them with their bottom at y, left and right the history's edges. the y above them */
int stepsview_draw(int x, int y, int right, int top);
/* lets go of them when their entry's gone */
void stepsview_check(void);
#else
static inline void stepsview_toggle(void) {}
static inline bool stepsview_on(int i) { (void)i; return false; }
static inline int stepsview_height(int i) { (void)i; return 0; }
static inline int stepsview_draw(int x, int y, int right, int top) { (void)x; (void)right; (void)top; return y; }
static inline void stepsview_check(void) {}
#endif

#endif
