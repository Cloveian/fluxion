#ifndef FLX_NO_INVERSE

#include "core/commands/polyfn/polyfn_cmds.h"
#include "core/commands/polyfn.h"
#include "core/commands/geom.h"
#include "core/form.h"
#include "core/work.h"

#include "core/core.h"
#include "core/values.h"
#include "core/args.h"
#include "core/settings.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"

/* the letter that stands for y in an inverse: y, or another one when f or the varaible has it. not n, that's the trig n. SYM_Z + 1 when there is none */
static Symbol free_letter(pcas_ast_t *f, Symbol var) {
    Symbol tmp = SYM_Y;

    if(var == SYM_Y || has_symbol(f, SYM_Y))
        for(tmp = SYM_A; tmp <= SYM_Z; tmp++)
            if(tmp != var && tmp != SYM_N && !has_symbol(f, tmp))
                break;
    return tmp;
}

/* solve y = f(x) for x, then call y x again. y is just the usual letter, if f
   already has one some other letter stands in */
static ans_t *inverse_of(pcas_ast_t *f, Symbol var, const char **message) {
    pcas_ast_t *roots[SOLVE_MAX] = { NULL }, *e, *t, *x;
    Symbol tmp = free_letter(f, var);
    ans_t *out = NULL;
    int n, i;

    if(tmp > SYM_Z) {
        *message = "no free letter";
        return NULL;
    }

    e = ast_Copy(f);
    if(setting_angle == ANGLE_DEGREES)
        e = degrees_in(e);
    e = ast_MakeBinary(OP_ADD, e, ast_MakeBinary(OP_MULT, ast_MakeInt(-1),
                                                 ast_MakeSymbol((Symbol)tmp)));
    n = solve_ex(e, var, roots, false);
    ast_Cleanup(e);

    if(pcas_cancelled) {
        for(i = 0; i < n; i++)
            ast_Cleanup(roots[i]);
        return NULL;
    }
    /* SOLVE_ALL too, f didn't have x in it so there's nothing to undo */
    if(n <= 0) {
        *message = "no inverse";
        return NULL;
    }

    t = ast_MakeSymbol((Symbol)tmp);
    x = ast_MakeSymbol((Symbol)var);
    for(i = 0; i < n; i++) {
        substitute(roots[i], t, x);
        simplify(roots[i], SIMP_ALL);
        if(setting_angle == ANGLE_DEGREES)
            degrees_out(roots[i]);
    }
    ast_Cleanup(t);
    ast_Cleanup(x);

    if(!pcas_cancelled)
        out = values_ans(roots, n); /* no x = in front, they're functions of x and x = sqrt(x) would be nonsense */
    for(i = 0; i < n; i++)
        ast_Cleanup(roots[i]);
    return out;
}

/* y = f(x), x and y swapped, then x = f(y) solved for y by the equation's own steps. false when those can't (a shape steps_solve doesn't take) */
static bool inverse_lines(steps_t *st, pcas_ast_t *f, Symbol var) {
    steps_t *scratch = work_scratch();
    Symbol tmp = free_letter(f, var);
    pcas_ast_t *x = ast_MakeSymbol((Symbol)var), *y = tmp <= SYM_Z ? ast_MakeSymbol((Symbol)tmp) : NULL, *swapped = ast_Copy(f);
    bool ok = x != NULL && y != NULL && swapped != NULL;

    if(ok) {
        substitute(swapped, x, y);
        steps_eq(st, ast_Copy(y), ast_Copy(f));
        steps_rule(&st->line[st->n - 1], "swap x and y");
        steps_eq(st, ast_Copy(x), ast_Copy(swapped));
        ok = steps_solve(x, swapped, tmp, METHOD_OPTIMAL, scratch) && steps_append(st, scratch) && !pcas_cancelled;
    }
    ast_Cleanup(x);
    ast_Cleanup(y);
    ast_Cleanup(swapped);
    return ok;
}

static ans_t *inverse_calc(polyfn_job_t *j) {
    return inverse_of(j->a[0], j->var, j->message);
}

static bool inverse_steps(steps_t *st, polyfn_job_t *j) {
    return inverse_lines(st, j->a[0], j->var);
}

const polyfn_cmd_t polyfn_inverse_cmd = { "inverse", "inverse(f [,x])", 1, 2, 1, inverse_calc, inverse_steps, NULL };

#endif
