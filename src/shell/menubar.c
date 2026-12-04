#include "menubar.h"

#ifdef SCREEN_RESIZABLE

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "areas.h"
#include "hover.h"
#include "keypad.h"
#include "menu.h"
#include "page.h"
#include "work.h"
#include "input/input.h"
#include "render/draw.h"

#define PAD         8   /* either side of a header's name */
#define GROUP_GAP   10  /* before the folders and before Help */
#define OWN_COUNT   4   /* File Edit View Help */

typedef struct {
    const char *label; /* NULL is a line between groups */
    action_t a;
    const char *keys;  /* for the ones the window takes itself, the shortcut table hasn't them */
    bool (*on)(void);  /* a switch, NULL for the rest */
} entry_t;

#define ACT(op, n)  { op, n, NULL, 0 }
#define ROW(l, op, n)        { l, ACT(op, n), NULL, NULL }
#define KEYED(l, op, n, k)   { l, ACT(op, n), k, NULL }
#define LINE                 { NULL, ACT(A_NONE, 0), NULL, NULL }

static const entry_t file_menu[] = {
    ROW("Variables", A_VARS, 0),
    ROW("Settings", A_SETTINGS, 0),
    LINE,
    ROW("Quit", A_QUIT, 0),
};

static const entry_t edit_menu[] = {
    ROW("Undo", A_UNDO, 0),
    ROW("Redo", A_REDO, 0),
    LINE,
    ROW("Cut", A_CUT, 0),
    ROW("Copy", A_COPY, 0),
    ROW("Paste", A_PASTE, 0),
    ROW("Select all", A_SELECT_ALL, 0),
    LINE,
    ROW("Clear line", A_CLEAR_LINE, 0),
};

static const entry_t view_menu[] = {
    { "Keypad", ACT(A_KEYPAD, 0), NULL, keypad_wanted },
    LINE,
    KEYED("Zoom in", A_ZOOM, 1, "Ctrl+Plus"),
    KEYED("Zoom out", A_ZOOM, -1, "Ctrl+Minus"),
    KEYED("Actual size", A_ZOOM, 0, "Ctrl+0"),
    KEYED("Full screen", A_FULLSCREEN, 0, "F11"),
    LINE,
    ROW("Answer form", A_NEXT_FORM, 0),
    ROW("Decimal answer", A_DECIMAL, 0),
    ROW("Steps under answer", A_STEPS_VIEW, 0),
};

static const entry_t help_menu[] = {
    ROW("Command palette", A_PALETTE, 0),
    ROW("Command catalog", A_CATALOG, 0),
};

/* the right click's, over the input line and over a history entry */
static const entry_t line_menu[] = {
    ROW("Cut", A_CUT, 0),
    ROW("Copy", A_COPY, 0),
    ROW("Paste", A_PASTE, 0),
    LINE,
    ROW("Select all", A_SELECT_ALL, 0),
};

static const entry_t hist_menu[] = {
    ROW("Copy", A_COPY, 0),
    ROW("Use in line", A_ENTER, 0),
    ROW("Steps", A_STEPS_VIEW, 0),
};

#define CTX_LINE    OWN_COUNT     /* dropdowns after the bar's own four */
#define CTX_HIST    (OWN_COUNT + 1)

static const struct { const entry_t *rows; int n; } own[OWN_COUNT + 2] = {
    { file_menu, (int)(sizeof file_menu / sizeof file_menu[0]) },
    { edit_menu, (int)(sizeof edit_menu / sizeof edit_menu[0]) },
    { view_menu, (int)(sizeof view_menu / sizeof view_menu[0]) },
    { help_menu, (int)(sizeof help_menu / sizeof help_menu[0]) },
    { line_menu, (int)(sizeof line_menu / sizeof line_menu[0]) },
    { hist_menu, (int)(sizeof hist_menu / sizeof hist_menu[0]) },
};

static const char *const own_name[OWN_COUNT] = { "File", "Edit", "View", "Help" };

static int open_own = -1; /* the dropdown showing, an index into own[] */
static int sel;           /* its highligted row */
static int ctx_x, ctx_y;  /* where the right click was */

static int own_of(int header) {
    return header == BAR_HELP ? 3 : header < BAR_FOLDER0 ? header : -1;
}

/* -1 for a right click's */
static int header_of(int o) {
    return o == 3 ? BAR_HELP : o < OWN_COUNT ? o : -1;
}

