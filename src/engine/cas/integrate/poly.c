#include "shared.h"

/*a polynomial multiplied out, e taken*/
pcas_ast_t *integ_poly_tidy(pcas_ast_t *e) {
    expand(e, EXP_ALL);
    simplify(e, SIMP_LIGHT | SIMP_LIKE_TERMS);
    return e;
}

static pcas_ast_t *poly_mult(pcas_ast_t *a, pcas_ast_t *b) {
    return integ_poly_tidy(ast_MakeBinary(OP_MULT, ast_Copy(a), ast_Copy(b)));
}

static pcas_ast_t *poly_minus(pcas_ast_t *a, pcas_ast_t *b) {
    return integ_poly_tidy(ast_MakeBinary(OP_ADD, ast_Copy(a), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(b))));
}

static pcas_ast_t *poly_mod(pcas_ast_t *a, pcas_ast_t *b, Symbol var) {
    pcas_ast_t *r = poly_remainder(a, b, var);

    return r != NULL ? integ_poly_tidy(r) : NULL;
}

/*a/b when it divides evenly, NULL when it doesn't*/
static pcas_ast_t *poly_exact(pcas_ast_t *a, pcas_ast_t *b, Symbol var) {
    bool exact;
    pcas_ast_t *q = poly_quotient(a, b, var, &exact);

    if(q == NULL || exact)
        return q != NULL ? integ_poly_tidy(q) : NULL;
    ast_Cleanup(q);
    return NULL;
}

/*s with s a = 1 mod b by Euclid on the remainders, the t of t0 - q t1 riding along. new, NULL when a and b share a factor*/
static pcas_ast_t *inverse_mod(pcas_ast_t *a, pcas_ast_t *b, Symbol var) {
    pcas_ast_t *r0 = integ_poly_tidy(ast_Copy(b)), *r1 = poly_mod(a, b, var), *t0 = ast_MakeInt(0), *t1 = ast_MakeInt(1), *q, *r2, *t2, *qt, *s = NULL;
    bool exact;
    int guard;

    for(guard = 0; r1 != NULL && !is_ast_int(r1, 0) && poly_degree(r1, var, NULL) > 0 && guard < 40 && !pcas_cancelled; guard++) {
        q = poly_quotient(r0, r1, var, &exact);
        r2 = poly_mod(r0, r1, var);
        qt = q != NULL ? poly_mult(q, t1) : NULL;
        t2 = qt != NULL ? poly_minus(t0, qt) : NULL;
        ast_Cleanup(q);
        ast_Cleanup(qt);
        ast_Cleanup(r0);
        ast_Cleanup(t0);
        r0 = r1;
        t0 = t1;
        r1 = t2 != NULL ? r2 : NULL;
        t1 = t2;
        if(t2 == NULL)
            ast_Cleanup(r2);
    }
    if(r1 != NULL && t1 != NULL && !is_ast_int(r1, 0) && poly_degree(r1, var, NULL) == 0)
        s = integ_poly_tidy(ast_MakeBinary(OP_MULT, ast_Copy(t1), ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(r1))));
    ast_Cleanup(r0);
    ast_Cleanup(r1);
    ast_Cleanup(t0);
    ast_Cleanup(t1);
    return s;
}

