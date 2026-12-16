#include "shared.h"

/*1/(x^4 + 1) and x^2/(x^4 + 1) through (x^2 + sqrt(2)x + 1)(x^2 - sqrt(2)x + 1), P and M below. the atan part is shared, the ln flips sign*/
const char *integ_quartic_one(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *top, *bot, *want, *P, *M, *r2, *lnpart, *atans;
    bool plain;

    if(!isoptype(f, OP_DIV) || x->type != NODE_SYMBOL)
        return NULL;
    top = ast_ChildGet(f, 0);
    bot = ast_ChildGet(f, 1);
    plain = is_ast_int(top, 1);
    if(!plain && !(isoptype(top, OP_POW) && ast_Compare(ast_ChildGet(top, 0), x) && is_ast_int(ast_ChildGet(top, 1), 2)))
        return NULL;
    want = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeInt(4)), ast_MakeInt(1));
    if(want == NULL || !ast_Compare(bot, want)) {
        ast_Cleanup(want);
        return NULL;
    }
    ast_Cleanup(want);
    r2 = sqrt_of(ast_MakeInt(2));
    P = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeInt(2)), ast_MakeBinary(OP_MULT, ast_Copy(r2), ast_Copy(x))), ast_MakeInt(1));
    M = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeInt(2)), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_MULT, ast_Copy(r2), ast_Copy(x)))), ast_MakeInt(1));
    lnpart = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), plain ? P : M), /*a ln of P/M would get split into fractions*/
                ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), plain ? M : P)));
    atans = ast_MakeBinary(OP_ADD,
        ast_MakeUnary(OP_TAN_INV, ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_Copy(r2), ast_Copy(x)), ast_MakeInt(1))),
        ast_MakeUnary(OP_TAN_INV, ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_Copy(r2), ast_Copy(x)), ast_MakeInt(-1))));
    replace_node(e, ast_MakeBinary(OP_ADD,
        ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeBinary(OP_MULT, ast_MakeInt(4), ast_Copy(r2))), lnpart),
        ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeBinary(OP_MULT, ast_MakeInt(2), r2)), atans)));
    return "x^4 + 1 = (x^2 + sqrt(2)x + 1)(x^2 - sqrt(2)x + 1)";
}

/*cos(k pi/n), simplified. a whole turn is 2n*/
static pcas_ast_t *cos_part(int k, int n) {
    pcas_ast_t *c = ast_MakeUnary(OP_COS, ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(k % (2 * n)), ast_MakeSymbol(SYM_PI)), ast_MakeInt(n)));
    pcas_ast_t *r, *t;
    int j = k % (2 * n), sign = 1;

    simplify(c, SIMP_ALL);
    if(!has_operator(c, OP_COS))
        return c;
    if(j > n) /*cos(2pi - t) = cos(t)*/
        j = 2 * n - j;
    if(2 * j > n) { /*cos(pi - t) = -cos(t)*/
        j = n - j;
        sign = -1;
    }
    if(n == 5) { /*cos(pi/5) = (1 + sqrt(5))/4, cos(2pi/5) = (sqrt(5) - 1)/4*/
        ast_Cleanup(c);
        r = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ADD, sqrt_of(ast_MakeInt(5)), ast_MakeInt(j == 1 ? 1 : -1)), ast_MakeInt(4));
        if(sign < 0)
            r = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), r);
        simplify(r, SIMP_ALL);
        return r;
    }
    if(n != 8 || (j != 1 && j != 3)) /*n = 12 (14 s in the nested radicals) is left out*/
        return c; /*still a cos, the caller gives up*/
    /*cos(pi/8), cos(3pi/8) = sqrt(2 +- sqrt(2))/2*/
    t = ast_MakeBinary(OP_ADD, ast_MakeInt(2), ast_MakeBinary(OP_MULT, ast_MakeInt(j == 1 ? 1 : -1), sqrt_of(ast_MakeInt(2))));
    r = ast_MakeBinary(OP_DIV, sqrt_of(t), ast_MakeInt(2));
    ast_Cleanup(c);
    if(sign < 0)
        r = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), r);
    simplify(r, SIMP_ALL);
    return r;
}

/*a small whole number node, -1 for anything else*/
static int whole_of(pcas_ast_t *e) {
    double v;

    if(e->type != NODE_NUMBER || !approx_double(e, &v) || v < 0 || v > 99 || v != floor(v))
        return -1;
    return (int)v;
}

/*(u + v)/w a term at a time, e is the integral*/
static const char *split_top(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *sum = ast_MakeOperator(OP_ADD), *term;

    for(term = ast_ChildGet(ast_ChildGet(f, 0), 0); term != NULL && sum != NULL; term = term->next)
        ast_ChildAppend(sum, integ_integral(ast_MakeBinary(OP_DIV, ast_Copy(term), ast_Copy(ast_ChildGet(f, 1))), x));
    if(sum == NULL)
        return NULL;
    replace_node(e, sum);
    return "int (u + v)/w dx = int u/w dx + int v/w dx";
}

