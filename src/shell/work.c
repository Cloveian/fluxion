#ifndef FLX_NO_STEPS

/* the steps page, laid out and drawn. what's on it is core/work.c */

#include "work.h"
#include "areas.h"
#include "mathtext.h"
#include "menu.h"
#include <stdlib.h>
#include <string.h>
#include "device/screen.h"
#include "render/ast_boxes.h"
#include "render/draw.h"
#include "render/layout.h"
#include "editor/editor.h"
#include "engine/cas/steps.h"

#define GAP 3

static box_t *rows[WORK_ROWS_MAX];
static int built; /* rows with a box */
static unsigned built_gen; /* the core's generation they're from */
static int row_top[WORK_ROWS_MAX], row_bot[WORK_ROWS_MAX]; /* where the last draw put each row, bot 0 if it didn't show */
static bool wide; /* some line is wider than the page, so there's a cursor to pan it with */
static short pan_x[WORK_ROWS_MAX]; /* how far each too wide line is panned left, in pixels */
static int top; /* first row showing */
static bool aligned; /* every line showing is one expression: the = signs line up and the first line and the rules start where the expressions do */
static bool plain[WORK_ROWS_MAX]; /* a line that is just an expression, not an equation */
static short lead[WORK_ROWS_MAX]; /* width of the "= " in front of each line, 0 without one */
static int lead_w, block_w; /* that "= " in pixels, the whole aligned block */

static box_t *text(char c) {
    char s[2] = { c, '\0' };

    return layout_text(s, 0);
}

static void add_spaced(box_t *row, box_t *b) {
    layout_add(row, layout_space(LAYOUT_SPACE(0)));
    layout_add(row, b);
    layout_add(row, layout_space(LAYOUT_SPACE(0)));
}

/* a minus up front or a sum, so -5 and x+1 get brackets after a sign: /(-2) */
static bool needs_parens(pcas_ast_t *e) {
    if(e->type == NODE_NUMBER)
        return mp_rat_compare_zero(e->op.num) < 0;
    if(isoptype(e, OP_MULT))
        return needs_parens(ast_ChildGet(e, 0));
    return isoptype(e, OP_ADD);
}

/* right, right +- pm, or (right +- pm)/den */
static box_t *right_box(const step_eq_t *q) {
    box_t *row, *frac;

    if(q->pm == NULL)
        return layout_build(q->right, &draw_font);
    row = layout_box(BOX_ROW, 0);
    if(q->right != NULL) {
        layout_add(row, layout_build(q->right, &draw_font));
        add_spaced(row, text(CH_PM));
    } else {
        layout_add(row, text(CH_PM));
    }
    layout_add(row, layout_build(q->pm, &draw_font));
    if(q->den == NULL)
        return row;
    frac = layout_box(BOX_FRAC, 0);
    layout_add(frac, row);
    layout_add(frac, layout_build(q->den, &draw_font));
    return frac;
}

/* the sign between two sides, = unless the line is an inequality */
static const char *rel_text(char sign) {
    static char t[2][2] = { { CH_LE, '\0' }, { CH_GE, '\0' } };

    switch(sign) {
    case '<': return "<";
    case '>': return ">";
    case 'l': return t[0];
    case 'g': return t[1];
    default: return "=";
    }
}

/* one x+2 = 0, or 2 < x < 3 */
static box_t *eq_box(const step_eq_t *q) {
    box_t *row = layout_box(BOX_ROW, 0);

    if(q->low != NULL) {
        layout_add(row, layout_build(q->low, &draw_font));
        add_spaced(row, layout_text(rel_text(q->low_rel), 0));
    }
    layout_add(row, layout_build(q->left, &draw_font));
    add_spaced(row, layout_text(rel_text(q->rel), 0));
    layout_add(row, right_box(q));
    return row;
}

/* what goes between two of a line's equations: ", " for a list, " or " */
static box_t *sep_box(bool list) {
    box_t *row = layout_box(BOX_ROW, 0);

    if(list) {
        layout_add(row, layout_text(",", 0));
        layout_add(row, layout_space(2 * LAYOUT_SPACE(0)));
    } else {
        layout_add(row, layout_space(LAYOUT_SPACE(0)));
        add_spaced(row, layout_text("or", 0));
        layout_add(row, layout_space(LAYOUT_SPACE(0)));
    }
    return row;
}

#define WRAP_ROWS_MAX 12 /* rows a sum breaks into, the last one takes the rest */

