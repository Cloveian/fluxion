#include "core/commands/applied.h"

#include "core/core.h"
#include "core/values.h"
#include "core/numval.h"
#include "core/args.h"
#include "core/commands/calc1.h"
#include "core/commands/geom.h"
#include "core/work.h"
#include "engine/cas/steps.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "render/chars.h"
#include "engine/ast.h"
#include "engine/cas/cas.h"

/* a first course's uses of the integral, *dih*rivative and limit, cut at the commas like calc1's */

#define ARGS_MAX 7

enum { P_AVERAGE, P_AREA, P_MVT, P_CONTINUOUS, P_VOLUME, P_ABSOLUTE, P_INITIAL, P_RIEMANN, P_LINEAR, P_NEWTON, P_DEFINITION, P_DIFFERENTIAL, P_ARCLENGTH, P_SURFACE, P_TOINT, P_TOSUM, P_COUNT };

static const struct {
    const char *name, *usage;
    int least, most;
} cmds[P_COUNT] = {
    { "average", "average(f, a<=x<=b)", 3, 4 },
    { "area", "area(f, g [,a<=x<=b])", 2, 5 },
    { "mvt", "mvt(f, a<=x<=b)", 3, 4 },
    { "continuous", "continuous(f, x=a)", 2, 3 },
    { "volume", "volume(f, g, a<=x<=b, y=c|x=c)", 5, 6 },
    { "absolute", "absolute(f, a<=x<=b)", 3, 4 },
    { "initial", "initial(g, f(a)=A [,f(b)=B])", 4, 7 },
    { "riemann", "riemann(f, a<=x<=b, n [,side])", 5, 6 },
    { "linear", "linear(f, x=a, x0)", 3, 4 },
    { "newton", "newton(f, x=x1, n)", 3, 4 },
    { "definition", "definition(f [,x=a])", 1, 3 },
    { "delta", "delta(f, x=a, dx)", 3, 4 }, /* "differential" is a letter too long for the editor's function node */
    { "arclength", "arclength(f, a<=x<=b)", 3, 4 },
    { "surface", "surface(f, a<=x<=b)", 3, 4 },
    { "toint", "toint(f, a<=x<=b)", 3, 4 },
    { "tosum", "tosum(f, a<=x<=b)", 3, 4 },
};

/* is there an op node anywere in e, an integral the engine couldn't do or a limit it couldn't finish */
static bool has_op(pcas_ast_t *e, OperatorType op) {
    pcas_ast_t *found[STEPS_FOUND_MAX];

    return e != NULL && steps_find(e, op, found, 0) > 0;
}

/* integral(f, var, a, b) not worked out, no bounds when a is NULL. f is the new one's to keep, a and b get copied */
static pcas_ast_t *integral_of(pcas_ast_t *f, Symbol var, pcas_ast_t *a, pcas_ast_t *b) {
    pcas_ast_t *e = ast_MakeOperator(OP_INTEGRAL);

    ast_ChildAppend(e, f);
    ast_ChildAppend(e, ast_MakeSymbol((Symbol)var));
    if(a != NULL) {
        ast_ChildAppend(e, ast_Copy(a));
        ast_ChildAppend(e, ast_Copy(b));
    }
    return e;
}

static bool between(double v, double lo, double hi) {
    return v - lo > 1e-9 && hi - v > 1e-9;
}

/* the roots of d from small to large. with bounded, only the ones stricly between lo and hi, and a trig family (one with an n in it) tried for n from -20 to 20.
   how many, or SOLVE_ALL / SOLVE_UNKNOWN */
static int roots_between(pcas_ast_t *d, Symbol var, bool bounded, double lo, double hi, pcas_ast_t **roots) {
    pcas_ast_t *found[SOLVE_MAX] = { NULL }, *g, *k;
    int n = solve_ex(d, var, found, false), m = 0, i, step;
    bool usable = true;
    double v;

    for(i = 0; i < n; i++) {
        if(approx_double(found[i], &v)) {
            if(m < SOLVE_MAX && (!bounded || between(v, lo, hi)))
                roots[m++] = found[i];
            else
                ast_Cleanup(found[i]);
        } else if(bounded && has_symbol(found[i], SYM_N)) {
            for(step = -20; step <= 20; step++) {
                k = ast_MakeInt(step);
                g = value_at(found[i], SYM_N, k);
                ast_Cleanup(k);
                if(m < SOLVE_MAX && approx_double(g, &v) && between(v, lo, hi))
                    roots[m++] = g;
                else
                    ast_Cleanup(g);
            }
            ast_Cleanup(found[i]);
        } else {
            usable = false;
            ast_Cleanup(found[i]);
        }
    }
    if(!usable) {
        for(i = 0; i < m; i++) {
            ast_Cleanup(roots[i]);
            roots[i] = NULL;
        }
        return SOLVE_UNKNOWN;
    }
    sort_roots(roots, m);
    return n < 0 ? n : m;
}

static steps_t *rec; /* set while applied_work runs a command for its steps, integral_answer fills it */
static bool rec_flat; /* the setup was the integral itself, its steps end on the answer */
static const char *rec_message;
static pcas_ast_t *typed_minus(pcas_ast_t *a, pcas_ast_t *b);
static bool sample_between(pcas_ast_t *f, Symbol var, pcas_ast_t *a, pcas_ast_t *b, int i, int n, double *v);
static int rec_base; /* lines already on the page before the setup line goes on, area's crossings */
#define scratch (*work_scratch()) /* working of one limit / integral / equation on its way onto the page, the one spare page work.c keeps */

/* the answer into the history, or while recording just what it said */
static void put(ans_t *out, const char *message, unsigned long ms) {
    if(rec == NULL) {
        push_ans(out, message, ms);
        return;
    }
    rec_message = message;
    ans_free(out);
}

#define INTEGRALS_MAX 3 /* pieces of a setup that still fit a page, a crossing makes 2 */

/* each of the n integrals' own working, folded under the line before. false (page cut) when one doesn't fit */
static bool integrals_under(steps_t *st, pcas_ast_t **found, int n) {
    bool ok = true;
    int i;

    steps_in(st);
    for(i = 0; ok && i < n; i++) {
        if(!steps_calc(found[i], &scratch)) {
            ok = false;
        } else if(steps_expr(st, ast_Copy(found[i])) == NULL) {
            steps_free(&scratch);
            ok = false;
        } else {
            ok = steps_append(st, &scratch);
        }
    }
    steps_out(st);
    if(!ok)
        steps_cut(st, 0); /* no half page */
    return ok;
}

/* steps page: e as the setup line, its integrals' working under it (or straight on when e is the one integral) */
static void integral_setup(steps_t *st, pcas_ast_t *e) {
    pcas_ast_t *found[STEPS_FOUND_MAX];
    step_t *l;
    int n, i;

    if(st->n > rec_base || (l = steps_expr(st, ast_Copy(e))) == NULL)
        return;
    n = steps_find(e, OP_INTEGRAL, found, 0);
    if(n > INTEGRALS_MAX && n <= STEPS_FOUND_MAX) {
        /* too many to work out here, just what each piece comes to */
        steps_rule(l, "int_a^b(f dx)");
        steps_in(st);
        for(i = 0; i < n; i++) {
            pcas_ast_t *v = ast_Copy(found[i]);

            simplify(v, SIMP_ALL);
            if(steps_eq(st, ast_Copy(found[i]), v) == NULL)
                break;
        }
        steps_out(st);
        if(i < n)
            steps_cut(st, 0); /* no half page */
        return;
    }
    if(n < 1 || n > INTEGRALS_MAX)
        return;
    if(found[0] == e) {
        rec_flat = steps_calc(e, &scratch);
        if(rec_flat)
            steps_append(st, &scratch);
        return;
    }
    steps_rule(l, "int_a^b(f dx)");
    integrals_under(st, found, n);
}

/* e with its integrals worked out, as label = e. e stays the caller's */
static ans_t *integral_answer(const char *label, pcas_ast_t *e, const char **message) {
    ans_t *out = NULL;

    if(rec != NULL)
        integral_setup(rec, e);
    simplify(e, SIMP_ALL);
    if(!has_op(e, OP_INTEGRAL))
        simplify_canonical_form(e, CANONICAL_ALL); /* 10^(3/2) is 10sqrt(10) there, value_ans would leave it */
    if(rec != NULL && rec->n > 1 && !rec_flat && !has_op(e, OP_INTEGRAL))
        steps_expr(rec, ast_Copy(e));
    if(has_op(e, OP_INTEGRAL)) {
        *message = "no integral";
    } else if(!pcas_cancelled) {
        out = labelled_ans(label, value_ans(e));
    }
    return out;
}

static ans_t *average(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message) {
    pcas_ast_t *e, *width;
    ans_t *out;

    if(ast_Compare(a, b)) {
        *message = "a = b";
        return NULL;
    }
    width = minus(ast_Copy(b), ast_Copy(a));
    simplify(width, SIMP_ALL);
    if(rec != NULL && rec->n == 0) {
        step_t *l = steps_eq_typed(rec, typed_minus(ast_Copy(b), ast_Copy(a)), ast_Copy(width));

        if(l != NULL) {
            steps_rule(l, "average = int f dx / (b - a)");
            rec_base = rec->n;
        }
    }
    e = ast_MakeBinary(OP_DIV, integral_of(ast_Copy(f), var, a, b), width);
    out = integral_answer("average =", e, message);
    ast_Cleanup(e);
    return out;
}

static pcas_ast_t *midpoint(pcas_ast_t *p, pcas_ast_t *q) {
    return ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ADD, ast_Copy(p), ast_Copy(q)), ast_MakeInt(2));
}

/* integral of |d| a gap at a time, the sign from d in the gap's middle. NULL and a message when that isn't a number */
static pcas_ast_t *area_sum(pcas_ast_t *d, Symbol var, pcas_ast_t **edge, int edges, const char **message) {
    pcas_ast_t *mid, *piece, *total = NULL;
    double v;
    int i;

    for(i = 0; i + 1 < edges && !pcas_cancelled; i++) {
        mid = midpoint(edge[i], edge[i + 1]);
        piece = value_at(d, var, mid);
        ast_Cleanup(mid);
        if(!approx_double(piece, &v)) {
            *message = "order: undecided";
            ast_Cleanup(piece);
            ast_Cleanup(total);
            return NULL;
        }
        ast_Cleanup(piece);
        piece = integral_of(v < 0 ? minus(ast_MakeInt(0), ast_Copy(d)) : ast_Copy(d), var, edge[i], edge[i + 1]);
        total = total == NULL ? piece : ast_MakeBinary(OP_ADD, total, piece);
    }
    return total;
}

