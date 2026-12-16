#ifndef FLX_NO_ABSOLUTE

#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/values.h"
#include "core/commands/calc1.h"

/* absolute( and its steps */

/* steps page: f' with its rules, f' = 0 and where, f at those and the ends, then the max and min. cand is the ends first, y their f. a page that doesn't fit is no page */
static void absolute_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *d, Symbol var, pcas_ast_t **cand, pcas_ast_t **y, const double *v, int n, double top, double bottom) {
    pcas_ast_t *x = ast_MakeSymbol((Symbol)var);
    bool level = numbers_same(top, bottom), ok;
    int i, hi = 0, lo = 0;

    if(!applied_derivative_lines(st, f, NULL, var)) {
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
        ok = applied_point_lines(st, NULL, x, cand, y, 2, n);
    }
    if(ok) {
        steps_rule(&st->line[st->n - 1], "y = f(x)");
        ok = applied_point_lines(st, f, x, cand, y, 0, n);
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
static ans_t *applied_absolute(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message) {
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
    if(has_other_letter(f, (Symbol)var)) { /* max and min get compared as numbers */
        *message = "f: numbers besides x";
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
    found = applied_roots_between(d, var, true, lo, hi, roots);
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
            if(approx_double(corners.holes[i], &t) && applied_between(t, lo, hi))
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
        if(applied_rec != NULL)
            absolute_note(applied_rec, f, d, var, cand, y, v, n, top, bottom);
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

static ans_t *absolute_calc(applied_job_t *j) {
    return applied_absolute(j->a[0], j->a[1], j->a[2], j->var, j->message);
}

const applied_cmd_t applied_absolute_cmd = { "absolute", "absolute(f, a<=x<=b)", 3, 4, LETTER_FULL, false, true, NULL, NULL, NULL, absolute_calc };

#endif
