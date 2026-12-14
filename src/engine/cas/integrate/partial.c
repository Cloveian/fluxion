#include "shared.h"

/*top divided by Q: integral of q (or q/Q) plus integral of the remainder over rem_bottom. e is the integral node*/
static const char *divide_split(pcas_ast_t *e, pcas_ast_t *Q, pcas_ast_t *rem_bottom, bool q_over_Q) {
    pcas_ast_t *top = ast_ChildGet(ast_ChildGet(e, 0), 0), *x = ast_ChildGet(e, 1), *q, *r, *sum;
    bool exact;

    if((q = poly_quotient(top, Q, x->op.symbol, &exact)) == NULL)
        return NULL;
    if(q_over_Q)
        q = ast_MakeBinary(OP_DIV, q, ast_Copy(Q));
    if(exact) {
        replace_node(e, integ_integral(q, x));
        return "a/b = q";
    }
    r = poly_remainder(top, Q, x->op.symbol);
    if(r == NULL || (sum = ast_MakeOperator(OP_ADD)) == NULL) {
        ast_Cleanup(q);
        ast_Cleanup(r);
        return NULL;
    }
    ast_ChildAppend(sum, integ_integral(q, x));
    ast_ChildAppend(sum, integ_integral(ast_MakeBinary(OP_DIV, r, ast_Copy(rem_bottom)), x));
    replace_node(e, sum);
    return "a/b = q + r/b";
}

/*an a/b anywhere in e*/
static bool has_fraction(pcas_ast_t *e) {
    pcas_ast_t *c;

    if(e == NULL || e->type != NODE_OPERATOR) /*oom*/
        return false;
    if(isoptype(e, OP_DIV))
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(has_fraction(c))
            return true;
    return false;
}

/*e as N/D with nothing fractional in N, for sums, whole powers and products. new trees, false for a shape it doesnt take*/
bool integ_over_one(pcas_ast_t *e, pcas_ast_t **N, pcas_ast_t **D) {
    pcas_ast_t *c, *n, *d, *t;
    mp_small p;

    *N = *D = NULL;
    if(!has_fraction(e)) {
        *N = ast_Copy(e);
        *D = ast_MakeInt(1);
        return *N != NULL && *D != NULL;
    }
    if(isoptype(e, OP_ADD)) {
        t = ast_Copy(e);
        if(t != NULL) /* oom */
            comdenom(t, false);
        if(t != NULL && isoptype(t, OP_DIV) && ast_ChildLength(t) == 2 && !has_fraction(ast_ChildGet(t, 0)) && !has_fraction(ast_ChildGet(t, 1))) {
            *N = ast_Copy(ast_ChildGet(t, 0));
            *D = ast_Copy(ast_ChildGet(t, 1));
        }
        ast_Cleanup(t);
        if(*N != NULL && *D != NULL)
            return true;
        /*comdenom didnt get it (a fraction under a power): n1/d1 + n2/d2 is (n1 d2 + n2 d1) over d1 d2, any number of terms*/
        {
            pcas_ast_t *ns[8], *ds[8];
            int k, m = 0, j;
            bool ok = ast_ChildLength(e) <= 8;

            for(c = ast_ChildGet(e, 0); ok && c != NULL; c = c->next)
                ok = integ_over_one(c, &ns[m], &ds[m]) && ++m > 0;
            if(ok) {
                *N = ast_MakeOperator(OP_ADD);
                *D = ast_MakeOperator(OP_MULT);
                for(k = 0; k < m; k++) {
                    t = ast_MakeOperator(OP_MULT);
                    ast_ChildAppend(t, ast_Copy(ns[k]));
                    for(j = 0; j < m; j++)
                        if(j != k)
                            ast_ChildAppend(t, ast_Copy(ds[j]));
                    ast_ChildAppend(*N, t);
                    ast_ChildAppend(*D, ast_Copy(ds[k]));
                }
            }
            for(k = 0; k < m; k++) {
                ast_Cleanup(ns[k]);
                ast_Cleanup(ds[k]);
            }
            return ok;
        }
    }
    if(isoptype(e, OP_DIV)) { /*(a/b)/(c/d) is ad over bc*/
        pcas_ast_t *n2, *d2;

        if(!integ_over_one(ast_ChildGet(e, 0), &n, &d))
            return false;
        if(!integ_over_one(ast_ChildGet(e, 1), &n2, &d2)) {
            ast_Cleanup(n);
            ast_Cleanup(d);
            return false;
        }
        *N = ast_MakeBinary(OP_MULT, n, d2);
        *D = ast_MakeBinary(OP_MULT, d, n2);
        return true;
    }
    if(isoptype(e, OP_POW) && whole_number(ast_ChildGet(e, 1), &p) && p > 0 && integ_over_one(ast_ChildGet(e, 0), &n, &d)) {
        *N = ast_MakeBinary(OP_POW, n, ast_MakeInt(p));
        *D = ast_MakeBinary(OP_POW, d, ast_MakeInt(p));
        return true;
    }
    if(isoptype(e, OP_MULT)) {
        *N = ast_MakeOperator(OP_MULT);
        *D = ast_MakeOperator(OP_MULT);
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next) {
            if(!integ_over_one(c, &n, &d)) {
                ast_Cleanup(*N);
                ast_Cleanup(*D);
                *N = *D = NULL;
                return false;
            }
            ast_ChildAppend(*N, n);
            ast_ChildAppend(*D, d);
        }
        return true;
    }
    return false;
}