static bool point_lines(steps_t *st, pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **cand, pcas_ast_t **y, int from, int n);

/* steps page lead-in, f = g where they cross then top - bottom for one piece, sets rec_base */
static void area_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *g, pcas_ast_t *d, Symbol var, pcas_ast_t **cross, int n, pcas_ast_t **edge, int edges) {
    pcas_ast_t *x = ast_MakeSymbol((Symbol)var), *mid, *v, *top, *bottom;
    step_t *l;
    double dv;

    if(st->n > 0)
        return;
    if(n > 0) {
        l = steps_eq_typed(st, ast_Copy(f), ast_Copy(g));
        if(l == NULL || !point_lines(st, NULL, x, cross, NULL, 0, n)) {
            steps_cut(st, 0);
            ast_Cleanup(x);
            return;
        }
        steps_rule(l, "x = c");
    }
    if(n > 0 && edges == 2) {
        mid = midpoint(edge[0], edge[1]);
        v = value_at(d, var, mid);
        ast_Cleanup(mid);
        if(approx_double(v, &dv)) {
            top = dv < 0 ? g : f;
            bottom = dv < 0 ? f : g;
            steps_rule(&st->line[st->n - 1], "top - bottom");
            l = steps_expr(st, typed_minus(ast_Copy(top), ast_Copy(bottom)));
            if(l != NULL)
                l->as_is = true;
        }
        ast_Cleanup(v);
    }
    rec_base = st->n;
    ast_Cleanup(x);
}

/* between f and g from a to b, or from where they cross when there's no a and b */
static ans_t *area(pcas_ast_t *f, pcas_ast_t *g, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message) {
    pcas_ast_t *d, *roots[SOLVE_MAX] = { NULL }, *edge[SOLVE_MAX + 2], *total = NULL;
    double lo = 0, hi = 0;
    int n, edges = 0, i;
    ans_t *out = NULL;

    if(a != NULL && (!approx_double(a, &lo) || !approx_double(b, &hi))) {
        *message = "ends: numbers";
        return NULL;
    }
    if(a != NULL && lo >= hi) {
        *message = "a < b";
        return NULL;
    }
    d = minus(ast_Copy(f), ast_Copy(g));
    simplify(d, SIMP_ALL);
    n = roots_between(d, var, a != NULL, lo, hi, roots);
    if(n == SOLVE_ALL) {
        *message = "f = g";
    } else if(n < 0) {
        *message = "f=g: no solution";
    } else {
        if(a != NULL)
            edge[edges++] = a;
        for(i = 0; i < n; i++)
            edge[edges++] = roots[i];
        if(a != NULL)
            edge[edges++] = b;
        if(edges < 2)
            *message = "crossings: under 2";
        else
            total = area_sum(d, var, edge, edges, message);
    }
    if(total != NULL) {
        if(rec != NULL)
            area_note(rec, f, g, d, var, roots, n, edge, edges);
        out = integral_answer("area =", total, message);
    }
    ast_Cleanup(total);
    for(i = 0; i < n; i++)
        ast_Cleanup(roots[i]);
    ast_Cleanup(d);
    return out;
}

/* the roots of d strictly between lo and hi go on edge[*n..], taken over. false and a message when it can't. an identically 0 d adds none */
static bool edges_from(pcas_ast_t *d, Symbol var, double lo, double hi, pcas_ast_t **edge, int *n, const char **message) {
    pcas_ast_t *roots[SOLVE_MAX] = { NULL };
    int found = roots_between(d, var, true, lo, hi, roots), i;

    if(found < 0 && found != SOLVE_ALL) {
        *message = "f=g: no solution";
        return false;
    }
    for(i = 0; i < found; i++)
        edge[(*n)++] = roots[i];
    return true;
}

/* a - b as typed. a negative number b is -(-b) so it draws as 2 - (-1), the plain minus draws 2 - 1- */
static pcas_ast_t *typed_minus(pcas_ast_t *a, pcas_ast_t *b) {
    if(b == NULL || b->type != NODE_NUMBER || mp_rat_compare_zero(b->op.num) >= 0)
        return minus(a, b);
    absolute_val(b);
    return ast_MakeBinary(OP_ADD, a, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), b)));
}

#define RIEMANN_MAX 50
#define RIEMANN_LIST 8 /* up to this many rectangles the page lists the points and the heights */

static bool point_lines(steps_t *st, pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **cand, pcas_ast_t **y, int from, int n);

/* steps page: h = (b - a)/n, h worked out, the points and f at each when there are few, then h times the heights as they're added. side is -1, 0 or 1. false when nothing went on the page */
static bool riemann_note(steps_t *st, pcas_ast_t *f, Symbol var, pcas_ast_t *a, pcas_ast_t *b, pcas_ast_t *count, pcas_ast_t **pts, pcas_ast_t **ys, int n, pcas_ast_t *heights, double side) {
    static const char *const where[] = { "x = a, a + h, a + 2h, ...", "x = a + h/2, a + 3h/2, ...", "x = a + h, a + 2h, ..., b" };
    pcas_ast_t *h = ast_MakeSymbol(SYM_H), *w, *x;
    step_t *l;
    bool ok = true;

    if(st->n > 0) {
        ast_Cleanup(h);
        return false;
    }
    w = ast_MakeBinary(OP_DIV, typed_minus(ast_Copy(b), ast_Copy(a)), ast_Copy(count));
    l = steps_eq_typed(st, ast_Copy(h), ast_Copy(w));
    simplify(w, SIMP_ALL);
    steps_rule(l, "(b - a)/n");
    l = steps_eq(st, h, ast_Copy(w));
    if(n <= RIEMANN_LIST) {
        steps_rule(l, where[(int)side + 1]);
        x = ast_MakeSymbol((Symbol)var);
        ok = point_lines(st, NULL, x, pts, NULL, 0, n);
        if(ok) {
            steps_rule(&st->line[st->n - 1], "y = f(x)");
            ok = point_lines(st, f, x, pts, ys, 0, n);
        }
        ast_Cleanup(x);
        if(ok)
            steps_rule(&st->line[st->n - 1], "h(y1 + y2 + ...)");
    } else {
        steps_rule(l, side < 0 ? "f(a), f(a + h), ..." : side > 0 ? "f(a + h), ..., f(b)" : "f(a + h/2), ...");
    }
    l = ok ? steps_expr(st, ast_MakeBinary(OP_MULT, w, ast_Copy(heights))) : NULL;
    if(l == NULL) {
        if(!ok)
            ast_Cleanup(w); /* steps_expr frees it otherwise */
        steps_cut(st, 0);
        return false;
    }
    l->as_is = true;
    return true;
}

/* n rectanlges under f from a to b, heights from the left end (side -1), the middle (0) or the right end (1) of each. the sum worked out */
static ans_t *riemann(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, pcas_ast_t *count, pcas_ast_t *side, Symbol var, const char **message) {
    pcas_ast_t *width, *sum, *at, *k, *y, *pts[RIEMANN_LIST] = { NULL }, *ys[RIEMANN_LIST] = { NULL };
    double n, s, lo, hi;
    ans_t *out = NULL;
    bool noted;
    int i;

    if(!approx_double(count, &n) || n < 1 || n > RIEMANN_MAX || n != floor(n) || !approx_double(side, &s) || (s != -1 && s != 0 && s != 1)) {
        *message = "args: n 1-50 and side l m r";
        return NULL;
    }
    if(!approx_double(a, &lo) || !approx_double(b, &hi)) {
        *message = "ends: numbers";
        return NULL;
    }
    if(lo >= hi) {
        *message = "a < b";
        return NULL;
    }
    width = ast_MakeBinary(OP_DIV, minus(ast_Copy(b), ast_Copy(a)), ast_Copy(count));
    sum = ast_MakeOperator(OP_ADD);
    for(i = 0; i < (int)n && !pcas_cancelled; i++) {
        /* a + (i + 0, 1/2 or 1) width */
        k = ast_MakeBinary(OP_DIV, ast_MakeInt(2 * i + (int)s + 1), ast_MakeInt(2));
        at = ast_MakeBinary(OP_ADD, ast_Copy(a), ast_MakeBinary(OP_MULT, k, ast_Copy(width)));
        simplify(at, SIMP_ALL);
        y = value_at(f, var, at);
        if(i < RIEMANN_LIST) {
            pts[i] = at; /* the page lists these */
            ys[i] = y;
        } else {
            ast_Cleanup(at);
        }
        ast_ChildAppend(sum, y);
    }
    if(!pcas_cancelled) {
        noted = rec != NULL && riemann_note(rec, f, var, a, b, count, pts, ys, (int)n, sum, s);
        sum = ast_MakeBinary(OP_MULT, sum, width);
        width = NULL;
        simplify(sum, SIMP_ALL);
        if(noted) {
            steps_rule(&rec->line[rec->n - 1], "a + b + ...");
            if(steps_expr(rec, ast_Copy(sum)) == NULL)
                steps_cut(rec, 0);
        }
        out = labelled_ans("sum =", value_ans(sum));
    }
    for(i = 0; i < RIEMANN_LIST; i++)
        ast_Cleanup(pts[i]);
    ast_Cleanup(width);
    ast_Cleanup(sum);
    return out;
}

/* the tangent line at a, what it says at x0 and what f really is there */
static ans_t *linear(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *x0, Symbol var, const char **message) {
    pcas_ast_t *m = slope_at(f, var, a, message), *line, *est, *real;
    ans_t *col = NULL;

    if(m == NULL)
        return NULL;
    line = ast_MakeBinary(OP_ADD, value_at(f, var, a), ast_MakeBinary(OP_MULT, m, minus(ast_MakeSymbol((Symbol)var), ast_Copy(a))));
    est = value_at(line, var, x0);
    real = bottom_zero(f, var, x0) ? NULL : value_at(f, var, x0);
    simplify(line, SIMP_ALL);
    /* tangent steps, then the number put in */
    if(rec != NULL && real != NULL && steps_command(STEPS_TANGENT, f, a, 0, var, rec)) {
        pcas_ast_t *x = ast_MakeSymbol((Symbol)var), *shown;
        step_t *l;

        steps_rule(&rec->line[rec->n - 1], "x = x0");
        if((l = steps_eq(rec, steps_plug_in(line, x, x0), ast_Copy(est))) != NULL)
            l->as_is = true;
        steps_rule(&rec->line[rec->n - 1], "f(x0)");
        shown = ast_Copy(real);
        simplify_canonical_form(shown, CANONICAL_ALL);
        if((l = steps_eq(rec, steps_plug_in(f, x, x0), shown)) != NULL)
            l->as_is = true;
        ast_Cleanup(x);
    }
    if(real == NULL) {
        *message = "f: undefined at x0";
    } else if(!pcas_cancelled) {
        col = ans_col(0);
        ans_add(col, labelled_ans("line =", value_ans(line)));
        ans_add(col, labelled_ans("estimate =", value_ans(est)));
        ans_add(col, labelled_ans("actual =", value_ans(real)));
    }
    ast_Cleanup(line);
    ast_Cleanup(est);
    ast_Cleanup(real);
    return col;
}

