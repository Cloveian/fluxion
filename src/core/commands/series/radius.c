#ifndef FLX_NO_RADIUS

#include "core/commands/series/shared.h"

#include "core/core.h"
#include "core/values.h"
#include "core/numval.h"
#include "core/args.h"
#include "core/commands/calc1.h"
#include "core/work.h"

#include <math.h>
#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/parser.h"
#include "engine/cas/cas.h"
#include "engine/cas/derivative.h"

/* 1 for a series that adds up, 0 for one that doesn't, -1 when no test here settles it */
static int ends_converge(pcas_ast_t *g, pcas_ast_t *k, pcas_ast_t *first) {
    const char *message = NULL;
    pcas_ast_t *v = series_infinite_sum(g, k, first, &message, NULL);
    int verdict;

    if(v == NULL)
        verdict = message != NULL && strncmp(message, "converges", 9) == 0 ? 1 : -1;
    else
        verdict = inf_sign(v) != 0 || (v->type == NODE_SYMBOL && v->op.symbol == SYM_DNE) ? 0 : 1;
    ast_Cleanup(v);
    return verdict;
}

/* limit of abs(f) at inf, f's own limit first (abs of a fraction splits and the limit gives up) */
static pcas_ast_t *abs_limit_inf(pcas_ast_t *f, pcas_ast_t *k) {
    pcas_ast_t *l = series_limit_inf(f, k), *v;

    if(l != NULL && !has_operator(l, OP_LIMIT) && inf_sign(l) == 0) {
        v = ast_MakeUnary(OP_ABS, l);
        simplify(v, SIMP_ALL);
        return v;
    }
    ast_Cleanup(l);
    v = ast_MakeUnary(OP_ABS, ast_Copy(f));
    l = series_limit_inf(v, k);
    ast_Cleanup(v);
    return l;
}

/* steps page for radius inf (centre NULL) and 0: the ratio's limit, then r < 1 for every x, or only at the centre. series_head_k, series_head_lo and series_head_hi are set */
static void radius_edge_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *k, pcas_ast_t *first, pcas_ast_t *lim, pcas_ast_t *centre) {
    pcas_ast_t *inf;
    step_t *l;

    if(st == NULL)
        return;
    inf = ast_MakeSymbol(SYM_INF);
    series_head_k = k->op.symbol;
    series_head_lo = first;
    series_head_hi = inf;
    l = series_note_key(st, series_note_term(st, f, "lim |a(k+1)/a(k)|"), NULL, SYM_R, ast_Copy(lim));
    if(centre == NULL) {
        series_note_key(st, l, "r < 1 for every x", SYM_R, ast_MakeSymbol(SYM_INF));
    } else {
        l = series_note_key(st, l, "r < 1 only at the centre", SYM_C, ast_Copy(centre));
        series_note_key(st, l, NULL, SYM_R, ast_MakeInt(0));
    }
    ast_Cleanup(inf);
}

/* a ratio that grows like k (k! x^k, (k+1) x): radius 0, the centre where abs(ratio / k) has gone to 0 */
static ans_t *radius_zero(pcas_ast_t *r, pcas_ast_t *k, pcas_ast_t *x, const char **message, steps_t *st, pcas_ast_t *f, pcas_ast_t *first) {
    pcas_ast_t *v = ast_MakeBinary(OP_DIV, ast_Copy(r), ast_Copy(k)), *l, *roots[SOLVE_MAX] = { NULL };
    ans_t *col = NULL;
    int n, i;

    l = abs_limit_inf(v, k);
    ast_Cleanup(v);
    n = l != NULL && !has_operator(l, OP_LIMIT) && has_symbol(l, x->op.symbol) ? solve_ex(l, x->op.symbol, roots, false) : 0;
    ast_Cleanup(l);
    if(n == 1) {
        pcas_ast_t *grows = ast_MakeSymbol(SYM_INF);

        radius_edge_note(st, f, k, first, grows, roots[0]);
        ast_Cleanup(grows);
        col = ans_col(0);
        ans_add(col, ans_text("radius = 0, it adds up only at the centre", 0));
        ans_add(col, labelled_ans("centre", value_ans(roots[0])));
    } else {
        *message = "ratio limit: none";
    }
    for(i = 0; i < SOLVE_MAX; i++)
        ast_Cleanup(roots[i]);
    return col;
}

