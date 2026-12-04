#include "core/commands/series.h"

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

/* "converges: about 1.202057" with n *dih*gits, in a buffer that lasts as long as the history entry */
static const char *converges(double v, int n) {
    static char ring[DIGITS_RING][40];
    static int next;
    char *t = ring[next++ % DIGITS_RING];

    strcpy(t, "converges: about ");
    num_text(v, n, t + 17);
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

/* |f| at k = 200 and 2000 from f at 20 and the ratio, for terms like (-3)^k/3^k whose pieces overflow a float */
static bool shrink_by_ratio(pcas_ast_t *f, pcas_ast_t *k, double *near, double *far) {
    pcas_ast_t *at = ast_MakeInt(20), *e = value_at(f, k->op.symbol, at), *r = step_ratio(f, k);
    double a = 0, rv;
    int i;
    bool ok = e != NULL && r != NULL && approx_double(e, &a);

    ast_Cleanup(at);
    ast_Cleanup(e);
    *near = *far = fabs(a);
    for(i = 20; ok && i < 2000 && !pcas_check(); i++) {
        at = ast_MakeInt(i);
        ok = float_at(r, k, at, &rv);
        ast_Cleanup(at);
        *far *= fabs(rv);
        if(i == 199)
            *near = *far;
    }
    ast_Cleanup(r);
    return ok;
}

/* |f| going to 0, which an alternating series needs. the limit of |f| doesn't come out with the sign flipper in it, so it's f at 1e3 and 1e6 (less than 0.7 of the first and under 0.2) */
static bool terms_shrink(pcas_ast_t *f, pcas_ast_t *k) {
    pcas_ast_t *at = ast_MakeInt(1000);
    double near, far;
    bool ok = float_at(f, k, at, &near);

    ast_Cleanup(at);
    at = ast_MakeInt(1000000);
    ok = ok && float_at(f, k, at, &far);
    ast_Cleanup(at);
    if(!ok || !isfinite(near) || !isfinite(far) || near == 0 || far == 0) /* a float that overflawed on the way gives nan or 0 */
        ok = shrink_by_ratio(f, k, &near, &far);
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

/* f k^p settling on a number that isn't 0 for a p from 1 to 8 makes it a 1/k^p kind: 1 or under runs off, over 1 converges. the value for c/k^p with an even p, else a few thousand terms and the tail (text in *message). NULL when it isn't that kind, *twice_p is 2p once it is */
static pcas_ast_t *p_series(pcas_ast_t *f, pcas_ast_t *k, mp_small lo, const char **message, int *twice_p) {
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
    *twice_p = q;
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

/* the terms of f from lo added into *total, the last one in *term. the first 8 exact (1/k! isn't a float and a 0 term would break the ratio), then each from the one before by r so 2^k and (-3)^k/3^k never overflow. early stops once a term is under 1e-14 of the total */
static bool ratio_terms(pcas_ast_t *f, pcas_ast_t *r, pcas_ast_t *k, mp_small lo, int most, bool early, double *total, double *term) {
    pcas_ast_t *at, *v;
    double rv;
    mp_small i;
    bool ok = true;

    *total = *term = 0;
    for(i = lo; ok && i < lo + 8 && i < lo + most; i++) {
        at = ast_MakeInt(i);
        v = value_at(f, k->op.symbol, at);
        ast_Cleanup(at);
        ok = v != NULL && approx_double(v, term);
        ast_Cleanup(v);
        *total += *term;
    }
    for(; ok && i < lo + most && !(early && fabs(*term) <= 1e-14 * fabs(*total)) && !pcas_check(); i++) {
        at = ast_MakeInt(i - 1);
        ok = float_at(r, k, at, &rv);
        ast_Cleanup(at);
        *term *= rv;
        *total += *term;
    }
    return ok && isfinite(*total);
}

/* integral of f from k = from to inf worked out, NULL when it stays an integral */
static pcas_ast_t *improper_from(pcas_ast_t *f, pcas_ast_t *k, long from) {
    pcas_ast_t *e = ast_MakeOperator(OP_INTEGRAL);

    if(e == NULL)
        return NULL;
    ast_ChildAppend(e, ast_Copy(f));
    ast_ChildAppend(e, ast_Copy(k));
    ast_ChildAppend(e, ast_MakeInt(from));
    ast_ChildAppend(e, ast_MakeSymbol(SYM_INF));
    simplify(e, SIMP_ALL);
    if(pcas_cancelled || has_operator(e, OP_INTEGRAL)) {
        ast_Cleanup(e);
        return NULL;
    }
    return e;
}

/* terms positive and shrinkign at 3 spots past lo (the integral test needs that), the first few can wobble like ln(k)/k^2 */
static bool positive_shrinking(pcas_ast_t *f, pcas_ast_t *k, long lo) {
    static const long step[3] = { 20, 200, 2000 };
    double v[3];
    pcas_ast_t *at;
    int i;
    bool ok = true;

    for(i = 0; i < 3 && ok; i++) {
        at = ast_MakeInt(lo + step[i]);
        ok = float_at(f, k, at, &v[i]) && v[i] > 0 && (i == 0 || v[i] < v[i - 1]);
        ast_Cleanup(at);
    }
    return ok;
}

/* the integral test, 1/(k ln(k)) *dih*verges and 1/(k ln(k)^2) doesn't. inf, or NULL with *message set when it converges (the number from 200 terms and the integral after them) */
static pcas_ast_t *integral_test(pcas_ast_t *f, pcas_ast_t *k, long lo, const char **message) {
    pcas_ast_t *e, *at;
    double total = 0, tail, v = 0, last = 0;
    long i;
    bool ok = true;

    if(!positive_shrinking(f, k, lo) || (e = improper_from(f, k, lo)) == NULL)
        return NULL;
    if(inf_sign(e) > 0) {
        ast_Cleanup(e);
        return ast_MakeSymbol(SYM_INF);
    }
    ok = approx_double(e, &tail);
    ast_Cleanup(e);
    if(!ok)
        return NULL;
    for(i = lo; i < lo + 200 && ok && !pcas_check(); i++) {
        at = ast_MakeInt(i);
        ok = float_at(f, k, at, &v);
        ast_Cleanup(at);
        total += v;
        last = v;
    }
    e = ok && isfinite(total) ? improper_from(f, k, lo + 200) : NULL;
    if(e != NULL && approx_double(e, &tail)) /* what is left after the 200 is about its integral and half the next term */
        *message = converges(total + tail + last / 2, 4);
    else
        *message = "converges: integral test";
    ast_Cleanup(e);
    return NULL;
}

static Symbol head_k; /* the sigma over the term on a sum page: k = head_lo to head_hi, 0 on a product. set by sum_value */
static pcas_ast_t *head_lo, *head_hi;

/* steps page: the term with the rule on it, NULL (and nothing added) when st is NULL or a line is there alredy. rule strings stay as pointers, so literals */
static step_t *note_term(steps_t *st, pcas_ast_t *f, const char *rule) {
    step_t *l;

    if(st == NULL || st->n > 0)
        return NULL;
    l = steps_expr(st, ast_Copy(f));
    if(l != NULL && head_k != 0) {
        st->sum_var = (char)head_k;
        st->sum_lo = ast_Copy(head_lo);
        st->sum_hi = ast_Copy(head_hi);
    }
    steps_rule(l, rule);
    return l;
}

/* the next line is left rel right (rel 0 is =, < > or l g). takes both. a NULL after just frees them */
static step_t *note_eq(steps_t *st, step_t *after, const char *rule, pcas_ast_t *left, pcas_ast_t *right, char rel) {
    step_t *l;

    if(after == NULL) {
        ast_Cleanup(left);
        ast_Cleanup(right);
        return NULL;
    }
    if(rule != NULL)
        steps_rule(after, rule);
    l = steps_eq(st, left, right);
    if(l != NULL)
        l->eq[0].rel = rel;
    return l;
}

/* key = value as the next line, rule on the one before */
static step_t *note_key(steps_t *st, step_t *after, const char *rule, Symbol key, pcas_ast_t *value) {
    return note_eq(st, after, rule, ast_MakeSymbol(key), value, 0);
}

/* the next line is just e, as it's written, with the rule on the one before. takes e */
static step_t *note_expr(steps_t *st, step_t *after, const char *rule, pcas_ast_t *e) {
    step_t *l;

    if(after == NULL) {
        ast_Cleanup(e);
        return NULL;
    }
    steps_rule(after, rule);
    l = steps_expr(st, e);
    if(l != NULL)
        l->as_is = true;
    return l;
}

/* sum(f, k, lo, inf): the geometric ones, the telescoping rational ones, 1/k^p, and what the n-th term, ratio and a few thousand terms say. the value, inf, -inf or dne, or NULL with a message */
static pcas_ast_t *infinite_sum(pcas_ast_t *f, pcas_ast_t *k, pcas_ast_t *first, const char **message, steps_t *st) {
    pcas_ast_t *r, *l, *v, *p;
    mp_small lo;
    double rv, lv, total, term = 0;
    bool diverges = false;
    int twice_p = 0;
    step_t *line;

    if(!whole_value(first, &lo)) {
        *message = "from: whole number";
        return NULL;
    }
    if(!has_symbol(f, k->op.symbol)) { /* the same number every time */
        note_term(st, f, "c + c + c + ...");
        simplify(f, SIMP_ALL);
        return is_ast_int(f, 0) ? ast_MakeInt(0) : ast_MakeSymbol(SYM_INF);
    }
    r = step_ratio(f, k);
    if(r == NULL) /* oom */
        return NULL;
    if(!has_symbol(r, k->op.symbol) && approx_double(r, &rv)) { /* geometric: f(a)/(1 - r) */
        p = ast_MakeInt(lo);
        v = value_at(f, k->op.symbol, p);
        ast_Cleanup(p);
        line = note_key(st, note_term(st, f, "r = a(k+1)/a(k)"), NULL, SYM_R, ast_Copy(r));
        if(fabs(rv) >= 1 - 1e-12) { /* runs off the way the first term points, or flips sign each time */
            steps_rule(line, "|r| >= 1");
            ast_Cleanup(r);
            rv = rv > 0 && v != NULL && approx_double(v, &lv) ? lv : 0;
            ast_Cleanup(v);
            return run_off(rv);
        }
        v = ast_MakeBinary(OP_DIV, v, ast_MakeBinary(OP_ADD, ast_MakeInt(1), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), r)));
        note_expr(st, line, "|r| < 1: a/(1 - r)", ast_Copy(v));
        simplify(v, SIMP_ALL);
        return v;
    }
    ast_Cleanup(r);
    if((v = telescoping(f, k, lo, &diverges)) != NULL) {
        note_term(st, f, "a(k) = g(k) - g(k+1)");
        return v;
    }
    if(diverges) {
        note_term(st, f, "a(k) = g(k) - g(k+1), g runs off");
        return ast_MakeSymbol(SYM_INF);
    }
    if((v = p_series(f, k, lo, message, &twice_p)) != NULL || *message != NULL || pcas_cancelled) {
        if(!pcas_cancelled && twice_p > 0) { /* p = 2, 2 > 1 */
            p = twice_p % 2 == 0 ? ast_MakeInt(twice_p / 2) : ast_MakeBinary(OP_DIV, ast_MakeInt(twice_p), ast_MakeInt(2));
            line = note_key(st, note_term(st, f, "c/k^p"), NULL, SYM_P, ast_Copy(p));
            note_eq(st, line, twice_p > 2 ? "p > 1" : "p <= 1", p, ast_MakeInt(1), twice_p > 2 ? '>' : 'l');
        }
        return v;
    }
    l = limit_inf(f, k); /* the n-th term test, a nonzero limit runs off to inf or -inf */
    if(l != NULL && !has_operator(l, OP_LIMIT) && !(l->type == NODE_SYMBOL && l->op.symbol == SYM_DNE) && !(approx_double(l, &lv) && fabs(lv) < 1e-12)) {
        steps_rule(note_key(st, note_term(st, f, "lim a(k)"), NULL, SYM_L, ast_Copy(l)), "L != 0");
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
        line = note_key(st, note_term(st, f, "lim |a(k+1)/a(k)|"), NULL, SYM_R, ast_Copy(l));
        note_eq(st, line, "r > 1", ast_Copy(l), ast_MakeInt(1), '>');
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
        line = note_key(st, note_term(st, f, "lim |a(k+1)/a(k)|"), NULL, SYM_R, ast_Copy(l));
        note_eq(st, line, "r < 1", ast_Copy(l), ast_MakeInt(1), '<');
        ast_Cleanup(l);
        if(ratio_terms(f, r, k, lo, 5000, true, &total, &term) && !pcas_cancelled) {
            ast_Cleanup(r);
            *message = converges(total, 7);
            return NULL;
        }
    } else {
        ast_Cleanup(l);
        l = limit_inf(r, k); /* the ratio with its sign, -1 and terms going to 0 is an alternating series */
        if(l != NULL && approx_double(l, &lv) && fabs(lv + 1) < 1e-9) {
            ast_Cleanup(l);
            if(!terms_shrink(f, k)) { /* partial sums bounce around */
                note_term(st, f, "(-1)^k b(k), b(k) -/-> 0");
                ast_Cleanup(r);
                return ast_MakeSymbol(SYM_DNE);
            }
            note_term(st, f, "(-1)^k b(k), b(k) -> 0");
            if(ratio_terms(f, r, k, lo, 6000, false, &total, &term) && !pcas_cancelled) { /* the mean of two partial sums in a row is the limit to a few more *dih*gits */
                ast_Cleanup(r);
                *message = converges(total - term / 2, 6);
                return NULL;
            }
            l = NULL;
        }
        ast_Cleanup(l);
    }
    ast_Cleanup(r);
    if((v = integral_test(f, k, lo, message)) != NULL || *message != NULL || pcas_cancelled) {
        if(!pcas_cancelled)
            note_term(st, f, "sum <=> int a(k) dk");
        return v;
    }
    *message = "undecided";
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

/* 1 for a series that adds up, 0 for one that doesn't, -1 when no test here settles it */
static int ends_converge(pcas_ast_t *g, pcas_ast_t *k, pcas_ast_t *first) {
    const char *message = NULL;
    pcas_ast_t *v = infinite_sum(g, k, first, &message, NULL);
    int verdict;

    if(v == NULL)
        verdict = message != NULL && strncmp(message, "converges", 9) == 0 ? 1 : -1;
    else
        verdict = inf_sign(v) != 0 || (v->type == NODE_SYMBOL && v->op.symbol == SYM_DNE) ? 0 : 1;
    ast_Cleanup(v);
    return verdict;
}

/* limit of abs(f) at inf, f's own limit first (abs of a fraction splits and the limit gives up) */
static pcas_ast_t *abs_limit_inf(pcas_ast_t *f, pcas_ast_t *k) {
    pcas_ast_t *l = limit_inf(f, k), *v;

    if(l != NULL && !has_operator(l, OP_LIMIT) && inf_sign(l) == 0) {
        v = ast_MakeUnary(OP_ABS, l);
        simplify(v, SIMP_ALL);
        return v;
    }
    ast_Cleanup(l);
    v = ast_MakeUnary(OP_ABS, ast_Copy(f));
    l = limit_inf(v, k);
    ast_Cleanup(v);
    return l;
}

/* steps page for radius inf (centre NULL) and 0: the ratio's limit, then r < 1 for every x, or only at the centre. head_k, head_lo and head_hi are set */
static void radius_edge_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *k, pcas_ast_t *first, pcas_ast_t *lim, pcas_ast_t *centre) {
    pcas_ast_t *inf = ast_MakeSymbol(SYM_INF);
    step_t *l;

    if(st == NULL)
        return;
    head_k = k->op.symbol;
    head_lo = first;
    head_hi = inf;
    l = note_key(st, note_term(st, f, "lim |a(k+1)/a(k)|"), NULL, SYM_R, ast_Copy(lim));
    if(centre == NULL) {
        note_key(st, l, "r < 1 for every x", SYM_R, ast_MakeSymbol(SYM_INF));
    } else {
        l = note_key(st, l, "r < 1 only at the centre", SYM_C, ast_Copy(centre));
        note_key(st, l, NULL, SYM_R, ast_MakeInt(0));
    }
    ast_Cleanup(inf);
}

/* a ratio that grows like k (k! x^k, (k+1) x): radius 0, the centre where abs(ratio / k) has gone to 0 */
static ans_t *radius_zero(pcas_ast_t *r, pcas_ast_t *k, pcas_ast_t *x, const char **message, steps_t *st, pcas_ast_t *f, pcas_ast_t *first) {
    pcas_ast_t *v = ast_MakeBinary(OP_DIV, ast_Copy(r), ast_Copy(k)), *l, *roots[SOLVE_MAX] = { NULL };
    ans_t *col = NULL;
    int n, i;

    l = abs_limit_inf(v, k);
    ast_Cleanup(v);
    n = l != NULL && !has_operator(l, OP_LIMIT) && has_symbol(l, x->op.symbol) ? solve_ex(l, x->op.symbol, roots, false) : 0;
    ast_Cleanup(l);
    if(n == 1) {
        pcas_ast_t *grows = ast_MakeSymbol(SYM_INF);

        radius_edge_note(st, f, k, first, grows, roots[0]);
        ast_Cleanup(grows);
        col = ans_col(0);
        ans_add(col, ans_text("radius = 0, it adds up only at the centre", 0));
        ans_add(col, labelled_ans("centre", value_ans(roots[0])));
    } else {
        *message = "ratio limit: none";
    }
    for(i = 0; i < SOLVE_MAX; i++)
        ast_Cleanup(roots[i]);
    return col;
}

/* steps page: the sum with the ratio's limit, r < 1 and r = 1 solved for x, the centre and radius, then each end with what it does. the verdicts are -1 undecided, 0 *dih*verges, 1 converges */
static void radius_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *k, pcas_ast_t *first, pcas_ast_t *lim, pcas_ast_t *x, pcas_ast_t **roots, pcas_ast_t *centre, pcas_ast_t *width, const int *verdict) {
    static char interval[64];
    static const char *const ends[2][3] = { { "left end: undecided", "left end: diverges", "left end: converges" }, { "right end: undecided", "right end: diverges", "right end: converges" } };
    pcas_ast_t *inf = ast_MakeSymbol(SYM_INF), *sym = ast_MakeSymbol(x->op.symbol);
    step_t *l;
    double lo, hi;
    int i;

    head_k = k->op.symbol;
    head_lo = first;
    head_hi = inf;
    l = note_key(st, note_term(st, f, "lim |a(k+1)/a(k)|"), NULL, SYM_R, ast_Copy(lim));
    l = note_eq(st, l, "r < 1", ast_Copy(lim), ast_MakeInt(1), '<');
    l = note_eq(st, l, "r = 1", ast_Copy(sym), ast_Copy(roots[0]), 0);
    if(l != NULL) { /* x = -1, x = 1 on one line */
        l->list = true;
        l->eq[1].left = ast_Copy(sym);
        l->eq[1].right = ast_Copy(roots[1]);
        l->eqs = 2;
    }
    l = note_key(st, l, "(x - C)^k, R", SYM_C, ast_Copy(centre));
    l = note_key(st, l, NULL, SYM_R, ast_Copy(width));
    for(i = 0; i < 2 && l != NULL; i++) {
        steps_rule(l, ends[i][verdict[i] + 1]);
        l = steps_eq(st, ast_Copy(sym), ast_Copy(roots[i]));
        if(l != NULL && i == 1 && approx_double(roots[0], &lo) && approx_double(roots[1], &hi) && verdict[0] >= 0 && verdict[1] >= 0) {
            strcpy(interval, verdict[0] ? "interval [" : "interval (");
            num_text(lo, 6, interval + 10);
            strcat(interval, ", ");
            num_text(hi, 6, interval + strlen(interval));
            strcat(interval, verdict[1] ? "]" : ")");
            steps_rule(l, interval);
        }
    }
    ast_Cleanup(inf);
    ast_Cleanup(sym);
}