static const char *plain_name(int h) {
    int o = own_of(h);

    return o >= 0 ? own_name[o] : folders[h - BAR_FOLDER0].name;
}

/* all nine side by side don't fit, so the five folders become one "Menu" that lists them (the nspire's list of five) */
static bool compact(void) {
    int h, w = MARGIN + 2 * GROUP_GAP;

    for(h = 0; h < BAR_HEADERS; h++)
        w += draw_text_width(plain_name(h), draw_label_font()) + 2 * PAD;
    return w > areas.top.w;
}

static const char *header_name(int h) {
    return compact() && h == BAR_FOLDER0 ? "Menu" : plain_name(h);
}

static bool hidden(int h) {
    return compact() && h > BAR_FOLDER0 && h < BAR_HELP;
}

static int header_w(int h) {
    return hidden(h) ? 0 : draw_text_width(header_name(h), draw_label_font()) + 2 * PAD;
}

/* a page or the steps own the screen */
static bool live(void) {
    return !page_is_open() && !work_is_open();
}

/* under a page File, Edit, View and Help still work (an entry closes the page first), the folders type into a line that isn't showing */
static bool usable(int h) {
    return live() || own_of(h) >= 0;
}

/* the header after h in a direction, over the hidden ones and the ones a page switches off */
static int next_header(int h, int dir) {
    do
        h = (h + dir + BAR_HEADERS) % BAR_HEADERS;
    while(hidden(h) || !usable(h));
    return h;
}

int menubar_x(int header) {
    int x = areas.top.x + MARGIN, h;

    for(h = 0; h <= header; h++) {
        if(h == BAR_FOLDER0 || h == BAR_HELP)
            x += GROUP_GAP;
        if(h < header)
            x += header_w(h);
    }
    return x;
}

/* the header at x, -1 for none or a y off the bar */
static int header_at(int x, int y) {
    int h;

    if(y < areas.top.y || y >= areas.top.y + areas.top.h)
        return -1;
    for(h = 0; h < BAR_HEADERS; h++)
        if(!hidden(h) && x >= menubar_x(h) && x < menubar_x(h) + header_w(h))
            return h;
    return -1;
}

/* the header drawn pressed: the open dropdown's or the folder menu's */
static int lit_header(void) {
    if(open_own >= 0)
        return header_of(open_own);
    return menu_is_open() ? BAR_FOLDER0 + menu_folder() : -1;
}

bool menubar_is_open(void) {
    return open_own >= 0;
}

static void first_row(void) {
    sel = 0;
    while(sel < own[open_own].n - 1 && own[open_own].rows[sel].label == NULL)
        sel++;
}

void menubar_open(int header) {
    int o;

    if(header < 0)
        header = BAR_FILE;
    menu_close();
    o = own_of(header);
    open_own = o;
    if(o >= 0)
        first_row();
    else if(compact())
        menu_open_top();
    else
        menu_open(header - BAR_FOLDER0);
}

void menubar_close(void) {
    open_own = -1;
}

void menubar_context(int x, int y, bool on_history) {
    menu_close();
    open_own = on_history ? CTX_HIST : CTX_LINE;
    ctx_x = x;
    ctx_y = y;
    first_row();
}

void menubar_toggle(int header) {
    if(!usable(header < 0 ? BAR_FILE : header))
        return;
    if(header < 0 ? lit_header() >= 0 : lit_header() == header) {
        menubar_close();
        menu_close();
    } else {
        menubar_open(header);
    }
}

/* the letter of row i's label that picks it, first one no row above took. -1 for a line */
static int mnemonic(int menu, int i) {
    const entry_t *rows = own[menu].rows;
    unsigned taken = 0; /* a bit per letter */
    int r, c;

    for(r = 0; r <= i; r++) {
        if(rows[r].label == NULL)
            continue;
        for(c = 0; rows[r].label[c] != '\0'; c++) {
            int l = tolower((unsigned char)rows[r].label[c]) - 'a';

            if(l < 0 || l >= 26 || (taken & 1u << l) != 0)
                continue;
            taken |= 1u << l;
            if(r == i)
                return c;
            break;
        }
    }
    return -1;
}

/* up or down one row, over the lines */
static void step(int dir) {
    int n = own[open_own].n;

    do
        sel = (sel + dir + n) % n;
    while(own[open_own].rows[sel].label == NULL);
}