/* steps page: the sum with the ratio's limit, r < 1 and r = 1 solved for x, the centre and radius, then each end with what it does. the verdicts are -1 undecided, 0 *dih*verges, 1 converges */
static void radius_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *k, pcas_ast_t *first, pcas_ast_t *lim, pcas_ast_t *x, pcas_ast_t **roots, pcas_ast_t *centre, pcas_ast_t *width, const int *verdict) {
    static char interval[64];
    static const char *const ends[2][3] = { { "left end: undecided", "left end: diverges", "left end: converges" }, { "right end: undecided", "right end: diverges", "right end: converges" } };
    pcas_ast_t *inf = ast_MakeSymbol(SYM_INF), *sym = ast_MakeSymbol(x->op.symbol);
    step_t *l;
    double lo, hi;
    int i;

    series_head_k = k->op.symbol;
    series_head_lo = first;
    series_head_hi = inf;
    l = series_note_key(st, series_note_term(st, f, "lim |a(k+1)/a(k)|"), NULL, SYM_R, ast_Copy(lim));
    l = series_note_eq(st, l, "r < 1", ast_Copy(lim), ast_MakeInt(1), '<');
    l = series_note_eq(st, l, "r = 1", ast_Copy(sym), ast_Copy(roots[0]), 0);
    if(l != NULL) { /* x = -1, x = 1 on one line */
        l->list = true;
        l->eq[1].left = ast_Copy(sym);
        l->eq[1].right = ast_Copy(roots[1]);
        l->eqs = 2;
    }
    l = series_note_key(st, l, "(x - C)^k, R", SYM_C, ast_Copy(centre));
    l = series_note_key(st, l, NULL, SYM_R, ast_Copy(width));
    for(i = 0; i < 2 && l != NULL; i++) {
        steps_rule(l, ends[i][verdict[i] + 1]);
        l = steps_eq(st, ast_Copy(sym), ast_Copy(roots[i]));
        if(l != NULL && i == 1 && approx_double(roots[0], &lo) && approx_double(roots[1], &hi) && verdict[0] >= 0 && verdict[1] >= 0) {
            strcpy(interval, verdict[0] ? "interval [" : "interval (");
            num_text(lo, 6, interval + 10);
            strcat(interval, ", ");
            num_text(hi, 6, interval + strlen(interval));
            strcat(interval, verdict[1] ? "]" : ")");
            steps_rule(l, interval);
        }
    }
    ast_Cleanup(inf);
    ast_Cleanup(sym);
}

/* ends smallest first, letters ok when they differ by a number (a - 1, a + 1), false when they cant be told apart */
static bool ends_ordered(pcas_ast_t **roots) {
    pcas_ast_t *d, *t;
    double v;
    bool ok;

    if(approx_double(roots[0], &v) && approx_double(roots[1], &v)) {
        sort_roots(roots, 2);
        return true;
    }
    d = ast_MakeBinary(OP_ADD, ast_Copy(roots[1]), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(roots[0])));
    if(d != NULL)
        simplify(d, SIMP_ALL);
    ok = d != NULL && approx_double(d, &v) && v != 0;
    if(ok && v < 0) {
        t = roots[0];
        roots[0] = roots[1];
        roots[1] = t;
    }
    ast_Cleanup(d);
    return ok;
}