/* f' (at a, NULL is at var itself) as the page's first lines. false when it has lines already or a rule doesn't fit */
static bool derivative_lines(steps_t *st, pcas_ast_t *f, pcas_ast_t *at, Symbol var) {
    pcas_ast_t *d = ast_MakeOperator(OP_DERIV);
    bool ok;

    ast_ChildAppend(d, ast_Copy(f));
    ast_ChildAppend(d, ast_MakeSymbol((Symbol)var));
    ast_ChildAppend(d, at != NULL ? ast_Copy(at) : ast_MakeSymbol((Symbol)var));
    ok = st->n == 0 && steps_derivative(d, st);
    ast_Cleanup(d);
    return ok;
}

/* steps page: f'(a) with its rule lines, times dx for dy, then the real change */
static void differential_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *to, Symbol var, pcas_ast_t *typed, pcas_ast_t *dy, pcas_ast_t *change) {
    pcas_ast_t *x = ast_MakeSymbol((Symbol)var);
    step_t *l;

    if(!derivative_lines(st, f, a, var)) {
        ast_Cleanup(x);
        return;
    }
    steps_rule(&st->line[st->n - 1], "dy = f' dx");
    if((l = steps_expr(st, ast_Copy(typed))) != NULL)
        l->as_is = true;
    steps_rule(steps_expr(st, ast_Copy(dy)), "f(a+dx) - f(a)");
    if((l = steps_expr(st, typed_minus(steps_plug_in(f, x, to), steps_plug_in(f, x, a)))) != NULL)
        l->as_is = true;
    steps_expr(st, ast_Copy(change));
    ast_Cleanup(x);
}

static ans_t *differential(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *dx, Symbol var, const char **message) {
    pcas_ast_t *m = slope_at(f, var, a, message), *dy, *to, *change, *typed;
    ans_t *col = NULL;

    if(m == NULL)
        return NULL;
    dy = ast_MakeBinary(OP_MULT, m, ast_Copy(dx));
    typed = ast_Copy(dy);
    to = ast_MakeBinary(OP_ADD, ast_Copy(a), ast_Copy(dx));
    simplify(to, SIMP_ALL);
    if(bottom_zero(f, var, to)) {
        *message = "f: undefined at a+dx";
    } else if(!pcas_cancelled) {
        change = minus(value_at(f, var, to), value_at(f, var, a));
        simplify(dy, SIMP_ALL);
        simplify(change, SIMP_ALL);
        if(rec != NULL)
            differential_note(rec, f, a, to, var, typed, dy, change);
        col = ans_col(0);
        ans_add(col, labelled_ans("dy =", value_ans(dy)));
        ans_add(col, labelled_ans("change in y =", value_ans(change)));
        ast_Cleanup(change);
    }
    ast_Cleanup(typed);
    ast_Cleanup(dy);
    ast_Cleanup(to);
    return col;
}

/* steps page: f(x+h), the *dih*ference, then the limit of that over h and its working */
static void definition_note(steps_t *st, pcas_ast_t *shifted, pcas_ast_t *setup, pcas_ast_t *lim) {
    step_t *l;

    if(st->n > 0 || (l = steps_expr(st, ast_Copy(shifted))) == NULL)
        return;
    steps_rule(l, "- f(x)");
    if((l = steps_expr(st, ast_Copy(setup))) == NULL)
        return;
    steps_rule(l, "/h, h -> 0");
    if(steps_expr(st, ast_Copy(lim)) == NULL || !steps_calc(lim, &scratch) || !steps_append(st, &scratch))
        steps_cut(st, 0);
}

/* f' from the limit of (f(x+h) - f(x))/h, set up above the answer. a is NULL for f'(x), a number for f'(a) */
/* limit(num / h, h, 0), takes num */
static pcas_ast_t *limit_over_h(pcas_ast_t *num, Symbol h) {
    pcas_ast_t *lim = ast_MakeOperator(OP_LIMIT);

    ast_ChildAppend(lim, ast_MakeBinary(OP_DIV, num, ast_MakeSymbol((Symbol)h)));
    ast_ChildAppend(lim, ast_MakeSymbol((Symbol)h));
    ast_ChildAppend(lim, ast_MakeInt(0));
    return lim;
}

static ans_t *definition(pcas_ast_t *f, pcas_ast_t *a, Symbol var, const char **message) {
    static const Symbol spare[] = { SYM_H, SYM_K, SYM_J, SYM_M };
    static const char *const names[2][3] = { { "f(x+h) =", "f(x+h)-f(x) =", "f'(x) =" }, { "f(a+h) =", "f(a+h)-f(a) =", "f'(a) =" } };
    pcas_ast_t *at, *plus, *shifted, *level, *letter, *lim, *setup, *raw;
    const char *const *name = names[a != NULL];
    ans_t *col = NULL;
    Symbol h = 0;
    unsigned i;

    for(i = 0; i < sizeof spare / sizeof spare[0] && h == 0; i++)
        if(spare[i] != var && !has_symbol(f, spare[i]) && (a == NULL || !has_symbol(a, spare[i])))
            h = spare[i];
    if(h == 0) {
        *message = "f: uses h k j m";
        return NULL;
    }
    at = a != NULL ? ast_Copy(a) : ast_MakeSymbol((Symbol)var);
    plus = ast_MakeBinary(OP_ADD, ast_Copy(at), ast_MakeSymbol((Symbol)h));
    shifted = ast_Copy(f);
    level = ast_Copy(f);
    letter = ast_MakeSymbol((Symbol)var);
    if(at == NULL || plus == NULL || shifted == NULL || level == NULL || letter == NULL) {
        ast_Cleanup(at);
        ast_Cleanup(plus);
        ast_Cleanup(shifted);
        ast_Cleanup(level);
        ast_Cleanup(letter);
        *message = "no memory";
        return NULL;
    }
    substitute(shifted, letter, plus);
    substitute(level, letter, at);
    simplify(shifted, SIMP_ALL);
    setup = minus(ast_Copy(shifted), level); /* takes level */
    raw = ast_Copy(setup);
    simplify(setup, SIMP_ALL);
    lim = limit_over_h(ast_Copy(setup), h);
    if(rec != NULL)
        definition_note(rec, shifted, setup, lim);
    simplify(lim, SIMP_ALL);
    if(has_op(lim, OP_LIMIT) && raw != NULL && !pcas_cancelled) { /* spread over h, the limit can't take the terms (4x^4+2x^3+x^2+4) */
        ast_Cleanup(lim);
        lim = limit_over_h(raw, h);
        raw = NULL; /* the limit has it */
        simplify(lim, SIMP_ALL);
    }
    ast_Cleanup(raw);
    if(has_op(lim, OP_LIMIT)) {
        if(!pcas_cancelled)
            *message = "no limit";
    } else if(!pcas_cancelled) {
        col = ans_col(0);
        ans_add(col, labelled_ans(name[0], value_ans(shifted)));
        ans_add(col, labelled_ans(name[1], value_ans(setup)));
        ans_add(col, labelled_ans(name[2], value_ans(lim)));
    }
    ast_Cleanup(shifted);
    ast_Cleanup(at);
    ast_Cleanup(plus);
    ast_Cleanup(letter);
    ast_Cleanup(lim);
    ast_Cleanup(setup);
    return col;
}

#define NEWTON_MAX 10

/* e as a decimal NUMBER, 8 digits like the plain answer. NULL when it isn't a real number */
static pcas_ast_t *rounded(pcas_ast_t *e) {
    pcas_ast_t *r = ast_Copy(e);
    char text[32], *ex;
    double v;
    bool ok;
    mp_rat q;
    mp_int p;
    int k;

    simplify(r, SIMP_ALL); /* the typed form doesn't go straight to a number */
    ok = approx_double(r, &v) && fabs(v) < 1e12;
    ast_Cleanup(r);
    if(!ok)
        return NULL;
    num_text(v, 8, text);
    ex = strchr(text, 'E'); /* 3.2E-5 doesn't read as a number */
    if(ex != NULL)
        *ex = '\0';
    q = num_FromString(text);
    if(ex != NULL && q != NULL) {
        k = atoi(ex + 1);
        p = mp_int_alloc();
        mp_int_expt_value(10, k < 0 ? -k : k, p);
        mp_int_mul(k < 0 ? mp_rat_denom_ref(q) : mp_rat_numer_ref(q), p, k < 0 ? mp_rat_denom_ref(q) : mp_rat_numer_ref(q));
        mp_int_free(p);
        mp_rat_reduce(q);
    }
    return ast_MakeApprox(q);
}

/* steps page: f' first, then per guess x = x1 - f(x1)/f'(x1) as typed and what it came to, as decimels. no page when it doesn't all fit */
static void newton_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *d, pcas_ast_t *x1, int n, Symbol var) {
    pcas_ast_t *x = ast_MakeSymbol((Symbol)var), *at = ast_Copy(x1), *fc = ast_Copy(f), *dc = ast_Copy(d), *typed, *next;
    step_t *l;
    bool ok = derivative_lines(st, f, NULL, var);
    int k;

    simplify_canonical_form(fc, CANONICAL_ALL); /* x^2 - 2 order for the plugged lines */
    simplify_canonical_form(dc, CANONICAL_ALL);
    for(k = 2; ok && k <= n; k++) {
        typed = typed_minus(ast_Copy(at), ast_MakeBinary(OP_DIV, steps_plug_in(fc, x, at), steps_plug_in(dc, x, at)));
        next = rounded(typed);
        l = steps_eq_typed(st, ast_Copy(x), typed);
        if(k == 2)
            steps_rule(l, "x - f/f'");
        ast_Cleanup(at);
        at = next;
        ok = l != NULL && at != NULL && steps_eq(st, ast_Copy(x), ast_Copy(at)) != NULL;
    }
    st->decimal = ok;
    if(!ok)
        steps_cut(st, 0);
    ast_Cleanup(x);
    ast_Cleanup(at);
    ast_Cleanup(fc);
    ast_Cleanup(dc);
}

