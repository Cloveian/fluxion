#include "shared.h"

static poly_t *poly_new(void) {
    poly_t *p = pcas_calloc(1, sizeof(poly_t));
    int i;

    if(p == NULL)
        return NULL;

    p->scale = mp_rat_alloc();
    for(i = 0; i < 3; i++)
        p->tmp[i] = mp_int_alloc();
    if(p->scale != NULL && p->tmp[0] != NULL && p->tmp[1] != NULL && p->tmp[2] != NULL)
        return p;

    factor_poly_free(p);
    return NULL;
}

void factor_poly_free(poly_t *p) {
    int i;

    for(i = 0; i <= POLY_MAX_DEGREE; i++) {
        if(p->c[i] != NULL)
            mp_int_free(p->c[i]);
        if(p->rc[i] != NULL)
            mp_rat_free(p->rc[i]);
    }
    for(i = 0; i < 3; i++)
        if(p->tmp[i] != NULL)
            mp_int_free(p->tmp[i]);
    if(p->scale != NULL)
        mp_rat_free(p->scale);
    free(p);
}

/*reads one term, a number times var^k. coef is multiplied by its number and
*k increased by its power. *var is the variable so far, SYM_INVALID if none yet.*/
static bool poly_term(pcas_ast_t *e, Symbol *var, mp_rat coef, int *k) {
    pcas_ast_t *child;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;

    switch(e->type) {
    case NODE_NUMBER:
        return mp_rat_mul(coef, e->op.num, coef) == MP_OK;
    case NODE_SYMBOL:
        if(e->op.symbol == SYM_PI || e->op.symbol == SYM_EULER || e->op.symbol == SYM_IMAG)
            return false;
        if(*var != SYM_INVALID && *var != e->op.symbol)
            return false;
        *var = e->op.symbol;
        (*k)++;
        return true;
    case NODE_OPERATOR:
        break;
    }

    switch(optype(e)) {
    case OP_MULT:
        for(child = ast_ChildGet(e, 0); child != NULL; child = child->next)
            if(!poly_term(child, var, coef, k))
                return false;
        return true;

    case OP_DIV: {
        pcas_ast_t *den = ast_ChildGet(e, 1);

        if(den == NULL) /*Fluxion: oom*/
            return false;
        if(den->type != NODE_NUMBER || mp_rat_compare_zero(den->op.num) == 0)
            return false;
        if(!poly_term(ast_ChildGet(e, 0), var, coef, k))
            return false;
        return mp_rat_div(coef, den->op.num, coef) == MP_OK;
    }

    case OP_POW: {
        pcas_ast_t *base = ast_ChildGet(e, 0), *exp = ast_ChildGet(e, 1);
        mp_small num, den;

        if(base == NULL || exp == NULL) /*Fluxion: oom*/
            return false;
        if(base->type != NODE_SYMBOL || exp->type != NODE_NUMBER)
            return false;
        if(mp_rat_to_ints(exp->op.num, &num, &den) != MP_OK || den != 1 || num < 1 || num > POLY_MAX_DEGREE)
            return false;
        if(!poly_term(base, var, coef, k))
            return false;
        *k += (int)num - 1;
        return true;
    }

    default:
        return false;
    }
}

/*reads a sum of terms into integer coefficients: e = scale * (c[0] + c[1]X + ...).
false if e isn't a polynomial of degree 1 or more in one variable.*/
static bool poly_read(pcas_ast_t *e, poly_t *p) {
    mp_rat coef = p->scale;     /*free until the end*/
    mp_int lcm;
    pcas_ast_t *term;
    bool ok;
    int i;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;
    if(e == NULL) /*Fluxion: oom*/
        return false;
    ok = isoptype(e, OP_ADD);

    p->var = SYM_INVALID;
    p->deg = -1;

    for(term = ok ? ast_ChildGet(e, 0) : NULL; ok && term != NULL; term = term->next) {
        int k = 0;

        mp_rat_set_value(coef, 1, 1);
        ok = poly_term(term, &p->var, coef, &k) && k <= POLY_MAX_DEGREE;
        if(ok && p->rc[k] == NULL)
            ok = (p->rc[k] = mp_rat_alloc()) != NULL;
        if(ok)
            ok = mp_rat_add(p->rc[k], coef, p->rc[k]) == MP_OK;
    }

    for(i = 0; ok && i <= POLY_MAX_DEGREE; i++)
        if(p->rc[i] != NULL && mp_rat_compare_zero(p->rc[i]) != 0)
            p->deg = i;
    if(!ok || p->var == SYM_INVALID || p->deg < 1)
        return false;

    /*clear the denominators: times their lcm, which scale takes back out*/
    /*fart3-(slowed+reverb).flac*/
    lcm = mp_rat_denom_ref(p->scale);
    mp_int_set_value(mp_rat_numer_ref(p->scale), 1);
    mp_int_set_value(lcm, 1);
    for(i = 0; i <= p->deg; i++)
        if(p->rc[i] != NULL)
            mp_int_lcm(lcm, mp_rat_denom_ref(p->rc[i]), lcm);

    for(i = 0; i <= p->deg; i++) {
        if((p->c[i] = mp_int_alloc()) == NULL)
            return false;
        if(p->rc[i] != NULL) {
            mp_int_div(lcm, mp_rat_denom_ref(p->rc[i]), p->c[i], NULL);
            mp_int_mul(p->c[i], mp_rat_numer_ref(p->rc[i]), p->c[i]);
        }
    }
    return true;
}