/* radius(f, k, x, from): the ratio test for sum of f, k from `from` (1 if left out), the radius and centre of the x it adds up for and what happens at the two ends. st gets the lines when it isn't NULL */
static ans_t *radius_ans(pcas_ast_t *f, pcas_ast_t *k, pcas_ast_t *x, pcas_ast_t *first, const char **message, steps_t *st) {
    pcas_ast_t *r = series_step_ratio(f, k), *l, *eq, *roots[SOLVE_MAX] = { NULL }, *g, *half, *centre = NULL, *width = NULL, *lim;
    ans_t *col = NULL, *row;
    int n, i, verdict[2] = { -1, -1 };

    if(r == NULL)
        return NULL;
    l = abs_limit_inf(r, k);
    if(l == NULL || has_operator(l, OP_LIMIT) || inf_sign(l) != 0) {
        ast_Cleanup(l);
        col = radius_zero(r, k, x, message, st, f, first);
        ast_Cleanup(r);
        return col;
    }
    ast_Cleanup(r);
    if(!has_symbol(l, x->op.symbol)) { /* 0 settles it for every x, anything else is no x at all */
        if(is_ast_int(l, 0)) {
            radius_edge_note(st, f, k, first, l, NULL);
            col = ans_col(0);
            ans_add(col, ans_text("radius = inf, it adds up for every x", 0));
        } else {
            *message = "ratio: no x";
        }
        ast_Cleanup(l);
        return col;
    }
    lim = ast_Copy(l);
    eq = ast_MakeBinary(OP_ADD, l, ast_MakeInt(-1)); /* limit of the ratio = 1 */
    n = solve_ex(eq, x->op.symbol, roots, false);
    ast_Cleanup(eq);
    if(n != 2 || !ends_ordered(roots)) {
        for(i = 0; i < SOLVE_MAX; i++)
            ast_Cleanup(roots[i]);
        ast_Cleanup(lim);
        *message = n == 2 ? "ends: numbers" : "ratio test: no ends"; /* ends with letters that cant be told apart */
        return NULL;
    }
    half = ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(2));
    centre = ast_MakeBinary(OP_MULT, ast_Copy(half), ast_MakeBinary(OP_ADD, ast_Copy(roots[0]), ast_Copy(roots[1])));
    width = ast_MakeBinary(OP_MULT, half, ast_MakeBinary(OP_ADD, ast_Copy(roots[1]), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(roots[0]))));
    simplify(centre, SIMP_ALL);
    simplify(width, SIMP_ALL);
    for(i = 0; i < 2; i++) { /* the ends, f with the x put in */
        g = value_at(f, x->op.symbol, roots[i]);
        verdict[i] = g != NULL ? ends_converge(g, k, first) : -1;
        ast_Cleanup(g);
    }
    if(st != NULL)
        radius_note(st, f, k, first, lim, x, roots, centre, width, verdict);
    col = ans_col(0);
    ans_add(col, labelled_ans("radius", value_ans(width)));
    ans_add(col, labelled_ans("centre", value_ans(centre)));
    for(i = 0; i < 2; i++) {
        row = ans_row(0);
        ans_add(row, ans_text(i == 0 ? "left end " : "right end ", 0));
        ans_add(row, value_ans(roots[i]));
        ans_add(row, ans_text(verdict[i] < 0 ? " undecided" : verdict[i] ? " converges" : " diverges", 0));
        ans_add(col, row);
    }
    if(verdict[0] >= 0 && verdict[1] >= 0) {
        row = ans_row(0);
        ans_add(row, ans_text("interval ", 0));
        ans_add(row, ans_text(verdict[0] ? "[" : "(", 0));
        ans_add(row, value_ans(roots[0]));
        ans_add(row, ans_text(", ", 0));
        ans_add(row, value_ans(roots[1]));
        ans_add(row, ans_text(verdict[1] ? "]" : ")", 0));
        ans_add(col, row);
    }
    ast_Cleanup(centre);
    ast_Cleanup(width);
    ast_Cleanup(lim);
    for(i = 0; i < SOLVE_MAX; i++)
        ast_Cleanup(roots[i]);
    return col;
}

/* the pieces of radius( f, k, x, from ) into a, how many, a message when they're wrong. n is 3 or 4 and the second and third are leters */
static const char *radius_args(char *src, pcas_ast_t *a[4], int *n) {
    pcas_error_t err = E_SUCCESS;

    *n = args_read(src, a, 4, &err);
    if(*n < 3 || a[1]->type != NODE_SYMBOL || a[2]->type != NODE_SYMBOL || a[1]->op.symbol == a[2]->op.symbol
       || a[1]->op.symbol < SYM_A || a[1]->op.symbol > SYM_Z || a[2]->op.symbol < SYM_A || a[2]->op.symbol > SYM_Z)
        return *n < 0 ? error_text[err] : "radius(f, k, x [,from])";
    return NULL;
}

const char *series_radius_work(char *src) {
    pcas_ast_t *a[4] = { NULL }, *first;
    const char *message = NULL, *why;
    steps_t *st;
    int n, i;

    why = radius_args(src, a, &n);
    if(why == NULL) {
        why = "no steps";
        st = work_prepare();
        first = n == 4 ? a[3] : ast_MakeInt(1);
        ans_free(radius_ans(a[0], a[1], a[2], first, &message, st)); /* only for the lines it writes */
        if(n != 4)
            ast_Cleanup(first);
        if(st->n > 0 && !pcas_cancelled) {
            steps_shown(st);
            why = work_open_prepared();
        } else if(message != NULL) {
            why = message;
        }
        if(why != NULL)
            steps_free(st);
    }
    for(i = 0; i < n; i++)
        ast_Cleanup(a[i]);
    return why;
}

void series_radius_run(char *src) {
    pcas_ast_t *a[4] = { NULL }, *first;
    const char *message;
    ans_t *out = NULL;
    clock_t start;
    int n, i;

    message = radius_args(src, a, &n);
    start = clock();
    if(message == NULL) {
        first = n == 4 ? a[3] : ast_MakeInt(1);
        out = radius_ans(a[0], a[1], a[2], first, &message, NULL);
        if(n != 4)
            ast_Cleanup(first);
        if(pcas_cancelled) { /* an end that ran out of memory would say undecided */
            ans_free(out);
            out = NULL;
            message = pcas_oom ? "no memory" : "break";
        }
    }
    push_ans(out, message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
    for(i = 0; i < n; i++)
        ast_Cleanup(a[i]);
}

#endif
