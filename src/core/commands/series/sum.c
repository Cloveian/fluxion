#if !defined(FLX_NO_SUM) || !defined(FLX_NO_PRODUCT)

#include "core/commands/series/shared.h"

#include "core/core.h"
#include "core/values.h"
#include "core/numval.h"
#include "core/args.h"
#include "core/commands/calc1.h"
#include "core/work.h"

#include <math.h>
#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/parser.h"
#include "engine/cas/cas.h"
#include "engine/cas/derivative.h"

/* sum(f, k, a, b) and product(f, k, a, b) */

#define DEGREE_MAX 5 /* highest power with a sum formula */

/* lo + (lo+1) + ... + hi, or the product, each term worked out. NULL when cancelled */
static pcas_ast_t *run_terms(pcas_ast_t *f, pcas_ast_t *k, mp_small lo, mp_small hi, bool product) {
    pcas_ast_t *acc = ast_MakeInt(product ? 1 : 0), *v, *t;
    mp_small i;

    for(i = lo; i <= hi && !pcas_cancelled; i++) {
        v = ast_MakeInt(i);
        t = value_at(f, k->op.symbol, v);
        ast_Cleanup(v);
        if(t == NULL) { /* oom */
            ast_Cleanup(acc);
            return NULL;
        }
        acc = ast_MakeBinary(product ? OP_MULT : OP_ADD, acc, t);
        simplify(acc, SIMP_ALL);
    }
    if(pcas_cancelled) {
        ast_Cleanup(acc);
        return NULL;
    }
    return acc;
}

/* 1^j + 2^j + ... + n^j for j up to DEGREE_MAX */
static pcas_ast_t *power_sum(int j, pcas_ast_t *n) {
    pcas_ast_t *half = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(n), ast_MakeBinary(OP_ADD, ast_Copy(n), ast_MakeInt(1))), ast_MakeInt(2));

    switch(j) {
    case 0:
        ast_Cleanup(half);
        return ast_Copy(n);
    case 1:
        return half;
    case 2:
        ast_Cleanup(half);
        return ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(n), ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_ADD, ast_Copy(n), ast_MakeInt(1)),
                              ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(n)), ast_MakeInt(1)))), ast_MakeInt(6));
    case 3:
        return ast_MakeBinary(OP_POW, half, ast_MakeInt(2));
    case 4: { /* n(n+1)(2n+1)(3n^2+3n-1)/30 */
        pcas_ast_t *n1, *n2, *quad;

        ast_Cleanup(half);
        n1 = ast_MakeBinary(OP_ADD, ast_Copy(n), ast_MakeInt(1));
        n2 = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(n)), ast_MakeInt(1));
        quad = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_MakeInt(3), ast_MakeBinary(OP_POW, ast_Copy(n), ast_MakeInt(2))),
                              ast_MakeBinary(OP_MULT, ast_MakeInt(3), ast_Copy(n))), ast_MakeInt(-1));
        return ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(n), ast_MakeBinary(OP_MULT, n1, ast_MakeBinary(OP_MULT, n2, quad))), ast_MakeInt(30));
    }
    default: { /* n^2 (n+1)^2 (2n^2+2n-1)/12 */
        pcas_ast_t *n1sq, *quad;

        ast_Cleanup(half);
        n1sq = ast_MakeBinary(OP_POW, ast_MakeBinary(OP_ADD, ast_Copy(n), ast_MakeInt(1)), ast_MakeInt(2));
        quad = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeBinary(OP_POW, ast_Copy(n), ast_MakeInt(2))),
                              ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(n))), ast_MakeInt(-1));
        return ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_POW, ast_Copy(n), ast_MakeInt(2)), ast_MakeBinary(OP_MULT, n1sq, quad)), ast_MakeInt(12));
    }
    }
}