/*p(x)/(x^n + k), 1/(x^3 - 2), k with an irrational nth root: u = x/c with c^n = |k| leaves u^n +- 1. n 3 to 8*/
const char *integ_scale_binomial(pcas_ast_t *e, subs_t *subs) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *bot, *xt, *pw = NULL, *k = NULL, *lead = NULL, *c, *u, *q, *kc, *t;
    double kv, lv = 1;
    int n;
    bool rational;

    if(!isoptype(f, OP_DIV) || x->type != NODE_SYMBOL || subs->n >= SUBS_MAX)
        return NULL;
    bot = ast_ChildGet(f, 1);
    if(!isoptype(bot, OP_ADD) || ast_ChildLength(bot) != 2)
        return NULL;
    xt = has_symbol(ast_ChildGet(bot, 0), x->op.symbol) ? ast_ChildGet(bot, 0) : ast_ChildGet(bot, 1);
    k = xt == ast_ChildGet(bot, 0) ? ast_ChildGet(bot, 1) : ast_ChildGet(bot, 0);
    pw = xt;
    if(isoptype(xt, OP_MULT) && ast_ChildLength(xt) == 2 && ast_ChildGet(xt, 0)->type == NODE_NUMBER) { /*2x^3 - 3*/
        lead = ast_ChildGet(xt, 0);
        pw = ast_ChildGet(xt, 1);
    }
    if(!isoptype(pw, OP_POW) || !ast_Compare(ast_ChildGet(pw, 0), x) || has_symbol(k, x->op.symbol) || !approx_double(k, &kv) || kv == 0
       || (lead != NULL && (!approx_double(lead, &lv) || lv == 0)))
        return NULL;
    n = whole_of(ast_ChildGet(pw, 1));
    if(n < 3 || n > 8)
        return NULL;
    kc = ast_MakeBinary(OP_MULT, ast_MakeInt(lead != NULL && lv < 0 ? -(kv < 0 ? -1 : 1) : (kv < 0 ? -1 : 1)),
                        ast_MakeBinary(OP_DIV, ast_Copy(k), lead != NULL ? ast_Copy(lead) : ast_MakeInt(1)));
    simplify(kc, SIMP_ALL);
    c = ast_MakeBinary(OP_POW, kc, ast_MakeFraction(1, n)); /*left as (3/2)^(1/3), simplified it won't cube back*/
    t = ast_Copy(c);
    simplify(t, SIMP_ALL);
    rational = t->type == NODE_NUMBER || (isoptype(t, OP_DIV) && ast_ChildGet(t, 0)->type == NODE_NUMBER && ast_ChildGet(t, 1)->type == NODE_NUMBER);
    ast_Cleanup(t);
    if(rational) { /*factor() has it*/
        ast_Cleanup(c);
        return NULL;
    }
    if(isoptype(ast_ChildGet(f, 0), OP_ADD)) { /*an irrational c in (c u + 1) is no numerator for reduction*/
        ast_Cleanup(c);
        return split_top(e);
    }
    if((u = integ_fresh(subs)) == NULL) {
        ast_Cleanup(c);
        return NULL;
    }
    q = ast_Copy(ast_ChildGet(f, 0)); /*the bottom by hand, a (c u)^n + k is k (1 +- u^n) and simplify doesn't get there*/
    t = ast_MakeBinary(OP_MULT, ast_Copy(c), ast_Copy(u)); /*substitute copies it*/
    substitute(q, x, t);
    ast_Cleanup(t);
    simplify(q, SIMP_ALL);
    q = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_Copy(c), ast_Copy(k)), /*the constant out front, the bracket stays as it is for the rules*/
            ast_MakeBinary(OP_DIV, q, ast_MakeBinary(OP_ADD, ast_MakeInt(1),
                ast_MakeBinary(OP_MULT, ast_MakeInt((kv < 0) == (lv < 0) ? 1 : -1), ast_MakeBinary(OP_POW, ast_Copy(u), ast_MakeInt(n))))));
    if(pcas_cancelled || has_symbol(q, x->op.symbol)) {
        ast_Cleanup(q);
        ast_Cleanup(u);
        ast_Cleanup(c);
        return NULL;
    }
    subs->u[subs->n] = u;
    subs->g[subs->n++] = ast_MakeBinary(OP_DIV, ast_Copy(x), c);
    replace_node(e, integ_integral(q, u));
    return "u = x/c, c^n = |k|";
}

/*p(x)/(x^4 - x^3 + x^2 - x + 1) is p(x)(x + 1)/(x^5 + 1), and with + x^3 + x the same over x - 1 and x^5 - 1*/
const char *integ_quartic_over_five(pcas_ast_t *e, subs_t *subs) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *bot, *want, *d;
    int sign, j;
    bool same;

    if(!isoptype(f, OP_DIV) || x->type != NODE_SYMBOL || poly_degree(ast_ChildGet(f, 1), x->op.symbol, NULL) != 4)
        return NULL;
    bot = ast_ChildGet(f, 1);
    for(sign = -1; sign <= 1; sign += 2) { /*-1: 1 - x + x^2 - x^3 + x^4*/
        want = ast_MakeOperator(OP_ADD);
        for(j = 0; j <= 4; j++)
            ast_ChildAppend(want, ast_MakeBinary(OP_MULT, ast_MakeInt(sign < 0 && j % 2 == 1 ? -1 : 1), ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeInt(j))));
        d = ast_MakeBinary(OP_ADD, ast_Copy(bot), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), want));
        simplify(d, SIMP_ALL);
        same = is_ast_int(d, 0);
        ast_Cleanup(d);
        if(same && sign > 0) { /*x^4 + x^3 + x^2 + x + 1 at -u is the other one, over x - 1 the simplifier cancels it straight back*/
            pcas_ast_t *top = ast_Copy(ast_ChildGet(f, 0)), *neg = ast_Copy(bot), *u = integ_fresh(subs), *minus_u;

            if(u == NULL || subs->n >= SUBS_MAX) {
                ast_Cleanup(top);
                ast_Cleanup(neg);
                ast_Cleanup(u);
                return NULL;
            }
            minus_u = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(u));
            substitute(top, x, minus_u);
            substitute(neg, x, minus_u);
            ast_Cleanup(minus_u);
            simplify(top, SIMP_LIGHT);
            simplify(neg, SIMP_LIGHT);
            subs->u[subs->n] = u;
            subs->g[subs->n++] = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(x));
            replace_node(e, integ_integral(ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_DIV, top, neg)), u));
            return "u = -x";
        }
        if(same) {
            pcas_ast_t *top = ast_MakeBinary(OP_MULT, ast_Copy(ast_ChildGet(f, 0)), ast_MakeBinary(OP_ADD, ast_Copy(x), ast_MakeInt(1)));

            expand(top, EXP_ALL);
            simplify(top, SIMP_LIGHT);
            replace_node(e, integ_integral(ast_MakeBinary(OP_DIV, top, ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeInt(5)), ast_MakeInt(1))), x));
            return "(x + 1)(x^4 - x^3 + x^2 - x + 1) = x^5 + 1";
        }
    }
    return NULL;
}

