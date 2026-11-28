#include "series.h"

#include "app.h"
#include "args.h"
#include "calc1.h"
#include "settings.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/parser.h"
#include "engine/cas/cas.h"
#include "engine/cas/derivative.h"
#include "render/draw.h"

/* sum(f, k, a, b) and product(f, k, a, b) */

#define TERMS_MAX 100 /* each one is a substitute and a simplify */
#define DEGREE_MAX 3 /* highest power with a sum formula */

/* e as a whole number once simplified, false when it isn't one */
static bool whole_value(pcas_ast_t *e, mp_small *n) {
    pcas_ast_t *c = ast_Copy(e);
    bool ok;

    if(c == NULL) /* oom */
        return false;
    simplify(c, SIMP_ALL);
    ok = whole_number(c, n);
    ast_Cleanup(c);
    return ok;
}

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
    default:
        return ast_MakeBinary(OP_POW, half, ast_MakeInt(2));
    }
}

/* f as c0 + c1 k + c2 k^2 + c3 k^3 in c[], from the derivatives at 0. returns the degree, -1 when it's not a polynomial that small */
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

/* formula for the sum with k from a to b, b having a letter in it. NULL when f isn't a polynomial or r^k */
static pcas_ast_t *sum_formula(pcas_ast_t *f, pcas_ast_t *k, pcas_ast_t *a, pcas_ast_t *b) {
    pcas_ast_t *c[DEGREE_MAX + 1] = { NULL }, *total = NULL, *below, *r, *part, *base;
    int deg, j;

    /* r^k: (r^(b+1) - r^a)/(r-1) */
    if(isoptype(f, OP_POW) && !has_symbol(ast_ChildGet(f, 0), k->op.symbol) && ast_Compare(ast_ChildGet(f, 1), k)) {
        base = ast_ChildGet(f, 0);
        return ast_MakeBinary(OP_DIV,
            ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(base), ast_MakeBinary(OP_ADD, ast_Copy(b), ast_MakeInt(1))),
                           ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_POW, ast_Copy(base), ast_Copy(a)))),
            ast_MakeBinary(OP_ADD, ast_Copy(base), ast_MakeInt(-1)));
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

#define DIGITS_RING 16 /* history keeps the message pointer, one buffer per entry that can be on screen */

/* "converges, about 1.202057" with n *dih*gits, in a buffer that lasts as long as the history entry */
static const char *converges(double v, int n) {
    static char ring[DIGITS_RING][40];
    static int next;
    char *t = ring[next++ % DIGITS_RING];

    snprintf(t, sizeof ring[0], "converges, about %.*g", n, v);
    return t;
}

/* terms from, from + 1, ... of f added to *total, the last one in *last. false when one isn't a number */
static bool add_terms(pcas_ast_t *f, pcas_ast_t *k, mp_small from, int count, double *total, double *last) {
    pcas_ast_t *at;
    mp_small i;
    bool ok = true;

    for(i = from; i < from + count && ok && !pcas_check(); i++) {
        at = ast_MakeInt(i);
        ok = float_at(f, k, at, last);
        ast_Cleanup(at);
        *total += *last;
    }
    return ok;
}

/* inf for a positive sign, -inf for a negative one, dne for 0 */
static pcas_ast_t *run_off(double sign) {
    if(sign > 0)
        return ast_MakeSymbol(SYM_INF);
    return sign < 0 ? ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeSymbol(SYM_INF)) : ast_MakeSymbol(SYM_DNE);
}

/* f at k + 1 over f, worked out */
static pcas_ast_t *step_ratio(pcas_ast_t *f, pcas_ast_t *k) {
    pcas_ast_t *next = ast_MakeBinary(OP_ADD, ast_Copy(k), ast_MakeInt(1)), *at = value_at(f, k->op.symbol, next), *r;

    ast_Cleanup(next);
    r = ast_MakeBinary(OP_DIV, at, ast_Copy(f)); /* NULL on oom, so is the simplify */
    simplify(r, SIMP_ALL);
    return r;
}