/* f as c0 + c1 k + ... + c5 k^5 in c[], from the derivatives at 0. returns the degree, -1 when it's not a polynomial that small */
static int coefficients(pcas_ast_t *f, pcas_ast_t *k, pcas_ast_t **c) {
    pcas_ast_t *d = ast_Copy(f), *z = ast_MakeInt(0), *next;
    int j, fact = 1;

    for(j = 0; j <= DEGREE_MAX && d != NULL; j++) {
        if(!has_symbol(d, k->op.symbol)) {
            c[j] = ast_MakeBinary(OP_DIV, d, ast_MakeInt(fact));
            simplify(c[j], SIMP_ALL);
            ast_Cleanup(z);
            return j;
        }
        c[j] = ast_Copy(d);
        if(c[j] == NULL) /* oom */
            break;
        substitute(c[j], k, z);
        c[j] = ast_MakeBinary(OP_DIV, c[j], ast_MakeInt(fact));
        simplify(c[j], SIMP_ALL);
        next = slope_of(d, k);
        ast_Cleanup(d);
        d = next;
        fact *= j + 1;
    }
    ast_Cleanup(d);
    ast_Cleanup(z);
    for(j = 0; j <= DEGREE_MAX; j++) {
        ast_Cleanup(c[j]);
        c[j] = NULL;
    }
    return -1;
}

/* r of r^k, NULL when g isn't that or r has a k in it */
static pcas_ast_t *power_base(pcas_ast_t *g, pcas_ast_t *k) {
    if(!isoptype(g, OP_POW) || !ast_Compare(ast_ChildGet(g, 1), k) || has_symbol(ast_ChildGet(g, 0), k->op.symbol))
        return NULL;
    return ast_ChildGet(g, 0);
}

/* top as *scale times the one factor with a k in it, which is returned (NULL when there isn't exactly one, scale is made either way) */
static pcas_ast_t *split_scale(pcas_ast_t *top, Symbol s, pcas_ast_t **scale) {
    pcas_ast_t *c, *g = NULL;

    *scale = ast_MakeInt(1);
    if(!isoptype(top, OP_MULT)) {
        if(has_symbol(top, s))
            return top;
        *scale = ast_MakeBinary(OP_MULT, *scale, ast_Copy(top));
        return NULL;
    }
    for(c = ast_ChildGet(top, 0); c != NULL; c = c->next) {
        if(!has_symbol(c, s))
            *scale = ast_MakeBinary(OP_MULT, *scale, ast_Copy(c));
        else if(g == NULL)
            g = c;
        else
            return NULL;
    }
    return g;
}

/* f as scale r^k with scale and r free of k: a 2^k, 3 a r^k, 2^k/3, a/2^k (r is 1/2). false when it isn't */
static bool geometric_form(pcas_ast_t *f, pcas_ast_t *k, pcas_ast_t **scale, pcas_ast_t **base) {
    pcas_ast_t *top = f, *bottom = NULL, *g, *r = NULL;
    Symbol s = k->op.symbol;

    *scale = *base = NULL;
    if(isoptype(f, OP_DIV)) {
        top = ast_ChildGet(f, 0);
        bottom = ast_ChildGet(f, 1);
    }
    if(bottom != NULL && has_symbol(bottom, s)) { /*a / 2^k*/
        if(has_symbol(top, s))
            return false;
        g = bottom;
        *scale = ast_Copy(top);
    } else {
        g = split_scale(top, s, scale);
        if(bottom != NULL) /*2^k / a*/
            *scale = ast_MakeBinary(OP_DIV, *scale, ast_Copy(bottom));
    }
    if(g != NULL)
        r = power_base(g, k);
    if(r == NULL) {
        ast_Cleanup(*scale);
        *scale = NULL;
        return false;
    }
    *base = ast_Copy(r);
    if(g == bottom)
        *base = ast_MakeBinary(OP_DIV, ast_MakeInt(1), *base);
    return true;
}

