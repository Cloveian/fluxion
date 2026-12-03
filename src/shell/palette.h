#ifndef FLUXION_PALETTE_H
#define FLUXION_PALETTE_H

#include <stdbool.h>
#include "input/actions.h"
#include "device/screen.h"

/* the desktop's Ctrl+K: type a few letters, a list of the commands and menu entries that match, Enter does the picked one */

#ifdef SCREEN_RESIZABLE
bool palette_is_open(void);
void palette_open(void);
void palette_close(void);
/* a key while it's open. true when it picked a menu entry, run is what that does (closed already). catalog items go into the line themselves */
bool palette_act(action_t a, action_t *run);
/* a click: on a row it picks it, anywhere else it shuts. a is what to run, A_NONE if nothing */
bool palette_click(int x, int y, action_t *a);
void palette_draw(void);
#else
static inline bool palette_is_open(void) { return false; }
static inline void palette_open(void) {}
static inline void palette_close(void) {}
static inline bool palette_act(action_t a, action_t *run) { (void)a; (void)run; return false; }
static inline bool palette_click(int x, int y, action_t *a) { (void)x; (void)y; (void)a; return false; }
static inline void palette_draw(void) {}
#endif

#endif
