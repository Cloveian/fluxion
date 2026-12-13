#ifndef FLX_NO_APART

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

/* a lone linear bottom stays as it is, (x + 1)/(x^2 - 1) cancels down to 1/(x - 1) first. new, NULL when neither */
static pcas_ast_t *apart_cancelled(pcas_ast_t *top, pcas_ast_t *bottom, Symbol var) {
    pcas_ast_t *g = ast_MakeBinary(OP_DIV, ast_Copy(top), ast_Copy(bottom)), *t, *b, *sum = NULL;
    int db;

    if(g == NULL)
        return NULL;
    if(poly_degree(bottom, var, NULL) == 1)
        return g;
    simplify(g, SIMP_ALL);
    comdenom(g, true);
    if(isoptype(g, OP_DIV)) {
        t = ast_ChildGet(g, 0);
        b = ast_ChildGet(g, 1);
        db = poly_degree(b, var, NULL);
        if(db == 1)
            sum = ast_Copy(g);
        else if(db > 1 && db < poly_degree(bottom, var, NULL) && poly_degree(t, var, NULL) < db)
            sum = partial_sum(t, b, var);
    }
    ast_Cleanup(g);
    return sum;
}

/* a / b as a sum of simpler fractions: the whole part from the long *dih*vision, the rest over the roots of b. NULL (and message) when it can't */
static ans_t *apart_of(pcas_ast_t *f, Symbol var, const char **message) {
    pcas_ast_t *e = ast_Copy(f), *top, *bottom, *q = NULL, *r = NULL, *sum = NULL, *whole = NULL, *t;
    ans_t *out = NULL;
    bool exact;

    if(setting_angle == ANGLE_DEGREES)
        e = degrees_in(e);
    simplify(e, SIMP_ALL);
    comdenom(e, true);
    if(pcas_cancelled || e == NULL) {
        ast_Cleanup(e);
        *message = pcas_oom ? "no memory" : "break";
        return NULL;
    }
    if(!isoptype(e, OP_DIV) || !has_symbol(ast_ChildGet(e, 1), var)) {
        if(poly_degree(e, var, NULL) >= 0) { /* also a fraction that cancelled to one */
            simplify_canonical_form(e, CANONICAL_ALL);
            out = ans_expr(ast_Copy(e), false);
        }
        else
            *message = "f: rational only";
        ast_Cleanup(e);
        return out;
    }
    top = ast_ChildGet(e, 0);
    bottom = ast_ChildGet(e, 1);
    if(poly_degree(top, var, NULL) >= poly_degree(bottom, var, NULL)) {
        q = poly_quotient(top, bottom, var, &exact);
        r = q != NULL ? poly_remainder(top, bottom, var) : NULL;
        if(q == NULL || r == NULL) {
            *message = "top bottom: polynomials";
            goto done;
        }
        top = r;
        whole = q;
    }
    if(is_ast_int(top, 0)) { /*it *dih*vides evenly, there's no fraction left*/
        sum = ast_Copy(whole);
    } else if((sum = partial_sum(top, bottom, var)) == NULL && (sum = partial_general(top, bottom, var, true)) == NULL
              && (sum = apart_cancelled(top, bottom, var)) == NULL) {
        *message = "bottom: rational roots, x^2 + c";
        goto done;
    } else if(whole != NULL) {
        sum = ast_MakeBinary(OP_ADD, ast_Copy(whole), sum);
    }
    if(sum == NULL) /*oom*/
        goto done;
    if(isoptype(sum, OP_ADD)) /*a term at a time, all of it at once puts the fractions back over one bottom*/
        for(t = ast_ChildGet(sum, 0); t != NULL; t = t->next)
            simplify(t, SIMP_ALL);
    else
        simplify(sum, SIMP_ALL);
    simplify(sum, SIMP_NORMALIZE | SIMP_COMMUTATIVE);
    simplify_canonical_form(sum, CANONICAL_ALL);
    if(setting_angle == ANGLE_DEGREES)
        degrees_out(sum);
    out = pcas_cancelled ? NULL : ans_expr(ast_Copy(sum), false);
done:
    ast_Cleanup(e);
    ast_Cleanup(q);
    ast_Cleanup(r);
    ast_Cleanup(sum);
    return out;
}

/* x - r, x + 1 when r is -1, x for 0 */
static pcas_ast_t *linear_factor(pcas_ast_t *x, pcas_ast_t *r) {
    pcas_ast_t *at = ast_Copy(r);

    if(at == NULL) /*oom*/
        return NULL;
    if(at->type == NODE_NUMBER && mp_rat_compare_zero(at->op.num) == 0) {
        ast_Cleanup(at);
        return ast_Copy(x);
    }
    if(at->type == NODE_NUMBER && mp_rat_compare_zero(at->op.num) < 0) {
        absolute_val(at);
        return ast_MakeBinary(OP_ADD, ast_Copy(x), at);
    }
    return ast_MakeBinary(OP_ADD, ast_Copy(x), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), at));
}

/* row i of a list line (A = 1, B = 2): the first row makes the line, the rest fill it. takes both */
static void list_row(steps_t *st, step_t **l, int i, pcas_ast_t *left, pcas_ast_t *right, bool typed) {
    if(i == 0) {
        *l = typed ? steps_eq_typed(st, left, right) : steps_eq(st, left, right);
        if(*l != NULL)
            (*l)->list = true;
    } else if(*l != NULL) {
        (*l)->eq[i].left = left;
        (*l)->eq[i].right = right;
        (*l)->eqs = i + 1;
    } else {
        ast_Cleanup(left);
        ast_Cleanup(right);
    }
}

