#ifndef FLUXION_AREAS_H
#define FLUXION_AREAS_H

#include <stdbool.h>
#include "render/draw.h"
#include "device/screen.h"

/* the bands down the screen, where everything in shell/ gets its edges */
typedef struct {
    rect_t top; /* modifiirs, form, battery. the desktop's menu bar */
    rect_t body; /* history and the input line, or a page */
    rect_t keys; /* soft-key names. the desktop's status strip, a page's keys go in it */
    rect_t pad; /* the desktop's button panel under the body, w is 0 when it's off or doesn't fit */
} areas_t;

/* the desktop's input is linked: menu bar on top, status strip at the bottom, none of the calculator's bars. always false on the calculators */
#ifdef SCREEN_RESIZABLE
extern bool on_desktop;
#else
#define on_desktop false
#endif

extern areas_t areas;

#define MARGIN 4 /* from the screen's edge to the bars and the history */

/* the nspire has no keys under its screen: no folder bar, [menu] drops a list of the five down from the top like its own */
#ifdef _TINSPIRE
#define NSPIRE 1
#else
#define NSPIRE 0
#endif

/* where a page's content ends, above the key row or past it when the page has no keys */
int areas_page_bottom(bool keys);

/* where the history's band ends, the nspire's main screen gets the bar's rows too */
int areas_body_bottom(void);

/* after the fonts, the top bar is as tall as the label font */
void areas_init(void);

#endif