/* x2 to xn of Newton's method from x1, x - f(x)/f'(x), as decimals cuz the exact ones swell every step */
static ans_t *newton(pcas_ast_t *f, pcas_ast_t *x1, pcas_ast_t *count, Symbol var, const char **message) {
    pcas_ast_t *d = derive(f, var, 1), *letter;
    char text[48];
    double n, x, fx, dx;
    ans_t *col = NULL;
    int k;

    if(d == NULL)
        return NULL;
    if(!approx_double(count, &n) || n < 2 || n > NEWTON_MAX || n != floor(n)) {
        *message = "n: 2-10";
    } else if(!approx_double(x1, &x)) {
        *message = "guess: number";
    } else if((letter = ast_MakeSymbol((Symbol)var)) != NULL) {
        col = ans_col(0);
        for(k = 2; k <= (int)n && col != NULL && *message == NULL && !pcas_cancelled; k++) {
            if(!number_at(f, letter, x, &fx) || !number_at(d, letter, x, &dx))
                *message = "f: not a number";
            else if(fabs(dx) < 1e-12)
                *message = "f'=0: no root";
            else if(fabs(x) > 1e9)
                *message = "diverges";
            else {
                x -= fx / dx;
                text[0] = 'x';
                text[1 + int_text(text + 1, k)] = '\0';
                strcat(text, " = ");
                num_text(x, 8, text + strlen(text));
                ans_add(col, ans_text(text, 0));
            }
        }
        ast_Cleanup(letter);
        if(*message != NULL || pcas_cancelled) {
            ans_free(col);
            col = NULL;
        } else {
            if(rec != NULL)
                newton_note(rec, f, d, x1, (int)n, var);
        }
    }
    ast_Cleanup(d);
    return col;
}

/* the antiderivative of e, worked out, no constant. NULL when it stays an integral */
static pcas_ast_t *antiderivative_of(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *i = integral_of(ast_Copy(e), var, NULL, NULL);

    simplify(i, SIMP_ALL);
    if(pcas_cancelled || has_op(i, OP_INTEGRAL)) {
        ast_Cleanup(i);
        return NULL;
    }
    return i;
}

/* steps page, the end of an initial value: F(a) + C = A with the point put in, then C. g1 is F, level is A - F(a) as it goes into f. f(a) = A goes on whatever line is last */
static void initial_tail(steps_t *st, pcas_ast_t *g1, pcas_ast_t *a, pcas_ast_t *y0, pcas_ast_t *level, Symbol var) {
    pcas_ast_t *x = ast_MakeSymbol((Symbol)var), *c = ast_MakeSymbol(SYM_C), *worked = ast_Copy(level);
    step_t *l, *r;

    steps_rule(&st->line[st->n - 1], "f(a) = A");
    l = steps_eq_typed(st, ast_MakeBinary(OP_ADD, steps_plug_in(g1, x, a), ast_Copy(c)), ast_Copy(y0));
    simplify(worked, SIMP_ALL);
    steps_rule(l, "- F(a)");
    r = steps_eq(st, ast_Copy(c), worked); /* takes worked even when l didn't work out */
    if(l == NULL || r == NULL)
        steps_cut(st, 0);
    ast_Cleanup(c);
    ast_Cleanup(x);
}

/* steps page, order 1: g's integral with its own steps, then the tail. false when there's no page */
static bool initial_note(steps_t *st, pcas_ast_t *g, pcas_ast_t *g1, pcas_ast_t *a, pcas_ast_t *y0, pcas_ast_t *level, Symbol var) {
    pcas_ast_t *node = integral_of(ast_Copy(g), var, NULL, NULL);
    bool ok = st->n == 0 && steps_calc(node, st);

    if(ok)
        initial_tail(st, g1, a, y0, level, var);
    ast_Cleanup(node);
    return ok && st->n > 0;
}

/* steps page, order 2 with f(a) = A, f'(a) = B: f' as an order 1 page (slope is the B - G1(a) of it), then f = the integral of that, folded, and its own tail. g2 is G2, level2 is A - F(a) */
static void initial2_note(steps_t *st, pcas_ast_t *g, pcas_ast_t *g1, pcas_ast_t *g2, pcas_ast_t *a, pcas_ast_t *y0, pcas_ast_t *dy0, pcas_ast_t *slope, pcas_ast_t *level2, Symbol var) {
    pcas_ast_t *f, *x, *d, *fp, *node, *both;
    step_t *l;

    if(!initial_note(st, g, g1, a, dy0, slope, var))
        return;
    steps_rule(&st->line[st->n - 1], "F + C");
    f = ast_MakeSymbol(SYM_F);
    x = ast_MakeSymbol((Symbol)var);
    d = ast_MakeOperator(OP_DERIV);
    ast_ChildAppend(d, ast_Copy(f));
    ast_ChildAppend(d, ast_Copy(x));
    ast_ChildAppend(d, ast_Copy(x));
    fp = ast_MakeBinary(OP_ADD, ast_Copy(g1), ast_Copy(slope));
    simplify(fp, SIMP_ALL);
    node = integral_of(ast_Copy(fp), var, NULL, NULL);
    both = ast_MakeBinary(OP_ADD, ast_Copy(g2), ast_MakeBinary(OP_MULT, ast_Copy(slope), ast_Copy(x))); /* G2 + slope x, the integral of f' */
    simplify(both, SIMP_ALL);
    /* a failed steps_eq frees what it was given, and the || stopps the rest */
    if(steps_eq(st, d, fp) == NULL || (l = steps_eq(st, ast_Copy(f), ast_Copy(node))) == NULL || !integrals_under(st, &node, 1) ||
       steps_eq(st, ast_Copy(f), ast_MakeBinary(OP_ADD, ast_Copy(both), ast_MakeSymbol(SYM_C))) == NULL) {
        steps_cut(st, 0);
    } else {
        steps_rule(l, "f = int f' dx");
        initial_tail(st, both, a, y0, level2, var);
    }
    ast_Cleanup(node);
    ast_Cleanup(both);
    ast_Cleanup(f);
    ast_Cleanup(x);
}

/* a 0 bottom, ln(0), or asin / acos of a number past 1, anywhere in e. what a value at a hole leaves behind */
static bool hole_in(pcas_ast_t *e) {
    pcas_ast_t *k, *b = NULL;

    if(e->type != NODE_OPERATOR)
        return false;
    if(isoptype(e, OP_DIV) || isoptype(e, OP_LOG))
        b = ast_ChildGet(e, 1);
    else if(isoptype(e, OP_POW) && ast_ChildGet(e, 1) != NULL && ast_ChildGet(e, 1)->type == NODE_NUMBER && mp_rat_compare_zero(ast_ChildGet(e, 1)->op.num) < 0)
        b = ast_ChildGet(e, 0);
    if(b != NULL && b->type == NODE_NUMBER && mp_rat_compare_zero(b->op.num) == 0)
        return true;
    if(isoptype(e, OP_SIN_INV) || isoptype(e, OP_COS_INV)) {
        b = ast_ChildGet(e, 0);
        if(b->type == NODE_NUMBER && (mp_rat_compare_value(b->op.num, 1, 1) > 0 || mp_rat_compare_value(b->op.num, -1, 1) < 0))
            return true;
    }
    for(k = ast_ChildGet(e, 0); k != NULL; k = k->next)
        if(hole_in(k))
            return true;
    return false;
}

/* e at a has a hole or an i in it */
static bool bad_value(pcas_ast_t *e, Symbol var, pcas_ast_t *a) {
    pcas_ast_t *v = value_at(e, var, a);
    bool bad = v != NULL && (hole_in(v) || has_imaginary_node(v));

    ast_Cleanup(v);
    return bad;
}

/* steps page for f'' = g with f(a) = A and f(b) = B: F twice, f = G + C x + K, both points put in, C and K solved for. the page is cut when something doesn't fit */
static void initial3_note(steps_t *st, pcas_ast_t *g, pcas_ast_t *g2, pcas_ast_t *a, pcas_ast_t *y0, pcas_ast_t *b, pcas_ast_t *y1, pcas_ast_t *slope, pcas_ast_t *level, Symbol var) {
    pcas_ast_t *x = ast_MakeSymbol((Symbol)var), *f = ast_MakeSymbol(SYM_F), *form, *d, *left, *worked[2];
    step_t *l;
    int i;

    if(st->n > 0) {
        ast_Cleanup(x);
        ast_Cleanup(f);
        return;
    }
    d = ast_MakeOperator(OP_DERIV); /* the second *dih*rivative, the derivative of F' */
    ast_ChildAppend(d, ast_MakeOperator(OP_DERIV));
    ast_ChildAppend(ast_ChildGet(d, 0), ast_Copy(f));
    ast_ChildAppend(ast_ChildGet(d, 0), ast_Copy(x));
    ast_ChildAppend(ast_ChildGet(d, 0), ast_Copy(x));
    ast_ChildAppend(d, ast_Copy(x));
    ast_ChildAppend(d, ast_Copy(x));
    form = ast_Copy(g2);
    simplify_canonical_form(form, CANONICAL_ALL);
    form = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_ADD, form, ast_MakeBinary(OP_MULT, ast_MakeSymbol(SYM_C), ast_Copy(x))), ast_MakeSymbol(SYM_K));
    l = steps_eq(st, d, ast_Copy(g));
    if(l == NULL) {
        steps_cut(st, 0);
        ast_Cleanup(form);
        ast_Cleanup(x);
        ast_Cleanup(f);
        return;
    }
    steps_rule(l, "f' = int f'' dx");
    steps_rule(l, "f = int f' dx");
    l = steps_eq_typed(st, ast_Copy(f), ast_Copy(form));
    for(i = 0; l != NULL && i < 2; i++) {
        if(i == 0)
            steps_rule(l, "f(a) = A, f(b) = B");
        left = steps_plug_in(form, x, i == 0 ? a : b);
        if(i == 0) {
            l = steps_eq_typed(st, left, ast_Copy(y0));
            if(l != NULL)
                l->list = true;
        } else {
            l->eq[1].left = left;
            l->eq[1].right = ast_Copy(y1);
            l->eqs = 2;
        }
    }
    if(l != NULL) {
        steps_rule(l, "C = ..., K = ...");
        worked[0] = ast_Copy(slope);
        worked[1] = ast_Copy(level);
        simplify(worked[0], SIMP_ALL);
        simplify(worked[1], SIMP_ALL);
        l = steps_eq(st, ast_MakeSymbol(SYM_C), worked[0]);
        if(l != NULL) {
            l->list = true;
            l->eq[1].left = ast_MakeSymbol(SYM_K);
            l->eq[1].right = worked[1];
            l->eqs = 2;
        } else {
            ast_Cleanup(worked[1]);
        }
    }
    if(l == NULL)
        steps_cut(st, 0);
    ast_Cleanup(form);
    ast_Cleanup(x);
    ast_Cleanup(f);
}