/*1/(15x + 2/x + 13) over one bottom, 1/(e^x + 1/e^x)^3 too*/
const char *integ_fraction_bottom(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *N, *D;

    if(!isoptype(f, OP_DIV) || !has_fraction(ast_ChildGet(f, 1)) || !integ_over_one(ast_ChildGet(f, 1), &N, &D))
        return NULL;
    replace_node(e, integ_integral(ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(ast_ChildGet(f, 0)), D), N), x)); /*top D over N*/
    return "one fraction on the bottom, 1/X + 1 = (X + 1)/X";
}

#define LETTER_DEG_MAX 6 /*x^6/(a x + b), past that it is a lot of terms*/

/*P(x)/(a x + b) with a letter in a: r = -b/a, P = (x - r) q + P(r), q = sum of c_k x^j r^(k-1-j) over the c_k x^k in P*/
const char *integ_letter_linear_bottom(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *a, *b, *zero, *r, *d, *next, *c, *q, *sum;
    int deg, j, k, fact = 1;
    bool done;

    if(!isoptype(f, OP_DIV) || !isoptype(ast_ChildGet(f, 1), OP_ADD))
        return NULL;
    deg = poly_degree(ast_ChildGet(f, 0), x->op.symbol, NULL);
    if(deg < 1 || deg > LETTER_DEG_MAX || (a = integ_linear(ast_ChildGet(f, 1), x)) == NULL)
        return NULL;
    if(a->type == NODE_NUMBER || !has_other_letter(a, x->op.symbol)) {
        ast_Cleanup(a);
        return NULL;
    }
    zero = ast_MakeInt(0);
    b = ast_Copy(ast_ChildGet(f, 1));
    substitute(b, x, zero);
    r = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), b), ast_Copy(a));
    simplify(r, SIMP_ALL);
    q = ast_MakeOperator(OP_ADD);
    d = ast_Copy(ast_ChildGet(f, 0));
    for(k = 0; k <= deg && d != NULL && q != NULL; k++) { /*c_k is the k-th slope at 0 over k!*/
        if(k > 0) {
            c = ast_Copy(d);
            substitute(c, x, zero);
            c = ast_MakeBinary(OP_DIV, c, ast_MakeInt(fact));
            for(j = 0; j < k; j++)
                ast_ChildAppend(q, ast_MakeBinary(OP_MULT, ast_Copy(c), ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeInt(j)),
                                                  ast_MakeBinary(OP_POW, ast_Copy(r), ast_MakeInt(k - 1 - j)))));
            ast_Cleanup(c);
        }
        next = slope_of(d, x);
        ast_Cleanup(d);
        d = next;
        fact *= k + 1;
    }
    done = d != NULL; /*slope_of failed part way, q is short*/
    ast_Cleanup(d);
    ast_Cleanup(zero);
    c = ast_Copy(ast_ChildGet(f, 0));
    substitute(c, x, r); /*P(r)*/
    ast_Cleanup(r);
    if(!done || q == NULL || pcas_cancelled || (sum = ast_MakeOperator(OP_ADD)) == NULL) {
        ast_Cleanup(a);
        ast_Cleanup(q);
        ast_Cleanup(c);
        return NULL;
    }
    expand(q, EXP_ALL);
    simplify(q, SIMP_ALL);
    simplify(c, SIMP_ALL);
    ast_ChildAppend(sum, ast_MakeBinary(OP_DIV, integ_integral(q, x), a));
    ast_ChildAppend(sum, integ_integral(ast_MakeBinary(OP_DIV, c, ast_Copy(ast_ChildGet(f, 1))), x));
    replace_node(e, sum);
    return "P/(ax + b) = q/a + P(r)/(ax + b), r = -b/a";
}