/* the cover-up way of apart: factor the bottom, a letter over each factor, multiply by the bottom, x at each root, solve, put them in. proper fractions with 2 to 4 rational roots, like partial_sum. false when it isn't one */
static bool apart_lines(steps_t *st, pcas_ast_t *f, Symbol var) {
    Symbol letters[4], s;
    pcas_ast_t *e = ast_Copy(f), *roots[SOLVE_MAX] = { NULL }, *lead = NULL, *x = ast_MakeSymbol((Symbol)var), *top = NULL, *bottom;
    pcas_ast_t *prod, *setup, *times, *whole, *sum, *den, *num, *t;
    step_t *l = NULL;
    int i, j, n = 0;
    bool ok;

    simplify(e, SIMP_ALL);
    comdenom(e, true);
    ok = e != NULL && isoptype(e, OP_DIV) && has_symbol(ast_ChildGet(e, 1), var);
    /* first 4 letters that aren't x or in f, roots can be letters now */
    for(i = 0, s = SYM_A; i < 4 && s <= SYM_Z; s++)
        if(s != var && !has_symbol(f, s))
            letters[i++] = s;
    ok = ok && i == 4;
    if(ok) {
        top = ast_ChildGet(e, 0);
        bottom = ast_ChildGet(e, 1);
        n = partial_roots(top, bottom, var, roots, &lead);
    }
    if(n == 0) {
        ast_Cleanup(e);
        ast_Cleanup(x);
        return false;
    }

    /* the bottom factored, and a letter over each factor */
    steps_rule(steps_expr(st, ast_Copy(f)), "x^2 - a^2 = (x - a)(x + a)");
    prod = ast_Copy(lead);
    setup = ast_MakeOperator(OP_ADD);
    for(i = 0; i < n; i++) {
        prod = ast_MakeBinary(OP_MULT, prod, linear_factor(x, roots[i]));
        ast_ChildAppend(setup, ast_MakeBinary(OP_DIV, ast_MakeSymbol(letters[i]), linear_factor(x, roots[i])));
    }
    l = steps_expr(st, ast_MakeBinary(OP_DIV, ast_Copy(top), prod));
    if(l != NULL)
        l->as_is = true;
    steps_rule(l, "P/(a b) = A/a + B/b");
    l = steps_expr(st, setup);
    if(l != NULL)
        l->as_is = true;
    steps_rule(l, "P = A b + B a");
    /* top = A lead (x - r2)... + B lead (x - r1)... */
    times = ast_MakeOperator(OP_ADD);
    for(i = 0; i < n; i++) {
        t = ast_MakeBinary(OP_MULT, ast_Copy(lead), ast_MakeSymbol(letters[i]));
        for(j = 0; j < n; j++)
            if(j != i)
                t = ast_MakeBinary(OP_MULT, t, linear_factor(x, roots[j]));
        ast_ChildAppend(times, t);
    }
    steps_rule(steps_eq_typed(st, ast_Copy(top), times), "x = r");
    /* top at the root = the letter times what's left */
    sum = ast_MakeOperator(OP_ADD); /* the answer, built along the way */
    for(i = 0; i < n; i++) {
        cover_up(top, lead, roots, n, i, x, &num, &den);
        simplify(num, SIMP_ALL);
        simplify(den, SIMP_ALL);
        t = ast_MakeBinary(OP_DIV, ast_Copy(num), ast_Copy(den));
        simplify(t, SIMP_ALL);
        ast_ChildAppend(sum, ast_MakeBinary(OP_MULT, t, ast_MakeBinary(OP_DIV, ast_MakeInt(1), linear_factor(x, roots[i]))));
        whole = ast_MakeBinary(OP_MULT, ast_MakeSymbol(letters[i]), den);
        list_row(st, &l, i, num, whole, true);
    }
    steps_rule(l, "A = n/d");
    /* A = number */
    for(i = 0; i < n; i++)
        list_row(st, &l, i, ast_MakeSymbol(letters[i]), ast_Copy(ast_ChildGet(ast_ChildGet(sum, i), 0)), false);
    steps_rule(l, "A/a + B/b");
    for(t = ast_ChildGet(sum, 0); t != NULL; t = t->next)
        simplify(t, SIMP_ALL);
    simplify(sum, SIMP_NORMALIZE | SIMP_COMMUTATIVE);
    simplify_canonical_form(sum, CANONICAL_ALL);
    ok = steps_expr(st, sum) != NULL && !pcas_cancelled;
    for(i = 0; i < n; i++)
        ast_Cleanup(roots[i]);
    ast_Cleanup(e);
    ast_Cleanup(lead);
    ast_Cleanup(x);
    return ok;
}

static ans_t *apart_calc(polyfn_job_t *j) {
    return apart_of(j->a[0], j->var, j->message);
}

static bool apart_steps(steps_t *st, polyfn_job_t *j) {
    return apart_lines(st, j->a[0], j->var);
}

const polyfn_cmd_t polyfn_apart_cmd = { "apart", "apart(f [,x])", 1, 2, 1, apart_calc, apart_steps, NULL };

#endif