/* f from f' or f'' (order 1 or 2). c has a, A for f(a) = A, then for order 2 B for f'(a) = B or b, B for f(b) = B */
static ans_t *initial(pcas_ast_t *g, int order, pcas_ast_t **c, int nc, Symbol var, const char **message) {
    pcas_ast_t *g1 = antiderivative_of(g, var), *g2 = NULL, *slope = NULL, *f = NULL, *level;
    ans_t *out = NULL;
    bool bad;

    if(g1 != NULL && order == 2)
        g2 = antiderivative_of(g1, var);
    if(g1 == NULL || (order == 2 && g2 == NULL)) {
        if(!pcas_cancelled)
            *message = "no integral";
        ast_Cleanup(g1);
        return NULL;
    }
    /* ln|x| at 0, 1/sqrt(x) at -4 would put an i in the constant. f' having a hole is fine, 2sqrt(x) is f' = x^(-1/2) from 0 */
    if(order == 1)
        bad = bad_value(g1, var, c[0]);
    else /* f(a) is g2 at a, then f'(a) is g1 at a or f(b) is g2 at b */
        bad = bad_value(g2, var, c[0]) || (nc == 3 ? bad_value(g1, var, c[0]) : bad_value(g2, var, c[2]));
    if(bad) {
        *message = "F: undefined there";
        ast_Cleanup(g1);
        ast_Cleanup(g2);
        return NULL;
    }
    if(order == 1) {
        level = minus(ast_Copy(c[1]), value_at(g1, var, c[0]));
        f = ast_MakeBinary(OP_ADD, g1, level); /* takes both, the note still reads them */
        if(rec != NULL)
            initial_note(rec, g, g1, c[0], c[1], level, var);
    } else {
        if(nc == 3)
            slope = minus(ast_Copy(c[2]), value_at(g1, var, c[0]));
        else if(ast_Compare(c[0], c[2]))
            *message = "points: equal";
        else /* (B - A - (G(b) - G(a))) / (b - a) */
            slope = ast_MakeBinary(OP_DIV, minus(minus(ast_Copy(c[3]), ast_Copy(c[1])), minus(value_at(g2, var, c[2]), value_at(g2, var, c[0]))),
                                   minus(ast_Copy(c[2]), ast_Copy(c[0])));
        if(slope != NULL) {
            level = minus(minus(ast_Copy(c[1]), value_at(g2, var, c[0])), ast_MakeBinary(OP_MULT, ast_Copy(slope), ast_Copy(c[0])));
            if(rec != NULL && nc == 3)
                initial2_note(rec, g, g1, g2, c[0], c[1], c[2], slope, level, var);
            else if(rec != NULL && nc == 4)
                initial3_note(rec, g, g2, c[0], c[1], c[2], c[3], slope, level, var);
            f = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_ADD, g2, ast_MakeBinary(OP_MULT, slope, ast_MakeSymbol((Symbol)var))), level);
            g2 = NULL;
        }
        ast_Cleanup(g1);
        ast_Cleanup(g2);
    }
    if(f != NULL) {
        steps_t *page = rec;

        rec = NULL; /* f has no integral left, integral_answer would start the page over with it */
        out = integral_answer("f =", f, message);
        rec = page;
        if(rec != NULL && rec->n > 0 && out != NULL) {
            steps_rule(&rec->line[rec->n - 1], "F + C");
            if(steps_eq(rec, ast_MakeSymbol(SYM_F), ast_Copy(f)) == NULL)
                steps_cut(rec, 0);
        }
        ast_Cleanup(f);
    }
    return out;
}

/* x = c (f NULL) or f(c) = y lines for cand[from] to cand[n - 1], STEP_EQS_MAX to a line. false when the page is full */
static bool point_lines(steps_t *st, pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **cand, pcas_ast_t **y, int from, int n) {
    pcas_ast_t *left, *right;
    step_t *l = NULL;
    int j, k;

    for(j = from; j < n; j++) {
        left = f != NULL ? steps_plug_in(f, x, cand[j]) : ast_Copy(x);
        right = ast_Copy(f != NULL ? y[j] : cand[j]);
        k = (j - from) % STEP_EQS_MAX;
        if(k == 0) {
            if((l = steps_eq(st, left, right)) == NULL)
                return false;
            l->list = true;
            l->as_is = f != NULL;
        } else {
            l->eq[k].left = left;
            l->eq[k].right = right;
            l->eqs = k + 1;
        }
    }
    return true;
}

/* steps page: f' with its rules, f' = 0 and where, f at those and the ends, then the max and min. cand is the ends first, y their f. a page that doesn't fit is no page */
static void absolute_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *d, Symbol var, pcas_ast_t **cand, pcas_ast_t **y, const double *v, int n, double top, double bottom) {
    pcas_ast_t *x = ast_MakeSymbol((Symbol)var);
    bool level = numbers_same(top, bottom), ok;
    int i, hi = 0, lo = 0;

    if(!derivative_lines(st, f, NULL, var)) {
        ast_Cleanup(x);
        return;
    }
    for(i = n - 1; i >= 0; i--) { /* first point that gets there */
        hi = numbers_same(v[i], top) ? i : hi;
        lo = numbers_same(v[i], bottom) ? i : lo;
    }
    steps_rule(&st->line[st->n - 1], "f' = 0");
    ok = steps_eq(st, ast_Copy(d), ast_MakeInt(0)) != NULL;
    if(ok && n > 2) { /* where it is, the x of each */
        steps_rule(&st->line[st->n - 1], "x = c");
        ok = point_lines(st, NULL, x, cand, y, 2, n);
    }
    if(ok) {
        steps_rule(&st->line[st->n - 1], "y = f(x)");
        ok = point_lines(st, f, x, cand, y, 0, n);
    }
    if(ok) {
        steps_rule(&st->line[st->n - 1], level ? "M = m" : "M = f(c)");
        ok = steps_eq_typed(st, steps_plug_in(f, x, cand[hi]), ast_Copy(y[hi])) != NULL;
    }
    if(ok && !level) {
        steps_rule(&st->line[st->n - 1], "m = f(c)");
        ok = steps_eq_typed(st, steps_plug_in(f, x, cand[lo]), ast_Copy(y[lo])) != NULL;
    }
    if(!ok)
        steps_cut(st, 0);
    ast_Cleanup(x);
}

/* the biggest and smallest f gets on [a, b]: at the ends, where f' is 0 and where f' isn't there (a corner). a line each, every point that gets there */
static ans_t *absolute(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message) {
    pcas_ast_t *d, *x, *cand[2 * SOLVE_MAX + 2], *y[2 * SOLVE_MAX + 2], *roots[SOLVE_MAX] = { NULL };
    double lo, hi, t, v[2 * SOLVE_MAX + 2], top, bottom, at[2];
    const char *name[2] = { "absolute max", "absolute min" };
    int n = 0, made = 0, found, i, k;
    domain_t corners;
    bool ok;
    ans_t *col = NULL;

    if(!approx_double(a, &lo) || !approx_double(b, &hi)) {
        *message = "ends: numbers";
        return NULL;
    }
    if(lo >= hi) {
        *message = "a < b";
        return NULL;
    }
    x = ast_MakeSymbol((Symbol)var);
    ok = x != NULL && defined_across(f, x, a, b);
    ast_Cleanup(x);
    if(!ok) {
        *message = "f: break in [a,b]";
        return NULL;
    }
    d = derive(f, var, 1);
    if(d == NULL)
        return NULL;
    found = roots_between(d, var, true, lo, hi, roots);
    if(found < 0 && found != SOLVE_ALL) {
        *message = "f'=0: no solution";
        ast_Cleanup(d);
        return NULL;
    }
    cand[n++] = ast_Copy(a);
    cand[n++] = ast_Copy(b);
    for(i = 0; i < found; i++)
        cand[n++] = roots[i];
    if(domain(d, var, &corners)) { /* where f' isn't there, |x| at 0 */
        for(i = 0; i < corners.nholes && n < 2 * SOLVE_MAX + 2; i++)
            if(approx_double(corners.holes[i], &t) && between(t, lo, hi))
                cand[n++] = ast_Copy(corners.holes[i]);
    }
    domain_free(&corners);
    for(i = 0, ok = true; i < n && ok; i++) {
        y[i] = value_at(f, var, cand[i]);
        made = i + 1;
        ok = !pcas_cancelled && approx_double(y[i], &v[i]);
    }
    if(!ok) {
        *message = "f: undefined there";
    } else {
        top = bottom = v[0];
        for(i = 1; i < n; i++) {
            top = v[i] > top ? v[i] : top;
            bottom = v[i] < bottom ? v[i] : bottom;
        }
        at[0] = top;
        at[1] = bottom;
        if(rec != NULL)
            absolute_note(rec, f, d, var, cand, y, v, n, top, bottom);
        col = ans_col(0);
        for(k = 0; k < 2; k++)
            for(i = 0; i < n; i++)
                if(numbers_same(v[i], at[k])) {
                    ans_add(col, labelled_ans(name[k], point_ans(cand[i], y[i])));
                    if(numbers_same(top, bottom))
                        break; /* level everywhere, the max and the min are the same lines */
                }
    }
    for(i = 0; i < n; i++)
        ast_Cleanup(cand[i]);
    for(i = 0; i < made; i++)
        ast_Cleanup(y[i]);
    ast_Cleanup(d);
    return col;
}

/* a shell's |x - c| |f - g|. right is x past c, flip is f under g there */
static pcas_ast_t *shell_piece(pcas_ast_t *f, pcas_ast_t *g, pcas_ast_t *c, Symbol var, bool right, bool flip) {
    pcas_ast_t *x = ast_MakeSymbol((Symbol)var);

    return ast_MakeBinary(OP_MULT, right ? minus(x, ast_Copy(c)) : minus(ast_Copy(c), x),
                          flip ? minus(ast_Copy(g), ast_Copy(f)) : minus(ast_Copy(f), ast_Copy(g)));
}

/* R^2 - r^2 for u = f - c and w = g - c. a curve each side of the axis is a disk of the bigger one */
static pcas_ast_t *washer_piece(pcas_ast_t *u, pcas_ast_t *w, double uv, double wv) {
    pcas_ast_t *uu = ast_MakeBinary(OP_POW, ast_Copy(u), ast_MakeInt(2)), *ww = ast_MakeBinary(OP_POW, ast_Copy(w), ast_MakeInt(2));

    if(uv * wv < 0) {
        ast_Cleanup(uv * uv > wv * wv ? ww : uu);
        return uv * uv > wv * wv ? uu : ww;
    }
    return fabs(uv) > fabs(wv) ? minus(uu, ww) : minus(ww, uu);
}