/*P(x)/(a x + b)^m with a letter for a: u = a x + b, P((u - b)/a) = sum of d_j u^j, each term d_j u^(j-m) du / a. u is a letter not in f*/
const char *integ_letter_linear_power(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *B, *L, *a, *b, *zero, *uvar, *P, *back, *d, *next, *c, *sum, *term;
    mp_small m;
    int deg, j, fact = 1;
    Symbol us;

    if(!isoptype(f, OP_DIV))
        return NULL;
    B = ast_ChildGet(f, 1);
    if(!isoptype(B, OP_POW))
        return NULL;
    L = ast_ChildGet(B, 0);
    if(!whole_number(ast_ChildGet(B, 1), &m) || m < 2 || m > 6 || !isoptype(L, OP_ADD))
        return NULL;
    deg = poly_degree(ast_ChildGet(f, 0), x->op.symbol, NULL);
    if(deg < 1 || deg > LETTER_DEG_MAX || (a = integ_linear(L, x)) == NULL)
        return NULL;
    if(a->type == NODE_NUMBER || !has_other_letter(a, x->op.symbol)) {
        ast_Cleanup(a);
        return NULL;
    }
    for(us = SYM_Z; us > SYM_A && (us == x->op.symbol || has_symbol(f, us)); us--)
        ;
    zero = ast_MakeInt(0);
    uvar = ast_MakeSymbol(us);
    b = ast_Copy(L);
    substitute(b, x, zero);
    back = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ADD, ast_Copy(uvar), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), b)), ast_Copy(a)); /*x = (u - b)/a*/
    P = ast_Copy(ast_ChildGet(f, 0));
    substitute(P, x, back);
    ast_Cleanup(back);
    expand(P, EXP_ALL);
    simplify(P, SIMP_ALL);
    sum = ast_MakeOperator(OP_ADD);
    d = P;
    for(j = 0; j <= deg && d != NULL && sum != NULL; j++) { /*d_j is the j-th slope at u = 0 over j!*/
        c = ast_Copy(d);
        substitute(c, uvar, zero);
        c = ast_MakeBinary(OP_DIV, c, ast_MakeInt(fact));
        if(j - m == -1)
            term = integ_integral(ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(L)), x);
        else
            term = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_POW, ast_Copy(L), ast_MakeInt(j - m + 1)), ast_MakeInt(j - m + 1));
        ast_ChildAppend(sum, ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, c, term), j - m == -1 ? ast_MakeInt(1) : ast_Copy(a)));
        next = slope_of(d, uvar);
        if(d != P)
            ast_Cleanup(d);
        d = next;
        fact *= j + 1;
    }
    if(d != P)
        ast_Cleanup(d);
    ast_Cleanup(P);
    ast_Cleanup(zero);
    ast_Cleanup(uvar);
    ast_Cleanup(a);
    if(sum == NULL || pcas_cancelled || j <= deg) { /*a slope failed part way*/
        ast_Cleanup(sum);
        return NULL;
    }
    replace_node(e, sum);
    return "u = ax + b, x = (u - b)/a";
}