bool factor_one_letter_poly(pcas_ast_t *e) {
    poly_t *p = poly_new();
    bool ok = p != NULL && poly_read(e, p);

    if(p != NULL)
        factor_poly_free(p);
    return ok;
}

/*p /= X^n, the n lowest have to be 0*/
static void poly_drop_low(poly_t *p, int n) {
    int i;

    for(i = 0; i < n; i++)
        mp_int_free(p->c[i]);
    for(i = 0; i <= p->deg - n; i++)
        p->c[i] = p->c[i + n];
    for(; i <= p->deg; i++)
        p->c[i] = NULL;
    p->deg -= n;
}

/*moves the gcd of the coefficients (with the leading one's sign) into scale, and
the lowest power of the variable into low. p is then primitive, with c[0] != 0.*/
static void poly_primitive(poly_t *p) {
    mp_int g = p->tmp[0];
    int i;

    mp_int_zero(g);
    for(i = 0; i <= p->deg; i++)
        if(mp_int_compare_zero(p->c[i]) != 0)
            mp_int_gcd(g, p->c[i], g);
    if(mp_int_compare_zero(p->c[p->deg]) < 0)
        mp_int_neg(g, g);

    for(i = 0; i <= p->deg; i++)
        mp_int_div(p->c[i], g, p->c[i], NULL);
    mp_rat_mul_int(p->scale, g, p->scale);

    for(p->low = 0; mp_int_compare_zero(p->c[p->low]) == 0; p->low++);
    poly_drop_low(p, p->low);
}

/*positive divisors of n > 0. returns how many.*/
static int divisors(mp_small n, mp_small *out) {
    mp_small d;
    int count = 0;

    for(d = 1; d * d <= n; d++) {
        if(n % d == 0) {
            out[count++] = d;
            if(d != n / d)
                out[count++] = n / d;
        }
    }
    return count;
}

/*is p/q a root? Horner on q^deg * P(p/q), so it stays in integers (no float rounding bugs).
  s = 2 reads every other coefficient*/
/*integer? i hardly know 'er bwahahhhaaa*/
/*you need to leave!!*/
static bool poly_is_root(poly_t *poly, mp_small p, mp_small q, int s) {
    mp_int v = poly->tmp[0], qpow = poly->tmp[1], t = poly->tmp[2];
    int i;

    mp_int_copy(poly->c[poly->deg], v);
    mp_int_set_value(qpow, 1);
    for(i = poly->deg - s; i >= 0; i -= s) {
        mp_int_mul_value(v, p, v);
        mp_int_mul_value(qpow, q, qpow);
        mp_int_mul(poly->c[i], qpow, t);
        mp_int_add(v, t, v);
    }
    return mp_int_compare_zero(v) == 0;
}

