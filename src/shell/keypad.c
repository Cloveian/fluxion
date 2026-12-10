#include "keypad.h"
#include "engine/flx_features.h"

#ifdef SCREEN_RESIZABLE

#include "areas.h"
#include "hover.h"
#include "mathtext.h"
#include "page.h"
#include "work.h"
#include "device/store.h"
#include "editor/editor.h"
#include "render/draw.h"

#define COLS 10
#define ROWS 3 /* a tab row on top of these */
#define TABS 5

typedef struct {
    const char *label; /* <= -> pi inf come out as their signs, NULL is an empty cell */
    action_t a;
} button_t;

#define CHR(l, c)   { l, { A_CHAR, c, NULL, 0 } }
#define FN(l, s)    { l, { A_FUNC, 0, s, 0 } }
#define TMPL(l, k)  { l, { A_TEMPLATE, k, NULL, 0 } }
#define ITEM(l, w)  { l, { A_ITEM, 0, w, 0 } }
#define DO(l, op)   { l, { op, 0, NULL, 0 } }
#define NONE        { NULL, { A_NONE, 0, NULL, 0 } }

static const char theta[] = { CH_THETA, '\0' }, euler[] = { CH_EULER, '\0' };

static const char *const tab_name[TABS] = { "main", "trig", "algebra", "calculus", "digits" };

static const button_t pad[TABS][ROWS][COLS] = {
    { /* main, what a keybaord hasn't got */
        { CHR("pi", CH_PI), CHR("e", CH_EULER), CHR("i", CH_IMAG), CHR(theta, CH_THETA), CHR("inf", CH_INF),
          CHR("<=", CH_LE), CHR(">=", CH_GE), CHR("!=", CH_NE), CHR("<", '<'), CHR(">", '>') },
        { TMPL("a/b", ED_FRAC), TMPL("sqrt", ED_SQRT), TMPL("x^n", ED_POW), { "x^2", { A_POWER, 0, "2", 0 } }, TMPL("|x|", ED_ABS),
          { "ans", { A_TYPE, 0, "ans", 0 } }, ITEM("d/dx", "deriv"), ITEM("int", "integral"), ITEM("lim", "limit"), IF_SUM(ITEM("sum", "sum"),) NO_SUM(NONE,) },
        { TMPL("n-root", ED_NROOT), IF_PRODUCT(ITEM("prod", "product"),) NO_PRODUCT(NONE,) ITEM("nCr", "ncr"), IF_PIECEWISE(ITEM("pw", "piecewise"),) NO_PIECEWISE(NONE,) DO("form", A_NEXT_FORM),
          DO("undo", A_UNDO), DO("clear", A_CLEAR_LINE), NONE, NONE, NONE }
    },
    { /* trig */
        { FN("sin", "sin"), FN("cos", "cos"), FN("tan", "tan"), FN("sec", "sec"), FN("csc", "csc"), FN("cot", "cot"),
          FN("ln", "ln"), FN("log", "log"), { "e^x", { A_TYPE, ED_POW, euler, 0 } }, { "10^x", { A_TYPE, ED_POW, "10", 0 } } },
        { FN("asin", "asin"), FN("acos", "acos"), FN("atan", "atan"), NONE, NONE, NONE, NONE, NONE, NONE, NONE },
        { FN("sinh", "sinh"), FN("cosh", "cosh"), FN("tanh", "tanh"), FN("asinh", "asinh"), FN("acosh", "acosh"), FN("atanh", "atanh"),
          NONE, NONE, NONE, NONE }
    },
    { /* algebra */
        { ITEM("solve", "solve"), ITEM("system", "system"), ITEM("expand", "expand"), ITEM("factor", "factor"), ITEM("roots", "roots"),
          IF_APART(ITEM("apart", "apart"),) NO_APART(NONE,) IF_INVERSE(ITEM("inverse", "inverse"),) NO_INVERSE(NONE,) IF_SUBST(ITEM("subst", "subst"),) NO_SUBST(NONE,) ITEM("gcd", "gcd"), NONE },
        { NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE },
        { NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE }
    },
    { /* calculus */
        { IF_TANGENT(ITEM("tangent", "tangent"),) NO_TANGENT(NONE,) IF_TAYLOR(ITEM("taylor", "taylor"),) NO_TAYLOR(NONE,) IF_AREA(ITEM("area", "area"),) NO_AREA(NONE,) IF_VOLUME(ITEM("volume", "volume"),) NO_VOLUME(NONE,) IF_RIEMANN(ITEM("riemann", "riemann"),) NO_RIEMANN(NONE,)
          IF_ABSOLUTE(ITEM("absolute", "absolute"),) NO_ABSOLUTE(NONE,) IF_INITIAL(ITEM("initial", "initial"),) NO_INITIAL(NONE,) IF_NEWTON(ITEM("newton", "newton"),) NO_NEWTON(NONE,) IF_GIVEN(ITEM("given", "given"),) NO_GIVEN(NONE,) NONE },
        { NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE },
        { NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE, NONE }
    },
    { /* digits, for the mouse */
        { CHR("7", '7'), CHR("8", '8'), CHR("9", '9'), CHR("+", ED_PLUS), CHR("-", ED_SUB), CHR("(", '('), CHR(")", ')'),
          CHR("x", 'x'), CHR("y", 'y'), CHR("z", 'z') },
        { CHR("4", '4'), CHR("5", '5'), CHR("6", '6'), CHR("*", ED_TIMES), CHR("/", ED_DIVIDE), DO("left", A_LEFT), DO("right", A_RIGHT),
          DO("up", A_UP), DO("down", A_DOWN), DO("bs", A_BACKSPACE) },
        { CHR("1", '1'), CHR("2", '2'), CHR("3", '3'), CHR("0", '0'), CHR(".", '.'), CHR("(-)", ED_NEG), CHR(",", ','),
          CHR("=", '='), DO("clear", A_CLEAR_LINE), DO("enter", A_ENTER) }
    }
};