/* the *dih*stance from e to the axis line c, written c - e when e is below it. just e (or -e) for c = 0 */
static pcas_ast_t *from_axis(pcas_ast_t *e, pcas_ast_t *c, bool below) {
    if(is_ast_int(c, 0))
        return below ? ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(e)) : ast_Copy(e);
    return below ? typed_minus(ast_Copy(c), ast_Copy(e)) : typed_minus(ast_Copy(e), ast_Copy(c));
}

/* steps page lead-in for a solid of revolution: radii (washer, disc) or radius and height (shells) with the formula. moves rec_base past them */
static void volume_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *g, pcas_ast_t *c, Symbol var, bool shells, bool right, double uv, double wv) {
    pcas_ast_t *x, *fn[2] = { f, g };
    double val[2] = { uv, wv };
    step_t *l;
    int hi, lo;

    if(st->n > 0)
        return;
    if(shells) {
        x = ast_MakeSymbol((Symbol)var);
        l = steps_expr(st, from_axis(x, c, !right));
        ast_Cleanup(x);
        if(l != NULL) {
            l->as_is = true;
            steps_rule(l, "p = x - c");
            l = steps_expr(st, uv < 0 ? typed_minus(ast_Copy(g), ast_Copy(f)) : typed_minus(ast_Copy(f), ast_Copy(g)));
        }
        if(l != NULL) {
            l->as_is = true;
            steps_rule(l, "h = f - g");
            steps_rule(l, "V = 2 pi int p h dx");
        }
    } else {
        hi = fabs(uv) >= fabs(wv) ? 0 : 1;
        lo = 1 - hi;
        l = steps_expr(st, from_axis(fn[hi], c, val[hi] < 0));
        if(l != NULL)
            l->as_is = true;
        if(l != NULL && uv * wv > 0 && fabs(val[lo]) > 1e-12) {
            steps_rule(l, "R = f - c");
            l = steps_expr(st, from_axis(fn[lo], c, val[lo] < 0));
            if(l != NULL) {
                l->as_is = true;
                steps_rule(l, "r = g - c");
                steps_rule(l, "V = pi int (R^2 - r^2) dx");
            }
        } else if(l != NULL) {
            steps_rule(l, "R = f - c");
            steps_rule(l, "V = pi int R^2 dx");
        }
    }
    rec_base = st->n;
}

/* u and w (f - c, g - c) with opposite signs somewhere. their signs only change at their own roots, so the middle of each gap between the edges says (b stands in for the last edge) */
static bool opposite_gap(pcas_ast_t *u, pcas_ast_t *w, Symbol var, pcas_ast_t **edge, int n, pcas_ast_t *b) {
    pcas_ast_t *mid, *uc, *wc;
    double uv, wv;
    bool found = false;
    int i;

    sort_roots(edge + 1, n - 1);
    edge[n] = b;
    for(i = 0; i < n && !found && !pcas_cancelled; i++) {
        mid = midpoint(edge[i], edge[i + 1]);
        uc = value_at(u, var, mid);
        wc = value_at(w, var, mid);
        found = !approx_double(uc, &uv) || !approx_double(wc, &wv) || uv * wv < -1e-12; /* can't tell is opposite, the safe side */
        ast_Cleanup(mid);
        ast_Cleanup(uc);
        ast_Cleanup(wc);
    }
    return found;
}

/* f and g from a to b turned about axis = c (X or Y). the same letter as var is shells, the other washers. NULL and a message when it can't */
static ans_t *volume(pcas_ast_t *f, pcas_ast_t *g, pcas_ast_t *a, pcas_ast_t *b, pcas_ast_t *c, Symbol var, char axis, const char **message) {
    pcas_ast_t *d[4], *edge[4 * SOLVE_MAX + 2], *mid, *u, *w, *piece, *total = NULL, *setup;
    double lo, hi, cv, from, to, uv, wv, mv;
    bool shells = axis == (char)var, ok = true;
    int kinds = shells ? 1 : 4, n = 1, roots, i;
    ans_t *col = NULL, *out;

    if(!approx_double(a, &lo) || !approx_double(b, &hi) || !approx_double(c, &cv)) {
        *message = "limits axis: numbers";
        return NULL;
    }
    if(lo >= hi) {
        *message = "a < b";
        return NULL;
    }
    if(shells && cv > lo + 1e-9 && cv < hi - 1e-9) {
        *message = "axis: in region";
        return NULL;
    }
    d[0] = minus(ast_Copy(f), ast_Copy(g));
    if(!shells) {
        d[1] = minus(ast_Copy(f), ast_Copy(c));
        d[2] = minus(ast_Copy(g), ast_Copy(c));
        d[3] = ast_MakeBinary(OP_ADD, ast_Copy(d[1]), ast_Copy(d[2])); /* radii equal across the axis, outer one swaps there */
    }
    /* the radii only swap where they have opposite signs, so f - c and g - c keeping theirs skips d[3]'s root hunt (a cubic's, say) */
    kinds = shells ? 1 : 3;
    edge[0] = a;
    for(i = 0; i < kinds && ok; i++) {
        simplify(d[i], SIMP_ALL);
        ok = edges_from(d[i], var, lo, hi, edge, &n, message);
    }
    if(ok && !shells && opposite_gap(d[1], d[2], var, edge, n, b)) {
        simplify(d[3], SIMP_ALL);
        ok = edges_from(d[3], var, lo, hi, edge, &n, message);
    }
    roots = n;
    if(ok) {
        sort_roots(edge + 1, roots - 1);
        edge[n++] = b;
    }
    /* a gap at a time, the sings read off in the middle of it */
    for(i = 0; ok && i + 1 < n && !pcas_cancelled; i++) {
        if(!approx_double(edge[i], &from) || !approx_double(edge[i + 1], &to) || to - from < 1e-12)
            continue;
        mid = midpoint(edge[i], edge[i + 1]);
        u = value_at(d[shells ? 0 : 1], var, mid);
        w = shells ? NULL : value_at(d[2], var, mid);
        if(!approx_double(u, &uv) || (w != NULL && !approx_double(w, &wv)) || !approx_double(mid, &mv)) {
            *message = "order: undecided";
            ok = false;
        } else {
            if(rec != NULL && n == 2)
                volume_note(rec, f, g, c, var, shells, mv > cv, uv, wv);
            piece = shells ? shell_piece(f, g, c, var, mv > cv, uv < 0) : washer_piece(d[1], d[2], uv, wv);
            piece = integral_of(piece, var, edge[i], edge[i + 1]);
            total = total == NULL ? piece : ast_MakeBinary(OP_ADD, total, piece);
        }
        ast_Cleanup(mid);
        ast_Cleanup(u);
        ast_Cleanup(w);
    }
    for(i = 1; i < roots; i++)
        ast_Cleanup(edge[i]);
    for(i = 0; i < (shells ? 1 : 4); i++)
        ast_Cleanup(d[i]);
    if(!ok || total == NULL) {
        ast_Cleanup(total);
        return NULL;
    }
    total = ast_MakeBinary(OP_MULT, shells ? ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeSymbol(SYM_PI)) : ast_MakeSymbol(SYM_PI), total);
    setup = ast_Copy(total);
    out = integral_answer("V =", total, message);
    if(out != NULL) {
        col = ans_col(0);
        ans_add(col, labelled_ans("set up", value_ans(setup)));
        ans_add(col, out);
    }
    ast_Cleanup(setup);
    ast_Cleanup(total);
    return col;
}

/* lim of the sum as the integral it turns into, f(x) dx from a to b, written out and then worked */
static ans_t *toint(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message) {
    pcas_ast_t *setup = integral_of(ast_Copy(f), var, a, b), *e = ast_Copy(setup);
    ans_t *col = NULL, *shown, *value;

    shown = ans_expr(ast_Copy(setup), false);
    value = integral_answer("value =", e, message);
    if(shown != NULL && value != NULL) {
        col = ans_col(0);
        ans_add(col, shown);
        ans_add(col, value);
    } else {
        ans_free(shown);
        ans_free(value);
    }
    ast_Cleanup(setup);
    ast_Cleanup(e);
    return col;
}

/* the integral as the limit of right-endpoint sums: lim n->inf sum k = 1..n of f(a + k(b - a)/n) (b - a)/n */
static ans_t *tosum(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message) {
    pcas_ast_t *width, *at, *body, *x, *i = ast_MakeSymbol(SYM_K), *n = ast_MakeSymbol(SYM_N), *one = ast_MakeInt(1), *step;
    ans_t *row, *sigma, *to, *sub = ans_sub(), *bracket = ans_parens();
    char arrow[2] = { CH_ARROW, '\0' }, inf[2] = { CH_INF, '\0' };
    double lo, hi;

    if(!approx_double(a, &lo) || !approx_double(b, &hi)) {
        *message = "ends: numbers";
        ast_Cleanup(i);
        ast_Cleanup(n);
        ast_Cleanup(one);
        return NULL;
    }
    width = minus(ast_Copy(b), ast_Copy(a));
    simplify(width, SIMP_ALL);
    step = ast_MakeBinary(OP_DIV, ast_Copy(width), ast_Copy(n));
    at = ast_MakeBinary(OP_ADD, ast_Copy(a), ast_MakeBinary(OP_MULT, ast_Copy(i), ast_Copy(step)));
    simplify(at, SIMP_ALL);
    simplify(step, SIMP_ALL);
    x = ast_MakeSymbol((Symbol)var);
    body = ast_Copy(f);
    if(width == NULL || at == NULL || x == NULL || body == NULL || step == NULL || pcas_cancelled) {
        *message = pcas_oom ? "no memory" : "break";
        ast_Cleanup(width);
        ast_Cleanup(at);
        ast_Cleanup(body);
        ast_Cleanup(x);
        ast_Cleanup(i);
        ast_Cleanup(n);
        ast_Cleanup(one);
        ast_Cleanup(step);
        ans_free(sub);
        ans_free(bracket);
        return NULL;
    }
    substitute(body, x, at);
    body = ast_MakeBinary(OP_MULT, body, ast_Copy(step));
    sigma = ans_sum(ast_Copy(body), SYM_K, ast_Copy(one), ast_Copy(n));
    if(sigma == NULL || pcas_cancelled)
        *message = pcas_oom ? "no memory" : "break";
    row = ans_row(0);
    to = ans_row(1);
    if(row == NULL || to == NULL) { /* ans_add drops a child when the parent is NULL */
        ans_free(to);
        ans_free(sub);
        ans_free(bracket);
        ans_free(sigma);
        ans_free(row);
        row = NULL;
        *message = "no memory";
    } else {
        ans_add(to, ans_text("n", 1));
        ans_add(to, ans_text(arrow, 1));
        ans_add(to, ans_text(inf, 1));
        ans_add(sub, ans_text("lim", 0));
        ans_add(sub, to);
        ans_add(row, sub);
        ans_add(bracket, sigma);
        ans_add(row, bracket);
    }
    ast_Cleanup(width);
    ast_Cleanup(at);
    ast_Cleanup(body);
    ast_Cleanup(x);
    ast_Cleanup(i);
    ast_Cleanup(n);
    ast_Cleanup(one);
    ast_Cleanup(step);
    if(*message != NULL) { /* no memory for it */
        ans_free(row);
        return NULL;
    }
    return row;
}