/*B/V^m for squarefree V, one power at a time: B = B1 V' + C1 V gives -B1/((m-1) V^(m-1)) and C1 + B1'/(m-1) over V^(m-1). the rational parts into sum, and the integral left over V. false when it didn't work out*/
static bool reduce_power(pcas_ast_t *sum, pcas_ast_t *B, pcas_ast_t *V, int m, pcas_ast_t *scale, pcas_ast_t *x) {
    Symbol var = x->op.symbol;
    pcas_ast_t *dV = slope_of(V, x), *s = NULL, *cur = ast_Copy(B), *sb, *B1, *prod, *diff, *C1, *den, *dB1, *top;
    bool ok = dV != NULL && cur != NULL;

    if(ok) {
        integ_poly_tidy(dV);
        s = inverse_mod(dV, V, var);
        ok = s != NULL;
    }
    for(; ok && m > 1 && !pcas_cancelled; m--) {
        sb = poly_mult(cur, s);
        B1 = poly_mod(sb, V, var);
        prod = B1 != NULL ? poly_mult(B1, dV) : NULL;
        diff = prod != NULL ? poly_minus(cur, prod) : NULL;
        C1 = diff != NULL ? poly_exact(diff, V, var) : NULL;
        ok = C1 != NULL && (dB1 = slope_of(B1, x)) != NULL;
        if(ok) {
            den = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_MULT, ast_Copy(scale), ast_MakeInt(m - 1)), integ_factor_power(V, m - 1));
            simplify(den, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);
            ast_ChildAppend(sum, ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(B1)), den));
            top = integ_poly_tidy(ast_MakeBinary(OP_ADD, ast_Copy(C1), ast_MakeBinary(OP_MULT, dB1, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(m - 1)))));
            ast_Cleanup(cur);
            cur = top;
        }
        ast_Cleanup(sb);
        ast_Cleanup(B1);
        ast_Cleanup(prod);
        ast_Cleanup(diff);
        ast_Cleanup(C1);
    }
    if(ok && !is_ast_int(cur, 0)) {
        den = ast_MakeBinary(OP_MULT, ast_Copy(scale), ast_Copy(V));
        simplify(den, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);
        ast_ChildAppend(sum, integ_integral(ast_MakeBinary(OP_DIV, cur, den), x));
        cur = NULL;
    }
    ast_Cleanup(cur);
    ast_Cleanup(dV);
    ast_Cleanup(s);
    return ok;
}

/*gcd of two polynomials in var by Euclid, new, any scale*/
static pcas_ast_t *poly_gcd(pcas_ast_t *a, pcas_ast_t *b, Symbol var) {
    pcas_ast_t *r0 = integ_poly_tidy(ast_Copy(a)), *r1 = integ_poly_tidy(ast_Copy(b)), *r2;
    int guard;

    for(guard = 0; r1 != NULL && !is_ast_int(r1, 0) && guard < 40 && !pcas_cancelled; guard++) {
        r2 = poly_mod(r0, r1, var);
        ast_Cleanup(r0);
        r0 = r1;
        r1 = r2;
    }
    ast_Cleanup(r1);
    return r0;
}

/*p divided by its lead, new*/
static pcas_ast_t *poly_monic(pcas_ast_t *p, Symbol var) {
    pcas_ast_t *lead;

    if(poly_degree(p, var, &lead) < 0)
        return NULL;
    return integ_poly_tidy(ast_MakeBinary(OP_DIV, ast_Copy(p), lead));
}

/*Yun's square-free split of g: the product of base[i]^mult[i] times the lead of g. the bases are new, monic and have no repeated factor in them, though they needn't be irreducable. false when there's more than max of them*/
static bool squarefree_split(pcas_ast_t *g, pcas_ast_t *x, pcas_ast_t *base[], int mult[], int max, int *nf, pcas_ast_t **scale) {
    Symbol var = x->op.symbol;
    pcas_ast_t *P = integ_poly_tidy(ast_Copy(g)), *lead = NULL, *dP, *a, *b, *c, *d, *ai, *db, *t;
    bool ok = true;
    int i;

    *nf = 0;
    if(poly_degree(P, var, &lead) < 1) {
        ast_Cleanup(P);
        ast_Cleanup(lead);
        return false;
    }
    ast_Cleanup(*scale);
    *scale = lead;
    t = poly_monic(P, var);
    ast_Cleanup(P);
    P = t;
    dP = integ_poly_tidy(slope_of(P, x));
    a = poly_gcd(P, dP, var);
    b = poly_exact(P, a, var);
    c = poly_exact(dP, a, var);
    db = b != NULL ? slope_of(b, x) : NULL;
    d = c != NULL && db != NULL ? poly_minus(c, db) : NULL;
    ast_Cleanup(db);
    ast_Cleanup(c);
    for(i = 1; d != NULL && b != NULL && poly_degree(b, var, NULL) > 0 && !pcas_cancelled; i++) {
        ai = poly_gcd(b, d, var);
        if(poly_degree(ai, var, NULL) > 0) {
            if(*nf == max) {
                ok = false;
                ast_Cleanup(ai);
                break;
            }
            base[*nf] = poly_monic(ai, var);
            mult[(*nf)++] = i;
        }
        t = poly_exact(b, ai, var);
        ast_Cleanup(b);
        b = t;
        c = poly_exact(d, ai, var);
        ast_Cleanup(ai);
        ast_Cleanup(d);
        db = b != NULL ? slope_of(b, x) : NULL;
        d = c != NULL && db != NULL ? poly_minus(c, db) : NULL;
        ast_Cleanup(c);
        ast_Cleanup(db);
    }
    ok = ok && d != NULL && b != NULL;
    ast_Cleanup(P);
    ast_Cleanup(dP);
    ast_Cleanup(a);
    ast_Cleanup(b);
    ast_Cleanup(d);
    if(!ok) {
        for(i = 0; i < *nf; i++)
            ast_Cleanup(base[i]);
        *nf = 0;
    }
    return ok;
}

