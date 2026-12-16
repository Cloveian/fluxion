#ifndef FLX_NO_LINEAR

#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/values.h"
#include "core/commands/calc1.h"
#include "core/commands/geom.h"

/* linear( */

/* the tangent line at a, what it says at x0 and what f really is there */
static ans_t *applied_linear(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *x0, Symbol var, const char **message) {
    pcas_ast_t *m = slope_at(f, var, a, message), *line, *est, *real;
    ans_t *col = NULL;

    if(m == NULL)
        return NULL;
    line = ast_MakeBinary(OP_ADD, value_at(f, var, a), ast_MakeBinary(OP_MULT, m, minus(ast_MakeSymbol((Symbol)var), ast_Copy(a))));
    est = value_at(line, var, x0);
    real = bottom_zero(f, var, x0) ? NULL : value_at(f, var, x0);
    simplify(line, SIMP_ALL);
    /* tangent steps, then the number put in */
    if(applied_rec != NULL && real != NULL && steps_command(STEPS_TANGENT, f, a, 0, var, applied_rec)) {
        pcas_ast_t *x = ast_MakeSymbol((Symbol)var), *shown;
        step_t *l;

        steps_rule(&applied_rec->line[applied_rec->n - 1], "x = x0");
        if((l = steps_eq(applied_rec, steps_plug_in(line, x, x0), ast_Copy(est))) != NULL)
            l->as_is = true;
        steps_rule(&applied_rec->line[applied_rec->n - 1], "f(x0)");
        shown = ast_Copy(real);
        simplify_canonical_form(shown, CANONICAL_ALL);
        if((l = steps_eq(applied_rec, steps_plug_in(f, x, x0), shown)) != NULL)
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

static ans_t *linear_calc(applied_job_t *j) {
    return applied_linear(j->a[0], j->a[1], j->a[2], j->var, j->message);
}

const applied_cmd_t applied_linear_cmd = { "linear", "linear(f, x=a, x0)", 3, 4, LETTER_FULL, false, true, NULL, NULL, NULL, linear_calc };

#endif