/* radius(f, k, x, from): the ratio test for sum of f, k from `from` (1 if left out), the radius and centre of the x it adds up for and what happens at the two ends. st gets the lines when it isn't NULL */
static ans_t *radius_ans(pcas_ast_t *f, pcas_ast_t *k, pcas_ast_t *x, pcas_ast_t *first, const char **message, steps_t *st) {
    pcas_ast_t *r = step_ratio(f, k), *l, *eq, *roots[SOLVE_MAX] = { NULL }, *g, *half, *centre = NULL, *width = NULL, *lim;
    ans_t *col = NULL, *row;
    double lo, hi;
    int n, i, verdict[2] = { -1, -1 };

    if(r == NULL)
        return NULL;
    l = abs_limit_inf(r, k);
    if(l == NULL || has_operator(l, OP_LIMIT) || inf_sign(l) != 0) {
        ast_Cleanup(l);
        col = radius_zero(r, k, x, message, st, f, first);
        ast_Cleanup(r);
        return col;
    }
    ast_Cleanup(r);
    if(!has_symbol(l, x->op.symbol)) { /* 0 settles it for every x, anything else is no x at all */
        if(is_ast_int(l, 0)) {
            radius_edge_note(st, f, k, first, l, NULL);
            col = ans_col(0);
            ans_add(col, ans_text("radius = inf, it adds up for every x", 0));
        } else {
            *message = "ratio: no x";
        }
        ast_Cleanup(l);
        return col;
    }
    lim = ast_Copy(l);
    eq = ast_MakeBinary(OP_ADD, l, ast_MakeInt(-1)); /* limit of the ratio = 1 */
    n = solve_ex(eq, x->op.symbol, roots, false);
    ast_Cleanup(eq);
    if(n != 2 || !approx_double(roots[0], &lo) || !approx_double(roots[1], &hi)) {
        for(i = 0; i < SOLVE_MAX; i++)
            ast_Cleanup(roots[i]);
        ast_Cleanup(lim);
        *message = "ratio test: no ends";
        return NULL;
    }
    sort_roots(roots, 2);
    half = ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(2));
    centre = ast_MakeBinary(OP_MULT, ast_Copy(half), ast_MakeBinary(OP_ADD, ast_Copy(roots[0]), ast_Copy(roots[1])));
    width = ast_MakeBinary(OP_MULT, half, ast_MakeBinary(OP_ADD, ast_Copy(roots[1]), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(roots[0]))));
    simplify(centre, SIMP_ALL);
    simplify(width, SIMP_ALL);
    for(i = 0; i < 2; i++) { /* the ends, f with the x put in */
        g = value_at(f, x->op.symbol, roots[i]);
        verdict[i] = g != NULL ? ends_converge(g, k, first) : -1;
        ast_Cleanup(g);
    }
    if(st != NULL)
        radius_note(st, f, k, first, lim, x, roots, centre, width, verdict);
    col = ans_col(0);
    ans_add(col, labelled_ans("radius", value_ans(width)));
    ans_add(col, labelled_ans("centre", value_ans(centre)));
    for(i = 0; i < 2; i++) {
        row = ans_row(0);
        ans_add(row, ans_text(i == 0 ? "left end " : "right end ", 0));
        ans_add(row, value_ans(roots[i]));
        ans_add(row, ans_text(verdict[i] < 0 ? " undecided" : verdict[i] ? " converges" : " diverges", 0));
        ans_add(col, row);
    }
    if(verdict[0] >= 0 && verdict[1] >= 0) {
        row = ans_row(0);
        ans_add(row, ans_text("interval ", 0));
        ans_add(row, ans_text(verdict[0] ? "[" : "(", 0));
        ans_add(row, value_ans(roots[0]));
        ans_add(row, ans_text(", ", 0));
        ans_add(row, value_ans(roots[1]));
        ans_add(row, ans_text(verdict[1] ? "]" : ")", 0));
        ans_add(col, row);
    }
    ast_Cleanup(centre);
    ast_Cleanup(width);
    ast_Cleanup(lim);
    for(i = 0; i < SOLVE_MAX; i++)
        ast_Cleanup(roots[i]);
    return col;
}

