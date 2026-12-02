#include "settings.h"

#include "theme.h"
#include "platform/screen.h"
#include "platform/store.h"

int setting_brightness = 2;
int setting_theme = 0;

/* format byte, angle, form, rationalize, trig, brightness, theme, then the custom theme's six steps. nothing fancy, anything off and it's ignored. format 2 grew the trig byte, 3 the two screen ones, 4 the custom theme, anything older just gets dropped */
#define SLOT "FLXMODE"
#define SCREEN (1 + SETTINGS_BYTES) /* where brightness is, theme next, then the custom steps */
#define SIZE (SCREEN + 2 + CUS_COUNT)

void settings_save(void) {
    unsigned char b[SIZE];
    int i;

    b[0] = 4;
    settings_pack(b + 1);
    b[SCREEN] = (unsigned char)setting_brightness;
    b[SCREEN + 1] = (unsigned char)setting_theme;
    for(i = 0; i < CUS_COUNT; i++)
        b[SCREEN + 2 + i] = custom_theme[i];
    store_save(SLOT, b, sizeof b);
}

void settings_load(void) {
    unsigned char b[SIZE];
    size_t got = store_load(SLOT, b, sizeof b);
    int i;

    if(got == SCREEN + 2 && b[0] == 3) { /* the same without the custom steps, which stay at their defaults. green, rose and paper moved up one for contrast light */
        b[0] = 4;
        b[SCREEN + 1] = b[SCREEN + 1] >= 3 ? (unsigned char)(b[SCREEN + 1] + 1) : b[SCREEN + 1];
    } else if(got != SIZE)
        b[0] = 0;
    if(b[0] == 4) {
        settings_unpack(b + 1);
        setting_brightness = b[SCREEN] <= 7 ? b[SCREEN] : screen_brightness_current();
        setting_theme = b[SCREEN + 1] < theme_total() ? b[SCREEN + 1] : 0;
        if(got == SIZE)
            for(i = 0; i < CUS_COUNT; i++)
                custom_theme[i] = b[SCREEN + 2 + i] < custom_steps(i) ? b[SCREEN + 2 + i] : custom_theme[i];
    } else {
        setting_brightness = screen_brightness_current();  /* nothing saved yet, or an older format. start where the OS was */
    }

    /* outside the if, a first run with nothing saved still wants the defaults on screen */
    theme_apply(setting_theme);
    screen_brightness(setting_brightness);
}