/*P/Q with Q = scale (k1 x + b1)^m1 (k2 x + b2)^m2 ... after factor(), a letter in it. the part over (ki x + bi)^(mi - t) is H^(t)(ri) / (t! ki^t), H = P / (scale times the other factors) and ri = -bi/ki, each as an integral of its own*/
const char *integ_letter_roots(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *g, *scale = ast_MakeInt(1), *sum = ast_MakeOperator(OP_ADD), *base[FACTORS_MAX], *kk[FACTORS_MAX] = { NULL }, *rr[FACTORS_MAX] = { NULL };
    pcas_ast_t *H, *D, *b0, *c, *next, *term;
    Symbol var = x->op.symbol;
    int mult[FACTORS_MAX], nf = 0, i, j, t, dq, dp, total = 0, fact;
    bool ok;

    dq = isoptype(f, OP_DIV) && x->type == NODE_SYMBOL ? poly_degree(ast_ChildGet(f, 1), var, NULL) : -1;
    dp = dq > 0 ? poly_degree(ast_ChildGet(f, 0), var, NULL) : -1;
    if(dq < 2 || dq > LETTER_DEG_MAX || dp < 0 || dp >= dq || scale == NULL || sum == NULL || !has_other_letter(ast_ChildGet(f, 1), var) || (g = ast_Copy(ast_ChildGet(f, 1))) == NULL) {
        ast_Cleanup(scale);
        ast_Cleanup(sum);
        return NULL;
    }
    factor(g, FAC_POLYNOMIAL);
    ok = integ_split_factors(g, var, base, mult, FACTORS_MAX, &nf, &scale) && nf > 0;
    for(i = 0; ok && i < nf; i++) {
        total += mult[i] * poly_degree(base[i], var, NULL);
        ok = poly_degree(base[i], var, NULL) == 1 && (kk[i] = integ_linear(base[i], x)) != NULL;
        if(ok) { /*ri = -bi/ki*/
            b0 = ast_Copy(base[i]);
            c = ast_MakeInt(0);
            substitute(b0, x, c);
            ast_Cleanup(c);
            rr[i] = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), b0), ast_Copy(kk[i]));
            ok = rr[i] != NULL;
            if(ok)
                simplify(rr[i], SIMP_ALL);
        }
    }
    ok = ok && total == dq;
    for(i = 0; ok && i < nf && !pcas_cancelled; i++) {
        D = ast_MakeOperator(OP_MULT);
        ast_ChildAppend(D, ast_Copy(scale));
        for(j = 0; j < nf; j++)
            if(j != i)
                ast_ChildAppend(D, integ_factor_power(base[j], mult[j]));
        H = ast_MakeBinary(OP_DIV, ast_Copy(ast_ChildGet(f, 0)), D);
        fact = 1;
        for(t = 0; t < mult[i] && H != NULL; t++) {
            c = ast_Copy(H);
            substitute(c, x, rr[i]);
            c = ast_MakeBinary(OP_DIV, c, ast_MakeBinary(OP_MULT, ast_MakeInt(fact), ast_MakeBinary(OP_POW, ast_Copy(kk[i]), ast_MakeInt(t))));
            if(c != NULL)
                simplify(c, SIMP_ALL);
            term = ast_MakeBinary(OP_DIV, c, integ_factor_power(base[i], mult[i] - t));
            ast_ChildAppend(sum, integ_integral(term, x));
            next = t + 1 < mult[i] ? slope_of(H, x) : NULL;
            ast_Cleanup(H);
            H = next;
            fact *= t + 1;
        }
        ast_Cleanup(H);
        ok = t == mult[i];
    }
    for(i = 0; i < nf; i++) {
        ast_Cleanup(kk[i]);
        ast_Cleanup(rr[i]);
    }
    ast_Cleanup(g);
    ast_Cleanup(scale);
    if(!ok || pcas_cancelled) {
        ast_Cleanup(sum);
        return NULL;
    }
    replace_node(e, sum);
    return "P/Q = A/(x - r) + B/(x - r)^2 + ..., the parts by the cover-up with derivatives";
}

/*P/Q with P as big as Q or bigger, long *dih*vision: the quotient plus the remainder over Q*/
const char *integ_long_division(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1);
    int dp, dq;

    if(!isoptype(f, OP_DIV))
        return NULL;
    dq = poly_degree(ast_ChildGet(f, 1), x->op.symbol, NULL);
    dp = poly_degree(ast_ChildGet(f, 0), x->op.symbol, NULL);
    if(dq < 1 || dp < dq)
        return NULL;
    return divide_split(e, ast_ChildGet(f, 1), ast_ChildGet(f, 1), false);
}

