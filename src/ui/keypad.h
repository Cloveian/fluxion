#ifndef FLUXION_KEYPAD_H
#define FLUXION_KEYPAD_H

#include <stdbool.h>
#include "input/actions.h"
#include "platform/screen.h"

/* the desktop's panel of buttons beside the history, clicks come out as the same actions the keys give */

#ifdef SCREEN_RESIZABLE
#define KEYPAD_W 180 /* layout pixels, the window has to be a bit wider than that plus the history */

bool keypad_wanted(void); /* on, whether or not it fits */
void keypad_toggle(void);
void keypad_draw(void);
bool keypad_click(int x, int y, action_t *a);
#else
static inline bool keypad_wanted(void) { return false; }
static inline void keypad_toggle(void) {}
static inline void keypad_draw(void) {}
static inline bool keypad_click(int x, int y, action_t *a) { (void)x; (void)y; (void)a; return false; }
#endif

#endif
