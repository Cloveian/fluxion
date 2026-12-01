#include "page.h"
#include "mathtext.h"
#include "areas.h"
#include "menu.h"

#include <string.h>

#include "platform/screen.h"
#include "render/draw.h"

#define PAGE_DEPTH  4
#define HELP_LINES  4

typedef struct {
    const page_t *page;
    int sel, top;
} open_t;

static open_t stack[PAGE_DEPTH];
static int depth;
static int shown_rows = 1;  /* rows that fit last time it was drawn, for paging */

static bool is_header(const page_t *pg, int i) {
    return pg->header != NULL && pg->header(i);
}

/* nearest real row from i going dir, or the other way if that runs off the end.
   for paging, which clamps instead of wrapping */
static int settle(const page_t *pg, int i, int dir) {
    int k;

    for(k = i; k >= 0 && k < pg->count; k += dir)
        if(!is_header(pg, k))
            return k;
    for(k = i; k >= 0 && k < pg->count; k -= dir)
        if(!is_header(pg, k))
            return k;
    return i;   /* nothing but headers, nowhere to go */
}

/* one real row up or down, wrapping round like before */
static int step(const page_t *pg, int i, int dir) {
    int n = pg->count, k;

    for(k = 0; k < n; k++) {
        i = (i + dir + n) % n;
        if(!is_header(pg, i))
            break;
    }
    return i;
}

void page_open(const page_t *page) {
    if(depth == PAGE_DEPTH)
        return;     /* 4 deep is already silly lol */
    stack[depth].page = page;
    stack[depth].sel = settle(page, 0, 1);
    stack[depth].top = 0;
    depth++;
}

void page_close(void) {
    if(depth > 0)
        depth--;
}

bool page_is_open(void) {
    return depth > 0;
}

const char *const *page_softkeys(void) {
    return stack[depth - 1].page->softkeys;
}

static char lower(char c) {
    return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

bool page_act(action_t a) {
    open_t *o = &stack[depth - 1];
    int n = o->page->count;

    if(a.op == A_CHAR && ((lower((char)a.n) >= 'a' && lower((char)a.n) <= 'z') || a.n == CH_THETA)) {
        /* next row starting with it after the current one, so pressing the
           letter again walks through them (like the TI's catalog) */
        int i;

        for(i = 1; i <= n; i++) {
            int k = (o->sel + i) % n;
            const char *s = o->page->label(k);

            if(!is_header(o->page, k) && lower(s[0]) == lower((char)a.n)) {
                o->sel = k;
                break;
            }
        }
        return true;
    }

    switch(a.op) {
    case A_UP:    o->sel = step(o->page, o->sel, -1); break;
    case A_DOWN:  o->sel = step(o->page, o->sel, 1); break;
    case A_LEFT:  /* a page at a time */
        if(o->page->adjust != NULL && !is_header(o->page, o->sel) && o->page->adjust(o->sel, -1))
            break;
        o->sel = settle(o->page, o->sel > shown_rows ? o->sel - shown_rows : 0, -1);
        break;
    case A_RIGHT:
        if(o->page->adjust != NULL && !is_header(o->page, o->sel) && o->page->adjust(o->sel, 1))
            break;
        o->sel = settle(o->page, o->sel + shown_rows < n - 1 ? o->sel + shown_rows : n - 1, 1);
        break;
    case A_ENTER:
        if(is_header(o->page, o->sel))
            break;
        if(o->page->pick != NULL && o->page->pick(o->sel))
            page_close();
        else if(o->sel >= o->page->count)  /* it deleted the bottom row */
            o->sel = o->page->count - 1;
        break;
    case A_CLEAR: case A_ESC:
        page_close();
        break;
    case A_SOFT:
        if(o->page->jump != NULL) {
            int row = o->page->jump(a.n);

            if(row >= 0 && row < n) {
                o->sel = row;
                /* section starts at the top, its header with it */
                o->top = row > 0 && is_header(o->page, row - 1) ? row - 1 : row;
            }
        }
        break;
    default:
        return false;
    }
    return true;
}

/* word wraps text into w pixels, at most lines lines. returns how many it used */
static int wrapped(int x, int y, int w, const char *raw, const font_t *font, int lines) {
    int line_h = font->ascent + font->descent + 1, used = 0;
    char buf[64], signs[200];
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

void page_draw(void) {
    const open_t *o = &stack[depth - 1];
    const page_t *pg = o->page;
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
    shown_rows = rows;

    /* scroll so the selection shows (const page, the stack entry is ours) */
    if(o->sel < o->top)
        stack[depth - 1].top = o->sel;
    if(o->sel >= o->top + rows)
        stack[depth - 1].top = o->sel - rows + 1;
    /* and the header just above it, else you lose which section you're in */
    if(rows > 1 && o->sel > 0 && o->sel - 1 < o->top && is_header(pg, o->sel - 1))
        stack[depth - 1].top = o->sel - 1;

    for(i = 0; i < rows && o->top + i < pg->count; i++) {
        int n = o->top + i, y = list_top + i * row_h;
        const char *value;

        if(is_header(pg, n)) {
            /* just the name in accent, nothing to pick so no highlight */
            screen_color(COL_ACCENT);
            draw_text(x0 + 6, y, pg->label(n), font);
            continue;
        }
        value = pg->value != NULL ? pg->value(n) : NULL;
        if(n == o->sel) {
            screen_color(COL_ACCENT);
            screen_fill(x0 + 2, y - 1, w - 4, row_h);
        }
        screen_color(n == o->sel ? COL_BG : COL_FG);
        draw_text(x0 + 6, y, pg->label(n), font);
        if(value != NULL) {
            screen_color(n == o->sel ? COL_BG : COL_DIM);
            draw_text(x0 + w - 6 - draw_text_width(value, font), y, value, font);
        }
    }

    /* the scrollbar, only if it doesn't all fit */
    if(pg->count > rows) {
        int bar_h = (list_bottom - list_top) * rows / pg->count;
        int bar_y = list_top + (list_bottom - list_top - bar_h) * o->top / (pg->count - rows);

        screen_color(COL_DIM);
        screen_vline(x0 + w - 2, bar_y, bar_h > 2 ? bar_h : 2);
    }

    /* help for the highlighted row */
    screen_color(COL_DIM);
    screen_hline(x0 + 4, list_bottom + 1, w - 8);
    help = pg->help != NULL ? pg->help(o->sel) : NULL;
    if(help != NULL) {
        screen_color(COL_FG);
        wrapped(x0 + 6, list_bottom + 4, w - 12, help, font, help_lines);
    }

    if(pg->softkeys != NULL)
        menu_draw_keys(pg->softkeys, -1, 0);
}
