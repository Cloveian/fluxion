#ifndef FLUXION_SETTINGS_H
#define FLUXION_SETTINGS_H

/*
    the mode page's screen settings and the save / load of all of them (angle and
    trig are core/settings.h). the form (by hand / expanded / ...) and the
    identity toggles still live in app.c behind the app_* calls in app.h
*/

#include <stdbool.h>
#include "core/settings.h"

/* the screen. brightness is [2nd] up/down, 0 brightest .. 7 darkest (screen.h),
   theme indexes themes[] (theme.h), one past the end is the custom one */
extern int setting_brightness;
extern int setting_theme;

/* to and from the store (platform/store.h), a few bytes in their own slot. the
   mode page saves after every flip, the app loads at start. the form and
   rationalize go through app.h */
void settings_save(void);
void settings_load(void);

#endif
