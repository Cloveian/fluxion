#include "core/commands/applied/shared.h"

#include "core/core.h"
#include "core/values.h"
#include "core/commands/calc1.h"
#include "core/commands/geom.h"

#include <math.h>

/* is there an op node anywhere in e, an integral the engine couldn't do or a limit it couldn't finish */
bool applied_has_op(pcas_ast_t *e, OperatorType op) {
    pcas_ast_t *found[STEPS_FOUND_MAX];

    return e != NULL && steps_find(e, op, found, 0) > 0;
}

/* integral(f, var, a, b) not worked out, no bounds when a is NULL. f is the new one's to keep, a and b get copied */
pcas_ast_t *applied_integral_of(pcas_ast_t *f, Symbol var, pcas_ast_t *a, pcas_ast_t *b) {
    pcas_ast_t *e = ast_MakeOperator(OP_INTEGRAL);

    ast_ChildAppend(e, f);
    ast_ChildAppend(e, ast_MakeSymbol((Symbol)var));
    if(a != NULL) {
        ast_ChildAppend(e, ast_Copy(a));
        ast_ChildAppend(e, ast_Copy(b));
    }
    return e;
}

bool applied_between(double v, double lo, double hi) {
    return v - lo > 1e-9 && hi - v > 1e-9;
}

/* d has one sign over [lo, hi] at 41 points, for when solve gives up on d = 0 (e^x - x - 1). two crossings between the same neighbours get through */
static bool one_sign(pcas_ast_t *d, Symbol var, double lo, double hi) {
    pcas_ast_t *x = ast_MakeSymbol(var);
    double v;
    bool pos = false, neg = false, ok = x != NULL;
    int i;

    if(!isfinite(lo) || !isfinite(hi)) { /*no 41 points out to inf*/
        ast_Cleanup(x);
        return false;
    }
    for(i = 0; i <= 40 && ok; i++) {
        ok = number_at(d, x, lo + (hi - lo) * i / 40, &v);
        pos = pos || v > 1e-9;
        neg = neg || v < -1e-9;
    }
    ast_Cleanup(x);
    return ok && !(pos && neg);
}

/* the roots of d from small to large. with bounded, only the ones stricly between lo and hi, and a trig family (one with an n in it) tried for n from -20 to 20.
   how many, or SOLVE_ALL / SOLVE_UNKNOWN. bounded and solve gives up, but d keeps one sign: none */
int applied_roots_between(pcas_ast_t *d, Symbol var, bool bounded, double lo, double hi, pcas_ast_t **roots) {
    pcas_ast_t *found[SOLVE_MAX] = { NULL }, *g, *k;
    int n = solve_ex(d, var, found, false), m = 0, i, step;
    bool usable = true;
    double v;

    for(i = 0; i < n; i++) {
        if(approx_double(found[i], &v)) {
            if(m < SOLVE_MAX && (!bounded || applied_between(v, lo, hi)))
                roots[m++] = found[i];
            else
                ast_Cleanup(found[i]);
        } else if(bounded && has_symbol(found[i], SYM_N)) {
            for(step = -20; step <= 20; step++) {
                k = ast_MakeInt(step);
                g = value_at(found[i], SYM_N, k);
                ast_Cleanup(k);
                if(m < SOLVE_MAX && approx_double(g, &v) && applied_between(v, lo, hi))
                    roots[m++] = g;
                else
                    ast_Cleanup(g);
            }
            ast_Cleanup(found[i]);
        } else {
            usable = false;
            ast_Cleanup(found[i]);
        }
    }
    if(!usable) {
        for(i = 0; i < m; i++) {
            ast_Cleanup(roots[i]);
            roots[i] = NULL;
        }
        return bounded && one_sign(d, var, lo, hi) ? 0 : SOLVE_UNKNOWN;
    }
    if(n == SOLVE_UNKNOWN && bounded && one_sign(d, var, lo, hi))
        return 0;
    sort_roots(roots, m);
    return n < 0 ? n : m;
}

steps_t *applied_rec; /* set while applied_work runs a command for its steps, integral_answer fills it */
bool applied_rec_flat; /* the setup was the integral itself, its steps end on the answer */
const char *applied_rec_message;

int applied_rec_base; /* lines already on the page before the setup line goes on, area's crossings */

/* the answer into the history, or while recording just what it said */
void applied_put(ans_t *out, const char *message, unsigned long ms) {
    if(applied_rec == NULL) {
        push_ans(out, message, ms);
        return;
    }
    applied_rec_message = message;
    ans_free(out);
}

#define INTEGRALS_MAX 3 /* pieces of a setup that still fit a page, a crossing makes 2 */

/* each of the n integrals' own working, folded under the line before. false (page cut) when one doesn't fit */
bool applied_integrals_under(steps_t *st, pcas_ast_t **found, int n) {
    bool ok = true;
    int i;

    steps_in(st);
    for(i = 0; ok && i < n; i++) {
        if(!steps_calc(found[i], &scratch)) {
            ok = false;
        } else if(steps_expr(st, ast_Copy(found[i])) == NULL) {
            steps_free(&scratch);
            ok = false;
        } else {
            ok = steps_append(st, &scratch);
        }
    }
    steps_out(st);
    if(!ok)
        steps_cut(st, 0); /* no half page */
    return ok;
}