/*x^m/(x^5 - 1) is u = -x, (-1)^m u^m/(u^5 + 1) for cyclotomic*/
const char *integ_cyclotomic_minus(pcas_ast_t *e, subs_t *subs) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *top, *bot, *u, *q;
    int m = 0;

    if(!isoptype(f, OP_DIV) || x->type != NODE_SYMBOL || subs->n >= SUBS_MAX)
        return NULL;
    top = ast_ChildGet(f, 0);
    bot = ast_ChildGet(f, 1);
    if(!isoptype(bot, OP_ADD) || ast_ChildLength(bot) != 2)
        return NULL;
    bot = is_ast_int(ast_ChildGet(bot, 1), -1) ? ast_ChildGet(bot, 0) : is_ast_int(ast_ChildGet(bot, 0), -1) ? ast_ChildGet(bot, 1) : NULL;
    if(bot == NULL || !isoptype(bot, OP_POW) || !ast_Compare(ast_ChildGet(bot, 0), x) || whole_of(ast_ChildGet(bot, 1)) != 5)
        return NULL;
    if(isoptype(top, OP_POW) && ast_Compare(ast_ChildGet(top, 0), x))
        m = whole_of(ast_ChildGet(top, 1));
    else if(ast_Compare(top, x))
        m = 1;
    else if(!is_ast_int(top, 1))
        return NULL;
    if(m < 0 || m >= 5 || m == 2 || (u = integ_fresh(subs)) == NULL)
        return NULL;
    q = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(m % 2 == 0 ? 1 : -1), ast_MakeBinary(OP_POW, ast_Copy(u), ast_MakeInt(m))),
                       ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(u), ast_MakeInt(5)), ast_MakeInt(1)));
    subs->u[subs->n] = u;
    subs->g[subs->n++] = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(x));
    replace_node(e, integ_integral(q, u));
    return "u = -x";
}

/*x^m/(x^n + 1), m < n, n from 5 to CYCLO_MAX, only where cos_part is exact (n = 5 and 8 by hand). roots e^(i t) with t = (2k-1)pi/n pair up into x^2 - 2cos(t)x + 1, each over -(2/n)(cos((m+1)t)x - cos(mt)). odd n has -1 left over. the pieces go back through quadratic_bottom*/
const char *integ_cyclotomic(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *top, *bot, *sum, *piece, *pp, *qq, *Q;
    int n, m = 0, k;
    bool bad;

    if(!isoptype(f, OP_DIV) || x->type != NODE_SYMBOL)
        return NULL;
    top = ast_ChildGet(f, 0);
    bot = ast_ChildGet(f, 1);
    if(!isoptype(bot, OP_ADD) || ast_ChildLength(bot) != 2)
        return NULL;
    bot = is_ast_int(ast_ChildGet(bot, 1), 1) ? ast_ChildGet(bot, 0) : is_ast_int(ast_ChildGet(bot, 0), 1) ? ast_ChildGet(bot, 1) : NULL;
    if(bot == NULL)
        return NULL;
    if(!isoptype(bot, OP_POW) || !ast_Compare(ast_ChildGet(bot, 0), x))
        return NULL;
    n = whole_of(ast_ChildGet(bot, 1));
    if(n < 5 || n > CYCLO_MAX)
        return NULL;
    if(isoptype(top, OP_ADD)) /*(x + 1)/(x^5 + 1)*/
        return split_top(e);
    if(isoptype(top, OP_POW) && ast_Compare(ast_ChildGet(top, 0), x))
        m = whole_of(ast_ChildGet(top, 1));
    else if(ast_Compare(top, x))
        m = 1;
    else if(!is_ast_int(top, 1))
        return NULL;
    if(m < 0 || m >= n || (n == 5 && m == 2)) /*x^2/(x^5 + 1) is 24 s in the nested radicals, the other four 1 s*/
        return NULL;
    if(2 * (m + 1) == n) { /*x^2/(x^6+1), usub doesn't take x^3*/
        replace_node(e, ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(m + 1)),
                                       ast_MakeUnary(OP_TAN_INV, ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeInt(m + 1)))));
        return "u = x^(m+1), then 1/(u^2 + 1)";
    }
    for(k = 1; k < 2 * n; k++) { /*bail if any cos(k pi/n) stays a cos*/
        piece = cos_part(k, n);
        bad = has_operator(piece, OP_COS);
        ast_Cleanup(piece);
        if(bad)
            return NULL;
    }
    sum = ast_MakeOperator(OP_ADD);
    if(n % 2 != 0) {
        piece = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt((m % 2 == 0 ? 1 : -1)), ast_MakeInt(n)),
                               integ_integral(ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeBinary(OP_ADD, ast_Copy(x), ast_MakeInt(1))), x));
        ast_ChildAppend(sum, piece);
    }
    for(k = 1; 2 * k <= n; k++) {
        pp =ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt(-2), ast_MakeInt(n)), cos_part((m + 1) * (2 * k - 1), n));
        qq = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt(2), ast_MakeInt(n)), cos_part(m * (2 * k - 1), n));
        Q = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeInt(2)),
                ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_MULT, ast_MakeInt(-2), cos_part(2 * k - 1, n)), ast_Copy(x))), ast_MakeInt(1));
        piece = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, pp, ast_Copy(x)), qq);
        simplify(piece, SIMP_ALL);
        simplify(Q, SIMP_ALL);
        ast_ChildAppend(sum, integ_integral(ast_MakeBinary(OP_DIV, piece, Q), x));
    }
    replace_node(e, sum);
    return "x^n + 1 = product of (x^2 - 2cos((2k-1)pi/n)x + 1)";
}