#define PAD_SLOT "FLXPAD" /* two bytes, on or off and the tab */

static bool wanted = true;
static int tab;
static bool loaded;

/* what the last run left, on the first ask */
static void load(void) {
    unsigned char b[2];

    if(loaded)
        return;
    loaded = true;
    if(store_load(PAD_SLOT, b, sizeof b) == sizeof b && b[1] < TABS) {
        wanted = b[0] != 0;
        tab = b[1];
    }
}

static void save(void) {
    unsigned char b[2];

    b[0] = wanted;
    b[1] = (unsigned char)tab;
    store_save(PAD_SLOT, b, sizeof b);
}

bool keypad_wanted(void) {
    load();
    return wanted;
}

void keypad_toggle(void) {
    load();
    wanted = !wanted;
    save();
    areas_init();
}

static int cell_h(void) {
    const font_t *font = draw_label_font();

    return font->ascent + font->descent + 6;
}

int keypad_height(void) { return (ROWS + 1) * cell_h() + 4; }

static int cell_w(void) { return (areas.pad.w - 4) / COLS; }

/* a page or the steps cover the body, the panel goes with the history */
static bool shown(void) {
    return areas.pad.w != 0 && !page_is_open() && !work_is_open();
}

/* the cell at (x, y), row 0 is the tabs. false outside the buttons */
static bool cell_at(int x, int y, int *row, int *col) {
    int gx = x - areas.pad.x - 2, gy = y - areas.pad.y - 2, cw = cell_w(), ch = cell_h();

    if(!shown() || gx < 0 || gy < 0 || cw < 1)
        return false;
    *col = gx / cw;
    *row = gy / ch;
    return *col < COLS && *row <= ROWS;
}

static void label(const char *text, int x, int y, int w, int h) {
    const font_t *font = draw_label_font();
    char shown[16];

    mathtext_glyphs(shown, sizeof shown, text);
    screen_clip(x + 1, y + 1, w - 2, h - 2);
    draw_text(x + (w - draw_text_width(shown, font)) / 2, y + (h - font->ascent - font->descent) / 2, shown, font);
    screen_unclip();
}

void keypad_draw(void) {
    int cw = cell_w(), ch = cell_h(), tw = cw * COLS / TABS, r, c, t;

    if(!shown())
        return;
    screen_color(COL_BG);
    screen_fill(areas.pad.x, areas.pad.y, areas.pad.w, areas.pad.h);
    screen_color(COL_DIM);
    screen_hline(areas.pad.x, areas.pad.y, areas.pad.w);
    for(t = 0; t < TABS; t++) {
        int x = areas.pad.x + 2 + t * tw, y = areas.pad.y + 2;

        if(t == tab || hover_in(x + 1, y + 1, tw - 2, ch - 2)) {
            screen_color(COL_SELECT);
            screen_fill(x + 1, y + 1, tw - 2, ch - 2);
        }
        screen_color(COL_DIM);
        draw_frame(x, y, tw, ch);
        screen_color(COL_FG);
        label(tab_name[t], x, y, tw, ch);
    }
    for(r = 0; r < ROWS; r++) {
        for(c = 0; c < COLS; c++) {
            int x = areas.pad.x + 2 + c * cw, y = areas.pad.y + 2 + (r + 1) * ch;

            if(pad[tab][r][c].label == NULL)
                continue;
            if(hover_in(x + 1, y + 1, cw - 2, ch - 2)) {
                screen_color(COL_SELECT);
                screen_fill(x + 1, y + 1, cw - 2, ch - 2);
            }
            screen_color(COL_DIM);
            draw_frame(x, y, cw, ch);
            screen_color(COL_FG);
            label(pad[tab][r][c].label, x, y, cw, ch);
        }
    }
}

bool keypad_click(int x, int y, action_t *a) {
    int r, c;

    if(!cell_at(x, y, &r, &c))
        return false;
    if(r == 0) { /* a tab */
        tab = c * TABS / COLS;
        save();
        a->op = A_NONE;
        return true;
    }
    if(pad[tab][r - 1][c].label == NULL)
        return false;
    *a = pad[tab][r - 1][c].a;
    return true;
}

#endif
