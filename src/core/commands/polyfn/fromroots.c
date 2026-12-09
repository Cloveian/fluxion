#ifndef FLX_NO_FROMROOTS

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

/* var - r. no subtract node, it's a plus the negative */
static pcas_ast_t *factor_of(Symbol var, pcas_ast_t *r) {
    return ast_MakeBinary(OP_ADD, ast_MakeSymbol((Symbol)var),
                          ast_MakeBinary(OP_MULT, ast_MakeInt(-1), r));
}

/* (x - r1)(x - r2)... as typed, a trailing letter is the variable */
static pcas_ast_t *roots_product(pcas_ast_t **a, int n) {
    Symbol var = SYM_X;
    pcas_ast_t *e;
    int i;

    /* a letter at the end is the variable, unless it's the only thing there */
    if(n > 1 && polyfn_is_var(a[n - 1]))
        var = a[--n]->op.symbol;

    e = factor_of(var, ast_Copy(a[0]));
    for(i = 1; i < n; i++)
        e = ast_MakeBinary(OP_MULT, e, factor_of(var, ast_Copy(a[i])));
    return e;
}

static ans_t *from_roots(pcas_ast_t **a, int n) {
    pcas_ast_t *e = roots_product(a, n);
    ans_t *out;

    polyfn_multiply_out(e);
    /* not value_ans, that puts it over one denominator and (2x^2-7x+3)/2 isn't
       what expand( would say. rationalize is the only canon bit the app flips */
    simplify_canonical_form(e, form_rationalize() ? CANONICAL_ALL : CANONICAL_ALL & ~CANONICAL_RATIONALIZE);
    out = pcas_cancelled ? NULL : ans_expr(ast_Copy(e), false);
    ast_Cleanup(e);
    return out;
}

/* roots_product, then the expand( steps of it up to the polynomial */
static bool fromroots_lines(steps_t *st, pcas_ast_t **a, int n) {
    steps_t *scratch = work_scratch();
    pcas_ast_t *e = roots_product(a, n);
    bool ok = steps_expr(st, ast_Copy(e)) != NULL && steps_expand(e, scratch) && steps_append(st, scratch) && !pcas_cancelled;

    ast_Cleanup(e);
    return ok;
}

static ans_t *fromroots_calc(polyfn_job_t *j) {
    return from_roots(j->a, j->n);
}

static bool fromroots_steps(steps_t *st, polyfn_job_t *j) {
    return fromroots_lines(st, j->a, j->n);
}

const polyfn_cmd_t polyfn_fromroots_cmd = { "fromroots", "fromroots(r1, r2, ... [,x])", 1, ARGS_MAX, -1, fromroots_calc, fromroots_steps, NULL };

#endif