/*some rational root p/q (q > 0) of a primitive poly with c[0] != 0, by the
rational root theorem: p divides c[0], q divides c[deg]*/
static bool poly_find_root(poly_t *poly, mp_small *p, mp_small *q, int s) {
    mp_small a0, an, *dp = poly->dp, *dq = poly->dq;
    int np, nq, i, j, sign;

    if(mp_int_to_int(poly->c[0], &a0) != MP_OK || mp_int_to_int(poly->c[poly->deg], &an) != MP_OK)
        return false;
    if(a0 < 0)
        a0 = -a0;
    if(a0 > POLY_MAX_ROOT_SEARCH || an > POLY_MAX_ROOT_SEARCH)
        return false;

    np = divisors(a0, dp);
    nq = divisors(an, dq);
    for(j = 0; j < nq; j++) {
        for(i = 0; i < np; i++) {
            if(gcd_small(dp[i], dq[j]) != 1)
                continue;
            for(sign = 1; sign >= -1; sign -= 2) {
                if(poly_is_root(poly, sign * dp[i], dq[j], s)) {
                    *p = sign * dp[i];
                    *q = dq[j];
                    return true;
                }
            }
        }
    }
    return false;
}

/*poly /= (qX^s - p), for a root p/q. synthetic division, top down:
b[n-1] = c[n]/q, b[i-1] = (c[i] + p*b[i])/q, each b[i] kept in c[i+1] (c[i+s] for s = 2,
the odd zeros just move down with them)*/
static void poly_divide(poly_t *poly, mp_small p, mp_small q, int s) {
    mp_int t = poly->tmp[0];
    int i, n = poly->deg;

    mp_int_div_value(poly->c[n], q, poly->c[n], NULL);
    for(i = n - s; i >= s; i -= s) {
        mp_int_mul_value(poly->c[i + s], p, t);
        mp_int_add(poly->c[i], t, poly->c[i]);
        mp_int_div_value(poly->c[i], q, poly->c[i], NULL);
    }

    poly_drop_low(poly, s);
}

pcas_ast_t *factor_power_or_self(pcas_ast_t *e, int n) {
    return n == 1 ? e : ast_MakeBinary(OP_POW, e, ast_MakeNumber(num_FromInt(n)));
}

/*qX^k - p*/
static pcas_ast_t *poly_binomial(Symbol var, mp_small p, mp_small q, int k) {
    pcas_ast_t *x = factor_power_or_self(ast_MakeSymbol((Symbol)var), k);

    if(q != 1)
        x = ast_MakeBinary(OP_MULT, ast_MakeNumber(num_FromInt(q)), x);
    return ast_MakeBinary(OP_ADD, x, ast_MakeNumber(num_FromInt(-p)));
}

static pcas_ast_t *poly_to_ast(Symbol var, mp_int *c, int deg) {
    pcas_ast_t *sum = ast_MakeOperator(OP_ADD);
    int i;

    for(i = deg; i >= 0; i--) {
        pcas_ast_t *term;

        if(mp_int_compare_zero(c[i]) == 0)
            continue;

        if(i == 0) {
            term = int_number(c[i]);
        } else {
            term = factor_power_or_self(ast_MakeSymbol((Symbol)var), i);
            if(mp_int_compare_value(c[i], 1) != 0)
                term = ast_MakeBinary(OP_MULT, int_number(c[i]), term);
        }
        ast_ChildAppend(sum, term);
    }
    return sum;
}

/*every rational root, *dih*vided out. s = 2 for roots in X^2 of an even one, x^4-5x^2+6 is (x^2-2)(x^2-3)*/
static void poly_take_roots(poly_t *poly, int s) {
    mp_small p, q;
    int i;

    while(poly->deg >= s && poly_find_root(poly, &p, &q, s)) {
        poly_divide(poly, p, q, s);

        /*a root found again is one more power of its factor*/
        for(i = 0; i < poly->found && (poly->fp[i] != p || poly->fq[i] != q || poly->fk[i] != s); i++);
        if(i == poly->found) {
            poly->fp[i] = p;
            poly->fq[i] = q;
            poly->fk[i] = s;
            poly->mult[i] = 0;
            poly->found++;
        }
        poly->mult[i]++;
    }
}

#ifndef FLX_NO_CYCLOTOMIC /*make NO=cyclotomic, 8 KB on the CE*/

#define CYCLO_D_MAX 120 /*x^n - 1 up to n = 120, past that Phi_d mostly outgrows POLY_MAX_DEGREE*/

static int mobius(int n) {
    int p, m = 1;

    for(p = 2; p * p <= n; p++) {
        if(n % p == 0) {
            n /= p;
            if(n % p == 0)
                return 0;
            m = -m;
        }
    }
    return n > 1 ? -m : m;
}