/* formula for the sum with k from a to b, b having a letter in it. NULL when f isn't a polynomial or r^k */
static pcas_ast_t *sum_formula(pcas_ast_t *f, pcas_ast_t *k, pcas_ast_t *a, pcas_ast_t *b) {
    pcas_ast_t *c[DEGREE_MAX + 1] = { NULL }, *total = NULL, *below, *r, *part, *base;
    int deg, j;

    if(f == NULL) /*oom*/
        return NULL;
    /* r^k: (r^(b+1) - r^a)/(r-1) */
    if(isoptype(f, OP_POW) && !has_symbol(ast_ChildGet(f, 0), k->op.symbol) && ast_Compare(ast_ChildGet(f, 1), k)) {
        base = ast_ChildGet(f, 0);
        return ast_MakeBinary(OP_DIV,
            ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(base), ast_MakeBinary(OP_ADD, ast_Copy(b), ast_MakeInt(1))),
                           ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_POW, ast_Copy(base), ast_Copy(a)))),
            ast_MakeBinary(OP_ADD, ast_Copy(base), ast_MakeInt(-1)));
    }
    if(geometric_form(f, k, &r, &base)) { /*a 2^k is a times the sum of 2^k*/
        part = ast_MakeBinary(OP_POW, base, ast_Copy(k));
        total = sum_formula(part, k, a, b);
        ast_Cleanup(part);
        if(total == NULL) {
            ast_Cleanup(r);
            return NULL;
        }
        return ast_MakeBinary(OP_MULT, r, total);
    }
    deg = coefficients(f, k, c);
    if(deg < 0)
        return NULL;
    below = ast_MakeBinary(OP_ADD, ast_Copy(a), ast_MakeInt(-1));
    total = ast_MakeInt(0);
    for(j = 0; j <= deg; j++) {
        r = power_sum(j, b);
        part = power_sum(j, below);
        part = ast_MakeBinary(OP_MULT, ast_Copy(c[j]), ast_MakeBinary(OP_ADD, r, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), part)));
        total = ast_MakeBinary(OP_ADD, total, part);
    }
    for(j = 0; j <= DEGREE_MAX; j++)
        ast_Cleanup(c[j]);
    ast_Cleanup(below);
    return total;
}

/* an index i would be the imaginary unit, so it's swapped for the first K..Z letter the command doesn't use */
static void index_i_as_letter(pcas_ast_t *a[4]) {
    pcas_ast_t *k;
    Symbol s;
    bool used;
    int j;

    if(a[1]->type != NODE_SYMBOL || a[1]->op.symbol != SYM_IMAG)
        return;
    for(s = SYM_K; s <= SYM_Z; s++) {
        used = false;
        for(j = 0; j < 4; j++)
            used |= has_symbol(a[j], s);
        if(!used)
            break;
    }
    if(s > SYM_Z || (k = ast_MakeSymbol(s)) == NULL)
        return;
    substitute(a[0], a[1], k);
    ast_Cleanup(a[1]);
    a[1] = k;
}

/* steps page, a finite run of terms: the term, then each one with k put in (6 or fewr), the answer follows */
static void terms_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *k, mp_small lo, mp_small hi, bool product) {
    pcas_ast_t *list, *at;
    mp_small i;

    if(hi - lo >= 6) {
        series_note_term(st, f, product ? "a1 * a2 * ..." : "a1 + a2 + ...");
        return;
    }
    list = ast_MakeOperator(product ? OP_MULT : OP_ADD);
    series_note_term(st, f, "k = lo, ..., hi");
    for(i = lo; i <= hi; i++) {
        at = ast_MakeInt(i);
        ast_ChildAppend(list, value_at(f, k->op.symbol, at));
        ast_Cleanup(at);
    }
    if(steps_expr(st, list) != NULL)
        steps_rule(&st->line[st->n - 1], product ? "a1 * a2 * ..." : "a1 + a2 + ...");
}

