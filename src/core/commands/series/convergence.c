#if !defined(FLX_NO_SUM) || !defined(FLX_NO_PRODUCT) || !defined(FLX_NO_RADIUS)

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
pcas_ast_t *series_step_ratio(pcas_ast_t *f, pcas_ast_t *k) {
    pcas_ast_t *next = ast_MakeBinary(OP_ADD, ast_Copy(k), ast_MakeInt(1)), *at = value_at(f, k->op.symbol, next), *r;

    ast_Cleanup(next);
    r = ast_MakeBinary(OP_DIV, at, ast_Copy(f)); /* NULL on oom, so is the simplify */
    simplify(r, SIMP_ALL);
    if(r != NULL && (has_operator(r, OP_FACTORIAL) || !isoptype(r, OP_DIV))) /* (3k)!/(k!)^3 comes out as a product of fractions, the limit wants one */
        comdenom(r, true);
    return r;
}

/* the limit of f as k goes to inf, worked out, new */
pcas_ast_t *series_limit_inf(pcas_ast_t *f, pcas_ast_t *k) {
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
    pcas_ast_t *at = ast_MakeInt(20), *e = value_at(f, k->op.symbol, at), *r = series_step_ratio(f, k);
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

/* 1/(phi + i) */
static pcas_ast_t *recip_at(pcas_ast_t *phi, mp_small i) {
    return ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeBinary(OP_ADD, ast_Copy(phi), ast_MakeInt(i)));
}

/* 1/(phi + 1) + ... + 1/(phi + m), 0 for m = 0. phi 0 is the H(m) of 1 + 1/2 + ... + 1/m */
static pcas_ast_t *harmonic(pcas_ast_t *phi, mp_small m) {
    pcas_ast_t *h = ast_MakeInt(0);
    mp_small i;

    for(i = 1; i <= m; i++)
        h = ast_MakeBinary(OP_ADD, h, recip_at(phi, i));
    for(i = m + 1; i <= 0; i++) /* m under 0 is minus the terms m + 1 up to 0 */
        h = ast_MakeBinary(OP_ADD, h, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), recip_at(phi, i)));
    simplify(h, SIMP_ALL);
    return h;
}

/* c/(k - r) terms with every r a whole number apart, which telescope when the c's add up to 0: minus the sum of c H(a - 1 - r), H shifted by the shared fraction. NULL when it isn't that, *diverges when the c's don't add to 0 */
static pcas_ast_t *telescoping(pcas_ast_t *f, pcas_ast_t *k, mp_small lo, bool *diverges) {
    pcas_ast_t *top, *bottom, *parts, *t, *q, *w, *sign, *den, *slope, *zero, *b, *c, *sum, *total, *total_c, *phi = NULL;
    mp_small m;
    double bv;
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
            if(phi == NULL && approx_double(b, &bv)) { /* the first term sets the fraction every other index has to share, 1/(2k-1) - 1/(2k+1) has 1/2 */
                phi = ast_MakeBinary(OP_ADD, ast_Copy(b), ast_MakeInt(-(int)floor(bv + 1e-9)));
                simplify(phi, SIMP_ALL);
            }
            if(phi != NULL) {
                w = ast_MakeBinary(OP_ADD, ast_Copy(b), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(phi)));
                simplify(w, SIMP_ALL);
                ok = series_whole_value(w, &m) && m >= -TERMS_MAX && m <= TERMS_MAX;
                if(m < 0 && is_ast_int(phi, 0)) /* a pole at or past the first k */
                    ok = false;
                ast_Cleanup(w);
            } else {
                ok = false;
            }
            if(ok) {
                total_c = ast_MakeBinary(OP_ADD, total_c, ast_Copy(c));
                total = ast_MakeBinary(OP_ADD, total, ast_MakeBinary(OP_MULT, c, harmonic(phi, m)));
                c = NULL;
            }
            ast_Cleanup(c);
        }
        ast_Cleanup(slope);
        ast_Cleanup(b);
    }
    ast_Cleanup(zero);
    ast_Cleanup(phi);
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