/* the limit of f as k goes to inf, worked out, new */
static pcas_ast_t *limit_inf(pcas_ast_t *f, pcas_ast_t *k) {
    pcas_ast_t *l = ast_MakeOperator(OP_LIMIT);

    if(l == NULL)
        return NULL;
    ast_ChildAppend(l, ast_Copy(f));
    ast_ChildAppend(l, ast_Copy(k));
    ast_ChildAppend(l, ast_MakeSymbol(SYM_INF));
    simplify(l, SIMP_ALL);
    return l;
}

/* |f| going to 0, which an alternating series needs. the limit of |f| doesn't come out with the sign flipper in it, so it's f at 1e3 and 1e6 (less than 0.7 of it and under 0.2) */
static bool terms_shrink(pcas_ast_t *f, pcas_ast_t *k) {
    pcas_ast_t *at = ast_MakeInt(1000);
    double near, far;
    bool ok = float_at(f, k, at, &near);

    ast_Cleanup(at);
    at = ast_MakeInt(1000000);
    ok = ok && float_at(f, k, at, &far);
    ast_Cleanup(at);
    return ok && fabs(far) < 0.7 * fabs(near) && fabs(far) < 0.2;
}

/* the H(m) of 1 + 1/2 + ... + 1/m, 0 for m = 0 */
static pcas_ast_t *harmonic(mp_small m) {
    pcas_ast_t *h = ast_MakeInt(0);
    mp_small i;

    for(i = 1; i <= m; i++)
        h = ast_MakeBinary(OP_ADD, h, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(i)));
    simplify(h, SIMP_ALL);
    return h;
}

/* c/(k - r) terms with a whole r below the first k, which telescope when the c's add up to 0: minus the sum of c H(a - 1 - r). NULL when it isn't that, *diverges when the c's don't add to 0 */
static pcas_ast_t *telescoping(pcas_ast_t *f, pcas_ast_t *k, mp_small lo, bool *diverges) {
    pcas_ast_t *top, *bottom, *parts, *t, *q, *w, *sign, *den, *slope, *zero, *b, *c, *sum, *total, *total_c;
    mp_small m;
    bool ok = true;

    simplify(f, SIMP_ALL);
    if(!isoptype(f, OP_DIV))
        return NULL;
    top = ast_ChildGet(f, 0);
    bottom = ast_ChildGet(f, 1);
    if((parts = partial_sum(top, bottom, k->op.symbol)) == NULL)
        return NULL;
    sum = isoptype(parts, OP_ADD) ? parts : NULL;
    total = ast_MakeInt(0);
    total_c = ast_MakeInt(0);
    zero = ast_MakeInt(0);
    for(t = sum != NULL ? ast_ChildGet(sum, 0) : parts; t != NULL && ok && !pcas_cancelled; t = sum != NULL ? t->next : NULL) {
        q = t; /* a term is c/(k - r), or minus that, or a number times it */
        sign = ast_MakeInt(1);
        if(isoptype(t, OP_MULT)) {
            for(q = ast_ChildGet(t, 0); q != NULL && !(isoptype(q, OP_DIV) && has_symbol(q, k->op.symbol)); q = q->next)
                ;
            for(w = ast_ChildGet(t, 0); w != NULL; w = w->next)
                if(w != q)
                    sign = ast_MakeBinary(OP_MULT, sign, ast_Copy(w));
        }
        den = q != NULL && isoptype(q, OP_DIV) ? ast_ChildGet(q, 1) : NULL;
        slope = den != NULL ? slope_of(den, k) : NULL; /* a in a k + b */
        b = den != NULL ? value_at(den, k->op.symbol, zero) : NULL;
        if(slope == NULL || b == NULL || has_symbol(slope, k->op.symbol)) {
            ok = false;
            ast_Cleanup(sign);
        } else {
            c = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, sign, ast_Copy(ast_ChildGet(q, 0))), ast_Copy(slope)); /* c/a over k + b/a */
            b = ast_MakeBinary(OP_ADD, ast_MakeInt(lo - 1), ast_MakeBinary(OP_DIV, b, ast_Copy(slope))); /* lo - 1 - r, the H index */
            simplify(c, SIMP_ALL);
            simplify(b, SIMP_ALL);
            if(!whole_value(b, &m) || m < 0 || m > TERMS_MAX) { /* a pole at or past the first k */
                ok = false;
            } else {
                total_c = ast_MakeBinary(OP_ADD, total_c, ast_Copy(c));
                total = ast_MakeBinary(OP_ADD, total, ast_MakeBinary(OP_MULT, c, harmonic(m)));
                c = NULL;
            }
            ast_Cleanup(c);
        }
        ast_Cleanup(slope);
        ast_Cleanup(b);
    }
    ast_Cleanup(zero);
    ast_Cleanup(parts);
    simplify(total_c, SIMP_ALL);
    if(ok && !is_ast_int(total_c, 0)) {
        *diverges = true;
        ok = false;
    }
    ast_Cleanup(total_c);
    if(!ok) {
        ast_Cleanup(total);
        return NULL;
    }
    total = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), total);
    simplify(total, SIMP_ALL);
    return total;
}