/* k in some exponent of e, geometric (3*2^k, a/2^k) */
static bool k_in_exponent(pcas_ast_t *e, pcas_ast_t *k) {
    pcas_ast_t *c;

    if(isoptype(e, OP_POW) && has_symbol(ast_ChildGet(e, 1), k->op.symbol))
        return true;
    if(e->type == NODE_OPERATOR)
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            if(k_in_exponent(c, k))
                return true;
    return false;
}

/* g is c k or k c with no k in c, c handed back */
static bool c_times_k(pcas_ast_t *g, pcas_ast_t *k, pcas_ast_t **c) {
    if(!isoptype(g, OP_MULT) || ast_ChildLength(g) != 2)
        return false;
    if(ast_Compare(ast_ChildGet(g, 1), k))
        *c = ast_ChildGet(g, 0);
    else if(ast_Compare(ast_ChildGet(g, 0), k))
        *c = ast_ChildGet(g, 1);
    else
        return false;
    return !has_symbol(*c, k->op.symbol);
}

/* the value of sum( or product( from its 4 pieces, NULL and a message when it can't. st gets the steps when there is one */
static pcas_ast_t *sum_value(pcas_ast_t **a, bool product, const char **message, steps_t *st) {
    pcas_ast_t *e = NULL, *c = NULL;
    mp_small lo, hi;

    series_head_k = product ? 0 : a[1]->op.symbol;
    series_head_lo = a[2];
    series_head_hi = a[3];
    if(inf_sign(a[3]) > 0) {
        if(product) {
            *message = "ends: numbers";
        } else {
            e = series_infinite_sum(a[0], a[1], a[2], message, st);
            if(e != NULL && !pcas_cancelled && is_ast_int(e, 0) == false && e->type != NODE_SYMBOL)
                simplify_canonical_form(e, CANONICAL_ALL);
        }
    } else if(series_whole_value(a[2], &lo) && series_whole_value(a[3], &hi)) {
        if(hi < lo)
            e = ast_MakeInt(product ? 1 : 0);
        else if(hi - lo >= TERMS_MAX)
            *message = "max 100 terms";
        else
            e = run_terms(a[0], a[1], lo, hi, product);
        if(e != NULL && st != NULL && hi >= lo)
            terms_note(st, a[0], a[1], lo, hi, product);
    } else if(product) {
        if(ast_Compare(a[0], a[1]) && is_ast_int(a[2], 1)) {
            e = ast_MakeUnary(OP_FACTORIAL, ast_Copy(a[3]));
            series_note_term(st, a[0], "k! = 1*2*...*k");
        } else if(!has_symbol(a[0], a[1]->op.symbol)) { /* c n - lo + 1 times */
            e = ast_MakeBinary(OP_POW, ast_Copy(a[0]), ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_ADD, ast_Copy(a[3]), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(a[2]))), ast_MakeInt(1)));
            simplify(e, SIMP_ALL);
            series_note_term(st, a[0], "c * c * ... * c");
        } else if(c_times_k(a[0], a[1], &c) && is_ast_int(a[2], 1)) { /* c k from 1 is c^n n! */
            e = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_POW, ast_Copy(c), ast_Copy(a[3])), ast_MakeUnary(OP_FACTORIAL, ast_Copy(a[3])));
            simplify(e, SIMP_ALL);
            series_note_term(st, a[0], "c k = c * k");
        } else {
            *message = "product: number ends or 1<=k<=n";
        }
    } else {
        e = sum_formula(a[0], a[1], a[2], a[3]);
        if(e == NULL) {
            *message = "term: poly in k to k^5 or r^k";
        } else {
            series_note_term(st, a[0], k_in_exponent(a[0], a[1]) ? "sum r^k = (r^(n + 1) - 1)/(r - 1)" : "sum k = n(n + 1)/2, ...");
            expand(e, EXP_ALL);
            simplify(e, SIMP_ALL);
        }
    }
    return e;
}

