/* the steps page. the engine works the steps out (cas/steps.c), this draws them */

#include "work.h"
#include "app.h"
#include "areas.h"
#include "mathtext.h"
#include "menu.h"
#include "core/args.h"
#include "core/settings.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform/screen.h"
#include "render/ast_boxes.h"
#include "render/draw.h"
#include "render/layout.h"
#include "editor/editor.h"
#include "engine/cas/steps.h"

#define ROWS_MAX (STEPS_MAX * 2) /* a line and a move each */
#define GAP 3

/* the soft keys, in Method order */
static const char *const method_keys[5] = { "optimal", "root", "factor", "square", "formula" };

static bool open;
static pcas_ast_t *lhs, *rhs;
static pcas_ast_t *sys[SYSTEM_MAX]; /* the equations of a system, else NULLs */
static Symbol sys_vars[SYSTEM_MAX];
static int sys_n;
static int cmd_kind = -1; /* a STEPS_ kind when the page is for tangent(, critical( and the like */
static pcas_ast_t *cmd_f, *cmd_a;
static int cmd_n; /* order of a taylor */
static char expr_kind; /* 'e' for expand, 'f' factor, 's' simplify, 0 when calc is a d/dx, limit or integral */
static pcas_ast_t *calc; /* the d/dx, limit or integral node for those steps, else NULL */
static Symbol var;
static char rel; /* 0 for an equation, else < > or l g (<= >=) */
static Method method;
static box_t *rows[ROWS_MAX];
static bool is_move[ROWS_MAX];
static unsigned char row_level[ROWS_MAX]; /* 0 a main line, 1 working under the main line above it */
static bool kids[ROWS_MAX]; /* a main line with working under it */
static bool folded[ROWS_MAX]; /* ...that's tucked away */
static int row_top[ROWS_MAX], row_bot[ROWS_MAX]; /* where the last draw put each row, bot 0 if it didn't show */
static bool tree; /* some line has working, so the page has a cursor and folds */
static bool wide; /* some line is wider than the page, so there's a cursor to pan it with */
static short pan_x[ROWS_MAX]; /* how far each too wide line is panned left, in pixels */
static int nrows, top, sel; /* sel is the line the cursor's on, on a tree or wide page */
static unsigned off; /* a bit per method that doesn't fit, greyed out */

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