/*Phi_d into g, as the product of (x^e - 1)^mu(d/e) over the e that divide d, times first, then *dih*vides, so every division is exact. its degree, or -1 past max*/
static int cyclo_poly(int d, long *g, int max) {
    long *w = pcas_calloc(2 * CYCLO_D_MAX + 2, sizeof *w), *q = pcas_calloc(2 * CYCLO_D_MAX + 2, sizeof *q);
    int deg = 0, e, k, pass, n = -1;

    if(w == NULL || q == NULL)
        goto done;
    w[0] = 1;
    for(pass = 1; pass >= -1; pass -= 2) {
        for(e = 1; e <= d; e++) {
            if(d % e != 0 || mobius(d / e) != pass)
                continue;
            if(pass > 0) { /*times (x^e - 1)*/
                for(k = deg + e; k >= 0; k--)
                    w[k] = (k >= e ? w[k - e] : 0) - (k <= deg ? w[k] : 0);
                deg += e;
            } else { /*divided by it*/
                for(k = deg - e; k >= 0; k--)
                    q[k] = w[k + e] + (k + e <= deg - e ? q[k + e] : 0);
                deg -= e;
                for(k = 0; k <= deg; k++)
                    w[k] = q[k];
            }
            if(deg > 2 * CYCLO_D_MAX)
                goto done;
        }
    }
    if(deg > max)
        goto done;
    for(k = 0; k <= deg; k++)
        g[k] = w[k];
    n = deg;
done:
    free(w);
    free(q);
    return n;
}

/*P(2) *dih*visible by Phi_d(2) is cheap to tell and most d fail it*/
static bool cyclo_may_divide(poly_t *poly, const long *g, int m) {
    mp_int a = poly->tmp[0], b = poly->tmp[1];
    int i;

    mp_int_set_value(a, 0);
    for(i = poly->deg; i >= 0; i--) {
        if(mp_int_mul_value(a, 2, a) != MP_OK || mp_int_add(a, poly->c[i], a) != MP_OK)
            return false;
    }
    mp_int_set_value(b, 0);
    for(i = m; i >= 0; i--) {
        if(mp_int_mul_value(b, 2, b) != MP_OK || mp_int_add_value(b, g[i], b) != MP_OK)
            return false;
    }
    return mp_int_compare_zero(b) != 0 && mp_int_mod(a, b, poly->tmp[2]) == MP_OK && mp_int_compare_zero(poly->tmp[2]) == 0;
}

/*poly / g for a monic g of degree m, into poly when it divides with nothing over. false and poly untouched when not*/
static bool cyclo_divide(poly_t *poly, const long *g, int m) {
    mp_int a[POLY_MAX_DEGREE + 1] = { NULL }, q[POLY_MAX_DEGREE + 1] = { NULL };
    int n = poly->deg, i, j;
    bool ok = n >= m;

    for(i = 0; i <= n && ok; i++) {
        a[i] = mp_int_alloc();
        q[i] = mp_int_alloc();
        ok = a[i] != NULL && q[i] != NULL && mp_int_copy(poly->c[i], a[i]) == MP_OK;
    }
    for(i = n; i >= m && ok; i--) {
        ok = mp_int_copy(a[i], q[i - m]) == MP_OK;
        for(j = 0; j <= m && ok && mp_int_compare_zero(q[i - m]) != 0; j++) {
            ok = mp_int_mul_value(q[i - m], g[j], poly->tmp[0]) == MP_OK && mp_int_sub(a[i - m + j], poly->tmp[0], a[i - m + j]) == MP_OK;
        }
    }
    for(i = 0; i < m && ok; i++)
        ok = mp_int_compare_zero(a[i]) == 0;
    if(ok) {
        for(i = 0; i <= n - m; i++)
            mp_int_copy(q[i], poly->c[i]);
        for(i = n - m + 1; i <= n; i++)
            mp_int_set_value(poly->c[i], 0);
        poly->deg = n - m;
    }
    for(i = 0; i <= n; i++) {
        if(a[i] != NULL)
            mp_int_free(a[i]);
        if(q[i] != NULL)
            mp_int_free(q[i]);
    }
    return ok;
}

