#ifndef FLX_NO_AREA

#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/commands/calc1.h"
#include "core/commands/geom.h"

#include <math.h>

/* area( and its steps */

/* a bound as a number, inf and -inf too */
static bool area_bound(pcas_ast_t *e, double *v) {
    int s = inf_sign(e);

    if(s != 0) {
        *v = s * HUGE_VAL;
        return true;
    }
    return approx_double(e, v);
}

/* where to test the sign in a gap, one past the finite end when the other one is inf */
static pcas_ast_t *gap_point(pcas_ast_t *p, pcas_ast_t *q) {
    int sp = inf_sign(p), sq = inf_sign(q);

    if(sp == 0 && sq == 0)
        return applied_midpoint(p, q);
    if(sp != 0 && sq != 0)
        return ast_MakeInt(0);
    return ast_MakeBinary(OP_ADD, ast_Copy(sp != 0 ? q : p), ast_MakeInt(sp != 0 ? sp : sq));
}

/* integral of |d| a gap at a time, the sign from d in the gap's middle. NULL and a message when that isn't a number */
static pcas_ast_t *area_sum(pcas_ast_t *d, Symbol var, pcas_ast_t **edge, int edges, const char **message) {
    pcas_ast_t *mid, *piece, *total = NULL;
    double v;
    int i;

    for(i = 0; i + 1 < edges && !pcas_cancelled; i++) {
        mid = gap_point(edge[i], edge[i + 1]);
        piece = value_at(d, var, mid);
        ast_Cleanup(mid);
        if(!approx_double(piece, &v)) {
            *message = "order: undecided";
            ast_Cleanup(piece);
            ast_Cleanup(total);
            return NULL;
        }
        ast_Cleanup(piece);
        piece = applied_integral_of(v < 0 ? minus(ast_MakeInt(0), ast_Copy(d)) : ast_Copy(d), var, edge[i], edge[i + 1]);
        total = total == NULL ? piece : ast_MakeBinary(OP_ADD, total, piece);
    }
    return total;
}

/* steps page lead-in, f = g where they cross then top - bottom for one piece, sets rec_base */
static void area_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *g, pcas_ast_t *d, Symbol var, pcas_ast_t **cross, int n, pcas_ast_t **edge, int edges) {
    pcas_ast_t *x = ast_MakeSymbol((Symbol)var), *mid, *v, *top, *bottom;
    step_t *l;
    double dv;

    if(st->n > 0)
        return;
    if(n > 0) {
        l = steps_eq_typed(st, ast_Copy(f), ast_Copy(g));
        if(l == NULL || !applied_point_lines(st, NULL, x, cross, NULL, 0, n)) {
            steps_cut(st, 0);
            ast_Cleanup(x);
            return;
        }
        steps_rule(l, "x = c");
    }
    if(n > 0 && edges == 2) {
        mid = applied_midpoint(edge[0], edge[1]);
        v = value_at(d, var, mid);
        ast_Cleanup(mid);
        if(approx_double(v, &dv)) {
            top = dv < 0 ? g : f;
            bottom = dv < 0 ? f : g;
            steps_rule(&st->line[st->n - 1], "top - bottom");
            l = steps_expr(st, applied_typed_minus(ast_Copy(top), ast_Copy(bottom)));
            if(l != NULL)
                l->as_is = true;
        }
        ast_Cleanup(v);
    }
    applied_rec_base = st->n;
    ast_Cleanup(x);
}

/* between f and g from a to b, or from where they cross when there's no a and b */
static ans_t *applied_area(pcas_ast_t *f, pcas_ast_t *g, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message) {
    pcas_ast_t *d, *roots[SOLVE_MAX] = { NULL }, *edge[SOLVE_MAX + 2], *total = NULL;
    double lo = 0, hi = 0;
    int n, edges = 0, i;
    ans_t *out = NULL;

    if(a != NULL && (!area_bound(a, &lo) || !area_bound(b, &hi))) {
        *message = "ends: numbers";
        return NULL;
    }
    if(a != NULL && lo >= hi) {
        *message = "a < b";
        return NULL;
    }
    d = minus(ast_Copy(f), ast_Copy(g));
    simplify(d, SIMP_ALL);
    n = applied_roots_between(d, var, a != NULL, lo, hi, roots);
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
        if(applied_rec != NULL)
            area_note(applied_rec, f, g, d, var, roots, n, edge, edges);
        out = applied_integral_answer("area =", total, message);
    }
    ast_Cleanup(total);
    for(i = 0; i < n; i++)
        ast_Cleanup(roots[i]);
    ast_Cleanup(d);
    return out;
}

static ans_t *area_calc(applied_job_t *j) {
    return applied_area(j->a[0], j->a[1], j->parsed > 3 ? j->a[2] : NULL, j->parsed > 3 ? j->a[3] : NULL, j->var, j->message);
}

const applied_cmd_t applied_area_cmd = { "area", "area(f, g [,a<=x<=b])", 2, 5, LETTER_AREA, true, true, NULL, NULL, NULL, area_calc };

#endif
