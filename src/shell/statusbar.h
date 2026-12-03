#ifndef FLUXION_STATUSBAR_H
#define FLUXION_STATUSBAR_H

#include "device/screen.h"

/* the desktop's strip along the bottom: the message, the answer form, the angle mode and the working dot */

#ifdef SCREEN_RESIZABLE
/* message is the one-line status or NULL, form the name of a non-normal answer form or NULL */
void statusbar_draw(const char *message, const char *form);
/* a page's five keys as buttons in the strip, F1 to F5 on the keyboard. lit is the one pressed or -1, off a bit per greyed out one */
void statusbar_keys(const char *const names[5], int lit, unsigned off);
void statusbar_working(unsigned frame);
void statusbar_hint(unsigned long seconds);
#else
static inline void statusbar_draw(const char *message, const char *form) { (void)message; (void)form; }
static inline void statusbar_keys(const char *const names[5], int lit, unsigned off) { (void)names; (void)lit; (void)off; }
static inline void statusbar_working(unsigned frame) { (void)frame; }
static inline void statusbar_hint(unsigned long seconds) { (void)seconds; }
#endif

#endif