/* the 4 pieces of sum( or product( into a, n of them to clean up. NULL when they're all there, or what to say */
static const char *sum_args(char *src, bool product, pcas_ast_t *a[4], int *n) {
    pcas_error_t err = E_SUCCESS;
    const char *why;

    *n = args_read_forms(src, a, 4, 1, FORM_POINTS, &why, &err);
    if(*n == 4)
        index_i_as_letter(a);
    if(*n == 4 && a[1]->type == NODE_SYMBOL && a[1]->op.symbol >= SYM_A && a[1]->op.symbol <= SYM_Z)
        return NULL;
    if(*n < 0)
        return why != NULL ? why : error_text[err];
    return product ? "product(f, a<=k<=b)" : "sum(f, a<=k<=b)";
}

/* sum or product, whichever the build has */
static bool named(const char *cmd) {
    if(cmd == NULL)
        return false;
#ifndef FLX_NO_SUM
    if(strcmp(cmd, "sum") == 0)
        return true;
#endif
#ifndef FLX_NO_PRODUCT
    if(strcmp(cmd, "product") == 0)
        return true;
#endif
    return false;
}

/* the steps page for sum( or product( src: its own test or formula in front of the answer. NULL when it opened, or what to say */
const char *series_sum_work(const char *cmd, char *src) {
    pcas_ast_t *a[4] = { NULL }, *e;
    const char *message = NULL, *why;
    steps_t *st;
    step_t *last;
    bool product = cmd[0] == 'p';
    int n, i;

    why = sum_args(src, product, a, &n);
    if(why == NULL) {
        why = "no steps";
        st = work_prepare();
        e = sum_value(a, product, &message, st);
        if(e != NULL && !pcas_cancelled && st->n > 0) {
            simplify_canonical_form(e, CANONICAL_ALL);
            if(steps_expr(st, e) != NULL) {
                steps_shown(st);
                why = work_open_prepared();
            }
        } else {
            if(message != NULL && st->n > 0 && !pcas_cancelled) { /* a number to some *dih*gits takes the place of what the test meant */
                last = &st->line[st->n - 1];
                if(last->rules[1] != NULL)
                    last->rules[1] = message;
                else
                    steps_rule(last, message);
                steps_shown(st);
                why = work_open_prepared();
            } else if(message != NULL) { /* why it can't, like "ends: numbers" */
                why = message;
            }
            ast_Cleanup(e);
        }
        if(why != NULL)
            steps_free(st);
    }
    for(i = 0; i < n; i++)
        ast_Cleanup(a[i]);
    return why;
}

bool series_sum_run(const char *cmd, char *src) {
    pcas_ast_t *a[4] = { NULL }, *e = NULL, *shown;
    const char *message;
    bool product;
    ans_t *out = NULL;
    clock_t start;
    int n, i;

    if(!named(cmd))
        return false;
    product = cmd[0] == 'p';
    message = sum_args(src, product, a, &n);
    if(message != NULL) {
        push_ans(NULL, message, 0);
        for(i = 0; i < n; i++)
            ast_Cleanup(a[i]);
        return true;
    }

    start = clock();
    e = sum_value(a, product, &message, NULL);
    if(e != NULL && !pcas_cancelled) {
        simplify_canonical_form(e, CANONICAL_ALL);
        shown = pcas_cancelled ? NULL : ast_Copy(e);
        if(shown != NULL && !pcas_cancelled) /*a copy that ran out of memory is a branch short*/
            out = ans_expr(shown, false);
        else
            ast_Cleanup(shown);
    }
    if(pcas_cancelled && out == NULL)
        message = pcas_oom ? "no memory" : "break";
    push_ans(out, message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
    ast_Cleanup(e);
    for(i = 0; i < n; i++)
        ast_Cleanup(a[i]);
    return true;
}

#endif