/*the Phi_d (d from 3) that divide it, x^6 + x^3 + 1 and x^8 + x^4 + 1 = (x^2 + x + 1)(x^2 - x + 1)(x^4 - x^2 + 1). the roots of 1 and -1 are already out*/
static void poly_take_cyclotomic(poly_t *poly) {
    long g[POLY_MAX_DEGREE + 1];
    int d, m;

    for(d = 3; d <= CYCLO_D_MAX && poly->deg >= 2 && poly->ncyc < POLY_MAX_DEGREE && !pcas_cancelled; d++) {
        m = cyclo_poly(d, g, poly->deg);
        if(m < 2)
            continue;
        while(poly->deg >= m && poly->ncyc < POLY_MAX_DEGREE && cyclo_may_divide(poly, g, m) && cyclo_divide(poly, g, m))
            poly->cyc[poly->ncyc++] = d;
    }
}

/*g as a sum in var, the way poly_to_ast does it for mp_int coefficients*/
static pcas_ast_t *cyclo_ast(Symbol var, const long *g, int m) {
    pcas_ast_t *sum = ast_MakeOperator(OP_ADD), *term;
    int i;

    for(i = m; i >= 0; i--) {
        if(g[i] == 0)
            continue;
        if(i == 0) {
            term = ast_MakeInt(g[i]);
        } else {
            term = factor_power_or_self(ast_MakeSymbol((Symbol)var), i);
            if(g[i] != 1)
                term = ast_MakeBinary(OP_MULT, ast_MakeInt(g[i]), term);
        }
        ast_ChildAppend(sum, term);
    }
    return sum;
}

#else

static void poly_take_cyclotomic(poly_t *poly) {
    (void)poly;
}

#endif

/*only even powers of X*/
static bool poly_even(poly_t *poly) {
    int i;

    for(i = 1; i <= poly->deg; i += 2)
        if(mp_int_compare_zero(poly->c[i]) != 0)
            return false;
    return poly->deg % 2 == 0;
}

/*an even quartic with no roots in X or X^2 can still be (Px^2 + Rx + S)(Px^2 - Rx + S) = (Px^2 + S)^2 - R^2x^2,
  so P^2 the top, S^2 the bottom and R^2 = 2PS - middle, S either sign. x^4+4 is (x^2+2x+2)(x^2-2x+2).
  any other split of an even one is two even ones, those were roots in X^2*/
static pcas_ast_t *poly_pair(poly_t *poly) {
    mp_int *f = poly->tmp; /*S, R, P, low to high like c*/
    pcas_ast_t *first;
    int sign;

    if(mp_int_copy(poly->c[4], f[2]) != MP_OK || !int_root(f[2], 2)
       || mp_int_copy(poly->c[0], f[0]) != MP_OK || !int_root(f[0], 2)) /*the bottom < 0 fails here too*/
        return NULL;
    for(sign = 1; sign >= -1; sign -= 2) {
        if(mp_int_mul(f[2], f[0], f[1]) == MP_OK && mp_int_mul_value(f[1], 2, f[1]) == MP_OK
           && mp_int_sub(f[1], poly->c[2], f[1]) == MP_OK && mp_int_compare_zero(f[1]) > 0 && int_root(f[1], 2)) {
            first = poly_to_ast(poly->var, f, 2);
            mp_int_neg(f[1], f[1]);
            return ast_MakeBinary(OP_MULT, first, poly_to_ast(poly->var, f, 2));
        }
        mp_int_neg(f[0], f[0]);
    }
    return NULL;
}