/* rows one under the other, a short one padded so they all start at the left (a BOX_COL lines up on the right) */
static box_t *stack(box_t **rows, int n) {
    box_t *col = layout_box(BOX_COL, 0);
    int i, w = 0;

    for(i = 0; i < n; i++) {
        layout_finish(rows[i], &draw_font);
        if(rows[i]->width > w)
            w = rows[i]->width;
    }
    for(i = 0; i < n; i++) {
        if(rows[i]->width < w)
            layout_add(rows[i], layout_space(w - rows[i]->width));
        layout_add(col, rows[i]);
    }
    layout_finish(col, &draw_font);
    return col;
}

/* a minus up front: -3, -2x(x+1) */
static bool starts_minus(pcas_ast_t *e) {
    if(e->type == NODE_NUMBER)
        return mp_rat_compare_zero(e->op.num) < 0;
    return isoptype(e, OP_MULT) && starts_minus(ast_ChildGet(e, 0));
}

/* terms a to b-1 of sum as a row, a + up front on a later row unless it starts with a minus */
static box_t *terms_row(pcas_ast_t *sum, int a, int b, bool eq) {
    box_t *row = layout_box(BOX_ROW, 0);
    pcas_ast_t *part, *c;
    int i;

    if(eq) {
        layout_add(row, layout_text("=", 0));
        layout_add(row, layout_space(LAYOUT_SPACE(0)));
    } else if(a > 0 && !starts_minus(ast_ChildGet(sum, a))) {
        layout_add(row, layout_text("+", 0));
        layout_add(row, layout_space(LAYOUT_SPACE(0)));
    }
    if(b - a == 1) {
        part = ast_Copy(ast_ChildGet(sum, a));
    } else {
        part = ast_MakeOperator(OP_ADD);
        for(i = a, c = ast_ChildGet(sum, a); i < b; i++, c = c->next)
            ast_ChildAppend(part, ast_Copy(c));
    }
    layout_add(row, layout_build(part, &draw_font));
    ast_Cleanup(part);
    layout_finish(row, &draw_font);
    return row;
}

/* a sum wider than the body as rows broken before a term, eq = first row starts with = */
static box_t *sum_rows(pcas_ast_t *sum, bool eq) {
    box_t *rows[WRAP_ROWS_MAX], *next;
    int n = ast_ChildLength(sum), a = 0, b, k = 0;

    while(a < n) {
        b = a + 1;
        rows[k] = terms_row(sum, a, b, eq && a == 0);
        while(b < n) {
            next = terms_row(sum, a, b + 1, eq && a == 0);
            if(next->width > areas.body.w - 4 * GAP && k < WRAP_ROWS_MAX - 1) {
                layout_free(next);
                break;
            }
            layout_free(rows[k]);
            rows[k] = next;
            b++;
        }
        k++;
        a = b;
    }
    return k > 1 ? stack(rows, k) : rows[0];
}

static const steps_t *cur; /* the steps being laid out */

/* x+2 = 0  or  x+3 = 0, a = 1, b = 6  or  = 2x sin(x). too wide: equations break after a separator, a sum before a term */
static box_t *line_box(const step_t *l, bool first) {
    box_t *row = layout_box(BOX_ROW, 0), *rows[STEP_EQS_MAX], *eb, *sep;
    int j, row_w = 0, k = 0;
    bool sigma;

    if(l->eq[0].right == NULL && l->eq[0].pm == NULL) {
        if(!first) {
            layout_add(row, layout_text("=", 0));
            layout_add(row, layout_space(LAYOUT_SPACE(0)));
        }
        sigma = first && cur->sum_var != 0;
        if(sigma)
            layout_add(row, layout_sum(l->eq[0].left, (Symbol)cur->sum_var, cur->sum_lo, cur->sum_hi, &draw_font));
        else if(l->from != NULL)
            layout_add(row, layout_evaluated(l->eq[0].left, l->from, l->to, &draw_font));
        else
            layout_add(row, layout_build(l->eq[0].left, &draw_font));
        layout_finish(row, &draw_font);
        if(!sigma && l->from == NULL && row->width > areas.body.w - 4 * GAP && isoptype(l->eq[0].left, OP_ADD) && ast_ChildLength(l->eq[0].left) > 1) {
            layout_free(row);
            return sum_rows(l->eq[0].left, !first);
        }
        return row;
    }
    for(j = 0; j < l->eqs; j++) {
        eb = eq_box(&l->eq[j]);
        layout_finish(eb, &draw_font); /* its width, for where the row breaks */
        if(j > 0) {
            sep = sep_box(l->list);
            layout_finish(sep, &draw_font);
            layout_add(row, sep);
            /* the separator ends a row, the next equation starts one */
            if(row_w + sep->width + eb->width > areas.body.w - 2 * GAP && k < STEP_EQS_MAX - 1) {
                rows[k++] = row;
                row = layout_box(BOX_ROW, 0);
                row_w = 0;
            } else {
                row_w += sep->width;
            }
        }
        layout_add(row, eb);
        row_w += eb->width;
    }
    if(k > 0) {
        rows[k++] = row;
        return stack(rows, k);
    }
    layout_finish(row, &draw_font);
    return row;
}