/*x^2*/
static bool is_x_squared(pcas_ast_t *t, pcas_ast_t *x) {
    return isoptype(t, OP_POW) && ast_Compare(ast_ChildGet(t, 0), x) && is_ast_int(ast_ChildGet(t, 1), 2);
}

/*k/(x^2 + c)^m and x^2/(x^2 + c)^m with a letter in c, m 2 to 6. int 1/V^m = x/(2c(m-1)V^(m-1)) + (2m-3)/(2c(m-1)) int 1/V^(m-1), and x^2/V^m = 1/V^(m-1) - c/V^m*/
const char *integ_quadratic_power(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *B, *base, *c = NULL, *low, *cV, *whole, *t;
    mp_small m;
    bool x2top;

    if(!isoptype(f, OP_DIV))
        return NULL;
    B = ast_ChildGet(f, 1);
    if(!isoptype(B, OP_POW) || !whole_number(ast_ChildGet(B, 1), &m) || m < 2 || m > 6)
        return NULL;
    base = ast_ChildGet(B, 0);
    if(!isoptype(base, OP_ADD) || ast_ChildLength(base) != 2)
        return NULL;
    for(t = ast_ChildGet(base, 0); t != NULL; t = t->next)
        if(is_x_squared(t, x))
            c = t == ast_ChildGet(base, 0) ? ast_ChildGet(base, 1) : ast_ChildGet(base, 0);
    x2top = is_x_squared(ast_ChildGet(f, 0), x);
    if(c == NULL || has_symbol(c, x->op.symbol) || !has_other_letter(c, x->op.symbol) || (!x2top && has_symbol(ast_ChildGet(f, 0), x->op.symbol)))
        return NULL;
    low = ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeBinary(OP_POW, ast_Copy(base), ast_MakeInt(m - 1)));
    cV = ast_MakeBinary(OP_MULT, ast_Copy(c), ast_MakeBinary(OP_POW, ast_Copy(base), ast_MakeInt(m - 1)));
    whole = ast_MakeBinary(OP_ADD,
        ast_MakeBinary(OP_DIV, ast_Copy(x), ast_MakeBinary(OP_MULT, ast_MakeInt(2 * (m - 1)), cV)),
        ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt(2 * m - 3), ast_MakeBinary(OP_MULT, ast_MakeInt(2 * (m - 1)), ast_Copy(c))), integ_integral(ast_Copy(low), x)));
    if(x2top)
        whole = ast_MakeBinary(OP_ADD, integ_integral(low, x), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_MULT, ast_Copy(c), whole)));
    else {
        ast_Cleanup(low);
        whole = ast_MakeBinary(OP_MULT, ast_Copy(ast_ChildGet(f, 0)), whole);
    }
    replace_node(e, whole);
    return "int 1/V^m reduces to 1/V^(m-1), V = x^2 + c";
}

