#include "keypad.h"

#ifdef SCREEN_RESIZABLE

#include <string.h>

#include "areas.h"
#include "mathtext.h"
#include "editor/editor.h"
#include "render/draw.h"

#define COLS 5
#define ROWS 12

typedef struct {
    const char *label; /* <= -> pi inf come out as their signs */
    action_t a;
} button_t;

#define CHR(l, c)   { l, { A_CHAR, c, NULL, 0 } }
#define FN(l, s)    { l, { A_FUNC, 0, s, 0 } }
#define TMPL(l, k)  { l, { A_TEMPLATE, k, NULL, 0 } }
#define ITEM(l, w)  { l, { A_ITEM, 0, w, 0 } }
#define DO(l, op)   { l, { op, 0, NULL, 0 } }

static const char theta[] = { CH_THETA, '\0' };

static const button_t pad[ROWS][COLS] = {
    { CHR("pi", CH_PI), CHR("e", CH_EULER), CHR("i", CH_IMAG), CHR(theta, CH_THETA), CHR("inf", CH_INF) },
    { { "x^2", { A_POWER, 0, "2", 0 } }, TMPL("x^n", ED_POW), TMPL("sqrt", ED_SQRT), TMPL("|x|", ED_ABS), TMPL("a/b", ED_FRAC) },
    { FN("sin", "sin"), FN("cos", "cos"), FN("tan", "tan"), FN("ln", "ln"), FN("log", "log") },
    { CHR("7", '7'), CHR("8", '8'), CHR("9", '9'), CHR("(", '('), CHR(")", ')') },
    { CHR("4", '4'), CHR("5", '5'), CHR("6", '6'), CHR("*", ED_TIMES), CHR("/", ED_DIVIDE) },
    { CHR("1", '1'), CHR("2", '2'), CHR("3", '3'), CHR("+", ED_PLUS), CHR("-", ED_SUB) },
    { CHR("0", '0'), CHR(".", '.'), CHR(",", ','), CHR("(-)", ED_NEG), CHR("=", '=') },
    { CHR("x", 'x'), CHR("y", 'y'), CHR("z", 'z'), CHR("n", 'n'), CHR("k", 'k') },
    { CHR("<=", CH_LE), CHR(">=", CH_GE), CHR("!=", CH_NE), CHR("<", '<'), CHR(">", '>') },
    { ITEM("int", "integral"), ITEM("lim", "limit"), ITEM("sum", "sum"), ITEM("prod", "product"), ITEM("d/dx", "deriv") },
    { DO("left", A_LEFT), DO("right", A_RIGHT), DO("up", A_UP), DO("down", A_DOWN), DO("bs", A_BACKSPACE) },
    { { "ans", { A_TYPE, 0, "ans", 0 } }, DO("undo", A_UNDO), DO("clear", A_CLEAR_LINE), DO("form", A_NEXT_FORM), DO("enter", A_ENTER) }
};

static bool wanted;

bool keypad_wanted(void) { return wanted; }

void keypad_toggle(void) {
    wanted = !wanted;
    areas_init();
}

static int cell_w(void) { return (areas.pad.w - 4) / COLS; }
static int cell_h(void) { return (areas.pad.h - 4) / ROWS; }

/* the button cell at (x, y), false outside the buttons */
static bool cell_at(int x, int y, int *row, int *col) {
    int gx = x - areas.pad.x - 2, gy = y - areas.pad.y - 2, cw = cell_w(), ch = cell_h();

    if(areas.pad.w == 0 || gx < 0 || gy < 0 || cw < 1 || ch < 1)
        return false;
    *col = gx / cw;
    *row = gy / ch;
    return *col < COLS && *row < ROWS;
}

void keypad_draw(void) {
    const font_t *font = draw_label_font();
    int cw = cell_w(), ch = cell_h(), r, c;
    char shown[16];

    if(areas.pad.w == 0)
        return;
    screen_color(COL_BG);
    screen_fill(areas.pad.x, areas.pad.y, areas.pad.w, areas.pad.h);
    screen_color(COL_DIM);
    screen_vline(areas.pad.x, areas.pad.y, areas.pad.h);
    for(r = 0; r < ROWS; r++) {
        for(c = 0; c < COLS; c++) {
            int x = areas.pad.x + 2 + c * cw, y = areas.pad.y + 2 + r * ch;

            screen_color(COL_DIM);
            screen_hline(x + 1, y, cw - 2);
            screen_hline(x + 1, y + ch - 1, cw - 2);
            screen_vline(x, y + 1, ch - 2);
            screen_vline(x + cw - 1, y + 1, ch - 2);
            mathtext_glyphs(shown, sizeof shown, pad[r][c].label);
            screen_color(COL_FG);
            screen_clip(x + 1, y + 1, cw - 2, ch - 2);
            draw_text(x + (cw - draw_text_width(shown, font)) / 2, y + (ch - font->ascent - font->descent) / 2, shown, font);
            screen_unclip();
        }
    }
}

bool keypad_click(int x, int y, action_t *a) {
    int r, c;

    if(!cell_at(x, y, &r, &c))
        return false;
    *a = pad[r][c].a;
    return true;
}

#endif
