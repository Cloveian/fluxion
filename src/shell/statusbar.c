#include "statusbar.h"

#ifdef SCREEN_RESIZABLE

#include <stdio.h>

#include "areas.h"
#include "hover.h"
#include "mathtext.h"
#include "topbar.h"
#include "core/settings.h"
#include "input/input.h"
#include "render/draw.h"

#define DOT_SLOT    16  /* the working dot's room at the right end */
#define GAP         14  /* betwen the labels at the right */

static int text_top(const font_t *font) {
    return areas.keys.y + (areas.keys.h - font->ascent - font->descent) / 2;
}

void statusbar_draw(const char *message, const char *form) {
    const font_t *font = draw_label_font();
    const rect_t *bar = &areas.keys;
    const char *angle = setting_angle == ANGLE_DEGREES ? "deg" : "rad";
    int right = bar->x + bar->w - MARGIN - DOT_SLOT, top = text_top(font);

    screen_color(COL_BG);
    screen_fill(bar->x, bar->y, bar->w, bar->h);
    screen_color(COL_DIM);
    screen_hline(bar->x, bar->y, bar->w);

    draw_text(right - draw_text_width(angle, font), top, angle, font);
    right -= draw_text_width(angle, font) + GAP;
    if(form != NULL) {
        screen_color(COL_ACCENT);
        draw_text(right - draw_text_width(form, font), top, form, font);
    }

    if(message != NULL) {
        char shown[100];

        mathtext_glyphs(shown, sizeof shown, message);
        screen_color(COL_FG);
        draw_text(bar->x + MARGIN + 2, top, shown, font);
    } else {
        screen_color(COL_DIM);
        draw_text(bar->x + MARGIN + 2, top, "Ctrl+K commands   F10 menu", font);
    }
}

void statusbar_keys(const char *const names[5], int lit, unsigned off) {
    const font_t *font = draw_label_font();
    const rect_t *bar = &areas.keys;
    int w = bar->w / 5, hot = hover_cell(bar, 5), i;

    screen_color(COL_BG);
    screen_fill(bar->x, bar->y, bar->w, bar->h);
    screen_color(COL_DIM);
    screen_hline(bar->x, bar->y, bar->w);
    for(i = 0; i < 5; i++) {
        int x = bar->x + i * w + 2, y = bar->y + 3, cw = w - 4, ch = bar->h - 5;
        bool dim = (off & (1u << i)) != 0;
        char label[48];

        if(names[i] == NULL || names[i][0] == '\0')
            continue;
        snprintf(label, sizeof label, "F%d %s", i + 1, names[i]);
        if(i == lit) {
            screen_color(COL_ACCENT);
            screen_fill(x + 1, y + 1, cw - 2, ch - 2);
        } else if(i == hot && !dim) {
            screen_color(COL_SELECT);
            screen_fill(x + 1, y + 1, cw - 2, ch - 2);
        }
        screen_color(COL_DIM);
        draw_frame(x, y, cw, ch);
        screen_color(i == lit ? COL_BG : dim ? COL_SELECT : COL_FG);
        screen_clip(x + 1, y + 1, cw - 2, ch - 2);
        draw_text(x + (cw - draw_text_width(label, font)) / 2, y + (ch - font->ascent - font->descent) / 2, label, font);
        screen_unclip();
    }
}

void statusbar_working(unsigned frame) {
    const rect_t *bar = &areas.keys;

    topbar_dot(bar->x + bar->w - MARGIN - 10, bar->y + (bar->h - 8) / 2, frame);
}

/* "12s, Esc stops it" where the message goes */
void statusbar_hint(unsigned long s) {
    const font_t *font = draw_label_font();
    int x = areas.keys.x + MARGIN + 2;
    char t[32];

    snprintf(t, sizeof t, "%lus, %s stops it", s, input_cancel_hint());
    screen_direct(true);
    screen_color(COL_BG);
    screen_fill(x, areas.keys.y + 1, draw_text_width(t, font), areas.keys.h - 1);
    screen_color(COL_DIM);
    draw_text(x, text_top(font), t, font);
    screen_direct(false);
}

#endif