/*(p2 x^2 + p1 x + p0)/(k x^2 + c) with a letter in k, poly_quotient won't *dih*vide by one: p2/k + (p1 x + p0 - p2 c/k)/(k x^2 + c)*/
const char *integ_quad_over_quad(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *ct[3], *cb[3], *q, *r, *sum;
    Symbol var = x->op.symbol;
    int i;

    if(!isoptype(f, OP_DIV) || x->type != NODE_SYMBOL || poly_degree(ast_ChildGet(f, 0), var, NULL) != 2 || poly_degree(ast_ChildGet(f, 1), var, NULL) != 2)
        return NULL;
    if(!integ_poly_split(ast_ChildGet(f, 0), x, ct, 2))
        return NULL;
    if(!integ_poly_split(ast_ChildGet(f, 1), x, cb, 2)) { /*it cleans its own cb on a fail*/
        for(i = 0; i < 3; i++)
            ast_Cleanup(ct[i]);
        return NULL;
    }
    if(!is_ast_int(cb[1], 0) || !has_other_letter(cb[2], var)) {
        for(i = 0; i < 3; i++) {
            ast_Cleanup(ct[i]);
            ast_Cleanup(cb[i]);
        }
        return NULL;
    }
    q = ast_MakeBinary(OP_DIV, ast_Copy(ct[2]), ast_Copy(cb[2]));
    r = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_Copy(ct[1]), ast_Copy(x)),
                       ast_MakeBinary(OP_ADD, ast_Copy(ct[0]), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(ct[2]), ast_Copy(cb[0])), ast_Copy(cb[2])))));
    simplify(q, SIMP_ALL);
    simplify(r, SIMP_ALL);
    sum = ast_MakeOperator(OP_ADD);
    ast_ChildAppend(sum, integ_integral(q, x));
    ast_ChildAppend(sum, integ_integral(ast_MakeBinary(OP_DIV, r, ast_Copy(ast_ChildGet(f, 1))), x));
    for(i = 0; i < 3; i++) {
        ast_Cleanup(ct[i]);
        ast_Cleanup(cb[i]);
    }
    replace_node(e, sum);
    return "a/b = q + r/b";
}

/*numbers and letters (not var) with + * / and whole powers, no root or i: a root that comes out of a quadratic with a perfect square discriminant, -a or (b - a)/2*/
static bool rational_in_letters(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *c;

    if(e->type == NODE_NUMBER)
        return true;
    if(e->type == NODE_SYMBOL)
        return e->op.symbol != var && e->op.symbol != SYM_IMAG;
    if(isoptype(e, OP_POW) && !(ast_ChildGet(e, 1)->type == NODE_NUMBER && mp_rat_is_integer(ast_ChildGet(e, 1)->op.num)))
        return false;
    if(!isoptype(e, OP_ADD) && !isoptype(e, OP_MULT) && !isoptype(e, OP_DIV) && !isoptype(e, OP_POW))
        return false;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(!rational_in_letters(c, var))
            return false;
    return true;
}

/*the rational roots of bottom when it is degree 2 to 4 over *dih*stinct ones and top is a lower degree: how many, in roots (new trees) and the leading coefficient in *lead. 0 when it isn't, nothing left over*/
int partial_roots(pcas_ast_t *top, pcas_ast_t *bottom, Symbol var, pcas_ast_t *roots[SOLVE_MAX], pcas_ast_t **lead) {
    int dp, dq, i, n;
    bool ok = true;

    *lead = NULL;
    dq = poly_degree(bottom, var, lead);
    dp = poly_degree(top, var, NULL); /*-1 for sin(x) or e^x up there*/
    if(dq < 2 || dq > 4 || dp < 0 || dp >= dq) {
        ast_Cleanup(*lead);
        *lead = NULL;
        return 0;
    }
    n = solve_ex(bottom, var, roots, false);
    for(i = 0; i < n && ok; i++) {
        fold_number_divs(roots[i]);
        ok = rational_in_letters(roots[i], var);
    }
    if(n != dq || !ok) {
        for(i = 0; i < n; i++)
            ast_Cleanup(roots[i]);
        ast_Cleanup(*lead);
        *lead = NULL;
        return 0;
    }
    return n;
}