/* a rule as a finished row of math */
static box_t *text_row(const char *s) {
    box_t *row = mathtext(s);

    layout_finish(row, &draw_font);
    return row;
}

/* a rule as one row, two cut at the space nearest the middle when it's wider than the page */
static box_t *rule_box(const char *name) {
    char text[160] = "", *cut = NULL, *s;
    box_t *row = text_row(name), *two[2];
    long mid;
    int depth = 0;

    if(row->width <= areas.body.w - 4 * GAP)
        return row;
    strncat(text, name, sizeof text - 1);
    mid = (long)strlen(text) / 2;
    for(s = text; *s != '\0'; s++) {
        if(*s == '(')
            depth++;
        else if(*s == ')')
            depth--;
        else if(*s == ' ' && depth == 0 && (cut == NULL || labs((long)(s - text) - mid) < labs((long)(cut - text) - mid)))
            cut = s;
    }
    if(cut == NULL)
        return row;
    *cut = '\0';
    layout_free(row);
    two[0] = text_row(text);
    two[1] = text_row(cut + 1);
    return stack(two, 2);
}

/* the rules on one row with commas, or a row each when that's too wide */
static box_t *rules_box(const step_t *l) {
    char names[200] = "";
    box_t *each[STEP_RULES_MAX], *joined;
    int k;

    for(k = 0; k < STEP_RULES_MAX && l->rules[k] != NULL; k++) {
        if(k > 0)
            strncat(names, ", ", sizeof(names) - strlen(names) - 1);
        strncat(names, l->rules[k], sizeof(names) - strlen(names) - 1);
    }
    joined = text_row(names);
    if(joined->width <= areas.body.w - 4 * GAP)
        return joined;
    layout_free(joined);
    for(k = 0; k < STEP_RULES_MAX && l->rules[k] != NULL; k++)
        each[k] = rule_box(l->rules[k]);
    return k == 1 ? each[0] : stack(each, k);
}

/* the move between two lines: -5, /3, *2, a root sign */
static box_t *move_box(const step_t *l) {
    box_t *row, *by, *root;

    if(l->move == 'n')
        return rules_box(l);
    row = layout_box(BOX_ROW, 0);
    if(l->move == 'r') {
        root = layout_box(BOX_ROOT, 0);
        layout_add(root, layout_text("  ", 0)); /* a space box has no height, the sign came out flat */
        layout_add(row, root);
    } else if(l->move == 't') {
        /* a test point: x = -3 */
        pcas_ast_t *x = ast_MakeSymbol(work_var());

        layout_add(row, layout_build(x, &draw_font));
        ast_Cleanup(x);
        add_spaced(row, layout_text("=", 0));
        layout_add(row, layout_build(l->by, &draw_font));
    } else {
        layout_add(row, text(l->move == '_' ? CH_MINUS : l->move == '/' ? CH_DIV : l->move == '*' ? CH_TIMES : l->move));
        by = layout_build(l->by, &draw_font);
        if(needs_parens(l->by)) {
            box_t *p = layout_box(BOX_PARENS, 0);

            layout_add(p, by);
            by = p;
        }
        layout_add(row, by);
        if(l->flip) {
            layout_add(row, layout_space(2 * LAYOUT_SPACE(0)));
            layout_add(row, layout_text("flip it", 0));
        }
    }
    layout_finish(row, &draw_font);
    return row;
}

/* "= " at the front of a line that carries on from the one above */
static int eq_lead_width(void) {
    box_t *t = layout_box(BOX_ROW, 0);
    int w;

    layout_add(t, layout_text("=", 0));
    layout_add(t, layout_space(LAYOUT_SPACE(0)));
    layout_finish(t, &draw_font);
    w = t->width;
    layout_free(t);
    return w;
}

static void free_rows(void) {
    int i;

    for(i = 0; i < built; i++)
        layout_free(rows[i]);
    built = top = 0;
    wide = false;
    memset(pan_x, 0, sizeof pan_x);
}