bool menubar_act(action_t a, action_t *run) {
    const entry_t *e = &own[open_own].rows[sel];

    switch(a.op) {
    case A_UP:    step(-1); break;
    case A_DOWN:  step(1); break;
    case A_LEFT:  if(open_own < OWN_COUNT) menubar_open(next_header(header_of(open_own), -1)); break;
    case A_RIGHT: if(open_own < OWN_COUNT) menubar_open(next_header(header_of(open_own), 1)); break;
    case A_MENUBAR: menubar_toggle(a.n); break;
    case A_ESC: case A_CLEAR: case A_MENU:
        menubar_close();
        break;
    case A_ENTER:
        menubar_close();
        *run = e->a;
        return true;
    case A_CHAR: {
        int i, c;

        for(i = 0; i < own[open_own].n; i++) { /* a row's underlined letter */
            c = mnemonic(open_own, i);
            if(c >= 0 && tolower(own[open_own].rows[i].label[c]) == tolower(a.n)) {
                *run = own[open_own].rows[i].a;
                menubar_close();
                return true;
            }
        }
        break;
    }
    default:
        break;
    }
    return false;
}

int menubar_entry_count(void) {
    int o, n = 0;

    for(o = 0; o < OWN_COUNT; o++)
        n += own[o].n;
    return n;
}

/* what the shortcut table or the entry says its key is, "" for none */
static const char *keys_text(const entry_t *e, char *buf, int n) {
    unsigned i;

    if(e->keys != NULL)
        return e->keys;
    for(i = 0; i < input_binding_count(); i++) {
        bool plain;
        action_t b = input_binding(i, &plain);

        if(b.op == e->a.op && b.n == e->a.n && input_binding_text(i, buf, n))
            return buf;
    }
    return "";
}

/* the i-th entry over all four menus, "Edit: Paste" in label. false for a line between groups */
bool menubar_entry(int i, char *label, int n, action_t *a, char *keys, int kn) {
    int o;

    for(o = 0; o < OWN_COUNT; o++) {
        if(i < own[o].n) {
            const entry_t *e = &own[o].rows[i];
            char buf[24];

            if(e->label == NULL)
                return false;
            snprintf(label, (size_t)n, "%s: %s", own_name[o], e->label);
            snprintf(keys, (size_t)kn, "%s", keys_text(e, buf, sizeof buf));
            *a = e->a;
            return true;
        }
        i -= own[o].n;
    }
    return false;
}

/* the dropdown's box, and the height of its rows and of a line */
#define ROW_PAD     6
#define LINE_H      7

static int row_h(void) {
    const font_t *font = draw_label_font();

    return font->ascent + font->descent + ROW_PAD;
}

static int entry_h(const entry_t *e) {
    return e->label == NULL ? LINE_H : row_h();
}

static void drop_box(int *x, int *y, int *w, int *h) {
    const font_t *font = draw_label_font();
    const entry_t *rows = own[open_own].rows;
    int i, label_w = 0, keys_w = 0;
    char buf[24];

    *h = 4;
    for(i = 0; i < own[open_own].n; i++) {
        int lw = rows[i].label != NULL ? draw_text_width(rows[i].label, font) : 0;
        int kw = draw_text_width(keys_text(&rows[i], buf, sizeof buf), font);

        if(lw > label_w)
            label_w = lw;
        if(kw > keys_w)
            keys_w = kw;
        *h += entry_h(&rows[i]);
    }
    *w = 14 + label_w + 24 + keys_w + 10; /* a switch's mark, the gap before the keys */
    if(open_own < OWN_COUNT) {
        *x = menubar_x(header_of(open_own));
        *y = areas.top.y + areas.top.h;
    } else {
        *x = ctx_x;
        *y = ctx_y;
        if(*y + *h > areas.keys.y + areas.keys.h) /* up from the click when it'd run off the bottm */
            *y = ctx_y - *h > 0 ? ctx_y - *h : 0;
    }
    if(*x + *w > areas.top.x + areas.top.w)
        *x = areas.top.x + areas.top.w - *w;
}