void cover_up(pcas_ast_t *top, pcas_ast_t *lead, pcas_ast_t *roots[], int n, int i, pcas_ast_t *x, pcas_ast_t **num, pcas_ast_t **den) {
    int j;

    *num = ast_MakeBinary(OP_MULT, ast_MakeInt(1), ast_Copy(top)); /*substitute works on what's under the node*/
    substitute(*num, x, roots[i]);
    *den = ast_Copy(lead);
    for(j = 0; j < n; j++)
        if(j != i)
            *den = ast_MakeBinary(OP_MULT, *den,
                    ast_MakeBinary(OP_ADD, ast_Copy(roots[i]), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(roots[j]))));
}

/*P/Q with Q of degree 2 to 4 over *dih*stinct rational roots and P of a lower degree: A1/(x-r1) + A2/(x-r2) + ..., Ai = P(ri)/Q'(ri). new, NULL when it isn't one of those*/
pcas_ast_t *partial_sum(pcas_ast_t *top, pcas_ast_t *bottom, Symbol var) {
    pcas_ast_t *roots[SOLVE_MAX] = { NULL }, *lead, *sum, *t, *num, *den, *x = ast_MakeSymbol(var);
    int i, n;

    n = partial_roots(top, bottom, var, roots, &lead);
    if(x == NULL || n == 0 || (sum = ast_MakeOperator(OP_ADD)) == NULL) {
        for(i = 0; i < n; i++)
            ast_Cleanup(roots[i]);
        ast_Cleanup(lead);
        ast_Cleanup(x);
        return NULL;
    }
    for(i = 0; i < n; i++) {
        cover_up(top, lead, roots, n, i, x, &num, &den);
        t = ast_MakeBinary(OP_DIV, num, den);
        simplify(t, SIMP_ALL);
        ast_ChildAppend(sum, ast_MakeBinary(OP_MULT, t,
                ast_MakeBinary(OP_DIV, ast_MakeInt(1),
                    ast_MakeBinary(OP_ADD, ast_Copy(x), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(roots[i]))))));
    }
    for(i = 0; i < n; i++)
        ast_Cleanup(roots[i]);
    ast_Cleanup(lead);
    ast_Cleanup(x);
    return sum;
}

/*P/Q^2 with Q a quadratic and P of degree 2 or 3: p/Q + r/Q^2 by dividing P by Q, so r is a line and quadratic_squared takes it*/
const char *integ_squared_split(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *bottom;
    int dp;

    if(!isoptype(f, OP_DIV))
        return NULL;
    bottom = ast_ChildGet(f, 1);
    dp = poly_degree(ast_ChildGet(f, 0), x->op.symbol, NULL);
    if(!isoptype(bottom, OP_POW) || !integ_is_value(ast_ChildGet(bottom, 1), 2, 1) || poly_degree(ast_ChildGet(bottom, 0), x->op.symbol, NULL) != 2 || dp < 2 || dp > 3)
        return NULL;
    return divide_split(e, ast_ChildGet(bottom, 0), bottom, true);
}

/*b^p as a factor, 1 for p = 0*/
pcas_ast_t *integ_factor_power(pcas_ast_t *b, int p) {
    if(p == 0)
        return ast_MakeInt(1);
    return p == 1 ? ast_Copy(b) : ast_MakeBinary(OP_POW, ast_Copy(b), ast_MakeInt(p));
}