/*(p x + q)/(a x^2 + b x + c) with roots that aren't rational (partial fractions took those): p/(2a) ln|Q| + (q - p b/(2a)) times 1/Q. 1/Q is an atan when b^2-4ac is under 0, a ln of the roots over 0 and -2/(2ax+b) at 0*/
const char *integ_quadratic_bottom(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *Q = ast_ChildGet(f, 1), *cq[3], *ct[3] = {NULL};
    pcas_ast_t *A, *B, *C, *p, *q, *twoA, *lin, *D, *r = NULL, *inv = NULL, *res;
    double dv;
    int i, dv_top;

    if(!isoptype(f, OP_DIV) || poly_degree(Q, x->op.symbol, NULL) != 2
       || (dv_top = poly_degree(ast_ChildGet(f, 0), x->op.symbol, NULL)) < 0 || dv_top > 1)
        return NULL;
    poly_coefs(Q, x->op.symbol, cq);
    poly_coefs(ast_ChildGet(f, 0), x->op.symbol, ct);
    A = integ_coef_copy(cq[2]);
    B = integ_coef_copy(cq[1]);
    C = integ_coef_copy(cq[0]);
    p = integ_coef_copy(ct[1]);
    q = integ_coef_copy(ct[0]);
    for(i = 0; i < 3; i++) {
        ast_Cleanup(cq[i]);
        ast_Cleanup(ct[i]);
    }
    twoA = ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(A));
    lin = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_Copy(twoA), ast_Copy(x)), ast_Copy(B));
    D = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(B), ast_MakeInt(2)),
                       ast_MakeBinary(OP_MULT, ast_MakeInt(-4), ast_MakeBinary(OP_MULT, ast_Copy(A), ast_Copy(C))));
    simplify(D, SIMP_ALL);
    res = NULL;
    if(approx_double(D, &dv)) {
        if(dv < 0) {
            r = sqrt_of(ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(D)));
            inv = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt(2), ast_Copy(r)),
                                 ast_MakeUnary(OP_TAN_INV, ast_MakeBinary(OP_DIV, ast_Copy(lin), ast_Copy(r))));
        } else if(dv > 0) {
            r = sqrt_of(ast_Copy(D));
            inv = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(r)),
                                 integ_ln_abs(ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ADD, ast_Copy(lin), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(r))),
                                                       ast_MakeBinary(OP_ADD, ast_Copy(lin), ast_Copy(r)))));
        } else {
            inv = ast_MakeBinary(OP_DIV, ast_MakeInt(-2), ast_Copy(lin));
        }
        res = ast_MakeBinary(OP_ADD,
                ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_Copy(p), ast_Copy(twoA)), integ_ln_abs(ast_Copy(Q))),
                ast_MakeBinary(OP_MULT,
                    ast_MakeBinary(OP_ADD, ast_Copy(q), ast_MakeBinary(OP_MULT, ast_MakeInt(-1),
                        ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(p), ast_Copy(B)), ast_Copy(twoA)))),
                    inv));
        replace_node(e, res);
    }
    ast_Cleanup(A);
    ast_Cleanup(B);
    ast_Cleanup(C);
    ast_Cleanup(p);
    ast_Cleanup(q);
    ast_Cleanup(twoA);
    ast_Cleanup(lin);
    ast_Cleanup(D);
    ast_Cleanup(r);
    return res != NULL ? "x^2 + bx + c = (x + b/2)^2 + c - b^2/4" : NULL;
}

#define SUM(a, b) ast_MakeBinary(OP_ADD, a, b)
#define PROD(a, b) ast_MakeBinary(OP_MULT, a, b)
#define QUOT(a, b) ast_MakeBinary(OP_DIV, a, b)
#define NEG(a) ast_MakeBinary(OP_MULT, ast_MakeInt(-1), a)
#define COPY(a) ast_Copy(a)

