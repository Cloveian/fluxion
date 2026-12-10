#if !defined(FLX_NO_EXTREMA) || !defined(FLX_NO_INFLECT)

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

/* the sign of f a thousanth to one side of r (side is -1 or 1), 0 if it's 0, 2 if it isn't a number (a root with an n in it) */
static int sign_beside(pcas_ast_t *f, Symbol var, pcas_ast_t *r, int side) {
    pcas_ast_t *p = beside(r, side);
    pcas_ast_t *e = value_at(f, var, p);
    double v;
    int s = 2;

    if(approx_double(e, &v))
        s = v > 0 ? 1 : v < 0 ? -1 : 0;
    ast_Cleanup(e);
    ast_Cleanup(p);
    return s;
}

ans_t *calc1_turning_points(pcas_ast_t *f, Symbol var, bool inflection, const char **message) {
    pcas_ast_t *roots[SOLVE_MAX] = { NULL }, *d = derive(f, var, inflection ? 2 : 1), *y;
    ans_t *col = NULL;
    int n, i, before, after, lines = 0, unsure = 0;

    if(d == NULL)
        return NULL;
    n = calc1_zeros_of(d, var, roots, message);
    if(n >= 0 && !pcas_cancelled)
        n = calc1_add_holes(f, d, var, roots, n); /* |x| turns at 0 where f' isn't 0 */
    if(n > 0) {
        col = ans_col(0);
        for(i = 0; i < n && !pcas_cancelled; i++) {
            before = sign_beside(d, var, roots[i], -1);
            after = sign_beside(d, var, roots[i], 1);
            if(before == 2 || after == 2) {
                unsure++;
                continue;
            }
            if(before == 0 || after == 0 || before == after)
                continue;
            y = value_at(f, var, roots[i]);
            ans_add(col, labelled_ans(inflection ? "inflection" : before > 0 ? "max" : "min", point_ans(roots[i], y)));
            ast_Cleanup(y);
            lines++;
        }
        if(lines == 0) {
            ans_free(col);
            col = NULL;
            *message = unsure > 0 ? "turns: undecided" : inflection ? "no inflection points" : "no max or min";
        }
    } else if(n == 0) {
        *message = inflection ? "no inflection points" : "no max or min";
    }
    for(i = 0; i < n; i++)
        ast_Cleanup(roots[i]);
    ast_Cleanup(d);
    return col;
}

#ifndef FLX_NO_EXTREMA
static ans_t *extrema_calc(calc1_job_t *j) {
    return calc1_turning_points(j->a[0], j->var, false, j->message);
}

const calc1_cmd_t calc1_extrema_cmd = { "extrema", "extrema(f [,x])", 1, 2, 1, STEPS_EXTREMA, extrema_calc, NULL, NULL, NULL };
#endif

#endif
