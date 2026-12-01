#include "settings.h"
#include "form.h"

angle_t setting_angle = ANGLE_RADIANS;  /* the engine's native one */
trig_t setting_trig = TRIG_GENERAL;

void settings_pack(unsigned char *b) {
    b[0] = (unsigned char)setting_angle;
    b[1] = (unsigned char)form_get();
    b[2] = (unsigned char)form_rationalize();
    b[3] = (unsigned char)setting_trig;
}

void settings_unpack(const unsigned char *b) {
    setting_angle = b[0] == ANGLE_DEGREES ? ANGLE_DEGREES : ANGLE_RADIANS;
    if(b[1] < FORM_COUNT)
        form_put((form_t)b[1]);
    if(form_rationalize() != (b[2] != 0))
        form_toggle_rationalize();
    setting_trig = b[3] == TRIG_ONE_TURN ? TRIG_ONE_TURN : TRIG_GENERAL;
}
