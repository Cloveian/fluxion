#include "app.h"
#include "core/core.h"
#include "core/history.h"
#include "core/numval.h"
#include "core/run.h"
#include "core/edit.h"
#include "core/pick.h"
#include "core/paste.h"
#include "history_view.h"
#include "areas.h"
#include "hover.h"
#include "mode.h"
#include "keypad.h"
#include "mathtext.h"
#include "menu.h"
#include "menubar.h"
#include "palette.h"
#include "statusbar.h"
#include "stepsview.h"
#include "topbar.h"
#include "popup.h"
#include "settings.h"
#include "work.h"
#include "input/input.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "editor/editor.h"
#include "render/draw.h"
#include "device/screen.h"
#include "shell/page.h"
#ifdef SCREEN_RESIZABLE
#include "device/pc/window_pc.h"
#endif

/*
    screen, top to bottom:
        history     input left, result right, newest at the bottom
        ─────────
        input line  with the cursor
        soft keys   Algebra | Calculus | Functions | Templates | Tools
    a folder opens as a list above its soft key. keys: docs/design-choices/input.md
*/

#define GAP         4

static int cur_x, cur_top; /* where the cursor was last drawn, for the popup */

#define HITS_MAX 24 /* history halves on screen at once, for clicks */
static struct { int y0, y1, id; } hits[HITS_MAX];
static int hit_n;
static int in_left, in_base, in_top; /* where draw_screen put the input line (left edge, baseline) and the band it's in, for mouse clicks */

/* -- menus -- */

/* the rows drawn as whatever picking them would put in the line. goes through
   pick_into on a scratch editor so the preview cant drift from what enter
   actually inserts */
static editor_t preview;

static box_t *menu_preview(const item_t *it, const layout_font_t *font) {
    if(preview.root == NULL && !ed_init(&preview))
        return NULL;
    ed_clear(&preview);
    return pick_into(&preview, it, false) ? ed_layout(&preview, font, false) : NULL;
}

static void host_will_edit(void) {
    will_edit(false);
}

static void menu_say(const char *message) {
    core.status = message;
}

static bool menu_said(void) {
    return core.status != NULL;
}

static int menu_checked(const item_t *it) {
    return is_action(it) ? -1 : setting_on(it);
}

static const menu_host_t menu_host = { pick, menu_preview, host_will_edit, menu_say, menu_said, menu_checked };

static void popup_insert_func(const char *name) {
    ed_insert(&core.ed, ED_FUNC, name);
}

static void popup_insert_char(char c) {
    ed_insert_char(&core.ed, c);
}

static const popup_host_t popup_host = { host_will_edit, popup_insert_func, popup_insert_char };

/* the mouse as an action: soft keys, an open menu's or popup's items, the input line. nothing for the rest yet */
static action_t pointer_action(const input_t *p) {
    action_t a = { A_NONE, 0, NULL };
    bool down = !p->drag;
    int row;

    if(palette_is_open() && down && palette_click(p->x, p->y, &a))
        return a;
    if(on_desktop && down && menubar_click(p->x, p->y, &a))
        return a;
    if(menu_is_open() && down) {
        if(menu_click(p->x, p->y, &a))
            return a;
        if(!menu_on_bar(p->y)) {
            a.op = A_ESC; /* outside it */
            return a;
        }
    }
    if(popup_is_open() && down)
        return popup_click(p->x, p->y);

    if(down && keypad_click(p->x, p->y, &a))
        return a;
    if(down && menu_bar_click(p->x, p->y, &a))
        return a;
    if(down && work_is_open()) { /*a line of the steps*/
        a.op = A_POINT;
        a.n = p->x;
        a.m = p->y;
        return a;
    }
    if(down && page_is_open() && page_row_at(p->x, p->y, &row)) { /* a row of a list page */
        a.op = A_PICK;
        a.n = row;
        return a;
    }
    if(down && p->y < in_top) {
        for(row = 0; row < hit_n; row++)
            if(p->y >= hits[row].y0 && p->y < hits[row].y1) {
                a.op = A_HIST_POINT;
                a.n = hits[row].id;
                break;
            }
    } else if(p->y >= in_top && p->y < areas.body.y + areas.body.h) {
        a.op = p->drag || p->shift ? A_POINT_DRAG : A_POINT;
        a.n = p->x;
        a.m = p->y;
    }
    return a;
}

