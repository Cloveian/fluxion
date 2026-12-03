#include "page.h"
#include "mathtext.h"
#include "areas.h"
#include "menu.h"

#include <string.h>

#include "device/screen.h"
#include "render/draw.h"

#define HELP_LINES  4

/* word wraps text into w pixels, at most lines lines. returns how many it used */
static int wrapped(int x, int y, int w, const char *raw, const font_t *font, int lines) {
    int line_h = font->ascent + font->descent + 1, used = 0;
    char signs[200], buf[sizeof signs]; /* wide window, more than 63 chars a line */
    const char *text = signs;

    mathtext_glyphs(signs, sizeof signs, raw);

    while(*text != '\0' && used < lines) {
        int len = 0, fit = 0;

        /* the most whole words that fit (or one cut word if it's that long) */
        while(text[len] != '\0' && len < (int)sizeof buf - 1) {
            buf[len] = text[len];
            buf[len + 1] = '\0';
            if(draw_text_width(buf, font) > w)
                break;
            len++;
            if(text[len] == ' ' || text[len] == '\0')
                fit = len;
        }
        if(fit == 0)
            fit = len > 0 ? len : 1;

        memcpy(buf, text, fit);
        buf[fit] = '\0';
        draw_text(x, y + used * line_h, buf, font);
        used++;

        text += fit;
        while(*text == ' ')
            text++;
    }
    return used;
}

static int hit_top, hit_row_h, hit_first, hit_rows; /* the rows of the last draw, for clicks */

bool page_row_at(int x, int y, int *row) {
    int r = hit_row_h > 0 ? (y - hit_top) / hit_row_h : -1;

    if(!page_is_open() || y < hit_top || r >= hit_rows || x < areas.body.x || x >= areas.body.x + areas.body.w)
        return false;
    *row = hit_first + r;
    return *row < page_current()->count;
}

void page_draw(void) {
    const page_t *pg = page_current();
    int sel = page_sel(), first = page_top();
    const font_t *font = draw_label_font(), *big = draw_font_for(draw_font.base);
    int row_h = font->ascent + font->descent + 2;
    /* the bar eats about a line, so the help gives one up and the list keeps its rows */
    int help_lines = pg->softkeys != NULL ? HELP_LINES - 1 : HELP_LINES;
    int help_h = help_lines * (font->ascent + font->descent + 1) + 4;
    int top = areas.body.y + 2, list_top = top + big->ascent + big->descent + 4;
    int bottom = areas_page_bottom(pg->softkeys != NULL); /* no keys, it gets their row too */
    int list_bottom = bottom - help_h - 2;
    int rows, i, x0 = areas.body.x, w = areas.body.w;
    const char *help;

    /* title */
    screen_color(COL_ACCENT);
    draw_text(x0 + 4, top + 1, pg->title, big);
    screen_color(COL_DIM);
    screen_hline(x0 + 4, list_top - 2, w - 8);

    rows = (list_bottom - list_top) / row_h;
    if(rows < 1)
        rows = 1;
    page_set_shown(rows);

    /* scroll so the selection shows */
    if(sel < first)
        first = sel;
    if(sel >= first + rows)
        first = sel - rows + 1;
    /* and the header just above it, else you lose which section you're in */
    if(rows > 1 && sel > 0 && sel - 1 < first && page_is_header(sel - 1))
        first = sel - 1;
    page_set_top(first);
    hit_top = list_top;
    hit_row_h = row_h;
    hit_first = first;
    hit_rows = rows;

    for(i = 0; i < rows && first + i < pg->count; i++) {
        int n = first + i, y = list_top + i * row_h;
        const char *value;

        if(page_is_header(n)) {
            /* just the name in accent, nothing to pick so no highlight */
            screen_color(COL_ACCENT);
            draw_text(x0 + 6, y, pg->label(n), font);
            continue;
        }
        value = pg->value != NULL ? pg->value(n) : NULL;
        if(n == sel) {
            screen_color(COL_ACCENT);
            screen_fill(x0 + 2, y - 1, w - 4, row_h);
        }
        screen_color(n == sel ? COL_BG : COL_FG);
        draw_text(x0 + 6, y, pg->label(n), font);
        if(value != NULL) {
            screen_color(n == sel ? COL_BG : COL_DIM);
            draw_text(x0 + w - 6 - draw_text_width(value, font), y, value, font);
        }
    }

    /* the scrollbar, only if it doesn't all fit */
    if(pg->count > rows) {
        int bar_h = (list_bottom - list_top) * rows / pg->count;
        int bar_y = list_top + (list_bottom - list_top - bar_h) * first / (pg->count - rows);

        screen_color(COL_DIM);
        screen_vline(x0 + w - 2, bar_y, bar_h > 2 ? bar_h : 2);
    }

    /* help for the highlighted row */
    screen_color(COL_DIM);
    screen_hline(x0 + 4, list_bottom + 1, w - 8);
    help = pg->help != NULL ? pg->help(sel) : NULL;
    if(help != NULL) {
        screen_color(COL_FG);
        wrapped(x0 + 6, list_bottom + 4, w - 12, help, font, help_lines);
    }

    if(pg->softkeys != NULL)
        menu_draw_keys(pg->softkeys, -1, 0);
}