/*the factored form of e, or NULL if e isn't a polynomial or doesn't factor*/
static pcas_ast_t *poly_factor(pcas_ast_t *e) {
    poly_t *poly;
    pcas_ast_t *result = NULL, *pair = NULL;
    int pieces, i;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return NULL;
    poly = poly_new();
    if(poly == NULL)
        return NULL;
    if(!poly_read(e, poly)) {
        factor_poly_free(poly);
        return NULL;
    }
    poly_primitive(poly);

    poly_take_roots(poly, 1);
    poly_take_cyclotomic(poly);
    if(poly_even(poly))
        poly_take_roots(poly, 2);
    if(poly->deg == 4 && poly_even(poly) && (pair = poly_pair(poly)) != NULL)
        poly->deg = 0;

    /*only a change if it's now a product of two or more things*/
    pieces = (mp_rat_compare_value(poly->scale, 1, 1) != 0) + (poly->low > 0) + (poly->deg >= 1) + 2 * (pair != NULL) + poly->ncyc;
    for(i = 0; i < poly->found; i++)
        pieces += poly->mult[i];

    if(pieces >= 2) {
        result = ast_MakeOperator(OP_MULT);

        if(mp_rat_compare_value(poly->scale, 1, 1) != 0) {
            ast_ChildAppend(result, ast_MakeNumber(poly->scale));
            poly->scale = NULL;
        }
        if(poly->low > 0)
            ast_ChildAppend(result, factor_power_or_self(ast_MakeSymbol((Symbol)poly->var), poly->low));
        for(i = 0; i < poly->found; i++)
            ast_ChildAppend(result, factor_power_or_self(poly_binomial(poly->var, poly->fp[i], poly->fq[i], poly->fk[i]), poly->mult[i]));
#ifndef FLX_NO_CYCLOTOMIC
        for(i = 0; i < poly->ncyc; i++) {
            long g[POLY_MAX_DEGREE + 1];
            int m = cyclo_poly(poly->cyc[i], g, POLY_MAX_DEGREE), again = 1;

            while(i + 1 < poly->ncyc && poly->cyc[i + 1] == poly->cyc[i]) { /*the same one more times, taken one after the other*/
                again++;
                i++;
            }
            if(m >= 2)
                ast_ChildAppend(result, factor_power_or_self(cyclo_ast(poly->var, g, m), again));
        }
#endif
        if(pair != NULL)
            ast_ChildAppend(result, pair);
        if(poly->deg >= 1)
            ast_ChildAppend(result, poly_to_ast(poly->var, poly->c, poly->deg));
    }

    factor_poly_free(poly);
    return result;
}

/*b with its u put over v and multiplied by v^deg: 2u + 1 is 2u + v*/
static pcas_ast_t *homogenized(pcas_ast_t *b, Symbol u, Symbol v) {
    pcas_ast_t *h, *from, *to;
    int d = poly_degree(b, u, NULL);

    if(d < 1 || (h = ast_Copy(b)) == NULL)
        return ast_Copy(b);
    from = ast_MakeSymbol(u);
    to = ast_MakeBinary(OP_DIV, ast_MakeSymbol(u), ast_MakeSymbol(v));
    substitute(h, from, to);
    ast_Cleanup(from);
    ast_Cleanup(to);
    h = ast_MakeBinary(OP_MULT, h, factor_power_or_self(ast_MakeSymbol(v), d));
    expand(h, EXP_ALL);
    simplify(h, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL | SIMP_LIKE_TERMS);
    return h;
}

/*a -1 or other negative number out front*/
static bool negative_lead(pcas_ast_t *prod) {
    pcas_ast_t *c = ast_ChildGet(prod, 0);

    return c != NULL && c->type == NODE_NUMBER && mp_rat_compare_zero(c->op.num) < 0;
}

/*x^2 + 3xy + 2y^2 in two letters: P(t, 1), t = u, factored, then v put back. the product is checked against e, so one that isn't the same degree all through fails there*/
static pcas_ast_t *homogeneous_try(pcas_ast_t *e, Symbol u, Symbol v) {
    pcas_ast_t *g, *one, *f, *prod, *ch, *base, *chk, *ee;
    int n, m, pieces;
    double pw;
    bool same;

    n = poly_degree(ast_ChildGet(e, 0), u, NULL) + poly_degree(ast_ChildGet(e, 0), v, NULL); /*the first term's degree*/
    m = n - poly_degree(e, u, NULL); /*the v^m that P(t, 1) lost*/
    g = ast_Copy(e);
    base = ast_MakeSymbol(v);
    one = ast_MakeInt(1);
    substitute(g, base, one);
    ast_Cleanup(base);
    ast_Cleanup(one);
    simplify(g, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL | SIMP_LIKE_TERMS);
    f = poly_factor(g);
    ast_Cleanup(g);
    if(f == NULL)
        return NULL;
    for(ch = ast_ChildGet(f, 0), pieces = 0; ch != NULL; ch = ch->next) { /*-x + y is only -(x - y), not a factoring*/
        if(ch->type == NODE_NUMBER)
            continue;
        if(isoptype(ch, OP_POW) && ast_ChildGet(ch, 1) != NULL && is_whole_node(ast_ChildGet(ch, 1)) && approx_double(ast_ChildGet(ch, 1), &pw))
            pieces += (int)pw;
        else
            pieces++;
    }
    if(m < 0 || pieces < 2) {
        ast_Cleanup(f);
        return NULL;
    }
    prod = ast_MakeOperator(OP_MULT);
    for(ch = ast_ChildGet(f, 0); ch != NULL; ch = ch->next) {
        if(isoptype(ch, OP_POW)) {
            base = homogenized(ast_ChildGet(ch, 0), u, v);
            ast_ChildAppend(prod, ast_MakeBinary(OP_POW, base, ast_Copy(ast_ChildGet(ch, 1))));
        } else {
            ast_ChildAppend(prod, homogenized(ch, u, v));
        }
    }
    ast_Cleanup(f);
    if(m > 0)
        ast_ChildAppend(prod, factor_power_or_self(ast_MakeSymbol(v), m));
    chk = ast_Copy(prod);
    ee = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(e));
    chk = ast_MakeBinary(OP_ADD, chk, ee);
    expand(chk, EXP_ALL);
    simplify(chk, SIMP_ALL);
    same = chk != NULL && is_ast_int(chk, 0);
    ast_Cleanup(chk);
    if(!same || pcas_cancelled) {
        ast_Cleanup(prod);
        return NULL;
    }
    return prod;
}

