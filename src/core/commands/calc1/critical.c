#ifndef FLX_NO_CRITICAL

#include "core/commands/calc1/calc1_cmds.h"
#include "core/commands/calc1.h"

#include "core/core.h"
#include "core/values.h"
#include "engine/cas/cas.h"
#include "engine/cas/steps.h"

static ans_t *critical_calc(calc1_job_t *j) {
    pcas_ast_t *roots[SOLVE_MAX] = { NULL }, *d = derive(j->a[0], j->var, 1);
    ans_t *out = NULL;
    int k = d != NULL ? calc1_zeros_of(d, j->var, roots, j->message) : 0, i;

    if(k >= 0 && d != NULL && !pcas_cancelled)
        k = calc1_add_holes(j->a[0], d, j->var, roots, k);
    if(k > 0)
        out = solutions_ans(j->shown, roots, k);
    else if(k == 0 && *j->message == NULL && d != NULL)
        *j->message = "no critical points";
    ast_Cleanup(d);
    for(i = 0; i < k; i++)
        ast_Cleanup(roots[i]);
    return out;
}

const calc1_cmd_t calc1_critical_cmd = { "critical", "critical(f [,x])", 1, 2, 1, STEPS_CRITICAL, critical_calc, NULL, NULL, NULL };

#endif
