#ifndef FLX_NO_TAYLOR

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

#define ORDER_MAX 8 /* each term is a *dih*rivative and a simplify */
static const char order_says[] = "the order is a whole number from 0 to 8";

static bool read_order(pcas_ast_t *order, mp_small *n) {
    return whole_number(order, n) && *n >= 0 && *n <= ORDER_MAX;
}

/* f(a) + f'(a)(x-a) + f''(a)/2 (x-a)^2 + ... up to the order, zero terms left out. order and a are worked out already. NULL and a message when it doesn't work */
static ans_t *taylor(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *order, Symbol var, const char **message) {
    pcas_ast_t *d = ast_Copy(f), *sum = ast_MakeOperator(OP_ADD), *c, *next;
    ans_t *out = NULL;
    mp_small n, k;
    int fact = 1;

    if(!read_order(order, &n)) {
        *message = order_says;
    } else {
        pcas_ast_t *xs = ast_MakeSymbol(var);

        for(k = 0; k <= n && d != NULL && !pcas_cancelled; k++) {
            /* sin(x)/x at 0 has nothing to plug in, its limit is the coefficient */
            pcas_ast_t *v = defined_across(d, xs, a, a) ? value_at(d, var, a) : limit_at(d, var, a, 0);

            if(v != NULL && (has_operator(v, OP_LIMIT) || has_symbol(v, SYM_DNE) || has_symbol(v, SYM_INF))) {
                ast_Cleanup(v);
                *message = "no series here, f or a derivative isn't finite at a";
                ast_Cleanup(xs);
                ast_Cleanup(d);
                ast_Cleanup(sum);
                return NULL;
            }
            c = ast_MakeBinary(OP_DIV, v, ast_MakeInt(fact));
            simplify(c, SIMP_ALL);
            if(c != NULL && !is_ast_int(c, 0))
                ast_ChildAppend(sum, taylor_term(c, a, var, (int)k));
            else
                ast_Cleanup(c);
            next = derive(d, var, 1);
            ast_Cleanup(d);
            d = next;
            fact *= (int)k + 1;
        }
        ast_Cleanup(xs);
        if(pcas_cancelled) {
            *message = pcas_oom ? "no memory" : "break";
        } else if(ast_ChildLength(sum) == 0) {
            out = ans_text("0", 0);
        } else {
            simplify(sum, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_EVAL | SIMP_LIKE_TERMS);
            simplify_canonical_form(sum, CANONICAL_ALL);
            out = ans_expr(ast_Copy(sum), false);
        }
    }
    ast_Cleanup(d);
    ast_Cleanup(sum);
    return out;
}

static ans_t *taylor_calc(calc1_job_t *j) {
    return taylor(j->a[0], j->a[1], j->a[2], j->var, j->message);
}

/* the steps page wants the order checked before it opens */
static const char *taylor_order(pcas_ast_t **a, int *order) {
    mp_small n = 0;

    simplify(a[2], SIMP_ALL);
    if(!read_order(a[2], &n))
        return order_says;
    *order = (int)n;
    return NULL;
}

const calc1_cmd_t calc1_taylor_cmd = { "taylor", "taylor(f, x=a, n)", 3, 4, 3, STEPS_TAYLOR, taylor_calc, NULL, NULL, taylor_order };

#endif