/* f k^p settling on a number that isn't 0 for a p from 1 to 8 makes it a 1/k^p kind: 1 or under runs off, over 1 converges. the value for c/k^p with an even p, else a few thousand terms and the tail (text in *message). NULL when it isn't that kind */
static pcas_ast_t *p_series(pcas_ast_t *f, pcas_ast_t *k, mp_small lo, const char **message) {
    static const int zeta[] = { 6, 90, 945, 9450 }; /* zeta(2) is pi^2/6, zeta(4) pi^4/90 */
    pcas_ast_t *g, *l = NULL, *v, *part;
    double L = 0, total = 0, term = 0;
    int q, i;
    bool exact = false;

    for(q = 1; q <= 16 && !pcas_cancelled; q++) { /* p is q over 2, so 1/sqrt(k) is there too */
        g = ast_MakeBinary(OP_MULT, ast_Copy(f), ast_MakeBinary(OP_POW, ast_Copy(k), ast_MakeBinary(OP_DIV, ast_MakeInt(q), ast_MakeInt(2))));
        if(g == NULL) /* oom */
            break;
        simplify(g, SIMP_ALL);
        exact = !has_symbol(g, k->op.symbol); /* c/k^p on the nose, l is the c */
        if(exact) {
            l = g;
        } else {
            l = limit_inf(g, k);
            ast_Cleanup(g);
        }
        if(l != NULL && !has_operator(l, OP_LIMIT) && inf_sign(l) == 0 && !is_ast_int(l, 0) && approx_double(l, &L))
            break;
        ast_Cleanup(l);
        l = NULL;
    }
    if(l == NULL)
        return NULL;
    if(q <= 2) { /* p of 1 or less */
        ast_Cleanup(l);
        return run_off(L);
    }
    if(exact && q % 4 == 0 && q <= 16 && lo >= 1) { /* c (zeta(p) - the terms below lo) for an even p */
        part = ast_MakeInt(0);
        for(i = 1; i < lo; i++)
            part = ast_MakeBinary(OP_ADD, part, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeBinary(OP_POW, ast_MakeInt(i), ast_MakeInt(q / 2))));
        v = ast_MakeBinary(OP_MULT, l, ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_POW, ast_MakeSymbol(SYM_PI), ast_MakeInt(q / 2)), ast_MakeInt(zeta[q / 4 - 1])),
                           ast_MakeBinary(OP_MULT, ast_MakeInt(-1), part)));
        simplify(v, SIMP_ALL);
        return v;
    }
    ast_Cleanup(l);
    if(add_terms(f, k, lo, 2000, &total, &term) && !pcas_cancelled) { /* then the tail as L times the integral of 1/k^p past them */
        total += L * pow(lo + 2000, 1 - q / 2.0) / (q / 2.0 - 1);
        *message = converges(total, 7);
    }
    return NULL;
}

