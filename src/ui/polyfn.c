#include "polyfn.h"
#include "work.h"

#include "app.h"
#include "core/args.h"
#include "core/settings.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"
#include "render/ast_boxes.h"
#include "render/draw.h"

/*
    fromroots(, inverse(, apart( and divide(, run by the app like geom's. same deal: the line gets
    cut at the top level commas and each piece parsed on its own. roots( isn't
    here, it's just solve( with a different name so app.c sends it to run_solve
*/

#define ARGS_MAX 12

#define SIMP_BASIC (SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL)

/* a letter on its own (or theta), so it can be the variable */
static bool is_var(const pcas_ast_t *e) {
    return e->type == NODE_SYMBOL
           && ((e->op.symbol >= SYM_A && e->op.symbol <= SYM_Z) || e->op.symbol == SYM_THETA);
}

/* var - r. no subtract node, it's a plus the negative */
static pcas_ast_t *factor_of(Symbol var, pcas_ast_t *r) {
    return ast_MakeBinary(OP_ADD, ast_MakeSymbol((char)var),
                          ast_MakeBinary(OP_MULT, ast_MakeInt(-1), r));
}

/* (x - r1)(x - r2)... multiplied out the way expand( does it */
static box_t *from_roots(pcas_ast_t **a, int n) {
    pcas_ast_t *e;
    Symbol var = SYM_X;
    box_t *out;
    int i;

    /* a letter at the end is the variable, unless it's the only thing there */
    if(n > 1 && is_var(a[n - 1]))
        var = a[--n]->op.symbol;

    e = factor_of(var, ast_Copy(a[0]));
    for(i = 1; i < n; i++)
        e = ast_MakeBinary(OP_MULT, e, factor_of(var, ast_Copy(a[i])));

    simplify(e, SIMP_BASIC);
    expand(e, EXP_ALL);
    simplify(e, SIMP_BASIC | SIMP_EVAL | SIMP_LIKE_TERMS);
    /* not value_box, that puts it over one denominator and (2x^2-7x+3)/2 isn't
       what expand( would say. rationalize is the only canon bit the app flips */
    simplify_canonical_form(e, app_rationalize() ? CANONICAL_ALL : CANONICAL_ALL & ~CANONICAL_RATIONALIZE);
    out = pcas_cancelled ? NULL : layout_build(e, &draw_font);
    ast_Cleanup(e);
    return out;
}

/* solve y = f(x) for x, then call y x again. y is just the usual letter, if f
   already has one some other letter stands in. not n, that's the trig n */
static box_t *inverse_of(pcas_ast_t *f, Symbol var, const char **message) {
    pcas_ast_t *roots[SOLVE_MAX] = { NULL }, *e, *t, *x;
    Symbol tmp = SYM_Y;
    box_t *out = NULL;
    int n, i;

    if(var == SYM_Y || has_symbol(f, SYM_Y))
        for(tmp = SYM_A; tmp <= SYM_Z; tmp++)
            if(tmp != var && tmp != SYM_N && !has_symbol(f, tmp))
                break;
    if(tmp > SYM_Z) {
        *message = "no letter left over to use";
        return NULL;
    }

    e = ast_Copy(f);
    if(setting_angle == ANGLE_DEGREES)
        e = degrees_in(e);
    e = ast_MakeBinary(OP_ADD, e, ast_MakeBinary(OP_MULT, ast_MakeInt(-1),
                                                 ast_MakeSymbol((char)tmp)));
    n = solve_ex(e, var, roots, false);
    ast_Cleanup(e);

    if(pcas_cancelled) {
        for(i = 0; i < n; i++)
            ast_Cleanup(roots[i]);
        return NULL;
    }
    /* SOLVE_ALL too, f didn't have x in it so there's nothing to undo */
    if(n <= 0) {
        *message = "no inverse found";
        return NULL;
    }

    t = ast_MakeSymbol((char)tmp);
    x = ast_MakeSymbol((char)var);
    for(i = 0; i < n; i++) {
        substitute(roots[i], t, x);
        simplify(roots[i], SIMP_ALL);
        if(setting_angle == ANGLE_DEGREES)
            degrees_out(roots[i]);
    }
    ast_Cleanup(t);
    ast_Cleanup(x);

    if(!pcas_cancelled)
        out = values_box(roots, n); /* no x = in front, they're functions of x and x = sqrt(x) would be nonsense */
    for(i = 0; i < n; i++)
        ast_Cleanup(roots[i]);
    return out;
}