/* a right click: Cut Copy Paste over the input line, Copy and Use over a history entry (lit first) */
static void right_click(const input_t *p) {
    int row;

    if(!on_desktop || popup_is_open() || palette_is_open() || menu_is_open() || page_is_open() || work_is_open())
        return;
    if(p->y >= in_top && p->y < areas.body.y + areas.body.h) {
        menubar_context(p->x, p->y, false);
        return;
    }
    for(row = 0; row < hit_n; row++)
        if(p->y >= hits[row].y0 && p->y < hits[row].y1 && p->y < in_top) {
            action_t a = { A_HIST_POINT, hits[row].id, NULL, 1 };

            core_act(a);
            menubar_context(p->x, p->y, true);
            return;
        }
}

static bool handle(const input_t *in) {
    action_t a = in->a, plain = in->plain;

    core.status = NULL;
    if(!menu_is_open())
        core.menu_from = -1; /* [2nd][y=] and such open nothing */

    if(in->quit)
        return false;

    if(in->pointer && in->right) {
        right_click(in);
        return true;
    }
    /* pointer clicks have no modifiers, so a and plain are the same */
    if(in->pointer)
        a = plain = pointer_action(in);

    if(popup_is_open()) {
        if(!popup_act(a))
            popup_act(plain);
        return true;
    }
    if(in->eaten)
        return true;

    if(palette_is_open()) { /* a menu entry it picked runs as if it was pressed */
        action_t run;

        if(!palette_act(a, &run))
            return true;
        a = plain = run;
    } else if(on_desktop && a.op == A_PALETTE) {
        if(!page_is_open() && !work_is_open())
            palette_open();
        return true;
    }
    if(on_desktop && a.op == A_MENUBAR) { /* over a folder's menu too */
        menubar_toggle(a.n);
        return true;
    }
    if(menubar_is_open()) { /* a File, Edit, View or Help entry runs as if it was pressed */
        action_t run;

        if(!menubar_act(a, &run))
            return true;
        a = plain = run;
        if(page_is_open())
            page_close(); /* the entry works on the line, or opens a page of its own */
        if(work_is_open())
            work_close();
    }
    if(menu_is_open()) {
        if(!menu_act(a))
            menu_act(plain);
        return true;
    }
    if(work_is_open()) { /* over a page when it's the catalog's usage page */
        if(a.op == A_QUIT)
            work_close();
        else if(a.op == A_MENU && work_softkeys() != NULL)
            menu_open_soft(work_softkeys());
        else if(!work_act(a))
            work_act(plain);
        return true;
    }
    if(page_is_open()) {
        if(a.op == A_QUIT)  /* [2nd][mode] is quit, out of the page here */
            page_close();
        else if(a.op == A_MENU && page_softkeys() != NULL)
            menu_open_soft(page_softkeys());
        else if(!page_act(a))
            page_act(plain);
        return true;
    }

    /* before the history so it works with an answer highlighted too */
    if(a.op == A_BRIGHTNESS) {
        setting_brightness += a.n;
        if(setting_brightness < 0) setting_brightness = 0;
        if(setting_brightness > 7) setting_brightness = 7;
        screen_brightness(setting_brightness);
        settings_save();
        return true;
    }

    switch(core_act(a)) {
    case CORE_QUIT:
        return false;
    case CORE_SHELL:
        switch(a.op) {
        case A_SOFT:   menu_open(a.n); break;
        case A_MENU:   menu_open_top(); break;
        case A_POPUP:  popup_open(a.n); break;
        case A_SETTINGS: mode_open(); break;
        case A_KEYPAD:
            keypad_toggle();
            if(keypad_wanted() && areas.pad.w == 0)
                core.status = "window too narrow";
            break;
#ifdef SCREEN_RESIZABLE
        case A_ZOOM:       window_zoom(a.n); break;
        case A_FULLSCREEN: window_fullscreen_toggle(); break;
        case A_STEPS_VIEW: stepsview_toggle(); break;
        case A_REDO:
            core.typing_run = false;
            if(!ed_redo(&core.ed))
                core.status = "no redo";
            break;
        case A_TEXT: /* the palette's arguments, in like a paste */
            will_edit(false);
            if(!paste_plain(a.s, strlen(a.s)))
                core.status = "not math";
            break;
#endif
        case A_POINT: case A_POINT_DRAG:
            core.typing_run = false;
            ed_click(&core.ed, &draw_font, a.n - in_left, a.m - in_base, a.op == A_POINT_DRAG);
            break;
        default:
            break;
        }
        break;
    default:
        break;
    }
    return true;
}