/* the pieces of radius( f, k, x, from ) into a, how many, a message when they're wrong. n is 3 or 4 and the second and third are leters */
static const char *radius_args(char *src, pcas_ast_t *a[4], int *n) {
    pcas_error_t err = E_SUCCESS;

    *n = args_read(src, a, 4, &err);
    if(*n < 3 || a[1]->type != NODE_SYMBOL || a[2]->type != NODE_SYMBOL || a[1]->op.symbol == a[2]->op.symbol
       || a[1]->op.symbol < SYM_A || a[1]->op.symbol > SYM_Z || a[2]->op.symbol < SYM_A || a[2]->op.symbol > SYM_Z)
        return *n < 0 ? error_text[err] : "radius(f, k, x [,from])";
    return NULL;
}

static const char *radius_work(char *src) {
    pcas_ast_t *a[4] = { NULL }, *first;
    const char *message = NULL, *why;
    steps_t *st;
    int n, i;

    why = radius_args(src, a, &n);
    if(why == NULL) {
        why = "no steps";
        st = work_prepare();
        first = n == 4 ? a[3] : ast_MakeInt(1);
        ans_free(radius_ans(a[0], a[1], a[2], first, &message, st)); /* only for the lines it writes */
        if(n != 4)
            ast_Cleanup(first);
        if(st->n > 0 && !pcas_cancelled) {
            steps_shown(st);
            why = work_open_prepared();
        } else if(message != NULL) {
            why = message;
        }
        if(why != NULL)
            steps_free(st);
    }
    for(i = 0; i < n; i++)
        ast_Cleanup(a[i]);
    return why;
}