/*(c3 x^3 + c2 x^2 + c1 x + c0)/(x^4 + a x^2 + b) with q = sqrt(b) (any b > 0) and p^2 = 2q - a over 0, as (alpha x + beta)/(x^2 + px + q) + (gamma x + delta)/(x^2 - px + q). 1/(x^4+1) is a case of it, 1/(x^4 - x^2 + 1) with p = sqrt(3) another. the pieces go on to quadratic_bottom*/
const char *integ_biquadratic(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *cb[5], *ct[4], *a, *b, *q, *p2, *p, *c[4], *w, *v, *Q1, *Q2, *sum;
    pcas_ast_t *piece[4];
    double bv, pv;
    int i;

    if(!isoptype(f, OP_DIV) || x->type != NODE_SYMBOL || poly_degree(ast_ChildGet(f, 1), x->op.symbol, NULL) != 4)
        return NULL;
    i = poly_degree(ast_ChildGet(f, 0), x->op.symbol, NULL);
    if(i < 0 || i > 3 || !integ_numbers_and(ast_ChildGet(f, 1), x->op.symbol) || !integ_numbers_and(ast_ChildGet(f, 0), x->op.symbol))
        return NULL;
    if(!integ_poly_split(ast_ChildGet(f, 1), x, cb, 4))
        return NULL;
    if(!integ_poly_split(ast_ChildGet(f, 0), x, ct, 3)) {
        for(i = 0; i <= 4; i++)
            ast_Cleanup(cb[i]);
        return NULL;
    }
    a = ast_MakeBinary(OP_DIV, COPY(cb[2]), COPY(cb[4]));
    b = ast_MakeBinary(OP_DIV, COPY(cb[0]), COPY(cb[4]));
    simplify(a, SIMP_ALL);
    simplify(b, SIMP_ALL);
    q = sqrt_of(COPY(b));
    simplify(q, SIMP_ALL);
    p2 = SUM(PROD(ast_MakeInt(2), COPY(q)), NEG(COPY(a)));
    simplify(p2, SIMP_ALL);
    p = NULL;
    sum = NULL;
    if(is_ast_int(cb[1], 0) && is_ast_int(cb[3], 0) && approx_double(b, &bv) && bv > 0 && approx_double(p2, &pv) && pv > 1e-9) {
        p = sqrt_of(COPY(p2));
        simplify(p, SIMP_ALL);
        for(i = 0; i < 4; i++) { /*top over the bottom's lead, so the bottom is monic*/
            c[i] = QUOT(COPY(ct[i]), COPY(cb[4]));
            simplify(c[i], SIMP_ALL);
        }
        /*w = (c0/q - c2)/p, v = (q c3 - c1)/p*/
        w = QUOT(SUM(QUOT(COPY(c[0]), COPY(q)), NEG(COPY(c[2]))), COPY(p));
        v = QUOT(SUM(PROD(COPY(q), COPY(c[3])), NEG(COPY(c[1]))), COPY(p));
        piece[0] = QUOT(SUM(COPY(c[3]), COPY(w)), ast_MakeInt(2)); /*alpha, gamma, beta, delta*/
        piece[1] = QUOT(SUM(COPY(c[3]), NEG(COPY(w))), ast_MakeInt(2));
        piece[2] = QUOT(SUM(QUOT(COPY(c[0]), COPY(q)), COPY(v)), ast_MakeInt(2));
        piece[3] = QUOT(SUM(QUOT(COPY(c[0]), COPY(q)), NEG(COPY(v))), ast_MakeInt(2));
        for(i = 0; i < 4; i++)
            simplify(piece[i], SIMP_ALL);
        Q1 = SUM(SUM(ast_MakeBinary(OP_POW, COPY(x), ast_MakeInt(2)), PROD(COPY(p), COPY(x))), COPY(q));
        Q2 = SUM(SUM(ast_MakeBinary(OP_POW, COPY(x), ast_MakeInt(2)), PROD(NEG(COPY(p)), COPY(x))), COPY(q));
        simplify(Q1, SIMP_ALL);
        simplify(Q2, SIMP_ALL);
        sum = ast_MakeBinary(OP_ADD,
                integ_integral(QUOT(SUM(PROD(COPY(piece[0]), COPY(x)), COPY(piece[2])), Q1), x),
                integ_integral(QUOT(SUM(PROD(COPY(piece[1]), COPY(x)), COPY(piece[3])), Q2), x));
        for(i = 0; i < 4; i++) {
            ast_Cleanup(piece[i]);
            ast_Cleanup(c[i]);
        }
        ast_Cleanup(w);
        ast_Cleanup(v);
    }
    for(i = 0; i <= 4; i++)
        ast_Cleanup(cb[i]);
    for(i = 0; i <= 3; i++)
        ast_Cleanup(ct[i]);
    ast_Cleanup(a);
    ast_Cleanup(b);
    ast_Cleanup(q);
    ast_Cleanup(p2);
    ast_Cleanup(p);
    if(sum == NULL)
        return NULL;
    replace_node(e, sum);
    return "x^4 + ax^2 + b = (x^2 + px + q)(x^2 - px + q), q^2 = b, p^2 = 2q - a";
}

#undef SUM
#undef PROD
#undef QUOT
#undef NEG
#undef COPY