/* a / b as a sum of simpler fractions: the whole part from the long *dih*vision, the rest over the roots of b. NULL (and message) when it can't */
static box_t *apart_of(pcas_ast_t *f, Symbol var, const char **message) {
    pcas_ast_t *e = ast_Copy(f), *top, *bottom, *q = NULL, *r = NULL, *sum = NULL, *whole = NULL, *t;
    box_t *out = NULL;
    bool exact;

    if(setting_angle == ANGLE_DEGREES)
        e = degrees_in(e);
    simplify(e, SIMP_ALL);
    comdenom(e, true);
    if(pcas_cancelled || e == NULL) {
        ast_Cleanup(e);
        *message = pcas_oom ? "out of memory" : "cancelled";
        return NULL;
    }
    if(!isoptype(e, OP_DIV) || !has_symbol(ast_ChildGet(e, 1), var)) {
        ast_Cleanup(e);
        *message = "not a rational function";
        return NULL;
    }
    top = ast_ChildGet(e, 0);
    bottom = ast_ChildGet(e, 1);
    if(poly_degree(top, var, NULL) >= poly_degree(bottom, var, NULL)) {
        q = poly_quotient(top, bottom, var, &exact);
        r = q != NULL ? poly_remainder(top, bottom, var) : NULL;
        if(q == NULL || r == NULL) {
            *message = "top, bottom: polynomials";
            goto done;
        }
        top = r;
        whole = q;
    }
    if(is_ast_int(top, 0)) { /*it divides evenly, there's no fraction left*/
        sum = ast_Copy(whole);
    } else if((sum = partial_sum(top, bottom, var)) == NULL) {
        *message = "bottom: distinct rational roots";
        goto done;
    } else if(whole != NULL) {
        sum = ast_MakeBinary(OP_ADD, ast_Copy(whole), sum);
    }
    if(isoptype(sum, OP_ADD)) /*a term at a time, all of it at once puts the fractions back over one bottom*/
        for(t = ast_ChildGet(sum, 0); t != NULL; t = t->next)
            simplify(t, SIMP_ALL);
    else
        simplify(sum, SIMP_ALL);
    simplify(sum, SIMP_NORMALIZE | SIMP_COMMUTATIVE);
    simplify_canonical_form(sum, CANONICAL_ALL);
    if(setting_angle == ANGLE_DEGREES)
        degrees_out(sum);
    out = pcas_cancelled ? NULL : layout_build(sum, &draw_font);
done:
    ast_Cleanup(e);
    ast_Cleanup(q);
    ast_Cleanup(r);
    ast_Cleanup(sum);
    return out;
}

/* divide(p, q [,x]): the quotient and what's left, p = quotient q + remainder */
static box_t *divide_of(pcas_ast_t *p, pcas_ast_t *q, Symbol var, const char **message) {
    pcas_ast_t *top = ast_Copy(p), *bottom = ast_Copy(q), *quo, *rem;
    box_t *col = NULL;
    bool exact;

    simplify(top, SIMP_ALL);
    simplify(bottom, SIMP_ALL);
    quo = poly_quotient(top, bottom, var, &exact);
    rem = quo != NULL ? poly_remainder(top, bottom, var) : NULL;
    if(quo == NULL || rem == NULL) {
        *message = "p, q: polynomials in x";
    } else {
        simplify(quo, SIMP_ALL);
        simplify(rem, SIMP_ALL);
        simplify_canonical_form(quo, CANONICAL_ALL);
        simplify_canonical_form(rem, CANONICAL_ALL);
        col = layout_box(BOX_COL, 0);
        layout_add(col, labelled("quotient", layout_build(quo, &draw_font)));
        layout_add(col, labelled("remainder", layout_build(rem, &draw_font)));
        layout_finish(col, &draw_font);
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
    pcas_ast_t *r = ast_Copy(p), *quo = ast_MakeOperator(OP_ADD), *x = ast_MakeSymbol((char)var), *lq = NULL, *lr = NULL, *term, *prod, *rest, *qc = ast_Copy(q);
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
        steps_rule(&st->line[st->n - 1], "add the terms");
        ok = steps_expr(st, ast_Copy(quo)) != NULL;
        if(ok) {
            steps_rule(&st->line[st->n - 1], "quotient");
            ok = steps_expr(st, ast_Copy(r)) != NULL;
        }
        if(ok)
            steps_rule(&st->line[st->n - 1], "remainder");
    }
    ast_Cleanup(r);
    ast_Cleanup(quo);
    ast_Cleanup(x);
    ast_Cleanup(lq);
    ast_Cleanup(qc);
    return ok && !pcas_cancelled;
}

