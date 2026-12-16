#ifndef FLX_NO_NEWTON

#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/numval.h"
#include "core/commands/calc1.h"

#include <math.h>
#include <string.h>

/* newton( and its steps */

#define NEWTON_MAX 10

/* e as a decimal NUMBER, 8 digits like the plain answer. NULL when it isn't a real number */
static pcas_ast_t *rounded(pcas_ast_t *e) {
    pcas_ast_t *r = ast_Copy(e);
    char text[32], *ex;
    double v;
    bool ok;
    mp_rat q;
    mp_int p;
    int k;

    simplify(r, SIMP_ALL); /* the typed form doesn't go straight to a number */
    ok = approx_double(r, &v) && fabs(v) < 1e12;
    ast_Cleanup(r);
    if(!ok)
        return NULL;
    num_text(v, 8, text);
    ex = strchr(text, 'E'); /* 3.2E-5 doesn't read as a number */
    if(ex != NULL)
        *ex = '\0';
    q = num_FromString(text);
    if(ex != NULL && q != NULL) {
        k = atoi(ex + 1);
        p = mp_int_alloc();
        mp_int_expt_value(10, k < 0 ? -k : k, p);
        mp_int_mul(k < 0 ? mp_rat_denom_ref(q) : mp_rat_numer_ref(q), p, k < 0 ? mp_rat_denom_ref(q) : mp_rat_numer_ref(q));
        mp_int_free(p);
        mp_rat_reduce(q);
    }
    return ast_MakeApprox(q);
}

/* steps page: f' first, then per guess x = x1 - f(x1)/f'(x1) as typed and what it came to, as decimels. no page when it doesn't all fit */
static void newton_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *d, pcas_ast_t *x1, int n, Symbol var) {
    pcas_ast_t *x = ast_MakeSymbol((Symbol)var), *at = ast_Copy(x1), *fc = ast_Copy(f), *dc = ast_Copy(d), *typed, *next;
    step_t *l;
    bool ok = applied_derivative_lines(st, f, NULL, var);
    int k;

    simplify_canonical_form(fc, CANONICAL_ALL); /* x^2 - 2 order for the plugged lines */
    simplify_canonical_form(dc, CANONICAL_ALL);
    for(k = 2; ok && k <= n; k++) {
        typed = applied_typed_minus(ast_Copy(at), ast_MakeBinary(OP_DIV, steps_plug_in(fc, x, at), steps_plug_in(dc, x, at)));
        next = rounded(typed);
        l = steps_eq_typed(st, ast_Copy(x), typed);
        if(k == 2)
            steps_rule(l, "x - f/f'");
        ast_Cleanup(at);
        at = next;
        ok = l != NULL && at != NULL && steps_eq(st, ast_Copy(x), ast_Copy(at)) != NULL;
    }
    st->decimal = ok;
    if(!ok)
        steps_cut(st, 0);
    ast_Cleanup(x);
    ast_Cleanup(at);
    ast_Cleanup(fc);
    ast_Cleanup(dc);
}

/* x2 to xn of Newton's method from x1, x - f(x)/f'(x), as decimals cuz the exact ones swell every step */
static ans_t *applied_newton(pcas_ast_t *f, pcas_ast_t *x1, pcas_ast_t *count, Symbol var, const char **message) {
    pcas_ast_t *d = derive(f, var, 1), *letter;
    char text[48];
    double n, x, fx, dx;
    ans_t *col = NULL;
    int k;

    if(d == NULL)
        return NULL;
    if(!approx_double(count, &n) || n < 2 || n > NEWTON_MAX || n != floor(n)) {
        *message = "n: 2-10";
    } else if(!approx_double(x1, &x)) {
        *message = "guess: number";
    } else if((letter = ast_MakeSymbol((Symbol)var)) != NULL) {
        col = ans_col(0);
        for(k = 2; k <= (int)n && col != NULL && *message == NULL && !pcas_cancelled; k++) {
            if(!number_at(f, letter, x, &fx) || !number_at(d, letter, x, &dx))
                *message = "f: not a number";
            else if(fabs(dx) < 1e-12)
                *message = "f'=0: no root";
            else if(fabs(x) > 1e9)
                *message = "diverges";
            else {
                x -= fx / dx;
                text[0] = 'x';
                text[1 + int_text(text + 1, k)] = '\0';
                strcat(text, " = ");
                num_text(x, 8, text + strlen(text));
                ans_add(col, ans_text(text, 0));
            }
        }
        ast_Cleanup(letter);
        if(*message != NULL || pcas_cancelled) {
            ans_free(col);
            col = NULL;
        } else {
            if(applied_rec != NULL)
                newton_note(applied_rec, f, d, x1, (int)n, var);
        }
    }
    ast_Cleanup(d);
    return col;
}

static ans_t *newton_calc(applied_job_t *j) {
    return applied_newton(j->a[0], j->a[1], j->a[2], j->var, j->message);
}

const applied_cmd_t applied_newton_cmd = { "newton", "newton(f, x=x1, n)", 3, 4, LETTER_FULL, false, true, NULL, NULL, NULL, newton_calc };

#endif