/* drawing */

/* screen x of the cursor inside b drawn at x, or -1 */
static int cursor_x(const box_t *b, int x) {
    const box_t *k;

    x += b->x;
    if(b->kind == BOX_CURSOR)
        return x;
    for(k = b->child; k != NULL; k = k->next) {
        int found = cursor_x(k, x);
        if(found >= 0)
            return found;
    }
    return -1;
}

/* x shifted so the cursor stays 8 px inside the edges, only for a browsed box wider than the screen */
static int keep_cursor(const box_t *b, int x, int left, int right) {
    int cx = b->width > right - left ? cursor_x(b, 0) : -1;

    if(cx < 0)
        return x;
    if(x + cx < left + 8)
        return left + 8 - cx;
    if(x + cx > right - 8)
        return right - 8 - cx;
    return x;
}

/* behind the highlighted half of a history entry. browsing gets just an outline,
   the selection inside it is the highlight then */
static void highlight(int x, int base, const box_t *b) {
    int top = base - b->ascent - 1, h = b->ascent + b->descent + 2;

    if(core.browsing) {
        screen_color(COL_DIM);
        screen_hline(x - 2, top, b->width + 4);
        screen_hline(x - 2, top + h - 1, b->width + 4);
        screen_vline(x - 2, top, h);
        screen_vline(x + b->width + 1, top, h);
    } else {
        screen_color(COL_SELECT);
        screen_fill(x - 2, top, b->width + 4, h);
    }
}

/* an answer wider than the screen as lines, NULL when it fits. caller frees */
static box_t *fit(const box_t *out) {
    return out != NULL ? layout_wrapped(out, areas.body.w - 2 * MARGIN, &draw_font) : NULL;
}

#define MSG_LINES 4

/* a message cut at spaces into lines that fit the body, from[i] and len[i] of each. how many */
static int message_lines(const char *text, const font_t *f, const char **from, int *len) {
    static char signs[200]; /* the lines point into this till the next call */
    char buf[120];
    const char *msg = signs, *p, *q, *last;
    int n = 0, w = areas.body.w - 2 * MARGIN;
    size_t k;

    mathtext_glyphs(signs, sizeof signs, text);
    p = msg;
    while(*p != '\0' && n < MSG_LINES) {
        last = NULL;
        for(q = p; ; q++) {
            if(*q != ' ' && *q != '\0')
                continue;
            k = (size_t)(q - p) < sizeof buf - 1 ? (size_t)(q - p) : sizeof buf - 1;
            memcpy(buf, p, k);
            buf[k] = '\0';
            if(last != NULL && draw_text_width(buf, f) > w)
                break;
            last = q;
            if(*q == '\0')
                break;
        }
        from[n] = p;
        len[n++] = (int)(last - p);
        for(p = last; *p == ' '; p++)
            ;
    }
    return n;
}

/* how far up one history entry goes, the same steps draw_screen takes */
static int entry_h(int i) {
    const font_t *small = draw_label_font();
    const entry_t *h = &history[i];
    box_t *own = entry_out(i), *in = entry_in(i), *lines = fit(own);
    const box_t *shown = lines != NULL ? lines : own;
    const char *from[MSG_LINES];
    int len[MSG_LINES];
    int n = shown != NULL ? shown->ascent + shown->descent + 2
          : message_lines(h->message, small, from, len) * (small->ascent + small->descent + 2);

    layout_free(lines);

    if(in != NULL)
        n += in->ascent + in->descent + GAP;
    entry_drop(i);
    return n + GAP + stepsview_height(i);
}

static void add_hit(int y0, int y1, int id) {
    if(hit_n < HITS_MAX) {
        hits[hit_n].y0 = y0;
        hits[hit_n].y1 = y1;
        hits[hit_n++].id = id;
    }
}

/* what's around the body: the calculator's padlock bar, or the desktop's menu bar and status strip (a page's keys take the strip) */
static void chrome_draw(void) {
    keypad_draw();
    if(!on_desktop) {
        topbar_draw(form_name(form_get()));
        return;
    }
    menubar_draw();
    if(!page_is_open() && !work_is_open())
        statusbar_draw(core.status, form_name(form_get()));
}

