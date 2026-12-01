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
    if(keypad_wanted() && SCREEN_W >= KEYPAD_W + 240) { /* 240 is what the history needs */
        areas.pad = (rect_t){ SCREEN_W - KEYPAD_W, top_h, KEYPAD_W, areas.keys.y - top_h };
        areas.body.w = areas.pad.x;
        areas.keys.w = areas.pad.x;
    }
#endif
}

int areas_page_bottom(bool keys) {
    return keys ? areas.keys.y : areas.keys.y + areas.keys.h;
}

int areas_body_bottom(void) {
    return NSPIRE ? areas.keys.y + areas.keys.h : areas.body.y + areas.body.h;
}
