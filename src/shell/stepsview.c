#ifndef FLX_NO_STEPS

#include "stepsview.h"

#ifdef SCREEN_RESIZABLE

#include "work.h"
#include "core/core.h"
#include "core/history.h"
#include "core/run.h"
#include "render/draw.h"

#define GAP     3
#define INDENT  24  /* from the history's left edge */
#define LEVEL   14  /* per level under a main line */

static work_line_t lines[WORK_ROWS_MAX];
static int count;
static unsigned open_id; /* the entry they're under, 0 for none */

static void close_steps(void) {
    int i;

    for(i = 0; i < count; i++)
        layout_free(lines[i].b);
    count = 0;
    open_id = 0;
}

void stepsview_toggle(void) {
    int at = core.hist >= 0 ? core.hist : history_len - 1;

    if(at < 0)
        return;
    if(open_id == history[at].id) {
        close_steps();
        return;
    }
    close_steps();
    core.menu_from = at; /* show_steps takes the entry from here */
    show_steps();
    core.menu_from = -1;
    if(!work_is_open())
        return;
    count = work_take(lines, WORK_ROWS_MAX);
    if(count > 0)
        open_id = history[at].id;
}

bool stepsview_on(int i) {
    return open_id != 0 && history[i].id == open_id;
}

static int line_h(int k) {
    return lines[k].b->ascent + lines[k].b->descent + GAP;
}

int stepsview_height(int i) {
    int k, h = 0;

    if(!stepsview_on(i))
        return 0;
    for(k = 0; k < count; k++)
        h += line_h(k);
    return h;
}

int stepsview_draw(int x, int y, int right, int top) {
    int k;

    for(k = count - 1; k >= 0; k--) {
        box_t *b = lines[k].b;
        int left = x + INDENT + lines[k].level * LEVEL;

        if(y - b->ascent - b->descent < top) /*no half lines under the bar*/
            break;

        screen_color(lines[k].move ? COL_ACCENT : lines[k].level > 0 ? COL_DIM : COL_FG);
        screen_clip(left, y - b->ascent - b->descent, right - left, b->ascent + b->descent + 1);
        draw_box(b, left, y - b->descent);
        screen_unclip();
        y -= line_h(k);
    }
    return y;
}

void stepsview_check(void) {
    int i;

    for(i = 0; i < history_len; i++)
        if(history[i].id == open_id)
            return;
    close_steps();
}

#endif

#endif