/*g after factor(): the number part into *scale (new, from what it is going in) and each factor with var in it as base[i]^mult[i], base pointing into g. false for a power that isn't a whole number from 2 up, or more than max factors or a power over max*/
bool integ_split_factors(pcas_ast_t *g, Symbol var, pcas_ast_t *base[], int mult[], int max, int *nf, pcas_ast_t **scale) {
    pcas_ast_t *c, *b;
    mp_small m;

    *nf = 0;
    for(c = isoptype(g, OP_MULT) ? ast_ChildGet(g, 0) : g; c != NULL; c = isoptype(g, OP_MULT) ? c->next : NULL) {
        b = c;
        m = 1;
        if(!has_symbol(c, var)) {
            *scale = ast_MakeBinary(OP_MULT, *scale, ast_Copy(c));
            continue;
        }
        if(isoptype(c, OP_POW)) {
            b = ast_ChildGet(c, 0);
            if(ast_ChildGet(c, 1)->type != NODE_NUMBER || !mp_rat_is_integer(ast_ChildGet(c, 1)->op.num)
               || mp_int_to_int(mp_rat_numer_ref(ast_ChildGet(c, 1)->op.num), &m) != MP_OK || m < 2 || m > 30)
                return false;
        }
        if(*nf == max)
            return false;
        base[*nf] = b;
        mult[(*nf)++] = (int)m;
    }
    return true;
}

/*P/Q with Q a product of factors of degree 1 or 2 to a power, a number for each lead, at most 6 in all (x^2 (x+1), (x-1)(x^2+4), (x^2+1)^2, x^2 (4+6x)): a term for each power, A/(x-r)^j or (Bx+C)/(x^2+..)^j. the numbers come from the identity P = sum of numirators times the rest of Q, taken at deg Q points. new, NULL when it isn't that*/
pcas_ast_t *partial_general(pcas_ast_t *top, pcas_ast_t *bottom, Symbol var, bool single) {
    static const int at[SYSTEM_MAX] = { 0, 1, -1, 2, -2, 3 };
    pcas_ast_t *g = ast_Copy(bottom), *lead = NULL, *base[SYSTEM_MAX], *scale = ast_MakeInt(1), *x = ast_MakeSymbol(var), *sum = NULL, *total, *term, *eqs[SYSTEM_MAX] = { NULL };
    pcas_ast_t *out[SYSTEM_SETS][SYSTEM_MAX] = { { NULL } };
    Symbol unk[SYSTEM_MAX];
    int dq = poly_degree(bottom, var, NULL), dp = poly_degree(top, var, NULL), nf = 0, deg = 0, nu = 0, nt = 0, i, j, k, sets;
    int mult[SYSTEM_MAX], dg[SYSTEM_MAX], it_b[SYSTEM_MAX], it_j[SYSTEM_MAX], it_u[SYSTEM_MAX];
    Symbol l;

    if(g == NULL || scale == NULL || x == NULL || dq < 2 || dq > SYSTEM_MAX || dp < 0 || dp >= dq)
        goto done;
    factor(g, FAC_POLYNOMIAL);
    if(!integ_split_factors(g, var, base, mult, SYSTEM_MAX, &nf, &scale))
        goto done;
    for(i = 0; i < nf; i++) {
        dg[i] = poly_degree(base[i], var, &lead);
        if(dg[i] < 1 || dg[i] > 2 || lead == NULL || lead->type != NODE_NUMBER) /*3x+1 is fine, a letter in the lead isn't*/
            goto done;
        ast_Cleanup(lead);
        lead = NULL;
        deg += mult[i] * dg[i];
    }
    if(deg != dq || (!single && nf == 1 && (mult[0] == 1 || dg[0] == 2))) /*one factor on its own is quadratic_bottom's, a quadratic to a power splits into itself. single (apart) wants the numbers anyway*/
        goto done;
    /*a letter for each number to find, not var and not in the way*/
    for(l = SYM_A; l <= SYM_Z && nu < dq; l++)
        if(l != var && !has_symbol(top, l) && !has_symbol(bottom, l))
            unk[nu++] = l;
    if(nu < dq)
        goto done;
    for(i = 0, k = 0; i < nf; i++) /*a term and its unknowns for each power of each factor*/
        for(j = 1; j <= mult[i]; j++) {
            it_b[nt] = i;
            it_j[nt] = j;
            it_u[nt++] = k;
            k += dg[i];
        }
    /*total = sum numerator * the rest of Q - P*/
    total = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(top));
    for(i = 0; i < nt; i++) {
        term = dg[it_b[i]] == 2
               ? ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_MakeSymbol(unk[it_u[i]]), ast_Copy(x)), ast_MakeSymbol(unk[it_u[i] + 1]))
               : ast_MakeSymbol(unk[it_u[i]]);
        for(j = 0; j < nf; j++)
            term = ast_MakeBinary(OP_MULT, term, integ_factor_power(base[j], j == it_b[i] ? mult[j] - it_j[i] : mult[j]));
        total = ast_MakeBinary(OP_ADD, total, term);
    }
    for(i = 0; i < dq; i++) {
        pcas_ast_t *v = ast_MakeInt(at[i]);

        eqs[i] = ast_MakeBinary(OP_MULT, ast_MakeInt(1), ast_Copy(total));
        substitute(eqs[i], x, v);
        ast_Cleanup(v);
        expand(eqs[i], EXP_ALL); /*numbers and the unknowns only, SIMP_ALL was most of the time*/
        simplify(eqs[i], SIMP_LIGHT | SIMP_LIKE_TERMS);
    }
    ast_Cleanup(total);
    sets = pcas_cancelled ? SOLVE_UNKNOWN : solve_system(eqs, dq, unk, out);
    if(sets != 1 || (sum = ast_MakeOperator(OP_ADD)) == NULL)
        goto done;
    for(i = 0; i < nt; i++) {
        pcas_ast_t *num, *den = ast_Copy(scale), *pw = integ_factor_power(base[it_b[i]], it_j[i]);

        if(dg[it_b[i]] == 2)
            num = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_Copy(out[0][it_u[i]]), ast_Copy(x)), ast_Copy(out[0][it_u[i] + 1]));
        else
            num = ast_Copy(out[0][it_u[i]]);
        simplify(num, SIMP_LIGHT | SIMP_LIKE_TERMS); /*top and bottom apart, a whole term splits over its bottom*/
        if(num == NULL || is_ast_int(num, 0)) { /*oom*/
            ast_Cleanup(num);
            ast_Cleanup(den);
            ast_Cleanup(pw);
            continue;
        }
        den = ast_MakeBinary(OP_MULT, den, pw);
        simplify(den, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);
        ast_ChildAppend(sum, ast_MakeBinary(OP_DIV, num, den));
    }