bool menubar_click(int x, int y, action_t *a) {
    int h = header_at(x, y), bx, by, bw, bh, i, row_y;

    a->op = A_NONE;
    a->n = 0;
    a->s = NULL;
    a->m = 0;
    if(h >= 0) {
        if(!usable(h))
            return false;
        a->op = A_MENUBAR;
        a->n = h;
        return true;
    }
    if(open_own < 0)
        return false;
    drop_box(&bx, &by, &bw, &bh);
    if(x >= bx && x < bx + bw && y >= by && y < by + bh) {
        row_y = by + 2;
        for(i = 0; i < own[open_own].n; i++) {
            const entry_t *e = &own[open_own].rows[i];

            if(y >= row_y && y < row_y + entry_h(e)) {
                if(e->label != NULL) {
                    *a = e->a;
                    menubar_close();
                }
                return true;
            }
            row_y += entry_h(e);
        }
        return true;
    }
    menubar_close(); /* a click anywhere else only shuts it */
    return true;
}

bool menubar_hover(int x, int y) {
    int h = header_at(x, y);

    if(h < 0 || !usable(h) || h == lit_header() || (open_own < 0 && !menu_is_open()) || open_own >= OWN_COUNT)
        return false;
    menubar_open(h);
    return true;
}

/* a line under letter c of text drawn at x y */
static void underline(const char *text, int c, int x, int y) {
    const font_t *font = draw_label_font();
    char before[32];

    if(c < 0 || c >= (int)sizeof before)
        return;
    memcpy(before, text, (size_t)c);
    before[c] = '\0';
    x += draw_text_width(before, font);
    before[0] = text[c];
    before[1] = '\0';
    screen_hline(x, y + font->ascent + 1, draw_text_width(before, font));
}

void menubar_draw(void) {
    const font_t *font = draw_label_font();
    int h, hit = lit_header(), top = areas.top.y;

    screen_color(COL_BG);
    screen_fill(areas.top.x, top, areas.top.w, areas.top.h);
    screen_color(COL_DIM);
    screen_hline(areas.top.x, top + areas.top.h - 1, areas.top.w);
    for(h = 0; h < BAR_HEADERS; h++) {
        int x = menubar_x(h), w = header_w(h);
        int text_y = top + (areas.top.h - 1 - font->ascent - font->descent) / 2;
        bool on = usable(h);

        if(hidden(h))
            continue;
        if(h == hit) {
            screen_color(COL_ACCENT);
            screen_fill(x, top, w, areas.top.h - 1);
            screen_color(COL_BG);
        } else if(on && hover_in(x, top, w, areas.top.h - 1)) {
            screen_color(COL_SELECT);
            screen_fill(x, top, w, areas.top.h - 1);
            screen_color(COL_FG);
        } else {
            screen_color(on ? COL_FG : COL_DIM);
        }
        draw_text(x + PAD, text_y, header_name(h), font);
        if(own_of(h) >= 0)
            underline(header_name(h), 0, x + PAD, text_y);
    }
}

void menubar_draw_menu(void) {
    const font_t *font = draw_label_font();
    const entry_t *rows;
    int x, y, w, h, i, row_y;
    char buf[24];

    if(open_own < 0)
        return;
    rows = own[open_own].rows;
    drop_box(&x, &y, &w, &h);
    screen_color(COL_BG);
    screen_fill(x, y, w, h);
    screen_color(COL_DIM);
    screen_hline(x, y + h - 1, w);
    screen_vline(x, y, h);
    screen_vline(x + w - 1, y, h);

    row_y = y + 2;
    for(i = 0; i < own[open_own].n; i++) {
        const entry_t *e = &rows[i];
        int eh = entry_h(e), text_y = row_y + (eh - font->ascent - font->descent) / 2;
        const char *keys;

        if(e->label == NULL) {
            screen_color(COL_DIM);
            screen_hline(x + 4, row_y + eh / 2, w - 8);
            row_y += eh;
            continue;
        }
        if(i == sel) {
            screen_color(COL_ACCENT);
            screen_fill(x + 1, row_y, w - 2, eh);
            screen_color(COL_BG);
        } else {
            if(hover_in(x + 1, row_y, w - 2, eh)) {
                screen_color(COL_SELECT);
                screen_fill(x + 1, row_y, w - 2, eh);
            }
            screen_color(COL_FG);
        }
        if(e->on != NULL && e->on())
            screen_fill(x + 5, row_y + eh / 2 - 2, 5, 5);
        draw_text(x + 14, text_y, e->label, font);
        underline(e->label, mnemonic(open_own, i), x + 14, text_y);
        keys = keys_text(e, buf, sizeof buf);
        if(i != sel)
            screen_color(COL_DIM);
        draw_text(x + w - 8 - draw_text_width(keys, font), text_y, keys, font);
        row_y += eh;
    }
}

#endif