/* 1/(k+c)^p and 1/(2k+c)^p (c odd) for p = 2 or 4, from k = lo: zeta(p), or its odd n for the 2k, less the n before the first one. NULL for any other term */
static pcas_ast_t *shifted_zeta(pcas_ast_t *f, pcas_ast_t *k, mp_small lo) {
    static const int whole_n[] = { 6, 90 }, odd_n[] = { 8, 96 }; /* zeta(p) = pi^p / 6, 90 and (1 - 2^-p) zeta(p) = pi^p / 8, 96 */
    pcas_ast_t *base, *slope, *at, *zero, *part, *v;
    mp_small p, m, c = 0, first, n;
    bool ok;

    if(lo < -TERMS_MAX || lo > TERMS_MAX || !isoptype(f, OP_DIV) || !is_ast_int(ast_ChildGet(f, 0), 1) || !isoptype(ast_ChildGet(f, 1), OP_POW) || !whole_number(ast_ChildGet(ast_ChildGet(f, 1), 1), &p) || (p != 2 && p != 4))
        return NULL;
    base = ast_ChildGet(ast_ChildGet(f, 1), 0);
    slope = slope_of(base, k);
    ok = slope != NULL && whole_number(slope, &m) && (m == 1 || m == 2);
    ast_Cleanup(slope);
    if(!ok)
        return NULL;
    zero = ast_MakeInt(0);
    at = value_at(base, k->op.symbol, zero);
    ast_Cleanup(zero);
    ok = at != NULL && whole_number(at, &c) && c >= -TERMS_MAX && c <= TERMS_MAX && (m == 1 || c % 2 != 0) && !(m == 1 && c == 0); /*1/k^p has its own steps*/
    ast_Cleanup(at);
    first = m * lo + c; /* the n it starts at, one term each before it so capped */
    if(!ok || first < 1 || first > TERMS_MAX)
        return NULL;
    part = ast_MakeInt(0);
    for(n = 1; n < first; n += m)
        part = ast_MakeBinary(OP_ADD, part, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeBinary(OP_POW, ast_MakeInt(n), ast_MakeInt(p))));
    v = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_POW, ast_MakeSymbol(SYM_PI), ast_MakeInt(p)), ast_MakeInt((m == 1 ? whole_n : odd_n)[p / 2 - 1])),
                       ast_MakeBinary(OP_MULT, ast_MakeInt(-1), part));
    simplify(v, SIMP_ALL);
    return v;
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
            l = series_limit_inf(g, k);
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
        if(!ok && fabs(*term) <= 1e-10 * fabs(*total)) /* k^k/(k+1)^k overflows before the terms are down to 1e-14 */
            return isfinite(*total);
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

/* f without a sin or cos of k on top (sin(k)/k^2 gives 1/k^2), NULL when there isn't one. a bounded factor can't change absolute convergence */
static pcas_ast_t *without_bounded(pcas_ast_t *f, pcas_ast_t *k) {
    pcas_ast_t *top = isoptype(f, OP_DIV) ? ast_ChildGet(f, 0) : f, *c, *rest, *g;
    bool found = false;

    if(isoptype(top, OP_SIN) || isoptype(top, OP_COS)) {
        rest = ast_MakeInt(1);
        found = true;
    } else if(isoptype(top, OP_MULT)) {
        rest = ast_MakeOperator(OP_MULT);
        for(c = ast_ChildGet(top, 0); c != NULL; c = c->next) {
            if(!found && (isoptype(c, OP_SIN) || isoptype(c, OP_COS)) && has_symbol(c, k->op.symbol))
                found = true;
            else
                ast_ChildAppend(rest, ast_Copy(c));
        }
    } else {
        return NULL;
    }
    if(!found || !has_symbol(f, k->op.symbol)) {
        ast_Cleanup(rest);
        return NULL;
    }
    g = isoptype(f, OP_DIV) ? ast_MakeBinary(OP_DIV, rest, ast_Copy(ast_ChildGet(f, 1))) : rest;
    simplify(g, SIMP_ALL);
    return g;
}

