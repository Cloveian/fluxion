#ifndef FLUXION_CORE_SETTINGS_H
#define FLUXION_CORE_SETTINGS_H

/* the mode page's settings that change what an answer is, with the form and
   rationalize from core/form.h. the screen ones (brightness, theme) are
   shell/settings.h */

typedef enum { ANGLE_RADIANS, ANGLE_DEGREES } angle_t;

extern angle_t setting_angle;

/* what solve gives for sin(x) = 1/2. the whole family (pi/6 + 2pi n, like the
   nspire) or just the ones in one turn, 0 up to 2pi (360 in degrees) */
typedef enum { TRIG_GENERAL, TRIG_ONE_TURN } trig_t;

extern trig_t setting_trig;

/* angle, form, rationalize, trig as 4 bytes, for the slot shell/settings.c keeps them in with the screen ones. anything off in unpack is ignored */
#define SETTINGS_BYTES 4
void settings_pack(unsigned char *b);
void settings_unpack(const unsigned char *b);

#endif
