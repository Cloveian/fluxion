#ifndef FLX_NO_SUBST

#include "core/commands/calc1/calc1_cmds.h"
#include "core/commands/calc1.h"

#include "core/values.h"
#include "engine/cas/steps.h"

static ans_t *subst_calc(calc1_job_t *j) {
    pcas_ast_t *d = value_at(j->a[0], j->var, j->a[1]);
    ans_t *out = d != NULL ? value_ans(d) : NULL;

    ast_Cleanup(d);
    return out;
}

const calc1_cmd_t calc1_subst_cmd = { "subst", "subst(f, x=a)", 2, 3, 2, STEPS_SUBST, subst_calc, NULL, NULL, NULL };

#endif