/*e^(a x) N(x)/(c x + d)^m, N a polynomial. N in t = x - r, e^(ax)/t^k taken down a k at a time. the 1/t left over is an Ei so it has to cancel ((x^2 + x - 5)e^x/(x - 1)^2)*/
const char *integ_exp_pole(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *top, *bot, *ex = NULL, *L, *c, *N, *a, *chk, *a1, *b1, *zero, *tn, *xr, *shifted, *cf[12], *C[12], *poly, *sum, *term;
    mp_small mm;
    int m = 1, deg, j, k;
    bool ok = false;

    if(x->type != NODE_SYMBOL || !isoptype(f, OP_DIV))
        return NULL;
    top = ast_ChildGet(f, 0);
    bot = ast_ChildGet(f, 1);
    L = bot;
    if(isoptype(bot, OP_POW) && whole_number(ast_ChildGet(bot, 1), &mm) && mm >= 1 && mm <= 8) {
        m = (int)mm;
        L = ast_ChildGet(bot, 0);
    }
    if(!isoptype(L, OP_ADD) || (a1 = integ_linear(L, x)) == NULL)
        return NULL;
    if(integ_is_e_power(top))
        ex = top;
    else if(isoptype(top, OP_MULT))
        for(c = ast_ChildGet(top, 0); c != NULL && ex == NULL; c = c->next)
            if(integ_is_e_power(c))
                ex = c;
    a = ex != NULL ? integ_linear(ast_ChildGet(ex, 1), x) : NULL;
    if(a == NULL || !integ_numbers_and(a, x->op.symbol)) { /*the exponent is a x, a a number*/
        ast_Cleanup(a);
        ast_Cleanup(a1);
        return NULL;
    }
    chk = ast_MakeBinary(OP_ADD, ast_Copy(ast_ChildGet(ex, 1)), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_MULT, ast_Copy(a), ast_Copy(x))));
    simplify(chk, SIMP_ALL);
    N = ast_MakeOperator(OP_MULT);
    if(isoptype(top, OP_MULT))
        for(c = ast_ChildGet(top, 0); c != NULL; c = c->next)
            if(c != ex)
                ast_ChildAppend(N, ast_Copy(c));
    if(ast_ChildLength(N) == 0)
        ast_ChildAppend(N, ast_MakeInt(1));
    simplify(N, SIMP_LIGHT | SIMP_LIKE_TERMS);
    deg = poly_degree(N, x->op.symbol, NULL);
    zero = ast_MakeInt(0);
    b1 = ast_Copy(L);
    substitute(b1, x, zero);
    ast_Cleanup(zero);
    tn = ast_MakeBinary(OP_ADD, ast_Copy(x), ast_MakeBinary(OP_DIV, ast_Copy(b1), ast_Copy(a1))); /*t = x - r*/
    simplify(tn, SIMP_ALL);
    xr = ast_MakeBinary(OP_ADD, ast_Copy(x), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_DIV, ast_Copy(b1), ast_Copy(a1)))); /*x as t - b/a*/
    shifted = ast_Copy(N);
    substitute(shifted, x, xr);
    integ_poly_tidy(shifted);
    sum = ast_MakeOperator(OP_ADD);
    poly = ast_MakeOperator(OP_ADD);
    for(k = 0; k < 12; k++)
        cf[k] = C[k] = NULL;
    if(is_ast_int(chk, 0) && deg >= 0 && deg <= 9 && integ_numbers_and(N, x->op.symbol) && integ_poly_split(shifted, x, cf, deg)) {
        ok = true;
        for(k = 1; k <= m; k++) { /*the 1/t^k coefficients*/
            C[k] = ast_MakeBinary(OP_DIV, m - k <= deg ? ast_Copy(cf[m - k]) : ast_MakeInt(0), ast_MakeBinary(OP_POW, ast_Copy(a1), ast_MakeInt(m)));
            simplify(C[k], SIMP_ALL);
        }
        for(j = m; j <= deg; j++) /*t^(j-m) and up*/
            ast_ChildAppend(poly, ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_Copy(cf[j]), ast_MakeBinary(OP_POW, ast_Copy(a1), ast_MakeInt(m))),
                                                 ast_MakeBinary(OP_POW, ast_Copy(tn), ast_MakeInt(j - m))));
        for(k = m; k >= 2; k--) {
            term = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(C[k])), ast_MakeInt(k - 1)),
                                  ast_MakeBinary(OP_DIV, ast_Copy(ex), ast_MakeBinary(OP_POW, ast_Copy(tn), ast_MakeInt(k - 1))));
            ast_ChildAppend(sum, term);
            C[k - 1] = ast_MakeBinary(OP_ADD, C[k - 1], ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_Copy(a), ast_MakeInt(k - 1)), ast_Copy(C[k])));
            simplify(C[k - 1], SIMP_ALL);
        }
        ok = is_ast_int(C[1], 0);
    }
    if(ok) {
        if(ast_ChildLength(poly) > 0) {
            simplify(poly, SIMP_LIGHT | SIMP_LIKE_TERMS);
            if(!is_ast_int(poly, 0))
                ast_ChildAppend(sum, integ_integral(ast_MakeBinary(OP_MULT, ast_Copy(poly), ast_Copy(ex)), x));
        }
        ok = ast_ChildLength(sum) > 0;
    }
    for(k = 0; k < 12; k++) {
        ast_Cleanup(cf[k]);
        ast_Cleanup(C[k]);
    }
    ast_Cleanup(a);
    ast_Cleanup(a1);
    ast_Cleanup(b1);
    ast_Cleanup(chk);
    ast_Cleanup(N);
    ast_Cleanup(tn);
    ast_Cleanup(xr);
    ast_Cleanup(shifted);
    ast_Cleanup(poly);
    if(!ok) {
        ast_Cleanup(sum);
        return NULL;
    }
    replace_node(e, sum);
    return "e^(ax)/t^k = -e^(ax)/((k-1) t^(k-1)) + a/(k-1) e^(ax)/t^(k-1)";
}