/* limit comparison with 1/k and 1/k^2. k a(k) going to a nonzero number or inf runs off (1/ln(k)), k^2 |a(k)| staying finite converges absolutely (sin(k)/k^2, text in *message). NULL with no message when it can't tell */
static pcas_ast_t *comparison_test(pcas_ast_t *f, pcas_ast_t *k, const char **message) {
    pcas_ast_t *g = without_bounded(f, k), *e, *l;
    double lv, sign;
    bool bounded = g != NULL;

    if(g == NULL)
        g = ast_Copy(f);
    e = ast_MakeBinary(OP_MULT, ast_Copy(k), ast_Copy(g));
    l = series_limit_inf(e, k);
    ast_Cleanup(e);
    if(!bounded && l != NULL && !has_operator(l, OP_LIMIT) && (inf_sign(l) != 0 || (approx_double(l, &lv) && fabs(lv) > 1e-9))) {
        sign = inf_sign(l) != 0 ? inf_sign(l) : lv;
        ast_Cleanup(l);
        ast_Cleanup(g);
        return run_off(sign);
    }
    ast_Cleanup(l);
    e = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_POW, ast_Copy(k), ast_MakeInt(2)), ast_MakeUnary(OP_ABS, g));
    l = series_limit_inf(e, k);
    ast_Cleanup(e);
    if(l != NULL && !has_operator(l, OP_LIMIT) && inf_sign(l) == 0 && approx_double(l, &lv) && isfinite(lv))
        *message = "converges: compared with 1/k^2";
    ast_Cleanup(l);
    return NULL;
}

/* c b^k/k! from lo: c (e^b - the first lo terms of e^b). NULL when f isn't that shape */
static pcas_ast_t *exp_series(pcas_ast_t *f, pcas_ast_t *k, mp_small lo) {
    pcas_ast_t *r = series_step_ratio(f, k), *b, *c, *s;
    mp_small j;
    long fact = 1;

    if(r == NULL || lo < 0 || lo > 12) {
        ast_Cleanup(r);
        return NULL;
    }
    b = ast_MakeBinary(OP_MULT, r, ast_MakeBinary(OP_ADD, ast_Copy(k), ast_MakeInt(1))); /* b = a(k+1)/a(k) (k+1) */
    simplify(b, SIMP_ALL);
    if(b == NULL || has_symbol(b, k->op.symbol) || is_ast_int(b, 0)) { /* NULL is oom */
        ast_Cleanup(b);
        return NULL;
    }
    c = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(f), ast_MakeUnary(OP_FACTORIAL, ast_Copy(k))), ast_MakeBinary(OP_POW, ast_Copy(b), ast_Copy(k)));
    simplify(c, SIMP_ALL);
    if(c == NULL || has_symbol(c, k->op.symbol)) {
        ast_Cleanup(b);
        ast_Cleanup(c);
        return NULL;
    }
    s = ast_MakeBinary(OP_POW, ast_MakeSymbol(SYM_EULER), ast_Copy(b));
    for(j = 0; j < lo; j++) {
        if(j > 1)
            fact *= j;
        s = ast_MakeBinary(OP_ADD, s, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_POW, ast_Copy(b), ast_MakeInt(j)), ast_MakeInt(fact))));
    }
    ast_Cleanup(b);
    s = ast_MakeBinary(OP_MULT, c, s);
    simplify(s, SIMP_ALL);
    return s;
}