done:
    ast_Cleanup(lead);
    for(i = 0; i < SYSTEM_MAX; i++)
        ast_Cleanup(eqs[i]);
    for(j = 0; j < SYSTEM_SETS; j++)
        for(i = 0; i < SYSTEM_MAX; i++)
            ast_Cleanup(out[j][i]);
    ast_Cleanup(g);
    ast_Cleanup(scale);
    ast_Cleanup(x);
    return sum;
}

const char *integ_partial_fractions(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *sum, *each, *t;

    if(!isoptype(f, OP_DIV))
        return NULL;
    if((sum = partial_sum(ast_ChildGet(f, 0), ast_ChildGet(f, 1), x->op.symbol)) != NULL) {
        replace_node(e, integ_integral(sum, x));
        return "P/Q = A/(x - a) + B/(x - b)";
    }
    if((sum = partial_general(ast_ChildGet(f, 0), ast_ChildGet(f, 1), x->op.symbol, false)) == NULL)
        return NULL;
    /*one integral a term, the like terms pass would put the fractions back over one bottom*/
    if((each = ast_MakeOperator(OP_ADD)) != NULL)
        for(t = ast_ChildGet(sum, 0); t != NULL; t = t->next)
            ast_ChildAppend(each, integ_integral(ast_Copy(t), x));
    ast_Cleanup(sum);
    if(each == NULL)
        return NULL;
    replace_node(e, each);
    return "P/Q = A/(x - a)^j + (Bx + C)/(x^2 + b)^j";
}

/*numbers and var only, sums products powers and fractoins of them*/
bool integ_numbers_and(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *c;

    if(e->type == NODE_NUMBER)
        return true;
    if(e->type == NODE_SYMBOL)
        return e->op.symbol == var;
    if(!isoptype(e, OP_ADD) && !isoptype(e, OP_MULT) && !isoptype(e, OP_POW) && !isoptype(e, OP_DIV))
        return false;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(!integ_numbers_and(c, var))
            return false;
    return true;
}