/* sum(f, k, lo, inf): the geometric ones, the telescoping rational ones, 1/k^p, and what the n-th term, ratio and a few thousand terms say. the value, inf, -inf or dne, or NULL with a message */
static pcas_ast_t *infinite_sum(pcas_ast_t *f, pcas_ast_t *k, pcas_ast_t *first, const char **message) {
    pcas_ast_t *r, *l, *v, *p;
    mp_small lo, i;
    double rv, lv, total, term = 0;
    bool diverges = false, ok = true;

    if(!whole_value(first, &lo)) {
        *message = "the first k has to be a whole number";
        return NULL;
    }
    if(!has_symbol(f, k->op.symbol)) { /* the same number every time */
        simplify(f, SIMP_ALL);
        return is_ast_int(f, 0) ? ast_MakeInt(0) : ast_MakeSymbol(SYM_INF);
    }
    r = step_ratio(f, k);
    if(r == NULL) /* oom */
        return NULL;
    if(!has_symbol(r, k->op.symbol) && approx_double(r, &rv)) { /* geometric: f(a)/(1 - r) */
        if(fabs(rv) >= 1 - 1e-12) { /* runs off the way the first term points, or flips sign each time */
            ast_Cleanup(r);
            p = ast_MakeInt(lo);
            v = value_at(f, k->op.symbol, p);
            ast_Cleanup(p);
            rv = rv > 0 && v != NULL && approx_double(v, &lv) ? lv : 0;
            ast_Cleanup(v);
            return run_off(rv);
        }
        p = ast_MakeInt(lo);
        v = value_at(f, k->op.symbol, p);
        ast_Cleanup(p);
        v = ast_MakeBinary(OP_DIV, v, ast_MakeBinary(OP_ADD, ast_MakeInt(1), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), r)));
        simplify(v, SIMP_ALL);
        return v;
    }
    ast_Cleanup(r);
    if((v = telescoping(f, k, lo, &diverges)) != NULL)
        return v;
    if(diverges)
        return ast_MakeSymbol(SYM_INF);
    if((v = p_series(f, k, lo, message)) != NULL || *message != NULL || pcas_cancelled)
        return v;
    l = limit_inf(f, k); /* the n-th term test, a nonzero limit runs off to inf or -inf */
    if(l != NULL && !has_operator(l, OP_LIMIT) && !(approx_double(l, &lv) && fabs(lv) < 1e-12)) {
        if(inf_sign(l) != 0)
            lv = inf_sign(l);
        else if(!approx_double(l, &lv))
            lv = 0;
        ast_Cleanup(l);
        return run_off(lv);
    }
    ast_Cleanup(l);
    r = step_ratio(f, k); /* the ratio test, then the terms for the number */
    if(r == NULL) /* oom */
        return NULL;
    v = ast_MakeUnary(OP_ABS, ast_Copy(r));
    l = limit_inf(v, k);
    ast_Cleanup(v);
    if(l != NULL && approx_double(l, &lv) && lv > 1 + 1e-9) { /* terms grow, one way when the ratio stays positive */
        ast_Cleanup(l);
        l = limit_inf(r, k);
        lv = l != NULL && approx_double(l, &lv) && lv > 0 ? lv : 0;
        ast_Cleanup(l);
        ast_Cleanup(r);
        if(lv > 0) {
            p = ast_MakeInt(lo);
            v = value_at(f, k->op.symbol, p);
            ast_Cleanup(p);
            lv = v != NULL && approx_double(v, &rv) ? rv : 0;
            ast_Cleanup(v);
        }
        return run_off(lv);
    }
    if(l != NULL && approx_double(l, &lv) && lv < 0.9) { /* converges. terms from the ratio so 2^k never overflows */
        ast_Cleanup(l);
        total = 0;
        for(i = lo; ok && i < lo + 8; i++) { /* the first terms one by one, exact (1/k! isn't a float and a 0 term would break the ratio) */
            p = ast_MakeInt(i);
            v = value_at(f, k->op.symbol, p);
            ast_Cleanup(p);
            ok = v != NULL && approx_double(v, &term);
            ast_Cleanup(v);
            total += term;
        }
        for(; ok && i < lo + 5000 && fabs(term) > 1e-14 * fabs(total) && !pcas_check(); i++) { /* then each from the one before */
            p = ast_MakeInt(i - 1);
            ok = float_at(r, k, p, &rv);
            ast_Cleanup(p);
            term *= rv;
            total += term;
        }
        ast_Cleanup(r);
        if(ok) {
            *message = converges(total, 7);
            return NULL;
        }
    } else {
        ast_Cleanup(l);
        l = limit_inf(r, k); /* the ratio with its sign, -1 and terms going to 0 is an alternating series */
        ast_Cleanup(r);
        if(l != NULL && approx_double(l, &lv) && fabs(lv + 1) < 1e-9) {
            ast_Cleanup(l);
            if(!terms_shrink(f, k)) /* partial sums bounce around */
                return ast_MakeSymbol(SYM_DNE);
            total = 0;
            if(add_terms(f, k, lo, 6000, &total, &term) && !pcas_cancelled) { /* the mean of two partial sums in a row is the limit to a few more *dih*gits */
                *message = converges(total - term / 2, 6);
                return NULL;
            }
            l = NULL;
        }
        ast_Cleanup(l);
    }
    *message = "can't tell, no test here settles it";
    return NULL;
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

