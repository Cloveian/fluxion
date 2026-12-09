#ifndef FLX_NO_TOSUM

#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/commands/geom.h"

#include "render/chars.h"

/* tosum( */

/* the integral as the limit of right-endpoint sums: lim n->inf sum k = 1..n of f(a + k(b - a)/n) (b - a)/n */
static ans_t *applied_tosum(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message) {
    pcas_ast_t *width, *at, *body, *x, *i = ast_MakeSymbol(SYM_K), *n = ast_MakeSymbol(SYM_N), *one = ast_MakeInt(1), *step;
    ans_t *row, *sigma, *to, *sub = ans_sub(), *bracket = ans_parens();
    char arrow[2] = { CH_ARROW, '\0' }, inf[2] = { CH_INF, '\0' };
    double lo, hi;

    if(!approx_double(a, &lo) || !approx_double(b, &hi)) {
        *message = "ends: numbers";
        ast_Cleanup(i);
        ast_Cleanup(n);
        ast_Cleanup(one);
        return NULL;
    }
    width = minus(ast_Copy(b), ast_Copy(a));
    simplify(width, SIMP_ALL);
    step = ast_MakeBinary(OP_DIV, ast_Copy(width), ast_Copy(n));
    at = ast_MakeBinary(OP_ADD, ast_Copy(a), ast_MakeBinary(OP_MULT, ast_Copy(i), ast_Copy(step)));
    simplify(at, SIMP_ALL);
    simplify(step, SIMP_ALL);
    x = ast_MakeSymbol((Symbol)var);
    body = ast_Copy(f);
    if(width == NULL || at == NULL || x == NULL || body == NULL || step == NULL || pcas_cancelled) {
        *message = pcas_oom ? "no memory" : "break";
        ast_Cleanup(width);
        ast_Cleanup(at);
        ast_Cleanup(body);
        ast_Cleanup(x);
        ast_Cleanup(i);
        ast_Cleanup(n);
        ast_Cleanup(one);
        ast_Cleanup(step);
        ans_free(sub);
        ans_free(bracket);
        return NULL;
    }
    substitute(body, x, at);
    body = ast_MakeBinary(OP_MULT, body, ast_Copy(step));
    sigma = ans_sum(ast_Copy(body), SYM_K, ast_Copy(one), ast_Copy(n));
    if(sigma == NULL || pcas_cancelled)
        *message = pcas_oom ? "no memory" : "break";
    row = ans_row(0);
    to = ans_row(1);
    if(row == NULL || to == NULL) { /* ans_add drops a child when the parent is NULL */
        ans_free(to);
        ans_free(sub);
        ans_free(bracket);
        ans_free(sigma);
        ans_free(row);
        row = NULL;
        *message = "no memory";
    } else {
        ans_add(to, ans_text("n", 1));
        ans_add(to, ans_text(arrow, 1));
        ans_add(to, ans_text(inf, 1));
        ans_add(sub, ans_text("lim", 0));
        ans_add(sub, to);
        ans_add(row, sub);
        ans_add(bracket, sigma);
        ans_add(row, bracket);
    }
    ast_Cleanup(width);
    ast_Cleanup(at);
    ast_Cleanup(body);
    ast_Cleanup(x);
    ast_Cleanup(i);
    ast_Cleanup(n);
    ast_Cleanup(one);
    ast_Cleanup(step);
    if(*message != NULL) { /* no memory for it */
        ans_free(row);
        return NULL;
    }
    return row;
}

static ans_t *tosum_calc(applied_job_t *j) {
    return applied_tosum(j->a[0], j->a[1], j->a[2], j->var, j->message);
}

const applied_cmd_t applied_tosum_cmd = { "tosum", "tosum(f, a<=x<=b)", 3, 4, LETTER_FULL, false, true, NULL, NULL, NULL, tosum_calc };

#endif