/* (c0 + c1 k + c2 k^2) r^k from lo, r a number with |r| under 1: c0/(1-r) + c1 r/(1-r)^2 + c2 r(1+r)/(1-r)^3 less the first lo terms. NULL when f isn't that, n/2^n is 2 */
static pcas_ast_t *poly_geometric(pcas_ast_t *f, pcas_ast_t *k, mp_small lo) {
    pcas_ast_t *ratio = series_step_ratio(f, k), *r = ratio != NULL ? series_limit_inf(ratio, k) : NULL, *q, *c[3], *total = NULL, *s[3], *at, *term;
    double rv;
    mp_small j;
    int i, deg, try;
    bool ok;

    ast_Cleanup(ratio);
    if(r != NULL)
        fold_number_divs(r); /* 1/2 as a number */
    if(r == NULL || r->type != NODE_NUMBER || !approx_double(r, &rv) || fabs(rv) >= 1 || rv == 0 || lo < 0 || lo > 12) {
        ast_Cleanup(r);
        return NULL;
    }
    for(try = 0; try < 2; try++) { /* f / r^k, then f (1/r)^k where 2^k against n/2^n cancels */
        q = try == 0 ? ast_MakeBinary(OP_DIV, ast_Copy(f), ast_MakeBinary(OP_POW, ast_Copy(r), ast_Copy(k)))
                     : ast_MakeBinary(OP_MULT, ast_Copy(f), ast_MakeBinary(OP_POW, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(r)), ast_Copy(k)));
        simplify(q, SIMP_ALL);
        deg = poly_coefs(q, k->op.symbol, c);
        ast_Cleanup(q);
        for(i = 0, ok = deg >= 0 && deg <= 2; i < 3; i++)
            ok = ok && (c[i] == NULL || !has_symbol(c[i], k->op.symbol));
        if(ok)
            break;
        for(i = 0; i < 3; i++)
            ast_Cleanup(c[i]);
    }
    if(!ok) {
        ast_Cleanup(r);
        return NULL;
    }
    for(i = 0; i < 3; i++) { /* sums of r^k, k r^k, k^2 r^k over k from 0 */
        pcas_ast_t *base = ast_MakeBinary(OP_ADD, ast_MakeInt(1), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(r)));

        s[i] = i == 0 ? ast_MakeBinary(OP_DIV, ast_MakeInt(1), base)
             : i == 1 ? ast_MakeBinary(OP_DIV, ast_Copy(r), ast_MakeBinary(OP_POW, base, ast_MakeInt(2)))
             : ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(r), ast_MakeBinary(OP_ADD, ast_MakeInt(1), ast_Copy(r))), ast_MakeBinary(OP_POW, base, ast_MakeInt(3)));
    }
    total = ast_MakeOperator(OP_ADD);
    for(i = 0; i < 3; i++) {
        if(c[i] != NULL)
            ast_ChildAppend(total, ast_MakeBinary(OP_MULT, ast_Copy(c[i]), ast_Copy(s[i])));
        ast_Cleanup(c[i]);
        ast_Cleanup(s[i]);
    }
    for(j = 0; j < lo; j++) { /* the terms from 0 up to lo that aren't in it */
        at = ast_MakeInt(j);
        term = value_at(f, k->op.symbol, at);
        ast_Cleanup(at);
        ast_ChildAppend(total, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), term));
    }
    ast_Cleanup(r);
    simplify(total, SIMP_ALL);
    return total;
}

/* the k, k^2 or 2k + 1 under alt_series' (-1)^k, by which of the three it is */
static mp_small alt_under(int i, mp_small j) {
    return i == 0 ? j : i == 1 ? j * j : 2 * j + 1;
}

/* c (-1)^k over k, k^2 or 2k + 1: -c ln(2) from 1, -c pi^2/12 from 1, c pi/4 from 0, less the terms before lo. c is read off the first term and the next six have to agree. NULL when f isn't one of those */
static pcas_ast_t *alt_series(pcas_ast_t *f, pcas_ast_t *k, mp_small lo) {
    static const mp_small from[3] = { 1, 1, 0 };
    pcas_ast_t *c = NULL, *s, *at, *term;
    double cv, fv;
    mp_small j;
    int i, t;
    bool same;

    if(lo > 12)
        return NULL;
    for(i = 0; i < 3 && c == NULL; i++) {
        if(lo < from[i])
            continue;
        at = ast_MakeInt(from[i]);
        term = value_at(f, k->op.symbol, at);
        ast_Cleanup(at);
        if(term == NULL)
            continue;
        c = ast_MakeBinary(OP_MULT, term, ast_MakeInt((from[i] % 2 ? -1 : 1) * (int)alt_under(i, from[i])));
        if(c == NULL) /* oom */
            break;
        simplify(c, SIMP_ALL);
        same = c->type != NODE_SYMBOL && !has_symbol(c, k->op.symbol) && !is_ast_int(c, 0) && approx_double(c, &cv);
        for(t = 1; t <= 6 && same; t++) { /* f(j) against c (-1)^j / m(j) */
            j = from[i] + t;
            at = ast_MakeInt(j);
            same = float_at(f, k, at, &fv);
            ast_Cleanup(at);
            same = same && fabs(fv - cv * (j % 2 ? -1 : 1) / (double)alt_under(i, j)) <= 1e-4 * fabs(fv);
        }
        if(!same) {
            ast_Cleanup(c);
            c = NULL;
        }
    }
    if(c == NULL)
        return NULL;
    i--;
    s = i == 0 ? ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), ast_MakeInt(2)))
      : i == 1 ? ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_POW, ast_MakeSymbol(SYM_PI), ast_MakeInt(2)), ast_MakeInt(-12))
      : ast_MakeBinary(OP_DIV, ast_MakeSymbol(SYM_PI), ast_MakeInt(4));
    s = ast_MakeBinary(OP_MULT, c, s);
    for(j = from[i]; j < lo; j++) { /* the terms that aren't in it */
        at = ast_MakeInt(j);
        term = value_at(f, k->op.symbol, at);
        ast_Cleanup(at);
        s = ast_MakeBinary(OP_ADD, s, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), term));
    }
    simplify(s, SIMP_ALL);
    return s;
}