#define PAN_ARROW 6 /* room for the < and > at each end of a panned line */

/* how wide a line can be and still sit on the page, less the + / - column on a tree page */
static int line_room(void) {
    return areas.body.w - (work_tree() ? 6 : 2) * GAP;
}

/* line_room less the arrwos */
static int view_room(void) {
    return line_room() - 2 * PAN_ARROW;
}

static bool too_wide(int i) {
    return rows[i] != NULL && !work_row_move(i) && rows[i]->width > line_room();
}

/* furthest a too wide line pans */
static int pan_max(int i) {
    return rows[i]->width - view_room();
}

/* small label centered on a row, for the + / - and the pan arrows */
static void margin_text(int x, int y, int h, const char *s) {
    const font_t *small = draw_label_font();

    draw_text(x, y + (h - small->ascent - small->descent) / 2, s, small);
}

/* up / down move a cursor line, on a page with working or a line to pan */
static bool has_cursor(void) {
    return work_tree() || wide;
}

/* a page that doesn't fit starts with its working folded, one that does shows all of it as it always did */
static void fold_to_fit(void) {
    int i, h = 0, room = areas_page_bottom(true) - GAP - (areas.body.y + GAP);

    if(!work_tree())
        return;
    for(i = 0; i < built; i++)
        if(rows[i] != NULL)
            h += rows[i]->ascent + rows[i]->descent + GAP;
    work_fold_all(h > room);
}

/* the core's rows into boxes, when they've changed */
static void ensure_built(void) {
    const steps_t *st;
    bool was_decimal = false;
    int i, n;

    if(built_gen == work_generation())
        return;
    built_gen = work_generation();
    free_rows();
    if(!work_is_open())
        return;
    st = work_steps();
    cur = st;
    if(st != NULL)
        was_decimal = layout_decimal(st->decimal);
    n = work_rows();
    lead_w = eq_lead_width();
    for(i = 0; i < n; i++) {
        const step_t *l = work_row_step(i);

        lead[i] = 0;
        plain[i] = false;
        if(l == NULL) {
            rows[i] = rule_box(work_row_text(i));
        } else if(work_row_move(i)) {
            rows[i] = move_box(l);
        } else {
            rows[i] = line_box(l, work_row_line(i) == 0);
            plain[i] = l->eq[0].right == NULL && l->eq[0].pm == NULL;
            if(plain[i] && work_row_line(i) != 0)
                lead[i] = (short)lead_w;
        }
    }
    built = n;
    if(st != NULL) {
        layout_decimal(was_decimal);
        work_release();
    }
    fold_to_fit();
}

#ifdef SCREEN_RESIZABLE
int work_take(work_line_t *out, int max) {
    int i, n = 0;

    ensure_built();
    for(i = 0; i < built && n < max; i++) {
        if(rows[i] == NULL || work_hidden(i))
            continue;
        out[n].b = rows[i];
        out[n].move = work_row_move(i);
        out[n].level = work_row_level(i);
        rows[i] = NULL;
        n++;
    }
    work_close();
    ensure_built(); /* lets go of the hidden ones */
    return n;
}
#endif

/* slides the cursor line half a view, false at either end so left / right go on to close and open working */
static bool pan(int dir) {
    int to, sel = work_selected();

    if(!has_cursor() || !too_wide(sel))
        return false;
    to = pan_x[sel] + dir * (view_room() / 2);
    to = to < 0 ? 0 : to > pan_max(sel) ? pan_max(sel) : to;
    if(to == pan_x[sel])
        return false;
    pan_x[sel] = (short)to;
    return true;
}

bool work_act(action_t a) {
    bool r;
    int i;

    ensure_built();
    if((a.op == A_LEFT || a.op == A_RIGHT) && pan(a.op == A_RIGHT ? 1 : -1))
        return true;
    if(!has_cursor() && (a.op == A_UP || a.op == A_DOWN)) {
        if(a.op == A_UP && top > 0)
            top--;
        else if(a.op == A_DOWN && top < built - 1)
            top++;
        return true;
    }
    if(a.op == A_POINT) { /* cursor to the line clicked, flips its working */
        if(!has_cursor())
            return false;
        for(i = 0; i < built; i++)
            if(!work_row_move(i) && a.m >= row_top[i] && a.m < row_bot[i]) {
                work_pick(i);
                break;
            }
        return true;
    }
    r = work_key(a, wide);
    ensure_built(); /* a method flipped, or it closed */
    return r;
}

