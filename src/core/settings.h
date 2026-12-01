#ifndef FLUXION_CORE_SETTINGS_H
#define FLUXION_CORE_SETTINGS_H

/* the mode page's settings that change what an answer is. the form and the
   identity toggles still live in app.c behind the app_* calls in app.h, the
   screen ones (brightness, theme) are ui/settings.h */

typedef enum { ANGLE_RADIANS, ANGLE_DEGREES } angle_t;

extern angle_t setting_angle;

/* what solve gives for sin(x) = 1/2. the whole family (pi/6 + 2pi n, like the
   nspire) or just the ones in one turn, 0 up to 2pi (360 in degrees) */
typedef enum { TRIG_GENERAL, TRIG_ONE_TURN } trig_t;

extern trig_t setting_trig;

#endif
