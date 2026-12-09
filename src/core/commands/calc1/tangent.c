#if !defined(FLX_NO_TANGENT) || !defined(FLX_NO_NORMAL)

#include "core/commands/calc1/calc1_cmds.h"
#include "core/commands/calc1.h"

#include "core/core.h"
#include "core/values.h"
#include "core/args.h"
#include "core/commands/ineq.h"
#include "core/work.h"
#include "engine/cas/steps.h"

#include <math.h>
#include <string.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"

/* y = f'(a)x + b, or the line across it (slope -1 / f'(a), x = a where f' is 0) when normal */
static ans_t *tangent(pcas_ast_t *f, pcas_ast_t *a, Symbol var, bool normal, const char **message) {
    pcas_ast_t *m = slope_at(f, var, a, message), *fa, *line;
    ans_t *out = NULL;
    double v;

    if(m == NULL)
        return NULL;
    fa = value_at(f, var, a);
    if(normal && approx_double(m, &v) && v == 0) { /* flat there, the normal is straight up */
        out = labelled_ans("x =", value_ans(a));
        ast_Cleanup(m);
        ast_Cleanup(fa);
        return out;
    }
    if(normal)
        m = ast_MakeBinary(OP_DIV, ast_MakeInt(-1), m);
    /* fa - m a + m x */
    line = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_ADD, fa, ast_MakeBinary(OP_MULT, ast_MakeInt(-1),
                          ast_MakeBinary(OP_MULT, ast_Copy(m), ast_Copy(a)))),
                          ast_MakeBinary(OP_MULT, m, ast_MakeSymbol((Symbol)var)));
    simplify(line, SIMP_ALL);
    if(!pcas_cancelled)
        out = labelled_ans("y =", value_ans(line));
    ast_Cleanup(line);
    return out;
}

#ifndef FLX_NO_TANGENT
static ans_t *tangent_calc(calc1_job_t *j) {
    return tangent(j->a[0], j->a[1], j->var, false, j->message);
}

const calc1_cmd_t calc1_tangent_cmd = { "tangent", "tangent(f, x=a)", 2, 3, 2, STEPS_TANGENT, tangent_calc, NULL, NULL, NULL };
#endif

#ifndef FLX_NO_NORMAL
static ans_t *normal_calc(calc1_job_t *j) {
    return tangent(j->a[0], j->a[1], j->var, true, j->message);
}

const calc1_cmd_t calc1_normal_cmd = { "normal", "normal(f, x=a)", 2, 3, 2, STEPS_NORMAL, normal_calc, NULL, NULL, NULL };
#endif

#endif