/*half-odd power of a quadratic in x, (x^2+2x+5)^(-1/2). that node, NULL if none. cq gets the coeficients, copies*/
pcas_ast_t *integ_quad_root(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **cq) {
    pcas_ast_t *c, *p;
    double nv;
    int i;

    if(f->type != NODE_OPERATOR)
        return NULL;
    if(isoptype(f, OP_POW) && !has_symbol(ast_ChildGet(f, 1), x->op.symbol) && approx_double(ast_ChildGet(f, 1), &nv)
       && fabs(2 * nv - floor(2 * nv + 0.5)) < 1e-9 && (long)floor(2 * nv + 0.5) % 2 != 0
       && poly_degree(ast_ChildGet(f, 0), x->op.symbol, NULL) == 2) {
        poly_coefs(ast_ChildGet(f, 0), x->op.symbol, cq);
        for(i = 0; i < 3; i++)
            if(cq[i] == NULL)
                cq[i] = ast_MakeInt(0); /*a missing term is 0*/
        return f;
    }
    for(c = ast_ChildGet(f, 0); c != NULL; c = c->next)
        if((p = integ_quad_root(c, x, cq)) != NULL)
            return p;
    return NULL;
}

/*P/(a x^2 + b x + c)^2 with P a polynomial of degree 0 or 1, the quadratic's coefficients go in cq (copies, a missing term stays NULL)*/
static bool squared_bottom(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **cq) {
    pcas_ast_t *bottom, *Q;
    int dv_top;

    if(!isoptype(f, OP_DIV))
        return false;
    bottom = ast_ChildGet(f, 1);
    if(!isoptype(bottom, OP_POW) || !integ_is_value(ast_ChildGet(bottom, 1), 2, 1))
        return false;
    Q = ast_ChildGet(bottom, 0);
    dv_top = poly_degree(ast_ChildGet(f, 0), x->op.symbol, NULL);
    if(poly_degree(Q, x->op.symbol, NULL) != 2 || dv_top < 0 || dv_top > 1)
        return false;
    poly_coefs(Q, x->op.symbol, cq);
    return true;
}

/*root of a x^2 + b x + c, or the quadratic squared under a line, with b not 0 goes to u = x + b/2a, only the square term left*/
const char *integ_shift_square(pcas_ast_t *e, subs_t *subs) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *cq[3] = {NULL}, *u, *h, *g, *q, *back;
    const char *name = NULL;
    double a, b;
    int i;
    bool squared = false;

    if(subs->n >= SUBS_MAX)
        return NULL;
    if(integ_quad_root(f, x, cq) == NULL) {
        if(!squared_bottom(f, x, cq))
            return NULL;
        squared = true;
    }
    if(approx_double(cq[2], &a) && approx_double(cq[1], &b) && a != 0 && b != 0 && (u = integ_fresh(subs)) != NULL) {
        h = ast_MakeBinary(OP_DIV, ast_Copy(cq[1]), ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(cq[2])));
        simplify(h, SIMP_ALL);
        g = ast_MakeBinary(OP_ADD, ast_Copy(x), ast_Copy(h));
        back = ast_MakeBinary(OP_ADD, ast_Copy(u), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), h));
        q = ast_Copy(f);
        substitute(q, x, back);
        if(squared) { /*top and the quadratic each on their own, the fraction stays the shape quadratic_squared reads*/
            pcas_ast_t *base = ast_ChildGet(ast_ChildGet(q, 1), 0);

            expand(ast_ChildGet(q, 0), EXP_ALL);
            simplify(ast_ChildGet(q, 0), SIMP_ALL);
            expand(base, EXP_ALL);
            simplify(base, SIMP_ALL);
        } else {
            expand(q, EXP_ALL);
            simplify(q, SIMP_ALL);
        }
        if(!pcas_cancelled && !has_symbol(q, x->op.symbol)) {
            subs->u[subs->n] = u;
            subs->g[subs->n++] = g;
            replace_node(e, integ_integral(q, u));
            name = "x^2 + bx + c = (x + b/2)^2 + c - b^2/4";
        } else {
            ast_Cleanup(q);
            ast_Cleanup(g);
            ast_Cleanup(u);
        }
        ast_Cleanup(back);
    }
    for(i = 0; i < 3; i++)
        ast_Cleanup(cq[i]);
    return name;
}