static void draw_screen(void) {
    const font_t *small = draw_label_font();
    box_t *in = ed_layout(&core.ed, &draw_font, true);
    int left = areas.body.x + MARGIN, right = areas.body.x + areas.body.w - MARGIN;
    int line_y, y, i, avail = right - left, first;
    int top = areas.body.y, bottom = areas_body_bottom();

    hover_frame();
    screen_clear();
    stepsview_check();

    if(page_is_open() || work_is_open()) {
        layout_free(in);
        if(work_is_open())
            work_draw();
        else
            page_draw();
        if(menu_is_open())
            menu_draw();
        chrome_draw();
        menubar_draw_menu();
        screen_show();
        return;
    }

    if(!NSPIRE && !on_desktop)
        menu_draw_bar();

    /* input line, just above the soft keys. scrolls sideways to keep the cursor in view. */
    if(in != NULL) {
        int x = left, base = bottom - 3 - in->descent;

        if(in->width > avail) {
            int cx = cursor_x(in, 0), shift = cx - avail * 3 / 4;

            if(shift > in->width - avail)
                shift = in->width - avail;
            if(shift > 0)
                x -= shift;
        }
        screen_color(COL_FG);
        draw_box(in, x, base);
        in_left = x;
        in_base = base;
        cur_x = cursor_x(in, x);
        cur_top = base - in->ascent;
        line_y = base - in->ascent - 3;
        layout_free(in);
    } else {
        line_y = bottom - 20;
    }

    screen_color(COL_DIM);
    screen_hline(left, line_y, right - left);
    in_top = line_y;

    /* messages at the right of the line, the desktop has its strip for them */
    if(core.status != NULL && !on_desktop) {
        char shown[100];

        mathtext_glyphs(shown, sizeof shown, core.status);
        screen_color(COL_DIM);
        draw_text(right - draw_text_width(shown, small),
                  line_y - small->ascent - small->descent - 1, shown, small);
    }

    hit_n = 0;
    /* history, newest at the bottom, going up to the status bar (drawn over
       the top of the last one). scrolled so the highlighted one fits */
    i = history_len - 1;
    if(core.hist >= 0) {
        int below = 0, k;

        for(k = core.hist; k <= i; k++)
            below += entry_h(k);
        for(; i > core.hist && below > line_y - GAP - top; i--)
            below -= entry_h(i);
    }
    /* the status line takes the bottom row, else it lands on the last message */
    y = line_y - GAP - (core.status != NULL && !on_desktop ? small->ascent + small->descent + 2 : 0);
    /* the cleared ones stay hidden unless you've gone up into them */
    first = core.hist >= 0 && core.hist < core.cleared ? 0 : core.cleared;
    for(; i >= first && y > top; i--) {
        entry_t *h = &history[i];
        box_t *own = entry_out(i), *out = own, *inb = entry_in(i), *browse = NULL, *lines = NULL;

        /* when browsing, the editor's version (cursor, selection and all) goes in
           place of the highlighted half */
        if(i == core.hist && core.browsing && (browse = ed_layout(&core.view, &draw_font, true)) != NULL) {
            if(core.hist_out)
                out = browse;
            else
                inb = browse;
        }

        if(out == own && (lines = fit(out)) != NULL)
            out = lines;
        if(stepsview_on(i))
            y = stepsview_draw(left, y, right, top);
        if(out != NULL) {
            int base = y - out->descent, x = right - out->width;

            if(out == browse)
                x = keep_cursor(out, x, left, right);
            if(i == core.hist && core.hist_out)
                highlight(x, base, out);
            screen_color(COL_FG);
            draw_box(out, x, base);
            add_hit(y - out->ascent - out->descent - 2, y, i * 2 + 1);
            if(h->ms >= 100) {
                char t[32];
                int len = int_text(t, (int)(h->ms / 1000));

                t[len++] = '.';
                t[len++] = (char)('0' + h->ms % 1000 / 100);
                t[len++] = 's';
                t[len] = '\0';
                screen_color(COL_DIM);
                draw_text(left, base - small->ascent, t, small);
            }
            y -= out->ascent + out->descent + 2;
        } else {
            const char *from[MSG_LINES];
            int len[MSG_LINES], k, m = message_lines(h->message, small, from, len);
            char buf[120];

            screen_color(COL_DIM);
            for(k = m - 1; k >= 0; k--) {
                size_t cut = (size_t)len[k] < sizeof buf - 1 ? (size_t)len[k] : sizeof buf - 1;

                memcpy(buf, from[k], cut);
                buf[cut] = '\0';
                draw_text(right - draw_text_width(buf, small), y - small->ascent - small->descent, buf, small);
                y -= small->ascent + small->descent + 2;
            }
        }

        if(inb != NULL) {
            int x = inb == browse ? keep_cursor(inb, left, left, right) : left;

            if(i == core.hist && !core.hist_out)
                highlight(x, y - inb->descent, inb);
            screen_color(COL_FG);
            draw_box(inb, x, y - inb->descent);
            add_hit(y - inb->ascent - inb->descent - GAP, y, i * 2);
            y -= inb->ascent + inb->descent + GAP;
        }
        layout_free(browse);
        layout_free(lines);
        entry_drop(i);

        screen_color(COL_DIM);
        screen_hline(left + 20, y + 1, right - left - 40);
        y -= GAP;
    }
    chrome_draw();

    if(menu_is_open())
        menu_draw();
    menubar_draw_menu();
    palette_draw();
    if(popup_is_open())
        popup_draw(cur_x, cur_top);

    screen_show();
}