bool series_run(const char *cmd, char *src, box_t *in) {
    pcas_ast_t *a[4] = { NULL }, *e = NULL;
    pcas_error_t err = E_SUCCESS;
    const char *message = NULL;
    bool product;
    box_t *out = NULL;
    clock_t start;
    mp_small lo, hi;
    int n, i;

    if(cmd == NULL || (strcmp(cmd, "sum") != 0 && strcmp(cmd, "product") != 0))
        return false;
    product = cmd[0] == 'p';
    n = args_read(src, a, 4, &err);
    if(n == 4)
        index_i_as_letter(a);
    if(n != 4 || a[1]->type != NODE_SYMBOL || a[1]->op.symbol < SYM_A || a[1]->op.symbol > SYM_Z) {
        push(in, NULL, n < 0 ? error_text[err] : product ? "product(f, k, from, to)" : "sum(f, k, from, to)", 0);
        for(i = 0; i < n; i++)
            ast_Cleanup(a[i]);
        return true;
    }

    start = clock();
    if(inf_sign(a[3]) > 0) {
        if(product) {
            message = "product needs numbers at both ends";
        } else {
            e = infinite_sum(a[0], a[1], a[2], &message);
            if(e != NULL && !pcas_cancelled && is_ast_int(e, 0) == false && e->type != NODE_SYMBOL)
                simplify_canonical_form(e, CANONICAL_ALL);
        }
    } else if(whole_value(a[2], &lo) && whole_value(a[3], &hi)) {
        if(hi < lo)
            e = ast_MakeInt(product ? 1 : 0);
        else if(hi - lo >= TERMS_MAX)
            message = "up to 100 terms, a letter for the last one gives a formula";
        else
            e = run_terms(a[0], a[1], lo, hi, product);
    } else if(product) {
        if(ast_Compare(a[0], a[1]) && is_ast_int(a[2], 1))
            e = ast_MakeUnary(OP_FACTORIAL, ast_Copy(a[3]));
        else
            message = "product needs numbers at both ends, or product(k,k,1,n)";
    } else {
        e = sum_formula(a[0], a[1], a[2], a[3]);
        if(e == NULL)
            message = "the term has to be a polynomial in k up to k^3, or r^k";
        else {
            expand(e, EXP_ALL);
            simplify(e, SIMP_ALL);
        }
    }
    if(e != NULL && !pcas_cancelled) {
        simplify_canonical_form(e, CANONICAL_ALL);
        out = layout_build(e, &draw_font);
    }
    if(pcas_cancelled && out == NULL)
        message = pcas_oom ? "out of memory" : "cancelled";
    push(in, out, message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
    ast_Cleanup(e);
    for(i = 0; i < n; i++)
        ast_Cleanup(a[i]);
    return true;
}