/*the letter with more in it is t (x^3 - a x^2 is t^3 - t^2, not -t + 1), the other way round when that leaves a minus out front, x^2 y - y^3 with t = y is -y(-x + y)(x + y), with t = x it is y(x - y)(x + y)*/
static pcas_ast_t *homogeneous_factor(pcas_ast_t *e) {
    pcas_ast_t *r, *r2;
    Symbol s, u = SYM_INVALID, v = SYM_INVALID;

    if(e == NULL || !isoptype(e, OP_ADD)) /*NULL is oom*/
        return NULL;
    for(s = SYM_A; s <= SYM_Z; s++) {
        if(!has_symbol(e, s))
            continue;
        if(u == SYM_INVALID)
            u = s;
        else if(v == SYM_INVALID)
            v = s;
        else
            return NULL;
    }
    if(v == SYM_INVALID || poly_degree(e, u, NULL) < 1 || poly_degree(e, v, NULL) < 1)
        return NULL;
    if(poly_degree(e, v, NULL) > poly_degree(e, u, NULL)) {
        s = u;
        u = v;
        v = s;
    }
    r = homogeneous_try(e, u, v);
    if(r != NULL && negative_lead(r)) {
        r2 = homogeneous_try(e, v, u);
        if(r2 != NULL && !negative_lead(r2)) {
            ast_Cleanup(r);
            return r2;
        }
        ast_Cleanup(r2);
    }
    return r;
}

/*the square root of D when it is a polynomial's square: 4 a^2 is 2 a, 4 y^2 + 8 y + 4 is 2 (y + 1). new, NULL when it isn't*/
static pcas_ast_t *exact_sqrt(pcas_ast_t *D) {
    pcas_ast_t *r, *t, *f;
    double v, w;
    long k;

    if(D == NULL)
        return NULL;
    if(D->type == NODE_NUMBER) {
        if(!approx_double(D, &v) || v < 0 || v > 1000000 || v != (double)(long)v)
            return NULL;
        for(k = 0; (double)(k * k) < v; k++)
            ;
        return (double)(k * k) == v ? ast_MakeInt((int)k) : NULL;
    }
    if(isoptype(D, OP_POW)) {
        if(ast_ChildGet(D, 1) == NULL || !is_whole_node(ast_ChildGet(D, 1)) || !approx_double(ast_ChildGet(D, 1), &w) || w < 2 || ((long)w) % 2 != 0)
            return NULL;
        return factor_power_or_self(ast_Copy(ast_ChildGet(D, 0)), (int)w / 2);
    }
    if(isoptype(D, OP_MULT)) {
        r = ast_MakeOperator(OP_MULT);
        for(t = ast_ChildGet(D, 0); t != NULL && r != NULL; t = t->next) {
            f = exact_sqrt(t);
            if(f == NULL) {
                ast_Cleanup(r);
                return NULL;
            }
            ast_ChildAppend(r, f);
        }
        return r;
    }
    if(isoptype(D, OP_ADD)) { /*factored, 4y^2 + 8y + 4 is 4 (y + 1)^2*/
        f = ast_Copy(D);
        if(f == NULL) /*oom*/
            return NULL;
        factor(f, FAC_POLYNOMIAL);
        r = isoptype(f, OP_ADD) ? NULL : exact_sqrt(f);
        ast_Cleanup(f);
        return r;
    }
    return NULL;
}