/* f at a + (b - a) i / n as a number, false when it isn't one */
static bool sample_between(pcas_ast_t *f, Symbol var, pcas_ast_t *a, pcas_ast_t *b, int i, int n, double *v) {
    pcas_ast_t *at = ast_MakeBinary(OP_ADD, ast_Copy(a), ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, minus(ast_Copy(b), ast_Copy(a)), ast_MakeInt(i)), ast_MakeInt(n))), *e = value_at(f, var, at);
    bool ok = e != NULL && approx_double(e, v);

    ast_Cleanup(at);
    ast_Cleanup(e);
    return ok;
}

/* abs(u) with a letter in it becomes u or -u when u keeps one sign on [a, b] */
static void drop_abs(pcas_ast_t *e, Symbol var, pcas_ast_t *a, pcas_ast_t *b) {
    pcas_ast_t *c, *u;
    double v = 0, sign = 0;
    int i;
    bool same = true;

    if(e == NULL || e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        drop_abs(c, var, a, b);
    if(!isoptype(e, OP_ABS) || !has_symbol(e, var))
        return;
    u = ast_ChildGet(e, 0);
    for(i = 1; i < 10 && same; i++) { /* inisde, so a sign change right at an end doesn't count */
        same = sample_between(u, var, a, b, i, 10, &v) && (sign == 0 || v * sign >= 0);
        if(fabs(v) > 1e-9)
            sign = v;
    }
    if(!same || sign == 0)
        return;
    u = ast_Copy(u);
    replace_node(e, sign > 0 ? u : ast_MakeBinary(OP_MULT, ast_MakeInt(-1), u));
}

/* p -> c a^2 when it's a perfect square in var, the a from Euclid on p and p'. false and untouched when it isn't */
static bool square_form(pcas_ast_t *p, Symbol var) {
    pcas_ast_t *x, *y, *r, *sq, *q = NULL;
    bool exact = false, ok = false;
    int step, deg = poly_degree(p, var, NULL);

    if(deg < 2 || deg % 2 || deg > 12) /* a square has even degree. Euclid's coefficients blow up past 12, 2.9 s at degree 22 on the PC */
        return false;
    x = ast_Copy(p);
    y = derive(p, var, 1);
    for(step = 0; step < 24 && !pcas_cancelled && y != NULL && !is_ast_int(y, 0); step++) {
        simplify(y, SIMP_ALL);
        r = is_ast_int(y, 0) ? NULL : poly_remainder(x, y, var);
        ast_Cleanup(x);
        x = y;
        y = r;
        if(r != NULL) {
            expand(y, EXP_ALL);
            simplify(y, SIMP_ALL);
        }
    }
    if(y != NULL && is_ast_int(y, 0) && poly_degree(x, var, NULL) > 0) {
        sq = ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeInt(2));
        expand(sq, EXP_ALL);
        simplify(sq, SIMP_ALL);
        q = poly_quotient(p, sq, var, &exact);
        ast_Cleanup(sq);
        if(q != NULL && exact && q->type == NODE_NUMBER && mp_rat_compare_zero(q->op.num) > 0) {
            replace_node(p, ast_MakeBinary(OP_MULT, q, ast_MakeBinary(OP_POW, x, ast_MakeInt(2))));
            ok = true;
            q = x = NULL;
        }
    }
    ast_Cleanup(q);
    ast_Cleanup(x);
    ast_Cleanup(y);
    return ok;
}

/* the length of f from a to b, or with surface the area of it turned about the x axis. the integral set up above the answer */
static ans_t *curve_length(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, bool surface, const char **message) {
    pcas_ast_t *d, *root, *e, *x, *setup;
    double lo, hi, v;
    ans_t *col = NULL, *out;
    bool ok;
    int i;

    if(!approx_double(a, &lo) || !approx_double(b, &hi)) {
        *message = "ends: numbers";
        return NULL;
    }
    if(lo >= hi) {
        *message = "a < b";
        return NULL;
    }
    x = ast_MakeSymbol((Symbol)var);
    ok = x != NULL && defined_across(f, x, a, b);
    ast_Cleanup(x);
    if(!ok) {
        *message = "f: break in [a,b]";
        return NULL;
    }
    for(i = 0; surface && i <= 20; i++) /* the area formula wants f over the axis */
        if(!sample_between(f, var, a, b, i, 20, &v) || v < -1e-9) {
            *message = "f: >= 0";
            return NULL;
        }
    d = derive(f, var, 1);
    if(d == NULL)
        return NULL;
    root = ast_MakeBinary(OP_POW, ast_MakeBinary(OP_ADD, ast_MakeInt(1), ast_MakeBinary(OP_POW, ast_Copy(d), ast_MakeInt(2))), ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(2)));
    setup = integral_of(surface ? ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeSymbol(SYM_PI)), ast_MakeBinary(OP_MULT, ast_Copy(f), ast_Copy(root))) : ast_Copy(root), var, a, b);
    ast_Cleanup(root);
    /* 1 + f'^2 over one bottom with the top factored, so a perfect square comes out of the root as abs(u) */
    root = ast_MakeBinary(OP_ADD, ast_MakeInt(1), ast_MakeBinary(OP_POW, d, ast_MakeInt(2)));
    expand(root, EXP_ALL);
    simplify(root, SIMP_ALL);
    comdenom(root, true);
    if(root != NULL) /* oom */
        square_form(isoptype(root, OP_DIV) ? ast_ChildGet(root, 0) : root, var);
    root = ast_MakeBinary(OP_POW, root, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(2)));
    simplify(root, SIMP_ALL);
    drop_abs(root, var, a, b);
    e = surface ? ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeSymbol(SYM_PI)), ast_MakeBinary(OP_MULT, ast_Copy(f), root)) : root;
    e = integral_of(e, var, a, b);
    if(rec != NULL && rec->n == 0 && steps_command(STEPS_DERIV, f, NULL, 0, var, rec)) {
        steps_rule(&rec->line[rec->n - 1], surface ? "S = int 2 pi f sqrt(1 + f'^2) dx" : "L = int sqrt(1 + f'^2) dx");
        rec_base = rec->n;
    }
    out = integral_answer(surface ? "S =" : "L =", e, message);
    if(out != NULL) {
        col = ans_col(0);
        ans_add(col, labelled_ans("set up", value_ans(setup)));
        ans_add(col, out);
    }
    ast_Cleanup(setup);
    ast_Cleanup(e);
    return col;
}

/* steps page: f' with its rules, f'(c) = (f(b) - f(a))/(b - a) with the ends put in, then the slope, then that equation's own steps. d is f' */
static void mvt_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *d, pcas_ast_t *a, pcas_ast_t *b, Symbol var) {
    pcas_ast_t *typed, *slope;

    if(!derivative_lines(st, f, NULL, var))
        return;
    typed = ast_MakeBinary(OP_DIV, typed_minus(value_at(f, var, b), value_at(f, var, a)), typed_minus(ast_Copy(b), ast_Copy(a)));
    slope = ast_Copy(typed);
    simplify(slope, SIMP_ALL);
    steps_rule(&st->line[st->n - 1], "f'(c) = (f(b) - f(a))/(b - a)");
    steps_eq_typed(st, ast_Copy(d), typed);
    steps_eq(st, ast_Copy(d), ast_Copy(slope));
    if(steps_solve(d, slope, var, METHOD_OPTIMAL, &scratch))
        steps_append(st, &scratch);
    ast_Cleanup(slope);
}

/* the c in (a, b) where f'(c) is the slope from a to b. Rolle's theorem when the two ends of f are level */
static ans_t *mean_value(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message) {
    pcas_ast_t *d, *eq, *roots[SOLVE_MAX] = { NULL };
    double lo = 0, hi = 0;
    int n, i;
    ans_t *out = NULL;

    if(!approx_double(a, &lo) || !approx_double(b, &hi)) {
        *message = "ends: numbers";
        return NULL;
    }
    if(lo >= hi) {
        *message = "a < b";
        return NULL;
    }
    d = derive(f, var, 1);
    if(d == NULL)
        return NULL;
    if(rec != NULL)
        mvt_note(rec, f, d, a, b, var);
    /* f'(c) - (f(b) - f(a)) / (b - a), both the ends worked out first */
    eq = minus(d, ast_MakeBinary(OP_DIV, minus(value_at(f, var, b), value_at(f, var, a)), minus(ast_Copy(b), ast_Copy(a))));
    simplify(eq, SIMP_ALL);
    n = roots_between(eq, var, true, lo, hi, roots);
    ast_Cleanup(eq);
    if(n == SOLVE_ALL)
        *message = "f': constant";
    else if(n < 0) {
        *message = "f'=slope: no solution";
        if(rec != NULL)
            steps_cut(rec, 0); /* the page would end on a root that isn't one (1/x over -1, 1 says x = +-i) */
    } else if(n == 0)
        *message = "no c: f not smooth";
    else
        out = solutions_ans('c', roots, n);
    for(i = 0; i < n; i++)
        ast_Cleanup(roots[i]);
    return out;
}

/* steps page: the limit from the left with its own working under it, the value it came to, the same from the right, then f(a), the verdict on the last line */
static void continuity_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *a, Symbol var, pcas_ast_t *left, pcas_ast_t *right, pcas_ast_t *at, const char *verdict) {
    pcas_ast_t *side[2] = { left, right }, *node;
    step_t *l = NULL;
    int i;

    if(st->n > 0)
        return;
    for(i = 0; i < 2; i++) {
        node = ast_MakeOperator(OP_LIMIT);
        ast_ChildAppend(node, ast_Copy(f));
        ast_ChildAppend(node, ast_MakeSymbol((Symbol)var));
        ast_ChildAppend(node, ast_Copy(a));
        ast_ChildAppend(node, ast_MakeInt(i == 0 ? -1 : 1));
        l = steps_expr(st, ast_Copy(node));
        if(l != NULL) {
            steps_in(st);
            if(steps_calc(node, &scratch))
                steps_append(st, &scratch);
            steps_out(st);
            l = steps_expr(st, ast_Copy(side[i]));
        }
        ast_Cleanup(node);
        if(l == NULL) { /* page full, half a page has no verdict */
            steps_cut(st, 0);
            return;
        }
    }
    if(at != NULL && (l = steps_expr(st, ast_Copy(at))) == NULL)
        steps_cut(st, 0);
    else
        steps_rule(l, verdict);
}

