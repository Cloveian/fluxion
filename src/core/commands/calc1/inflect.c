#ifndef FLX_NO_INFLECT

#include "core/commands/calc1/calc1_cmds.h"

#include "engine/cas/steps.h"

static ans_t *inflect_calc(calc1_job_t *j) {
    return calc1_turning_points(j->a[0], j->var, true, j->message);
}

const calc1_cmd_t calc1_inflect_cmd = { "inflect", "inflect(f [,x])", 1, 2, 1, STEPS_INFLECT, inflect_calc, NULL, NULL, NULL };

#endif
