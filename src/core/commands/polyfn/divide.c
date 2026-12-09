#ifndef FLX_NO_DIVIDE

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

/* divide(p, q [,x]): the quotient and what's left, p = quotient q + remainder */
static ans_t *divide_of(pcas_ast_t *p, pcas_ast_t *q, Symbol var, const char **message) {
    pcas_ast_t *top = ast_Copy(p), *bottom = ast_Copy(q), *quo, *rem;
    ans_t *col = NULL;
    bool exact;

    simplify(top, SIMP_ALL);
    simplify(bottom, SIMP_ALL);
    quo = poly_quotient(top, bottom, var, &exact);
    rem = quo != NULL ? poly_remainder(top, bottom, var) : NULL;
    if(quo == NULL || rem == NULL) {
        *message = "p q: polynomials in x";
    } else {
        simplify(quo, SIMP_ALL);
        simplify(rem, SIMP_ALL);
        simplify_canonical_form(quo, CANONICAL_ALL);
        simplify_canonical_form(rem, CANONICAL_ALL);
        col = ans_col(0);
        ans_add(col, labelled_ans("quotient", ans_expr(ast_Copy(quo), false)));
        ans_add(col, labelled_ans("remainder", ans_expr(ast_Copy(rem), false)));
    }
    ast_Cleanup(top);
    ast_Cleanup(bottom);
    ast_Cleanup(quo);
    ast_Cleanup(rem);
    return col;
}

/* x^k, just x for 1 */
static pcas_ast_t *x_to(pcas_ast_t *x, int k) {
    return k == 1 ? ast_Copy(x) : ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeInt(k));
}

/* simplified and in canonical order, with the products multiplied out first when asked */
static void tidy(pcas_ast_t *e, bool multiply) {
    if(multiply)
        expand(e, EXP_ALL);
    simplify(e, SIMP_ALL);
    simplify_canonical_form(e, CANONICAL_ALL);
}

/* steps page for divide, one term of the quotient a round. false when it doesn't fit the page */
static bool divide_lines(steps_t *st, pcas_ast_t *p, pcas_ast_t *q, Symbol var) {
    pcas_ast_t *r = ast_Copy(p), *quo = ast_MakeOperator(OP_ADD), *x = ast_MakeSymbol((Symbol)var), *lq = NULL, *lr = NULL, *term, *prod, *rest, *qc = ast_Copy(q);
    int dq = poly_degree(q, var, &lq), dr;
    step_t *l;
    bool ok = r != NULL && quo != NULL && x != NULL && qc != NULL && dq >= 0;

    if(qc != NULL)
        simplify_canonical_form(qc, CANONICAL_ALL); /* x + 1, not 1 + x */

    if(ok) {
        tidy(r, false);
        ok = steps_expr(st, ast_Copy(r)) != NULL;
    }
    while(ok && !pcas_cancelled && (dr = poly_degree(r, var, &lr)) >= dq && !is_ast_int(r, 0) && st->n + 3 < STEPS_MAX - 2) {
        term = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_Copy(lr), ast_Copy(lq)), dr == dq ? ast_MakeInt(1) : x_to(x, dr - dq));
        tidy(term, false);
        l = steps_eq_typed(st, ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(lr), x_to(x, dr)),
                                              ast_MakeBinary(OP_MULT, ast_Copy(lq), x_to(x, dq))), ast_Copy(term));
        ok = l != NULL;
        prod = ast_MakeBinary(OP_MULT, ast_Copy(term), ast_Copy(qc));
        tidy(prod, true);
        if(ok) {
            l = steps_eq_typed(st, ast_MakeBinary(OP_MULT, ast_Copy(term), ast_Copy(qc)), ast_Copy(prod));
            ok = l != NULL;
        }
        rest = ast_MakeBinary(OP_ADD, ast_Copy(r), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(prod)));
        tidy(rest, true);
        if(ok) {
            l = steps_eq_typed(st, ast_MakeBinary(OP_ADD, ast_Copy(r), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(prod))), ast_Copy(rest));
            ok = l != NULL;
        }
        ast_ChildAppend(quo, term);
        ast_Cleanup(prod);
        ast_Cleanup(r);
        ast_Cleanup(lr);
        lr = NULL;
        r = rest;
    }
    ast_Cleanup(lr);
    if(ok) {
        simplify(quo, SIMP_ALL);
        steps_rule(&st->line[st->n - 1], "q = a + b + ...");
        ok = steps_expr(st, ast_Copy(quo)) != NULL;
        if(ok) {
            steps_rule(&st->line[st->n - 1], "p = q d + r");
            ok = steps_expr(st, ast_Copy(r)) != NULL;
        }
        if(ok)
            steps_rule(&st->line[st->n - 1], "r");
    }
    ast_Cleanup(r);
    ast_Cleanup(quo);
    ast_Cleanup(x);
    ast_Cleanup(lq);
    ast_Cleanup(qc);
    return ok && !pcas_cancelled;
}

static ans_t *divide_calc(polyfn_job_t *j) {
    return divide_of(j->a[0], j->a[1], j->var, j->message);
}

static bool divide_steps(steps_t *st, polyfn_job_t *j) {
    simplify(j->a[0], SIMP_ALL);
    simplify(j->a[1], SIMP_ALL);
    return divide_lines(st, j->a[0], j->a[1], j->var);
}

const polyfn_cmd_t polyfn_divide_cmd = { "divide", "divide(p, q [,x])", 2, 3, 2, divide_calc, divide_steps, NULL };

#endif