/* both sides of the limit against the value, and which of the four things it is */
static ans_t *continuity(pcas_ast_t *f, pcas_ast_t *a, Symbol var, const char **message) {
    /* no f(a) when a bottom is 0 there, simplify says 0/0 is 1 */
    pcas_ast_t *left = limit_at(f, var, a, -1), *right = limit_at(f, var, a, 1), *at = bottom_zero(f, var, a) ? NULL : value_at(f, var, a);
    double l = 0, r = 0, v = 0;
    bool left_ok, right_ok, at_ok;
    const char *verdict;
    ans_t *col = NULL;

    if(pcas_cancelled) {
        /* nothing to say, the caller reads pcas_cancelled */
    } else if(has_op(left, OP_LIMIT) || has_op(right, OP_LIMIT)) {
        *message = "no limit";
    } else {
        left_ok = approx_double(left, &l);
        right_ok = approx_double(right, &r);
        at_ok = at != NULL && approx_double(at, &v);
        if(left_ok && right_ok && numbers_same(l, r))
            verdict = at_ok && numbers_same(v, l) ? "continuous" : "discontinuity: removable";
        else if(left_ok && right_ok)
            verdict = "discontinuity: jump";
        else
            verdict = "discontinuity: infinite";
        if(rec != NULL)
            continuity_note(rec, f, a, var, left, right, at_ok ? at : NULL, verdict);
        col = limits_ans(left, right, at_ok ? at : NULL, verdict);
    }
    ast_Cleanup(left);
    ast_Cleanup(right);
    ast_Cleanup(at);
    return col;
}

/* cmds row for cmd, -1 if it isn't one of these */
static int command_index(const char *cmd) {
    int c;

    for(c = 0; cmd != NULL && c < P_COUNT; c++)
        if(strcmp(cmd, cmds[c].name) == 0)
            return c;
    return -1;
}

/* f(a) = A cut in place into a and A. false (and untouched) when it isn't one */
static bool value_cut(char *s, char **a, char **val) {
    char *p;
    int depth = 0;
    bool apply = strncmp(s, "apply(F,", 8) == 0; /* what the editor writes for f(a) */

    if(!apply && (s[0] != 'F' || s[1] != '('))
        return false;
    for(p = s + (apply ? 5 : 1); *p != '\0'; p++) {
        if(*p == '(')
            depth++;
        else if(*p == ')' && --depth == 0)
            break;
    }
    if(*p != ')' || p[1] != '=')
        return false;
    *a = s + (apply ? 8 : 2);
    *p = '\0';
    *val = p + 2;
    return true;
}

/* initial(g, (a, A)) is (g, 1, a, A) and initial(g, (a, A), (b, B)) is (g, 2, a, A, b, B). new count, n when it isn't that form */
static int initial_points(char **piece, int n) {
    int k = 0, m, i;

    while(k < 2 && 1 + k < n && piece[1 + k][0] == '(')
        k++;
    if(k == 0)
        return n;
    m = args_tuples(piece, n, ARGS_MAX + 1);
    if(m != n + k) /* a point that isn't two numbers */
        return n;
    for(i = m; i > 1; i--)
        piece[i] = piece[i - 1];
    piece[1] = (char *)(k == 1 ? "1" : "2");
    return m + 1;
}

/* initial(g, f(a) = A) is (g, 1, a, A) and initial(g, f(a) = A, f(b) = B) is (g, 2, a, A, b, B), the letter on the end stays. new count */
static int initial_forms(char **piece, int n) {
    char *at[2], *val[2], *out[ARGS_MAX + 1];
    int k = 0, m = 0, i;

    while(k < 2 && 1 + k < n && value_cut(piece[1 + k], &at[k], &val[k]))
        k++;
    if(k == 0)
        return initial_points(piece, n);
    out[m++] = piece[0];
    out[m++] = (char *)(k == 1 ? "1" : "2");
    for(i = 0; i < k; i++) {
        out[m++] = at[i];
        out[m++] = val[i];
    }
    for(i = 1 + k; i < n; i++)
        out[m++] = piece[i];
    memcpy(piece, out, (size_t)m * sizeof out[0]);
    return m;
}

/* left, middle or right typed out (any case, the e and i come through as the constants) as -1, 0, 1. NULL if it isn't one */
static const char *side_word(const char *s) {
    static const char *const words[] = { "left", "middle", "right" }, *const values[] = { "-1", "0", "1" };
    int i;
    size_t k;

    for(i = 0; i < 3; i++) {
        for(k = 0; words[i][k] != '\0' && (s[k] | 0x20) == words[i][k]; k++)
            ;
        if(words[i][k] == '\0' && s[k] == '\0')
            return values[i];
    }
    return NULL;
}

bool applied_run(const char *cmd, char *src) {
    pcas_ast_t *a[ARGS_MAX] = { NULL };
    pcas_error_t err = E_SUCCESS;
    char *piece[ARGS_MAX + 1];
    const char *message = NULL, *side;
    ans_t *out = NULL;
    clock_t start;
    Symbol var = SYM_X;
    char shown = 'x', axis = 'X';
    int c, n, parsed, i;
    bool has_var;

    c = command_index(cmd);
    if(c < 0)
        return false;

    n = args_split(src, piece, ARGS_MAX);
    if(c == P_DEFINITION && n == 1) {
        piece[1] = (char *)"X"; /* f' of x */
        n = 2;
    }
    if(n > 0 && c == P_INITIAL)
        n = initial_forms(piece, n);
    if(n > 0)
        n = args_forms(piece, n, ARGS_MAX + 1, -1, c != P_VOLUME && c != P_INITIAL, &message);
    if(n < 0) {
        put(NULL, message, 0);
        return true;
    }
    if(c == P_RIEMANN && n >= 5 && (side = side_word(piece[4])) != NULL)
        piece[4] = (char *)side;
    if(c == P_RIEMANN && (n == 4 || (n == 5 && args_var(piece[4], &var, NULL)))) {
        /* no side is the middle */
        piece[n] = piece[4];
        piece[4] = (char *)"0";
        n++;
    }
    if(n < cmds[c].least || n > cmds[c].most) {
        put(NULL, cmds[c].usage, 0);
        return true;
    }
    /* a letter on the end is the variable, when there's room for one. area has two forms, f g x and f g a b x */
    has_var = c == P_AREA ? n == 3 || n == 5 : c == P_INITIAL ? args_var(piece[n - 1], &var, &shown) : c == P_DEFINITION ? true : n == cmds[c].most;
    parsed = has_var ? n - 1 : n;
    if(has_var && !args_var(piece[n - 1], &var, &shown))
        message = cmds[c].usage;
    if(c == P_VOLUME && message == NULL) {
        /* axis typed y=3 or x=0, cut at the = */
        axis = piece[4][0];
        if((axis != 'X' && axis != 'Y') || piece[4][1] != '=' || (var != SYM_X && var != SYM_Y))
            message = cmds[c].usage;
        else
            piece[4] += 2;
    }
    for(i = 0; i < parsed && message == NULL; i++)
        if((a[i] = args_parse(piece[i], &err)) == NULL)
            message = error_text[err];
    if(message != NULL) {
        put(NULL, message, 0);
        for(i = 0; i < ARGS_MAX; i++)
            ast_Cleanup(a[i]);
        return true;
    }

    start = clock();
    /* the ends and the point, not f and g: the full simplify splits (x^2-1)/(x-1) into a sum whose limits don't come out */
    for(i = c == P_AREA || c == P_VOLUME ? 2 : 1; i < parsed; i++)
        simplify(a[i], SIMP_ALL);
    if(has_var && !has_symbol(a[0], var) && !((c == P_AREA || c == P_VOLUME) && has_symbol(a[1], var)))        message = "f: no such letter";
    else if(c == P_AVERAGE)
        out = average(a[0], a[1], a[2], var, &message);
    else if(c == P_AREA)
        out = area(a[0], a[1], parsed > 3 ? a[2] : NULL, parsed > 3 ? a[3] : NULL, var, &message);
    else if(c == P_VOLUME)
        out = volume(a[0], a[1], a[2], a[3], a[4], var, axis, &message);
    else if(c == P_ABSOLUTE)
        out = absolute(a[0], a[1], a[2], var, &message);
    else if(c == P_RIEMANN)
        out = riemann(a[0], a[1], a[2], a[3], a[4], var, &message);
    else if(c == P_LINEAR)
        out = linear(a[0], a[1], a[2], var, &message);
    else if(c == P_NEWTON)
        out = newton(a[0], a[1], a[2], var, &message);
    else if(c == P_DEFINITION)
        out = definition(a[0], parsed > 1 ? a[1] : NULL, var, &message);
    else if(c == P_DIFFERENTIAL)
        out = differential(a[0], a[1], a[2], var, &message);
    else if(c == P_TOINT)
        out = toint(a[0], a[1], a[2], var, &message);
    else if(c == P_TOSUM)
        out = tosum(a[0], a[1], a[2], var, &message);
    else if(c == P_ARCLENGTH || c == P_SURFACE)
        out = curve_length(a[0], a[1], a[2], var, c == P_SURFACE, &message);
    else if(c == P_INITIAL) {
        double order;

        /* f' takes a, A. f'' takes a, A, B or a, A, b, B */
        if(!approx_double(a[1], &order) || !((order == 1 && parsed == 4) || (order == 2 && (parsed == 5 || parsed == 6))))
            message = cmds[c].usage;
        else
            out = initial(a[0], (int)order, a + 2, parsed - 2, var, &message);
    } else if(c == P_MVT)
        out = mean_value(a[0], a[1], a[2], var, &message);
    else
        out = continuity(a[0], a[1], var, &message);

    if(pcas_cancelled && out == NULL)
        message = pcas_oom ? "no memory" : "break";
    put(out, message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
    for(i = 0; i < ARGS_MAX; i++)
        ast_Cleanup(a[i]);
    return true;
}

bool applied_has(const char *cmd) {
    return command_index(cmd) >= 0;
}

const char *applied_work(const char *cmd, char *src) {
    const char *why = "no steps";

    rec = work_prepare();
    rec_base = 0;
    rec_flat = false;
    rec_message = NULL;
    if(applied_run(cmd, src) && rec->n > 1) {
        steps_shown(rec);
        why = work_open_prepared();
    } else if(rec_message != NULL) {
        why = rec_message;
    }
    if(why != NULL)
        steps_free(rec);
    rec = NULL;
    return why;
}