/*P/Q for any Q that factors, P of a lower degree: each factor b^m split off by B U + C b^m = P (extended gcd), then b^m taken down to b a power at a time. no cap on the degree, partial_general's system of unknowns was*/
const char *integ_reduction(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *g, *scale = ast_MakeInt(1), *sum = ast_MakeOperator(OP_ADD), *A = NULL, *W, *U, *s, *B, *C, *base[FACTORS_MAX];
    Symbol var = x->op.symbol;
    int mult[FACTORS_MAX], nf = 0, i, j, dq, dp;
    bool ok, own = false; /*own: the bases are new trees from squarefree_split, not parts of g*/

    if(!isoptype(f, OP_DIV) || x->type != NODE_SYMBOL || !integ_numbers_and(f, var)) {
        ast_Cleanup(scale); /*made above*/
        ast_Cleanup(sum);
        return NULL;
    }
    dq = poly_degree(ast_ChildGet(f, 1), var, NULL);
    dp = poly_degree(ast_ChildGet(f, 0), var, NULL);
    if(dq < 2 || dp < 0 || dp >= dq || scale == NULL || sum == NULL || (g = ast_Copy(ast_ChildGet(f, 1))) == NULL) {
        ast_Cleanup(scale);
        ast_Cleanup(sum);
        return NULL;
    }
    factor(g, FAC_POLYNOMIAL);
    ok = integ_split_factors(g, var, base, mult, FACTORS_MAX, &nf, &scale) && nf > 0 && (A = integ_poly_tidy(ast_Copy(ast_ChildGet(f, 0)))) != NULL;
    for(i = 0; ok && i < nf && !own; i++) { /*factor() leaves a squared quartic multiplied out as one factor, or a whole cube*/
        if(mult[i] == 1 && poly_degree(base[i], var, NULL) >= 3) {
            s = integ_poly_tidy(slope_of(base[i], x));
            W = poly_gcd(base[i], s, var);
            own = poly_degree(W, var, NULL) > 0;
            ast_Cleanup(s);
            ast_Cleanup(W);
        }
    }
    if(own) {
        ok = squarefree_split(g, x, base, mult, FACTORS_MAX, &nf, &scale) && (nf > 1 || mult[0] > 1);
        if(!ok)
            own = false;
    }
    ok = ok && (nf > 1 || mult[0] > 1);
    for(i = 0; ok && i < nf && !pcas_cancelled; i++) {
        W = integ_factor_power(base[i], mult[i]);
        B = C = NULL;
        if(i == nf - 1) {
            B = ast_Copy(A);
        } else {
            U = ast_MakeOperator(OP_MULT);
            for(j = i + 1; j < nf; j++)
                ast_ChildAppend(U, integ_factor_power(base[j], mult[j]));
            integ_poly_tidy(U);
            s = inverse_mod(U, W, var);
            if(s != NULL) {
                pcas_ast_t *sa = poly_mult(A, s), *bu, *rest;

                B = poly_mod(sa, W, var);
                bu = B != NULL ? poly_mult(B, U) : NULL;
                rest = bu != NULL ? poly_minus(A, bu) : NULL; /*A - B U, W goes into it*/
                C = rest != NULL ? poly_exact(rest, W, var) : NULL;
                ast_Cleanup(sa);
                ast_Cleanup(bu);
                ast_Cleanup(rest);
            }
            ast_Cleanup(s);
            ast_Cleanup(U);
            ok = C != NULL;
        }
        ok = ok && B != NULL && reduce_power(sum, B, base[i], mult[i], scale, x);
        ast_Cleanup(W);
        ast_Cleanup(B);
        ast_Cleanup(A);
        A = C;
    }
    for(i = 0; own && i < nf; i++)
        ast_Cleanup(base[i]);
    if(!ok || ast_ChildLength(sum) == 0) {
        ast_Cleanup(A);
        ast_Cleanup(g);
        ast_Cleanup(scale);
        ast_Cleanup(sum);
        return NULL;
    }
    ast_Cleanup(g);
    ast_Cleanup(scale);
    replace_node(e, sum);
    return "P/Q = B/V^m + C/U, then B/V^m = -B1/((m-1)V^(m-1)) + (C1 + B1'/(m-1))/V^(m-1)";
}

/*a coefficient poly_coefs left (NULL is 0), as its own copy*/
pcas_ast_t *integ_coef_copy(pcas_ast_t *c) {
    return c != NULL ? ast_Copy(c) : ast_MakeInt(0);
}

/*the coefficients of p in x up to degree max, new trees (a zero is a 0 node). false when something doesn't divide out*/
bool integ_poly_split(pcas_ast_t *p, pcas_ast_t *x, pcas_ast_t *c[], int max) {
    pcas_ast_t *cur = integ_poly_tidy(ast_Copy(p)), *t;
    int k;

    for(k = 0; k <= max; k++)
        c[k] = NULL;
    for(k = 0; k <= max; k++) {
        c[k] = poly_mod(cur, x, x->op.symbol);
        if(c[k] == NULL)
            break;
        t = poly_minus(cur, c[k]);
        ast_Cleanup(cur);
        if(t == NULL) { /*oom*/
            cur = NULL;
            break;
        }
        cur = is_ast_int(t, 0) ? t : poly_exact(t, x, x->op.symbol);
        if(cur != t)
            ast_Cleanup(t);
        if(cur == NULL)
            break;
    }
    ast_Cleanup(cur);
    if(k <= max) {
        for(k = 0; k <= max; k++) {
            ast_Cleanup(c[k]);
            c[k] = NULL;
        }
        return false;
    }
    return true;
}
