#ifndef FLX_NO_DELTA

#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/values.h"
#include "core/commands/calc1.h"
#include "core/commands/geom.h"

/* delta( (differential) and its steps */

/* steps page: f'(a) with its rule lines, times dx for dy, then the real change */
static void differential_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *to, Symbol var, pcas_ast_t *typed, pcas_ast_t *dy, pcas_ast_t *change) {
    pcas_ast_t *x = ast_MakeSymbol((Symbol)var);
    step_t *l;

    if(!applied_derivative_lines(st, f, a, var)) {
        ast_Cleanup(x);
        return;
    }
    steps_rule(&st->line[st->n - 1], "dy = f' dx");
    if((l = steps_expr(st, ast_Copy(typed))) != NULL)
        l->as_is = true;
    steps_rule(steps_expr(st, ast_Copy(dy)), "f(a+dx) - f(a)");
    if((l = steps_expr(st, applied_typed_minus(steps_plug_in(f, x, to), steps_plug_in(f, x, a)))) != NULL)
        l->as_is = true;
    steps_expr(st, ast_Copy(change));
    ast_Cleanup(x);
}

static ans_t *applied_differential(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *dx, Symbol var, const char **message) {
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
        if(has_other_letter(change, var)) { /*(a+h)^2-a^2 is 2ah+h^2*/
            expand(change, EXP_ALL);
            simplify(change, SIMP_ALL);
        }
        if(applied_rec != NULL)
            differential_note(applied_rec, f, a, to, var, typed, dy, change);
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

static ans_t *delta_calc(applied_job_t *j) {
    return applied_differential(j->a[0], j->a[1], j->a[2], j->var, j->message);
}

/* "differential" is a letter too long for the editor's function node */
const applied_cmd_t applied_delta_cmd = { "delta", "delta(f, x=a, dx)", 3, 4, LETTER_FULL, false, true, NULL, NULL, NULL, delta_calc };

#endif