/* a product's factors sorted: the ones without k go to loose, the rest to bound. a lone factor counts as a product of one */
static void split_k(pcas_ast_t *e, pcas_ast_t *k, pcas_ast_t *loose, pcas_ast_t *bound) {
    pcas_ast_t *ch;

    if(!isoptype(e, OP_MULT)) {
        ast_ChildAppend(has_symbol(e, k->op.symbol) ? bound : loose, ast_Copy(e));
        return;
    }
    for(ch = ast_ChildGet(e, 0); ch != NULL; ch = ch->next)
        ast_ChildAppend(has_symbol(ch, k->op.symbol) ? bound : loose, ast_Copy(ch));
}

/* c f(k) or f(k)/c with c letters: the sum of f(k) times c. only when f(k) has a value, c could be 0 (c * inf is no answer) */
static pcas_ast_t *letter_scaled_sum(pcas_ast_t *f, pcas_ast_t *k, pcas_ast_t *first, const char **message, steps_t *st) {
    pcas_ast_t *top = f, *bottom = NULL, *c = ast_MakeOperator(OP_MULT), *d = ast_MakeOperator(OP_MULT);
    pcas_ast_t *tb = ast_MakeOperator(OP_MULT), *bb = ast_MakeOperator(OP_MULT), *rest = NULL, *v = NULL;

    if(isoptype(f, OP_DIV)) {
        top = ast_ChildGet(f, 0);
        bottom = ast_ChildGet(f, 1);
    }
    if(c != NULL && d != NULL && tb != NULL && bb != NULL) {
        split_k(top, k, c, tb);
        if(bottom != NULL)
            split_k(bottom, k, d, bb);
        if(has_other_letter(c, k->op.symbol) || has_other_letter(d, k->op.symbol)) {
            if(ast_ChildGet(tb, 0) == NULL)
                ast_ChildAppend(tb, ast_MakeInt(1));
            if(ast_ChildGet(bb, 0) == NULL) {
                rest = tb;
                tb = NULL;
                ast_Cleanup(bb);
                bb = NULL;
            } else {
                rest = ast_MakeBinary(OP_DIV, tb, bb);
                tb = bb = NULL;
            }
        }
    }
    if(rest == NULL || !has_symbol(rest, k->op.symbol)) {
        ast_Cleanup(c);
        ast_Cleanup(d);
        ast_Cleanup(tb);
        ast_Cleanup(bb);
        ast_Cleanup(rest);
        return NULL;
    }
    simplify(rest, SIMP_ALL);
    v = series_infinite_sum(rest, k, first, message, NULL);
    ast_Cleanup(rest);
    if(v == NULL || pcas_cancelled || inf_sign(v) != 0 || (v->type == NODE_SYMBOL && v->op.symbol == SYM_DNE)) {
        bool converges = v == NULL && !pcas_cancelled && *message != NULL && strncmp(*message, "converges", 9) == 0;

        ast_Cleanup(c);
        ast_Cleanup(d);
        ast_Cleanup(v);
        if(!converges)
            *message = "undecided";
        else if(strncmp(*message, "converges: about", 16) == 0) /* times c it's not that number, still converges (c = 0 too) */
            *message = "converges";
        return NULL;
    }
    series_note_term(st, f, "c f(k), the sum of f(k) times c");
    if(ast_ChildGet(c, 0) == NULL)
        ast_ChildAppend(c, ast_MakeInt(1));
    if(ast_ChildGet(d, 0) == NULL)
        ast_ChildAppend(d, ast_MakeInt(1));
    v = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, c, v), d);
    simplify(v, SIMP_ALL);
    return v;
}