/* height of the rows showing from a to b */
static int span(int a, int b) {
    int i, h = 0;

    for(i = a; i <= b; i++)
        if(rows[i] != NULL && !work_hidden(i))
            h += rows[i]->ascent + rows[i]->descent + GAP;
    return h - GAP;
}

/* top, so the cursor line is on the page and no room is left empty above it */
static void follow(int y0, int bottom) {
    int sel = work_selected();

    if(sel < top)
        top = sel;
    while(top < sel && y0 + span(top, sel) > bottom)
        top++;
    while(top > 0 && y0 + span(top - 1, built - 1) <= bottom)
        top--;
}

/* rows showing before row upto */
static int visible(int upto) {
    int i, n = 0;

    for(i = 0; i < upto; i++)
        if(rows[i] != NULL && !work_hidden(i))
            n++;
    return n;
}

/* aligned and block_w for the rows showing now */
static void align_rows(void) {
    int i, e;

    aligned = built > 0;
    block_w = 0;
    for(i = 0; i < built && aligned; i++) {
        if(rows[i] == NULL || work_hidden(i))
            continue;
        if(work_row_step(i) != NULL && !work_row_move(i) && !plain[i])
            aligned = false;
        e = rows[i]->width - lead[i];
        block_w = e > block_w ? e : block_w;
        aligned = aligned && rows[i]->width <= line_room();
    }
    block_w += lead_w;
}

void work_draw(void) {
    int x0 = areas.body.x, w = areas.body.w, y0 = areas.body.y + GAP, y = y0, bottom = areas_page_bottom(true) - GAP;
    int i, x, total, above, shown, left = x0 + (work_tree() ? 5 * GAP : GAP);

    ensure_built();
    align_rows();
    wide = false;
    for(i = 0; i < built; i++)
        wide = wide || too_wide(i);
    if(has_cursor())
        follow(y0, bottom);
    memset(row_bot, 0, sizeof row_bot);
    for(i = top; i < built; i++) {
        box_t *b = rows[i];
        bool pans;
        int h;

        if(b == NULL || work_hidden(i))
            continue;
        h = b->ascent + b->descent;
        if(y + h > bottom)
            break;
        row_top[i] = y;
        row_bot[i] = y + h;
        pans = too_wide(i);
        if(pans && pan_x[i] > pan_max(i)) /*the window grew*/
            pan_x[i] = (short)pan_max(i);
        /* centered, a line too wide for it starts at the left edge (past the + / - on a tree page) and slides with left / right */
        if(pans)
            x = left + PAN_ARROW - pan_x[i];
        else if(aligned)
            x = x0 + (w - block_w) / 2 + (lead[i] > 0 ? 0 : lead_w);
        else
            x = x0 + (w - b->width) / 2;
        if(has_cursor() && i == work_selected()) {
            screen_color(COL_SELECT);
            screen_fill(x0 + 1, y - 1, w - 2, h + 2);
        }
        if(work_row_kids(i)) { /* + when its working is tucked away, - when it shows */
            screen_color(COL_ACCENT);
            margin_text(x0 + GAP, y, h, work_row_folded(i) ? "+" : "-");
        }
        screen_color(work_row_move(i) ? COL_ACCENT : work_row_level(i) > 0 ? COL_DIM : COL_FG);
        if(pans)
            screen_clip(left + PAN_ARROW, y - 1, view_room(), h + 2);
        draw_box(b, x, y + b->ascent);
        if(pans) {
            screen_unclip();
            screen_color(COL_ACCENT); /* what's hidden on each side */
            if(pan_x[i] > 0)
                margin_text(left, y, h, "<");
            if(pan_x[i] < pan_max(i))
                margin_text(left + line_room() - PAN_ARROW, y, h, ">");
        }
        y += h + GAP;
    }

    /* the scrolbar when it doesn't all fit, by the rows that show */
    total = visible(built);
    above = visible(top);
    shown = visible(i);
    if(above > 0 || shown < total) {
        int bar_h = (bottom - y0) * (shown - above) / total;

        screen_color(COL_DIM);
        screen_vline(x0 + w - 2, y0 + (bottom - y0) * above / total, bar_h > 2 ? bar_h : 2);
    }
    if(work_softkeys() != NULL)
        menu_draw_keys(work_softkeys(), work_method(), work_off());
}

#else /* no steps in this build, no page to draw */

#include "work.h"

int work_take(work_line_t *out, int max) {
    (void)out;
    (void)max;
    return 0;
}

bool work_act(action_t a) {
    (void)a;
    return false;
}

void work_draw(void) {
}

#endif