/* x - r, x + 1 when r is -1, x for 0 */
static pcas_ast_t *linear_factor(pcas_ast_t *x, pcas_ast_t *r) {
    pcas_ast_t *at = ast_Copy(r);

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
    static const Symbol letters[4] = { SYM_A, SYM_B, SYM_C, SYM_D };
    pcas_ast_t *e = ast_Copy(f), *roots[SOLVE_MAX] = { NULL }, *lead = NULL, *x = ast_MakeSymbol((char)var), *top = NULL, *bottom;
    pcas_ast_t *prod, *setup, *times, *whole, *sum, *den, *num, *t;
    step_t *l = NULL;
    int i, j, n = 0;
    bool ok;

    simplify(e, SIMP_ALL);
    comdenom(e, true);
    ok = isoptype(e, OP_DIV) && has_symbol(ast_ChildGet(e, 1), var);
    for(i = 0; ok && i < 4; i++)
        ok = letters[i] != var;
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
    steps_rule(steps_expr(st, ast_Copy(f)), "factor the bottom");
    prod = ast_Copy(lead);
    setup = ast_MakeOperator(OP_ADD);
    for(i = 0; i < n; i++) {
        prod = ast_MakeBinary(OP_MULT, prod, linear_factor(x, roots[i]));
        ast_ChildAppend(setup, ast_MakeBinary(OP_DIV, ast_MakeSymbol(letters[i]), linear_factor(x, roots[i])));
    }
    l = steps_expr(st, ast_MakeBinary(OP_DIV, ast_Copy(top), prod));
    if(l != NULL)
        l->as_is = true;
    steps_rule(l, "a fraction for each factor");
    l = steps_expr(st, setup);
    if(l != NULL)
        l->as_is = true;
    steps_rule(l, "times the bottom");
    /* top = A lead (x - r2)... + B lead (x - r1)... */
    times = ast_MakeOperator(OP_ADD);
    for(i = 0; i < n; i++) {
        t = ast_MakeBinary(OP_MULT, ast_Copy(lead), ast_MakeSymbol(letters[i]));
        for(j = 0; j < n; j++)
            if(j != i)
                t = ast_MakeBinary(OP_MULT, t, linear_factor(x, roots[j]));
        ast_ChildAppend(times, t);
    }
    steps_rule(steps_eq_typed(st, ast_Copy(top), times), "x at each root");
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
    steps_rule(l, "solve for each letter");
    /* A = number */
    for(i = 0; i < n; i++)
        list_row(st, &l, i, ast_MakeSymbol(letters[i]), ast_Copy(ast_ChildGet(ast_ChildGet(sum, i), 0)), false);
    steps_rule(l, "put them in");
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

const char *polyfn_work(const char *cmd, char *src) {
    pcas_ast_t *a[ARGS_MAX] = { NULL };
    pcas_error_t err = E_SUCCESS;
    const char *why = "no steps for this one yet";
    steps_t *st;
    int n, i;

    bool division = strcmp(cmd, "divide") == 0;

    if(!division && strcmp(cmd, "apart") != 0)
        return why;
    n = args_read(src, a, ARGS_MAX, &err);
    if(division ? n < 2 || n > 3 || (n == 3 && !is_var(a[2])) : n < 1 || n > 2 || (n == 2 && !is_var(a[1]))) {
        for(i = 0; i < n; i++)
            ast_Cleanup(a[i]);
        return n < 0 ? error_text[err] : division ? "divide(p, q [,x])" : "apart(f [,x])";
    }
    if(division) {
        simplify(a[0], SIMP_ALL);
        simplify(a[1], SIMP_ALL);
    }
    st = work_prepare();
    if((division ? divide_lines(st, a[0], a[1], n == 3 ? a[2]->op.symbol : SYM_X) : apart_lines(st, a[0], n == 2 ? a[1]->op.symbol : SYM_X)) && st->n > 1) {
        steps_shown(st);
        why = work_open_prepared();
    } else {
        steps_free(st);
    }
    for(i = 0; i < n; i++)
        ast_Cleanup(a[i]);
    return why;
}

enum { K_FROMROOTS, K_INVERSE, K_APART, K_DIVIDE, K_COUNT };
static const char *const names[] = { "fromroots", "inverse", "apart", "divide" };
static const char *const usages[] = { "fromroots(r1, r2, ... [,x])", "inverse(f [,x])", "apart(f [,x])", "divide(p, q [,x])" };

bool polyfn_run(const char *cmd, char *src, box_t *in) {
    pcas_ast_t *a[ARGS_MAX] = { NULL };
    pcas_error_t err = E_SUCCESS;
    const char *message = NULL, *usage;
    box_t *out = NULL;
    clock_t start;
    int kind, n, i;

    if(cmd == NULL)
        return false;
    for(kind = 0; kind < K_COUNT; kind++)
        if(strcmp(cmd, names[kind]) == 0)
            break;
    if(kind == K_COUNT)
        return false;
    usage = usages[kind];

    n = args_read(src, a, ARGS_MAX, &err);
    if(n < 1 || ((kind == K_INVERSE || kind == K_APART) && (n > 2 || (n == 2 && !is_var(a[1]))))
       || (kind == K_DIVIDE && (n < 2 || n > 3 || (n == 3 && !is_var(a[2]))))) {
        for(i = 0; i < n; i++)
            ast_Cleanup(a[i]);
        push(in, NULL, n < 0 ? error_text[err] : usage, 0);
        return true;
    }

    start = clock();
    if(kind == K_INVERSE)
        out = inverse_of(a[0], n == 2 ? a[1]->op.symbol : SYM_X, &message);
    else if(kind == K_APART)
        out = apart_of(a[0], n == 2 ? a[1]->op.symbol : SYM_X, &message);
    else if(kind == K_DIVIDE)
        out = divide_of(a[0], a[1], n == 3 ? a[2]->op.symbol : SYM_X, &message);
    else
        out = from_roots(a, n);

    if(pcas_cancelled && out == NULL)
        message = pcas_oom ? "out of memory" : "cancelled";
    push(in, out, message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));

    for(i = 0; i < n; i++)
        ast_Cleanup(a[i]);
    return true;
}
