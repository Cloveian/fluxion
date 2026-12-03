#include "areas.h"

#include "keypad.h"
#include "input/input.h"
#include "device/screen.h"

#define KEYS_H 15

areas_t areas;

#ifdef SCREEN_RESIZABLE
bool on_desktop;
#endif

void areas_init(void) {
    const font_t *small = draw_label_font();
    int top_h = small->ascent + small->descent + 3;

    areas.top = (rect_t){ 0, 0, SCREEN_W, top_h };
    areas.keys = (rect_t){ 0, SCREEN_H - KEYS_H, SCREEN_W, KEYS_H };
#ifdef SCREEN_RESIZABLE
    on_desktop = input_desktop();
    if(on_desktop) {
        int line = small->ascent + small->descent, strip_h = line + 11; /* room for a page's buttons */

        areas.top.h = line + 8;
        areas.keys = (rect_t){ 0, SCREEN_H - strip_h, SCREEN_W, strip_h };
    }
#endif
    areas.body = (rect_t){ 0, areas.top.h, SCREEN_W, areas.keys.y - areas.top.h };
    areas.pad = (rect_t){ 0, 0, 0, 0 };
#ifdef SCREEN_RESIZABLE
    if(keypad_wanted() && SCREEN_W >= KEYPAD_MIN_W && areas.body.h >= keypad_height() + 150) { /* 150 is what the history needs */
        int h = keypad_height();

        areas.pad = (rect_t){ 0, areas.keys.y - h, SCREEN_W, h };
        areas.body.h -= h;
    }
#endif
}

int areas_page_bottom(bool keys) {
    return keys || on_desktop ? areas.keys.y : areas.keys.y + areas.keys.h; /* the desktop's strip stays under a page that has no keys */
}

int areas_body_bottom(void) {
    return NSPIRE ? areas.keys.y + areas.keys.h : areas.body.y + areas.body.h;
}