/*s^2 + b s + c with letters in b and c, b^2 - 4c a polynomial's square: (s + (b - d)/2)(s + (b + d)/2), d its root. x^2 + 2xy + y^2 - a^2, x^2 - y^2 - 2y - 1. checked against e after*/
static pcas_ast_t *quadratic_letter_factor(pcas_ast_t *e) {
    pcas_ast_t *c[3], *D, *d, *f1, *f2, *chk, *prod = NULL, *sv;
    Symbol s;
    int i;
    bool same;

    if(e == NULL || !isoptype(e, OP_ADD))
        return NULL;
    for(s = SYM_A; s <= SYM_Z && prod == NULL; s++) {
        if(!has_symbol(e, s) || !has_other_letter(e, s) || poly_degree(e, s, NULL) != 2 || poly_coefs(e, s, c) != 2) /*one letter goes to poly_factor*/
            continue;
        if(!is_ast_int(c[2], 1)) {
            for(i = 0; i < 3; i++)
                ast_Cleanup(c[i]);
            continue;
        }
        D = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, c[1] != NULL ? ast_Copy(c[1]) : ast_MakeInt(0), ast_MakeInt(2)),
                           ast_MakeBinary(OP_MULT, ast_MakeInt(-4), c[0] != NULL ? ast_Copy(c[0]) : ast_MakeInt(0)));
        expand(D, EXP_ALL);
        simplify(D, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL | SIMP_LIKE_TERMS);
        d = exact_sqrt(D);
        ast_Cleanup(D);
        if(d != NULL && !is_ast_int(d, 0)) {
            sv = ast_MakeSymbol(s);
            f1 = ast_MakeBinary(OP_ADD, ast_Copy(sv), ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ADD, c[1] != NULL ? ast_Copy(c[1]) : ast_MakeInt(0), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(d))), ast_MakeInt(2)));
            f2 = ast_MakeBinary(OP_ADD, sv, ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ADD, c[1] != NULL ? ast_Copy(c[1]) : ast_MakeInt(0), ast_Copy(d)), ast_MakeInt(2)));
            expand(f1, EXP_ALL);
            expand(f2, EXP_ALL);
            simplify(f1, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL | SIMP_LIKE_TERMS);
            simplify(f2, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL | SIMP_LIKE_TERMS);
            prod = ast_MakeBinary(OP_MULT, f1, f2);
            chk = ast_MakeBinary(OP_ADD, ast_Copy(prod), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(e)));
            expand(chk, EXP_ALL);
            simplify(chk, SIMP_ALL);
            same = chk != NULL && is_ast_int(chk, 0);
            ast_Cleanup(chk);
            if(!same || pcas_cancelled) {
                ast_Cleanup(prod);
                prod = NULL;
            }
        }
        ast_Cleanup(d);
        for(i = 0; i < 3; i++)
            ast_Cleanup(c[i]);
    }
    return prod;
}

/*factors e as one polynomial if it is one (products expanded first). if not,
the polynomials in its top-level parts: the top and bottom of a fraction, the
factors of a product, the base of a power. not inside functions: sin(X^2 _ 1)
stays as it is.*/
bool factor_factor_polynomial(pcas_ast_t *e) {
    pcas_ast_t *copy, *result, *child;
    bool changed = false;

    if(pcas_cancelled) /*Fluxion: stop here, the answer's being thrown away*/
        return false;

    if(e->type != NODE_OPERATOR)
        return false;

    copy = ast_Copy(e);
    expand(copy, EXP_ALL);
    simplify(copy, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL | SIMP_LIKE_TERMS);
    result = poly_factor(copy);
    if(result == NULL)
        result = homogeneous_factor(copy);
    if(result == NULL)
        result = quadratic_letter_factor(copy);
    ast_Cleanup(copy);

    if(result != NULL) {
        simplify(result, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);
        replace_node(e, result);
        return true;
    }

    if(isoptype(e, OP_DIV) || isoptype(e, OP_MULT)) {
        for(child = ast_ChildGet(e, 0); child != NULL; child = child->next)
            changed |= factor_factor_polynomial(child);
    } else if(isoptype(e, OP_POW)) {
        changed = factor_factor_polynomial(ast_ChildGet(e, 0));
    }

    /*a factored part is a product inside this one: flatten it*/
    if(changed) {
        simplify(e, SIMP_COMMUTATIVE);
        while(simplify_like_terms_multiplication(e)); /*Fluxion: (X_1)(2X_2) is 2(X_1)(X_1) after the flatten*/
    }
    return changed;
}