static steps_t s; /* 24 lines, ~2.4 KB on the CE */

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
        sigma = first && s.sum_var != 0;
        if(sigma)
            layout_add(row, layout_sum(l->eq[0].left, (Symbol)s.sum_var, s.sum_lo, s.sum_hi, &draw_font));
        else
            layout_add(row, layout_build(l->eq[0].left, &draw_font));
        layout_finish(row, &draw_font);
        if(!sigma && row->width > areas.body.w - 4 * GAP && isoptype(l->eq[0].left, OP_ADD) && ast_ChildLength(l->eq[0].left) > 1) {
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
        pcas_ast_t *x = ast_MakeSymbol(var);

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

static void free_rows(void) {
    int i;

    for(i = 0; i < nrows; i++)
        layout_free(rows[i]);
    nrows = top = sel = 0;
    tree = wide = false;
    memset(pan_x, 0, sizeof pan_x);
}

#define PAN_ARROW 6 /* room for the < and > at each end of a panned line */

/* how wide a line can be and still sit on the page, less the + / - column on a tree page */
static int line_room(void) {
    return areas.body.w - (tree ? 6 : 2) * GAP;
}

/* line_room less the arrwos */
static int view_room(void) {
    return line_room() - 2 * PAN_ARROW;
}

static bool too_wide(int i) {
    return rows[i] != NULL && !is_move[i] && rows[i]->width > line_room();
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
    return tree || wide;
}

/* in degrees, back the way the history shows them: sin(x), not sin(pi x/180) */
static void lines_out(steps_t *s) {
    int i, j;

    for(i = 0; i < s->n; i++) {
        for(j = 0; j < s->line[i].eqs; j++) {
            step_eq_t *q = &s->line[i].eq[j];

            degrees_out(q->left); /* NULL is fine */
            degrees_out(q->right);
            degrees_out(q->pm);
            degrees_out(q->den);
        }
        degrees_out(s->line[i].by);
    }
}

/* row i is tucked away: working under a main line that's folded (or under working that is), or the move after such a line */
static bool hidden(int i) {
    int j, level;

    if(is_move[i]) /* goes with the line before it */
        i--;
    level = row_level[i];
    for(j = i - 1; j >= 0 && level > 0; j--) {
        if(!is_move[j] && row_level[j] < level) {
            if(folded[j])
                return true;
            level = row_level[j];
        }
    }
    return false;
}

/* the next line row from i in dir (1 or -1) that shows, -1 when therre isn't one */
static int next_line(int i, int dir) {
    for(i += dir; i >= 0 && i < nrows; i += dir)
        if(!is_move[i] && !hidden(i))
            return i;
    return -1;
}

static void move_sel(int dir) {
    int n = next_line(sel, dir);

    if(n >= 0)
        sel = n;
}

/* a page that doesn't fit starts with its working folded, one that does shows all of it as it always did */
static void fold_to_fit(void) {
    int i, h = 0, room = areas_page_bottom(true) - GAP - (areas.body.y + GAP);

    if(!tree)
        return;
    for(i = 0; i < nrows; i++)
        if(rows[i] != NULL)
            h += rows[i]->ascent + rows[i]->descent + GAP;
    for(i = 0; i < nrows; i++)
        folded[i] = kids[i] && h > room;
}

static bool prepared; /* work_prepare() filled s, build() only draws it */

/* the steps into rows, false if it doesn't do this one */
static bool build(void) {
    bool ok, pre = prepared, was_decimal;
    int i;

    prepared = false;
    s.depth = 0;
    if(pre)
        ok = s.n > 0;
    else if(sys_n > 0)
        ok = steps_system(sys, sys_n, sys_vars, &s);
    else if(calc == NULL && rel != 0)
        ok = steps_ineq(lhs, rhs, rel, var, &s);
    else if(cmd_kind >= 0)
        ok = steps_command(cmd_kind, cmd_f, cmd_a, cmd_n, var, &s);
    else if(calc == NULL)
        ok = steps_solve(lhs, rhs, var, method, &s);
    else if(expr_kind != 0)
        ok = expr_kind == 'e' ? steps_expand(calc, &s) : expr_kind == 's' ? steps_simplify(calc, &s) : steps_factor(calc, &s);
    else
        ok = steps_calc(calc, &s);
    if(!ok)
        return false;
    if(setting_angle == ANGLE_DEGREES)
        lines_out(&s);
#ifdef COMPILE_PC
    if(getenv("FLX_STEPS") != NULL) { /* the page as one line of text, for test/app_steps.sh */
        static char text[8192];

        text[0] = '\0';
        steps_text(&s, text, sizeof text);
        printf("steps: %s\n", text);
    }
#endif
    free_rows();
    was_decimal = layout_decimal(s.decimal);
    for(i = 0; i < s.n && nrows < ROWS_MAX; i++) {
        is_move[nrows] = false;
        row_level[nrows] = s.line[i].level;
        kids[nrows] = i + 1 < s.n && s.line[i + 1].level > s.line[i].level;
        folded[nrows] = false;
        tree = tree || kids[nrows];
        rows[nrows++] = line_box(&s.line[i], i == 0);
        if(s.line[i].move != 0 && nrows < ROWS_MAX) {
            is_move[nrows] = true;
            row_level[nrows] = s.line[i].level;
            kids[nrows] = folded[nrows] = false;
            rows[nrows++] = move_box(&s.line[i]);
        }
    }
    layout_decimal(was_decimal);
    steps_free(&s);
    fold_to_fit();
    return true;
}

const char *work_open(char *src) {
    pcas_ast_t *l, *r;
    char shown, sign;
    const char *why = read_equation(src, &l, &r, &var, &shown, &sign);
    int m;

    if(why != NULL)
        return why;
    rel = sign == CH_LE ? 'l' : sign == CH_GE ? 'g' : sign;
    if(setting_angle == ANGLE_DEGREES) { /* back out again in build() */
        l = degrees_in(l);
        r = r != NULL ? degrees_in(r) : NULL;
    }
    lhs = l;
    rhs = r != NULL ? r : ast_MakeInt(0); /* solve(x^2-4) is = 0 */
    method = METHOD_OPTIMAL;
    if(!build()) {
        work_close();
        return "no steps for this one yet";
    }
    off = 0;
    for(m = 0; m < METHOD_COUNT; m++)
        if(!steps_fit(lhs, rhs, var, (Method)m))
            off |= 1u << m;
    open = true;
    return NULL;
}

const char *work_open_system(char *src) {
    char shown[SYSTEM_MAX];
    const char *why = read_system(src, sys, sys_vars, shown, &sys_n);

    if(why != NULL) {
        sys_n = 0;
        return why;
    }
    rel = 0;
    if(!build()) {
        work_close();
        return "steps are for linear systems";
    }
    open = true;
    return NULL;
}

/* kind as expr_kind. the page keeps e */
static const char *open_node(pcas_ast_t *e, char kind, const char *why) {
    calc = e;
    rel = 0;
    expr_kind = kind;
    if(!build()) {
        work_close();
        return why;
    }
    open = true;
    return NULL;
}

const char *work_open_command(int kind, pcas_ast_t *f, pcas_ast_t *a, int n, Symbol v) {
    cmd_kind = kind;
    cmd_n = n;
    cmd_f = ast_Copy(f);
    cmd_a = a != NULL ? ast_Copy(a) : NULL;
    var = v;
    rel = 0;
    if(!build()) {
        work_close();
        return "no steps for this one yet";
    }
    open = true;
    return NULL;
}

const char *work_open_expr(char kind, pcas_ast_t *e) {
    const char *why = "no steps for this one yet";

    if(kind == 'e')
        why = "nothing to open up";
    else if(kind == 's')
        why = "nothing to simplify";
    return open_node(e, kind, why);
}

const char *work_open_calc(pcas_ast_t *e) {
    return open_node(e, 0, "no steps for this one yet");
}

steps_t *work_prepare(void) {
    steps_free(&s);
    s.depth = 0;
    return &s;
}

const char *work_open_prepared(void) {
    cmd_kind = 0; /* no method soft keys, build() takes s as it is */
    prepared = true;
    if(!build()) {
        work_close();
        return "no steps for this one yet";
    }
    open = true;
    return NULL;
}

const char *work_open_doc(const char *const *lines, int n) {
    int i;

    free_rows();
    cmd_kind = 0; /* no method soft keys */
    for(i = 0; i < n && nrows < ROWS_MAX; i++) {
        const char *t = lines[i];
        bool blue = t[0] == '!';

        is_move[nrows] = blue;
        row_level[nrows] = 0;
        kids[nrows] = folded[nrows] = false;
        rows[nrows++] = rule_box(blue ? t + 1 : t[0] == '\0' ? " " : t);
    }
    open = true;
    return NULL;
}

bool work_is_open(void) {
    return open;
}

void work_close(void) {
    int i;

    free_rows();
    ast_Cleanup(lhs);
    ast_Cleanup(rhs);
    ast_Cleanup(calc);
    lhs = rhs = calc = NULL;
    ast_Cleanup(cmd_f);
    ast_Cleanup(cmd_a);
    cmd_f = cmd_a = NULL;
    cmd_kind = -1;
    expr_kind = 0;
    for(i = 0; i < sys_n; i++)
        ast_Cleanup(sys[i]);
    sys_n = 0;
    rel = 0;
    open = false;
}

/* a plain solve, the only page with the method soft keys */
static bool has_methods(void) {
    return calc == NULL && rel == 0 && sys_n == 0 && cmd_kind < 0;
}

/* slides the cursor line half a view, false at either end so left / right go on to close and open working */
static bool pan(int dir) {
    int to;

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
    int i;

    if((a.op == A_LEFT || a.op == A_RIGHT) && pan(a.op == A_RIGHT ? 1 : -1))
        return true;
    if(a.op == A_SOFT && has_methods()) {
        Method m = (Method)a.n;

        /* one that doesn't fit leaves the steps as they are */
        if(m != method && !(off & (1u << m))) {
            Method was = method;

            method = m;
            if(!build())
                method = was;
        }
        return true;
    }
    switch(a.op) {
    case A_UP:
        if(has_cursor())
            move_sel(-1);
        else if(top > 0)
            top--;
        break;
    case A_DOWN:
        if(has_cursor())
            move_sel(1);
        else if(top < nrows - 1)
            top++;
        break;
    case A_RIGHT: /* open it, enter flips it */
    case A_ENTER:
        if(!tree)
            return false;
        if(kids[sel])
            folded[sel] = a.op == A_ENTER ? !folded[sel] : false;
        break;
    case A_LEFT: /* close it, on a working line go up to the line above and close that */
        if(!tree)
            return false;
        if(kids[sel] && !folded[sel]) {
            folded[sel] = true;
        } else if(row_level[sel] > 0) {
            int j = sel - 1;

            while(j > 0 && (is_move[j] || row_level[j] >= row_level[sel]))
                j--;
            sel = j;
            folded[sel] = true;
        }
        break;
    case A_POINT: /* cursor to the line clicked, flips its working */
        if(!has_cursor())
            return false;
        for(i = 0; i < nrows; i++)
            if(!is_move[i] && a.m >= row_top[i] && a.m < row_bot[i]) {
                sel = i;
                folded[i] = kids[i] && !folded[i];
                break;
            }
        break;
    case A_CLEAR: case A_ESC:
        work_close();
        break;
    default:
        return false;
    }
    return true;
}

/* height of the rows showing from a to b */
static int span(int a, int b) {
    int i, h = 0;

    for(i = a; i <= b; i++)
        if(rows[i] != NULL && !hidden(i))
            h += rows[i]->ascent + rows[i]->descent + GAP;
    return h - GAP;
}

/* top, so the cursor line is on the page and no room is left empty above it */
static void follow(int y0, int bottom) {
    if(sel < top)
        top = sel;
    while(top < sel && y0 + span(top, sel) > bottom)
        top++;
    while(top > 0 && y0 + span(top - 1, nrows - 1) <= bottom)
        top--;
}

/* rows showing before row upto */
static int visible(int upto) {
    int i, n = 0;

    for(i = 0; i < upto; i++)
        if(rows[i] != NULL && !hidden(i))
            n++;
    return n;
}

void work_draw(void) {
    int x0 = areas.body.x, w = areas.body.w, y0 = areas.body.y + GAP, y = y0, bottom = areas_page_bottom(true) - GAP;
    int i, x, total, above, shown, left = x0 + (tree ? 5 * GAP : GAP);

    wide = false;
    for(i = 0; i < nrows; i++)
        wide = wide || too_wide(i);
    if(has_cursor())
        follow(y0, bottom);
    memset(row_bot, 0, sizeof row_bot);
    for(i = top; i < nrows; i++) {
        box_t *b = rows[i];
        bool pans;
        int h;

        if(b == NULL || hidden(i))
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
        x = pans ? left + PAN_ARROW - pan_x[i] : x0 + (w - b->width) / 2;
        if(has_cursor() && i == sel) {
            screen_color(COL_SELECT);
            screen_fill(x0 + 1, y - 1, w - 2, h + 2);
        }
        if(kids[i]) { /* + when its working is tucked away, - when it shows */
            screen_color(COL_ACCENT);
            margin_text(x0 + GAP, y, h, folded[i] ? "+" : "-");
        }
        screen_color(is_move[i] ? COL_ACCENT : row_level[i] > 0 ? COL_DIM : COL_FG);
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
    total = visible(nrows);
    above = visible(top);
    shown = visible(i);
    if(above > 0 || shown < total) {
        int bar_h = (bottom - y0) * (shown - above) / total;

        screen_color(COL_DIM);
        screen_vline(x0 + w - 2, y0 + (bottom - y0) * above / total, bar_h > 2 ? bar_h : 2);
    }
    if(has_methods())
        menu_draw_keys(method_keys, (int)method, off);
}

const char *const *work_softkeys(void) {
    return has_methods() ? method_keys : NULL;
}