static void radius_run(char *src) {
    pcas_ast_t *a[4] = { NULL }, *first;
    const char *message;
    ans_t *out = NULL;
    clock_t start;
    int n, i;

    message = radius_args(src, a, &n);
    start = clock();
    if(message == NULL) {
        first = n == 4 ? a[3] : ast_MakeInt(1);
        out = radius_ans(a[0], a[1], a[2], first, &message, NULL);
        if(n != 4)
            ast_Cleanup(first);
        if(pcas_cancelled) { /* an end that ran out of memory would say undecided */
            ans_free(out);
            out = NULL;
            message = pcas_oom ? "no memory" : "break";
        }
    }
    push_ans(out, message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
    for(i = 0; i < n; i++)
        ast_Cleanup(a[i]);
}

/* steps page, a finite run of terms: the term, then each one with k put in (6 or fewr), the answer follows */
static void terms_note(steps_t *st, pcas_ast_t *f, pcas_ast_t *k, mp_small lo, mp_small hi, bool product) {
    pcas_ast_t *list, *at;
    mp_small i;

    if(hi - lo >= 6) {
        note_term(st, f, product ? "a1 * a2 * ..." : "a1 + a2 + ...");
        return;
    }
    list = ast_MakeOperator(product ? OP_MULT : OP_ADD);
    note_term(st, f, "k = lo, ..., hi");
    for(i = lo; i <= hi; i++) {
        at = ast_MakeInt(i);
        ast_ChildAppend(list, value_at(f, k->op.symbol, at));
        ast_Cleanup(at);
    }
    if(steps_expr(st, list) != NULL)
        steps_rule(&st->line[st->n - 1], product ? "a1 * a2 * ..." : "a1 + a2 + ...");
}

/* the value of sum( or product( from its 4 pieces, NULL and a message when it can't. st gets the steps when there is one */
static pcas_ast_t *sum_value(pcas_ast_t **a, bool product, const char **message, steps_t *st) {
    pcas_ast_t *e = NULL;
    mp_small lo, hi;

    head_k = product ? 0 : a[1]->op.symbol;
    head_lo = a[2];
    head_hi = a[3];
    if(inf_sign(a[3]) > 0) {
        if(product) {
            *message = "ends: numbers";
        } else {
            e = infinite_sum(a[0], a[1], a[2], message, st);
            if(e != NULL && !pcas_cancelled && is_ast_int(e, 0) == false && e->type != NODE_SYMBOL)
                simplify_canonical_form(e, CANONICAL_ALL);
        }
    } else if(whole_value(a[2], &lo) && whole_value(a[3], &hi)) {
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
            note_term(st, a[0], "k! = 1*2*...*k");
        } else {
            *message = "product: number ends or 1<=k<=n";
        }
    } else {
        e = sum_formula(a[0], a[1], a[2], a[3]);
        if(e == NULL) {
            *message = "term: poly in k to k^3 or r^k";
        } else {
            note_term(st, a[0], isoptype(a[0], OP_POW) ? "sum r^k = (r^(n + 1) - 1)/(r - 1)" : "sum k = n(n + 1)/2, ...");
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

/* the steps page for sum( or product( src: its own test or formula in front of the answer. NULL when it opened, or what to say */
const char *series_work(const char *cmd, char *src) {
    pcas_ast_t *a[4] = { NULL }, *e;
    const char *message = NULL, *why;
    steps_t *st;
    step_t *last;
    bool product = cmd[0] == 'p';
    int n, i;

    if(cmd[0] == 'r')
        return radius_work(src);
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

bool series_run(const char *cmd, char *src) {
    pcas_ast_t *a[4] = { NULL }, *e = NULL;
    const char *message;
    bool product;
    ans_t *out = NULL;
    clock_t start;
    int n, i;

    if(cmd == NULL)
        return false;
    if(strcmp(cmd, "radius") == 0) {
        radius_run(src);
        return true;
    }
    if(strcmp(cmd, "sum") != 0 && strcmp(cmd, "product") != 0)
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
        out = ans_expr(ast_Copy(e), false);
    }
    if(pcas_cancelled && out == NULL)
        message = pcas_oom ? "no memory" : "break";
    push_ans(out, message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
    ast_Cleanup(e);
    for(i = 0; i < n; i++)
        ast_Cleanup(a[i]);
    return true;
}