/*(p x + q)/(A x^2 + C)^2 with A and C not 0: -p/(2(x^2+k)) and q (x/(2k(x^2+k)) + atan(x/a)/(2k a)) all over A^2, k = C/A and a = sqrt(k)*/
const char *integ_quadratic_squared(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *cq[3] = { NULL }, *cn[3] = { NULL };
    pcas_ast_t *k, *a, *Qk, *res = NULL, *px, *qq;
    const char *name = NULL;
    double av, cv;
    int i;

    if(!squared_bottom(f, x, cq))
        return NULL;
    poly_coefs(ast_ChildGet(f, 0), x->op.symbol, cn);
    if(cq[2] != NULL && cq[0] != NULL && (cq[1] == NULL || is_ast_int(cq[1], 0)) && approx_double(cq[2], &av) && approx_double(cq[0], &cv) && av != 0 && cv != 0) {
        bool neg = (cv < 0) != (av < 0); /*k under 0, the 1/(x^2 + k) left is a ln and the integrator has it*/

        name = neg ? "int dx/(x^2 + k)^2 = x/(2k(x^2 + k)) + 1/(2k) int dx/(x^2 + k)" : "int dx/(x^2 + k)^2 = x/(2k(x^2 + k)) + atan(x/a)/(2ka)";

        k = ast_MakeBinary(OP_DIV, ast_Copy(cq[0]), ast_Copy(cq[2]));
        simplify(k, SIMP_ALL);
        a = neg ? NULL : sqrt_of(ast_Copy(k));
        Qk = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeInt(2)), ast_Copy(k));
        px = ast_MakeBinary(OP_MULT, integ_coef_copy(cn[1]), ast_MakeBinary(OP_DIV, ast_MakeInt(-1), ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(Qk))));
        qq = ast_MakeBinary(OP_MULT, integ_coef_copy(cn[0]), ast_MakeBinary(OP_ADD,
                ast_MakeBinary(OP_DIV, ast_Copy(x), ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeBinary(OP_MULT, ast_Copy(k), ast_Copy(Qk)))),
                neg ? ast_MakeBinary(OP_DIV, integ_integral(ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(Qk)), x), ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(k)))
                    : ast_MakeBinary(OP_DIV, ast_MakeUnary(OP_TAN_INV, ast_MakeBinary(OP_DIV, ast_Copy(x), ast_Copy(a))),
                               ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeBinary(OP_MULT, ast_Copy(k), ast_Copy(a))))));
        res = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ADD, px, qq), ast_MakeBinary(OP_POW, ast_Copy(cq[2]), ast_MakeInt(2)));
        replace_node(e, res);
        ast_Cleanup(k);
        ast_Cleanup(a);
        ast_Cleanup(Qk);
    }
    for(i = 0; i < 3; i++) {
        ast_Cleanup(cq[i]);
        ast_Cleanup(cn[i]);
    }
    return res != NULL ? name : NULL;
}

/*|u| times a polynomial, u = ax+b: |u| = sign(u) u, so the answer is |u|/u (G(x) - G(r)) with G the integral of u times the polynomial and r = -b/a where u is 0, no jump there. x^2 |x| is x^3 |x|/4 on both sides of 0*/
const char *integ_abs_times_poly(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *ab = NULL, *c, *a, *u, *rest, *h, *I, *G, *at, *zero, *root, *Gr;
    bool exact;

    if(!isoptype(f, OP_MULT))
        return NULL;
    for(c = ast_ChildGet(f, 0); c != NULL; c = c->next) {
        if(isoptype(c, OP_ABS) && ab == NULL)
            ab = c;
        else if(has_operator(c, OP_ABS) || poly_degree(c, x->op.symbol, NULL) < 0)
            return NULL;
    }
    if(ab == NULL || (a = integ_linear(u = ast_ChildGet(ab, 0), x)) == NULL)
        return NULL;
    rest = ast_MakeOperator(OP_MULT);
    for(c = ast_ChildGet(f, 0); c != NULL && rest != NULL; c = c->next)
        if(c != ab)
            ast_ChildAppend(rest, ast_Copy(c));
    h = ast_MakeBinary(OP_MULT, ast_Copy(u), rest);
    expand(h, EXP_ALL);
    simplify(h, SIMP_LIGHT | SIMP_LIKE_TERMS);
    I = integ_integral(h, x);
    G = I != NULL ? integ_integral_of(I, NULL) : NULL; /*no abs left in it, so it can't come back here*/
    ast_Cleanup(I);
    if(G == NULL || pcas_cancelled) {
        ast_Cleanup(G);
        ast_Cleanup(a);
        return NULL;
    }
    zero = ast_MakeInt(0);
    at = ast_Copy(u);
    if(zero == NULL || at == NULL) { /*oom*/
        ast_Cleanup(zero);
        ast_Cleanup(at);
        ast_Cleanup(G);
        ast_Cleanup(a);
        return NULL;
    }
    substitute(at, x, zero);
    root = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), at), a);
    simplify(root, SIMP_ALL);
    Gr = ast_Copy(G);
    if(root == NULL || Gr == NULL) { /*oom*/
        ast_Cleanup(root);
        ast_Cleanup(zero);
        ast_Cleanup(Gr);
        ast_Cleanup(G);
        return NULL;
    }
    substitute(Gr, x, root);
    ast_Cleanup(root);
    ast_Cleanup(zero);
    G = ast_MakeBinary(OP_ADD, G, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), Gr));
    if(G == NULL)
        return NULL;
    expand(G, EXP_ALL);
    simplify(G, SIMP_LIGHT | SIMP_LIKE_TERMS);
    h = poly_quotient(G, u, x->op.symbol, &exact); /*G is 0 at r, so u goes into it*/
    ast_Cleanup(G);
    if(h == NULL || !exact) {
        ast_Cleanup(h);
        return NULL;
    }
    G = ast_MakeBinary(OP_MULT, ast_Copy(ab), h);
    simplify(G, SIMP_ALL);
    replace_node(e, G);
    return "|u| = sign(u) u";
}