#define BUSY_HINT 5 /* s */

static clock_t busy_next;
static unsigned busy_frame;
static clock_t busy_started;
static unsigned long busy_shown; /* seconds the hint says, 0 = not up yet */

static clock_t busy_keys_next;

static void working(unsigned frame) {
    if(on_desktop)
        statusbar_working(frame);
    else
        topbar_working(frame);
}

static void working_hint(unsigned long seconds) {
    if(on_desktop)
        statusbar_hint(seconds);
    else
        topbar_hint(seconds);
}

/* pcas_poll, the engine calls this constantly, so check the clock and only read
   the keys 40 times a second and draw a frame 10 times a second. 40 Hz so a quick
   tap doesn't fall between two polls */
static bool busy_poll(void) {
    unsigned long s;

    if(clock() < busy_keys_next)
        return false;
    busy_keys_next = clock() + CLOCKS_PER_SEC / 40;
    if(clock() >= busy_next) {
        busy_next = clock() + CLOCKS_PER_SEC / 10;
        busy_frame++;
        working(busy_frame);
        s = (unsigned long)((clock() - busy_started) / CLOCKS_PER_SEC);
        if(s >= BUSY_HINT && s != busy_shown) {
            busy_shown = s;
            working_hint(s);
        }
    }

    return input_poll();
}

void busy_start(void) {
    pcas_cancelled = false;
    pcas_oom = false;
    pcas_work = 0;
    busy_frame = 0;
    busy_started = clock();
    busy_shown = 0;
    busy_next = busy_started + CLOCKS_PER_SEC / 10;
    busy_keys_next = busy_next;
    input_poll_reset();
    working(busy_frame);
}

/* keys_wait calls this when it goes dark or wakes up. the waking key already got
   eaten down there, so all that's left here is a redraw */
static void on_sleep(bool asleep) {
    screen_power(!asleep);
    if(!asleep)
        draw_screen();
}

/* main loop */

void app_run(void) {
    if(!core_init())
        return;

    screen_begin();
    settings_load();    /* after, a first run starts from the OS brightness screen_begin read */
    input_begin(on_sleep);
    menu_init(&menu_host);
    popup_init(&popup_host);
    areas_init();
#ifdef SCREEN_RESIZABLE
    screen_resized = areas_init; /* the window got a new size */
#endif
    draw_screen();
    pcas_poll = busy_poll;

    for(;;) {
        input_t in = input_wait(palette_is_open() ? IN_PALETTE : popup_is_open() ? IN_POPUP : menu_is_open() ? IN_MENU : IN_TYPING);

        if(in.pointer && in.hover) { /* the status and the modifiers stay, and so does the screen unless something under the mouse lit up or went out */
            bool lit = hover_set(in.x, in.y);

            if(on_desktop && menubar_hover(in.x, in.y)) /* over another header with a menu open */
                lit = true;
            if(lit)
                draw_screen();
            continue;
        }
        if(in.a.op == A_ENTER && !menu_is_open() && !ed_is_empty(&core.ed))
            busy_start(); /* the form keys start it themselves */
        if(!handle(&in))
            break;
        draw_screen();
    }

    input_end();
    screen_end();
    core_shutdown();
    settings_save();
    menu_free();
    if(preview.root != NULL)
        ed_free(&preview);
    id_UnloadAll();
}
