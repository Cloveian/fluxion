#ifndef FLX_NO_TOINT

#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

/* toint( */

/* lim of the sum as the integral it turns into, f(x) dx from a to b, written out and then worked */
static ans_t *applied_toint(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message) {
    pcas_ast_t *setup = applied_integral_of(ast_Copy(f), var, a, b), *e = ast_Copy(setup);
    ans_t *col = NULL, *shown, *value;

    shown = ans_expr(ast_Copy(setup), false);
    value = applied_integral_answer("value =", e, message);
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

static ans_t *toint_calc(applied_job_t *j) {
    return applied_toint(j->a[0], j->a[1], j->a[2], j->var, j->message);
}

const applied_cmd_t applied_toint_cmd = { "toint", "toint(f, a<=x<=b)", 3, 4, LETTER_FULL, false, true, NULL, NULL, NULL, toint_calc };

#endif
