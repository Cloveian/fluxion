#ifndef FLUXION_KEYPAD_H
#define FLUXION_KEYPAD_H

#include <stdbool.h>
#include "input/actions.h"
#include "platform/screen.h"

/* the desktop's panel of buttons under the input line, clicks come out as the same actions the keys give */

#ifdef SCREEN_RESIZABLE
#define KEYPAD_MIN_W 360 /* layout pixels, narrower than this hides it */

bool keypad_wanted(void); /* on, whether or not it fits */
void keypad_toggle(void);
int keypad_height(void);
void keypad_draw(void);
bool keypad_click(int x, int y, action_t *a);
#else
static inline bool keypad_wanted(void) { return false; }
static inline void keypad_toggle(void) {}
static inline void keypad_draw(void) {}
static inline bool keypad_click(int x, int y, action_t *a) { (void)x; (void)y; (void)a; return false; }
#endif

#endif
