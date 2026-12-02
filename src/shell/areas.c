#include "areas.h"

#include "keypad.h"
#include "platform/screen.h"

#define KEYS_H 15

areas_t areas;

void areas_init(void) {
    const font_t *small = draw_label_font();
    int top_h = small->ascent + small->descent + 3;

    areas.top = (rect_t){ 0, 0, SCREEN_W, top_h };
    areas.keys = (rect_t){ 0, SCREEN_H - KEYS_H, SCREEN_W, KEYS_H };
    areas.body = (rect_t){ 0, top_h, SCREEN_W, areas.keys.y - top_h };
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
    if(areas.pad.w != 0)
        return areas.pad.y;
    return keys ? areas.keys.y : areas.keys.y + areas.keys.h;
}

int areas_body_bottom(void) {
    return NSPIRE ? areas.keys.y + areas.keys.h : areas.body.y + areas.body.h;
}