/* steps page: e as the setup line, its integrals' working under it (or straight on when e is the one integral) */
static void integral_setup(steps_t *st, pcas_ast_t *e) {
    pcas_ast_t *found[STEPS_FOUND_MAX];
    step_t *l;
    int n, i;

    if(st->n > applied_rec_base || (l = steps_expr(st, ast_Copy(e))) == NULL)
        return;
    n = steps_find(e, OP_INTEGRAL, found, 0);
    if(n > INTEGRALS_MAX && n <= STEPS_FOUND_MAX) {
        /* too many to work out here, just what each piece comes to */
        steps_rule(l, "int_a^b(f dx)");
        steps_in(st);
        for(i = 0; i < n; i++) {
            pcas_ast_t *v = ast_Copy(found[i]);

            simplify(v, SIMP_ALL);
            if(steps_eq(st, ast_Copy(found[i]), v) == NULL)
                break;
        }
        steps_out(st);
        if(i < n)
            steps_cut(st, 0); /* no half page */
        return;
    }
    if(n < 1 || n > INTEGRALS_MAX)
        return;
    if(found[0] == e) {
        applied_rec_flat = steps_calc(e, &scratch);
        if(applied_rec_flat)
            steps_append(st, &scratch);
        return;
    }
    steps_rule(l, "int_a^b(f dx)");
    applied_integrals_under(st, found, n);
}

/* e with its integrals worked out, as label = e. e stays the caller's */
ans_t *applied_integral_answer(const char *label, pcas_ast_t *e, const char **message) {
    ans_t *out = NULL;

    if(applied_rec != NULL)
        integral_setup(applied_rec, e);
    simplify(e, SIMP_ALL);
    if(!applied_has_op(e, OP_INTEGRAL))
        simplify_canonical_form(e, CANONICAL_ALL); /* 10^(3/2) is 10sqrt(10) there, value_ans would leave it */
    if(applied_rec != NULL && applied_rec->n > 1 && !applied_rec_flat && !applied_has_op(e, OP_INTEGRAL))
        steps_expr(applied_rec, ast_Copy(e));
    if(applied_has_op(e, OP_INTEGRAL)) {
        *message = "no integral";
    } else if(!pcas_cancelled) {
        out = labelled_ans(label, value_ans(e));
    }
    return out;
}

pcas_ast_t *applied_midpoint(pcas_ast_t *p, pcas_ast_t *q) {
    return ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ADD, ast_Copy(p), ast_Copy(q)), ast_MakeInt(2));
}

/* a bound as a number, inf and -inf too */
bool applied_bound(pcas_ast_t *e, double *v) {
    int s = inf_sign(e);

    if(s != 0) {
        *v = s * HUGE_VAL;
        return true;
    }
    return approx_double(e, v);
}

/* where to test the sign in a gap, one past the finite end when the other one is inf */
pcas_ast_t *applied_gap_point(pcas_ast_t *p, pcas_ast_t *q) {
    int sp = inf_sign(p), sq = inf_sign(q);

    if(sp == 0 && sq == 0)
        return applied_midpoint(p, q);
    if(sp != 0 && sq != 0)
        return ast_MakeInt(0);
    return ast_MakeBinary(OP_ADD, ast_Copy(sp != 0 ? q : p), ast_MakeInt(sp != 0 ? sp : sq));
}

/* a - b as typed. a negative number b is -(-b) so it draws as 2 - (-1), the plain minus draws 2 - 1- */
pcas_ast_t *applied_typed_minus(pcas_ast_t *a, pcas_ast_t *b) {
    if(b == NULL || b->type != NODE_NUMBER || mp_rat_compare_zero(b->op.num) >= 0)
        return minus(a, b);
    absolute_val(b);
    return ast_MakeBinary(OP_ADD, a, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), b)));
}

/* f' (at a, NULL is at var itself) as the page's first lines. false when it has lines already or a rule doesn't fit */
bool applied_derivative_lines(steps_t *st, pcas_ast_t *f, pcas_ast_t *at, Symbol var) {
    pcas_ast_t *d = ast_MakeOperator(OP_DERIV);
    bool ok;

    ast_ChildAppend(d, ast_Copy(f));
    ast_ChildAppend(d, ast_MakeSymbol((Symbol)var));
    ast_ChildAppend(d, at != NULL ? ast_Copy(at) : ast_MakeSymbol((Symbol)var));
    ok = st->n == 0 && steps_derivative(d, st);
    ast_Cleanup(d);
    return ok;
}

/* x = c (f NULL) or f(c) = y lines for cand[from] to cand[n - 1], STEP_EQS_MAX to a line. false when the page is full */
bool applied_point_lines(steps_t *st, pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **cand, pcas_ast_t **y, int from, int n) {
    pcas_ast_t *left, *right;
    step_t *l = NULL;
    int j, k;

    for(j = from; j < n; j++) {
        left = f != NULL ? steps_plug_in(f, x, cand[j]) : ast_Copy(x);
        right = ast_Copy(f != NULL ? y[j] : cand[j]);
        k = (j - from) % STEP_EQS_MAX;
        if(k == 0) {
            if((l = steps_eq(st, left, right)) == NULL)
                return false;
            l->list = true;
            l->as_is = f != NULL;
        } else {
            l->eq[k].left = left;
            l->eq[k].right = right;
            l->eqs = k + 1;
        }
    }
    return true;
}