/* sum(f, k, lo, inf): the geometric ones, the telescoping rational ones, 1/k^p, and what the n-th term, ratio and a few thousand terms say. the value, inf, -inf or dne, or NULL with a message */
pcas_ast_t *series_infinite_sum(pcas_ast_t *f, pcas_ast_t *k, pcas_ast_t *first, const char **message, steps_t *st) {
    pcas_ast_t *r, *l, *v, *p;
    mp_small lo;
    double rv, lv, total, term = 0;
    bool diverges = false;
    int twice_p = 0;
    step_t *line;

    if(!series_whole_value(first, &lo)) {
        *message = "from: whole number";
        return NULL;
    }
    series_even_signs(f, k);
    simplify(f, SIMP_ALL);
    if(!has_symbol(f, k->op.symbol) && has_other_letter(f, k->op.symbol)) { /* a could be 0 or below */
        *message = "undecided";
        return NULL;
    }
    if(!has_symbol(f, k->op.symbol)) { /* the same number every time */
        series_note_term(st, f, "c + c + c + ...");
        simplify(f, SIMP_ALL);
        return is_ast_int(f, 0) ? ast_MakeInt(0) : ast_MakeSymbol(SYM_INF);
    }
    if((v = letter_scaled_sum(f, k, first, message, st)) != NULL || *message != NULL)
        return v;
    r = series_step_ratio(f, k);
    if(r == NULL) /* oom */
        return NULL;
    if(!has_symbol(r, k->op.symbol) && approx_double(r, &rv)) { /* geometric: f(a)/(1 - r) */
        p = ast_MakeInt(lo);
        v = value_at(f, k->op.symbol, p);
        ast_Cleanup(p);
        line = series_note_key(st, series_note_term(st, f, "r = a(k+1)/a(k)"), NULL, SYM_R, ast_Copy(r));
        if(fabs(rv) >= 1 - 1e-12) { /* runs off the way the first term points, or flips sign each time */
            steps_rule(line, "|r| >= 1");
            ast_Cleanup(r);
            rv = rv > 0 && v != NULL && approx_double(v, &lv) ? lv : 0;
            ast_Cleanup(v);
            return run_off(rv);
        }
        v = ast_MakeBinary(OP_DIV, v, ast_MakeBinary(OP_ADD, ast_MakeInt(1), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), r)));
        series_note_expr(st, line, "|r| < 1: a/(1 - r)", ast_Copy(v));
        simplify(v, SIMP_ALL);
        return v;
    }
    ast_Cleanup(r);
    if(has_operator(f, OP_FACTORIAL) && (v = exp_series(f, k, lo)) != NULL) {
        series_note_term(st, f, "c b^k/k! adds up to c e^b");
        return v;
    }
    if(!has_operator(f, OP_FACTORIAL) && (v = poly_geometric(f, k, lo)) != NULL) {
        series_note_term(st, f, "p(k) r^k, p a polynomial");
        return v;
    }
    if(!has_operator(f, OP_FACTORIAL) && (v = alt_series(f, k, lo)) != NULL) {
        series_note_term(st, f, "known: ln(2), pi^2/12, pi/4");
        return v;
    }
    if((v = telescoping(f, k, lo, &diverges)) != NULL) {
        series_note_term(st, f, "a(k) = g(k) - g(k+1)");
        return v;
    }
    if(diverges) {
        series_note_term(st, f, "a(k) = g(k) - g(k+1), g runs off");
        return ast_MakeSymbol(SYM_INF);
    }
    if((v = shifted_zeta(f, k, lo)) != NULL) {
        series_note_term(st, f, "zeta(p), odd n only for 2k + c");
        return v;
    }
    if((v = p_series(f, k, lo, message, &twice_p)) != NULL || *message != NULL || pcas_cancelled) {
        if(!pcas_cancelled && twice_p > 0) { /* p = 2, 2 > 1 */
            p = twice_p % 2 == 0 ? ast_MakeInt(twice_p / 2) : ast_MakeBinary(OP_DIV, ast_MakeInt(twice_p), ast_MakeInt(2));
            line = series_note_key(st, series_note_term(st, f, "c/k^p"), NULL, SYM_P, ast_Copy(p));
            series_note_eq(st, line, twice_p > 2 ? "p > 1" : "p <= 1", p, ast_MakeInt(1), twice_p > 2 ? '>' : 'l');
        }
        return v;
    }
    l = series_limit_inf(f, k); /* the n-th term test, a nonzero limit runs off to inf or -inf */
    if(l != NULL && !has_operator(l, OP_LIMIT) && !(l->type == NODE_SYMBOL && l->op.symbol == SYM_DNE) && !(approx_double(l, &lv) && fabs(lv) < 1e-12)) {
        steps_rule(series_note_key(st, series_note_term(st, f, "lim a(k)"), NULL, SYM_L, ast_Copy(l)), "L != 0");
        if(inf_sign(l) != 0)
            lv = inf_sign(l);
        else if(!approx_double(l, &lv))
            lv = 0;
        ast_Cleanup(l);
        return run_off(lv);
    }
    ast_Cleanup(l);
    r = series_step_ratio(f, k); /* the ratio test, then the terms for the number */
    if(r == NULL) /* oom */
        return NULL;
    p = ast_MakeInt(20); /* k^k overflows a float much past that */
    l = value_at(r, k->op.symbol, p); /* a ratio over 0 there keeps no abs, the limit of abs(k^k/(k+1)^k) isn't found but without it is */
    ast_Cleanup(p);
    v = l != NULL && approx_double(l, &rv) && rv > 0 ? ast_Copy(r) : ast_MakeUnary(OP_ABS, ast_Copy(r));
    ast_Cleanup(l);
    l = series_limit_inf(v, k);
    ast_Cleanup(v);
    if(l != NULL && approx_double(l, &lv) && lv > 1 + 1e-9) { /* terms grow, one way when the ratio stays positive */
        line = series_note_key(st, series_note_term(st, f, "lim |a(k+1)/a(k)|"), NULL, SYM_R, ast_Copy(l));
        series_note_eq(st, line, "r > 1", ast_Copy(l), ast_MakeInt(1), '>');
        ast_Cleanup(l);
        l = series_limit_inf(r, k);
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
        line = series_note_key(st, series_note_term(st, f, "lim |a(k+1)/a(k)|"), NULL, SYM_R, ast_Copy(l));
        series_note_eq(st, line, "r < 1", ast_Copy(l), ast_MakeInt(1), '<');
        ast_Cleanup(l);
        if(ratio_terms(f, r, k, lo, 5000, true, &total, &term) && !pcas_cancelled) {
            ast_Cleanup(r);
            *message = converges(total, 7);
            return NULL;
        }
    } else {
        ast_Cleanup(l);
        l = series_limit_inf(r, k); /* the ratio with its sign, -1 and terms going to 0 is an alternating series */
        if(l != NULL && approx_double(l, &lv) && fabs(lv + 1) < 1e-9) {
            ast_Cleanup(l);
            if(!terms_shrink(f, k)) { /* partial sums bounce around */
                series_note_term(st, f, "(-1)^k b(k), b(k) -/-> 0");
                ast_Cleanup(r);
                return ast_MakeSymbol(SYM_DNE);
            }
            series_note_term(st, f, "(-1)^k b(k), b(k) -> 0");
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
            series_note_term(st, f, "sum <=> int a(k) dk");
        return v;
    }
    if((v = comparison_test(f, k, message)) != NULL || *message != NULL || pcas_cancelled) {
        if(!pcas_cancelled)
            series_note_term(st, f, "compared with 1/k, 1/k^2");
        return v;
    }
    *message = "undecided";
    return NULL;
}

#endif
