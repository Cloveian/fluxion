#ifndef FLX_NO_CONTINUOUS

#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/commands/calc1.h"

/* continuous( and its steps */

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
static ans_t *applied_continuity(pcas_ast_t *f, pcas_ast_t *a, Symbol var, const char **message) {
    /* no f(a) when a bottom is 0 there, simplify says 0/0 is 1 */
    pcas_ast_t *left = limit_at(f, var, a, -1), *right = limit_at(f, var, a, 1), *at = bottom_zero(f, var, a) ? NULL : value_at(f, var, a);
    double l = 0, r = 0, v = 0;
    bool left_ok, right_ok, at_ok;
    const char *verdict;
    ans_t *col = NULL;

    if(pcas_cancelled) {
        /* nothing to say, the caller reads pcas_cancelled */
    } else if(applied_has_op(left, OP_LIMIT) || applied_has_op(right, OP_LIMIT)) {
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
        if(applied_rec != NULL)
            continuity_note(applied_rec, f, a, var, left, right, at_ok ? at : NULL, verdict);
        col = limits_ans(left, right, at_ok ? at : NULL, verdict);
    }
    ast_Cleanup(left);
    ast_Cleanup(right);
    ast_Cleanup(at);
    return col;
}

static ans_t *continuous_calc(applied_job_t *j) {
    return applied_continuity(j->a[0], j->a[1], j->var, j->message);
}

const applied_cmd_t applied_continuous_cmd = { "continuous", "continuous(f, x=a)", 2, 3, LETTER_FULL, false, true, NULL, NULL, NULL, continuous_calc };

#endif
