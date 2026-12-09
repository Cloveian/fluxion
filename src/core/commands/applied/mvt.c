#ifndef FLX_NO_MVT

#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/values.h"
#include "core/commands/calc1.h"
#include "core/commands/geom.h"

/* mvt( and its steps */

/* steps page: f' with its rules, f'(c) = (f(b) - f(a))/(b - a) with the ends put in, then the slope, then that equation's own steps. d is f' */
static void mvt_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *d, pcas_ast_t *a, pcas_ast_t *b, Symbol var) {
    pcas_ast_t *typed, *slope;

    if(!applied_derivative_lines(st, f, NULL, var))
        return;
    typed = ast_MakeBinary(OP_DIV, applied_typed_minus(value_at(f, var, b), value_at(f, var, a)), applied_typed_minus(ast_Copy(b), ast_Copy(a)));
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
static ans_t *applied_mean_value(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message) {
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
    if(applied_rec != NULL)
        mvt_note(applied_rec, f, d, a, b, var);
    /* f'(c) - (f(b) - f(a)) / (b - a), both the ends worked out first */
    eq = minus(d, ast_MakeBinary(OP_DIV, minus(value_at(f, var, b), value_at(f, var, a)), minus(ast_Copy(b), ast_Copy(a))));
    simplify(eq, SIMP_ALL);
    n = applied_roots_between(eq, var, true, lo, hi, roots);
    ast_Cleanup(eq);
    if(n == SOLVE_ALL)
        *message = "f': constant";
    else if(n < 0) {
        *message = "f'=slope: no solution";
        if(applied_rec != NULL)
            steps_cut(applied_rec, 0); /* the page would end on a root that isn't one (1/x over -1, 1 says x = +-i) */
    } else if(n == 0)
        *message = "no c: f not smooth";
    else
        out = solutions_ans('c', roots, n);
    for(i = 0; i < n; i++)
        ast_Cleanup(roots[i]);
    return out;
}

static ans_t *mvt_calc(applied_job_t *j) {
    return applied_mean_value(j->a[0], j->a[1], j->a[2], j->var, j->message);
}

const applied_cmd_t applied_mvt_cmd = { "mvt", "mvt(f, a<=x<=b)", 3, 4, LETTER_FULL, false, true, NULL, NULL, NULL, mvt_calc };

#endif
