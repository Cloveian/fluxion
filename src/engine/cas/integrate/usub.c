#include "shared.h"

/*the factors of a product with no x, pulled out front. NULL when there's none, or nothing but*/
pcas_ast_t *integ_constant_part(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **rest) {
    pcas_ast_t *c = ast_MakeOperator(OP_MULT), *r = ast_MakeOperator(OP_MULT), *k;

    for(k = ast_ChildGet(f, 0); k != NULL && c != NULL && r != NULL; k = k->next)
        ast_ChildAppend(has_symbol(k, x->op.symbol) ? r : c, ast_Copy(k));
    if(c == NULL || r == NULL || ast_ChildLength(c) == 0 || ast_ChildLength(r) == 0) {
        ast_Cleanup(c);
        ast_Cleanup(r);
        return NULL;
    }
    *rest = r;
    return c;
}

/*the pieces of f with x in them that u could be, outermsot first. not f itself or a bare x*/
static int candidates(pcas_ast_t *f, pcas_ast_t *e, pcas_ast_t *x, pcas_ast_t **out, int n) {
    pcas_ast_t *c;

    if(e->type != NODE_OPERATOR || n >= CANDS_MAX || !has_symbol(e, x->op.symbol))
        return n;
    if(e != f && !isoptype(e, OP_MULT))
        out[n++] = e;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        n = candidates(f, c, x, out, n);
    return n;
}

/*a letter for u that isn't in the integral or used already. U first like on paper*/
pcas_ast_t *integ_fresh(subs_t *subs) {
    static const char pick[] = "UWVTSR";
    int i, k;

    for(i = 0; pick[i] != '\0'; i++) {
        for(k = 0; k < subs->n && subs->u[k]->op.symbol != (Symbol)pick[i]; k++)
            ;
        if(k == subs->n && !has_symbol(subs->all, (Symbol)pick[i]))
            return ast_MakeSymbol(pick[i]);
    }
    return NULL;
}

/*u stands for b^t, so b^(2t) is u^2 and b^(-t) is 1/u. whole k only*/
static void power_of_u(pcas_ast_t *e, pcas_ast_t *cand, pcas_ast_t *u, Symbol x) {
    pcas_ast_t *c, *ratio;
    double kv;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        power_of_u(c, cand, u, x);
    if((isoptype(e, OP_POW) && ast_Compare(ast_ChildGet(e, 0), ast_ChildGet(cand, 0)))
       || (isoptype(e, OP_ROOT) && ast_Compare(ast_ChildGet(e, 1), ast_ChildGet(cand, 0)))) { /*root(n, x) is x^(1/n)*/
        ratio = ast_MakeBinary(OP_DIV, isoptype(e, OP_ROOT) ? ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(ast_ChildGet(e, 0))) : ast_Copy(ast_ChildGet(e, 1)), ast_Copy(ast_ChildGet(cand, 1)));
        simplify(ratio, SIMP_ALL);
        if(!has_symbol(ratio, x) && approx_double(ratio, &kv) && kv == floor(kv) && kv != 0 && kv >= -2 * ROOT_MAX && kv <= 2 * ROOT_MAX)
            replace_node(e, ast_MakeBinary(OP_POW, ast_Copy(u), ast_MakeInt((long)kv)));
        ast_Cleanup(ratio);
    }
}

/*cos(g)^2 is 1 - u^2 when u stands for sin(g), and the other way round. even powers only*/
void integ_pythagoras(pcas_ast_t *e, pcas_ast_t *other, pcas_ast_t *u) {
    pcas_ast_t *c, *k;
    double kv;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        integ_pythagoras(c, other, u);
    if(isoptype(e, OP_POW) && ast_Compare(ast_ChildGet(e, 0), other)) {
        k = ast_ChildGet(e, 1);
        if(approx_double(k, &kv) && kv >= 2 && kv == floor(kv) && (long)kv % 2 == 0)
            replace_node(e, ast_MakeBinary(OP_POW, ast_MakeBinary(OP_ADD, ast_MakeInt(1), ast_MakeBinary(OP_MULT, ast_MakeInt(-1),
                                           ast_MakeBinary(OP_POW, ast_Copy(u), ast_MakeInt(2)))), ast_MakeInt((long)kv / 2)));
    }
}

/*only + * / ^ and roots, no trig, logs or exponentials*/
static bool algebraic_only(pcas_ast_t *e) {
    pcas_ast_t *c;

    if(e->type != NODE_OPERATOR)
        return true;
    if(!isoptype(e, OP_ADD) && !isoptype(e, OP_MULT) && !isoptype(e, OP_DIV) && !isoptype(e, OP_POW) && !isoptype(e, OP_ROOT))
        return false;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(!algebraic_only(c))
            return false;
    return true;
}

/*u = (a x + b)^(1/n), n 2 to 6, q still has an x (x/sqrt(x+1)) so x = (u^n - b)/a goes in*/
static void x_from_root(pcas_ast_t *q, pcas_ast_t *cand, pcas_ast_t *u, pcas_ast_t *x, unsigned short how) {
    pcas_ast_t *a, *b, *zero, *back;
    mp_small n;

    if(!isoptype(cand, OP_POW) || !has_symbol(ast_ChildGet(cand, 0), x->op.symbol))
        return;
    for(n = 2; n <= 6 && !integ_is_value(ast_ChildGet(cand, 1), 1, n); n++)
        ;
    if(n > 6)
        return;
    if((a = integ_linear(ast_ChildGet(cand, 0), x)) == NULL)
        return;
    zero = ast_MakeInt(0);
    b = ast_Copy(ast_ChildGet(cand, 0));
    substitute(b, x, zero);
    back = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(u), ast_MakeInt(n)), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), b)), a);
    substitute(q, x, back);
    expand(q, EXP_DISTRIB_NUMBERS | EXP_DISTRIB_MULTIPLICATION | EXP_EXPAND_POWERS | EXP_COLLECT_TERMS); /*x^2 comes out as (u^2-1)^2, multiplied out*/
    simplify(q, how);
    ast_Cleanup(back);
    ast_Cleanup(zero);
}

/*the two different linear sums in e with a fraction for an exponent ((1+x)^(3/2) (1-x)^(1/2)), copies in lin and the bottom of the exponent in den. false for a third one*/
static bool linear_powers(pcas_ast_t *e, pcas_ast_t *x, pcas_ast_t *lin[2], int den[2], int *k) {
    pcas_ast_t *c, *a, *base;
    double v;
    int q, i;
    bool root;

    if(e->type != NODE_OPERATOR)
        return true;
    root = isoptype(e, OP_ROOT); /*sqrt(1+x) is root(2, 1+x)*/
    base = ast_ChildGet(e, root ? 1 : 0);
    v = 0;
    if((root || isoptype(e, OP_POW)) && isoptype(base, OP_ADD) && has_symbol(base, x->op.symbol) && approx_double(ast_ChildGet(e, root ? 0 : 1), &v) && root && v != 0)
        v = 1 / v;
    if((root || isoptype(e, OP_POW)) && v != 0 && v != floor(v) && isoptype(base, OP_ADD) && has_symbol(base, x->op.symbol) && (a = integ_linear(base, x)) != NULL) {
        ast_Cleanup(a);
        for(q = 1; q <= 6 && fabs(v * q - floor(v * q + 0.5)) > 1e-9; q++)
            ;
        if(q > 6)
            return false;
        for(i = 0; i < *k && !ast_Compare(lin[i], base); i++)
            ;
        if(i == *k) {
            if(*k == 2)
                return false;
            lin[(*k)++] = ast_Copy(base);
            den[i] = q;
        } else {
            den[i] = den[i] / (int)gcd_small(den[i], q) * q;
        }
        return true;
    }
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(!linear_powers(c, x, lin, den, k))
            return false;
    return true;
}

/*u = ((a x + b)/(c x + d))^(1/n) for f with the two as fractional powers, 1/((1+x)^(5/2) (1-x)^(3/2)). new, NULL when there arent two*/
static pcas_ast_t *ratio_step(pcas_ast_t *f, pcas_ast_t *x) {
    pcas_ast_t *lin[2] = {NULL, NULL}, *g = NULL;
    int den[2] = {1, 1}, k = 0, n;

    if(linear_powers(f, x, lin, den, &k) && k == 2) {
        pcas_ast_t *s1 = integ_linear(lin[0], x), *s2 = integ_linear(lin[1], x), *z = ast_MakeInt(0), *c1 = ast_Copy(lin[0]), *c2 = ast_Copy(lin[1]), *t;
        double a1, a2, b1, b2;

        substitute(c1, x, z);
        substitute(c2, x, z);
        if(s1 != NULL && s2 != NULL && approx_double(s1, &a1) && approx_double(s2, &a2) && approx_double(c1, &b1) && approx_double(c2, &b2) && a1 * b2 - a2 * b1 < 0) {
            t = lin[0]; /*the one with a b' - a' b over 0 on top, the rule wants that*/
            lin[0] = lin[1];
            lin[1] = t;
        }
        ast_Cleanup(s1);
        ast_Cleanup(s2);
        ast_Cleanup(z);
        ast_Cleanup(c1);
        ast_Cleanup(c2);
        n = den[0] / (int)gcd_small(den[0], den[1]) * den[1];
        if(n <= 6)
            g = ast_MakeBinary(OP_POW, ast_MakeBinary(OP_DIV, ast_Copy(lin[0]), ast_Copy(lin[1])), ast_MakeFraction(1, n));
    }
    ast_Cleanup(lin[0]);
    ast_Cleanup(lin[1]);
    return g;
}

/*the fractional powers of the two linear sums in q written in u, L1 = D u^n / E and L2 = D / E for D = a b' - a' b and E = a - a' u^n. u is positive, so (L1)^p is D^p u^(n p) E^(-p) and the E's of the two go together*/
static void ratio_powers(pcas_ast_t *q, pcas_ast_t *L1, pcas_ast_t *L2, pcas_ast_t *u, int n, pcas_ast_t *D, pcas_ast_t *E) {
    pcas_ast_t *c, *base, *p, *r;
    bool root = isoptype(q, OP_ROOT); /*sqrt(1+x) is root(2, 1+x)*/

    if(q->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(q, 0); c != NULL; c = c->next)
        ratio_powers(c, L1, L2, u, n, D, E);
    if(!root && !isoptype(q, OP_POW))
        return;
    base = ast_ChildGet(q, root ? 1 : 0);
    if(!ast_Compare(base, L1) && !ast_Compare(base, L2))
        return;
    p = root ? ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(ast_ChildGet(q, 0))) : ast_Copy(ast_ChildGet(q, 1));
    r = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_POW, ast_Copy(D), ast_Copy(p)), ast_MakeBinary(OP_POW, ast_Copy(E), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(p))));
    if(ast_Compare(base, L1))
        r = ast_MakeBinary(OP_MULT, r, ast_MakeBinary(OP_POW, ast_Copy(u), ast_MakeBinary(OP_MULT, ast_MakeInt(n), ast_Copy(p))));
    ast_Cleanup(p);
    replace_node(q, r);
}

/*u = ((a x + b)/(c x + d))^(1/n), q still has an x so x = (d u^n - b)/(a - c u^n)*/
static void x_from_ratio(pcas_ast_t *q, pcas_ast_t *cand, pcas_ast_t *u, pcas_ast_t *x, unsigned short how) {
    pcas_ast_t *top, *bottom, *a1, *a2, *b1, *b2, *zero, *back, *D, *E, *L1, *L2;
    mp_small n;
    double dv;

    if(!isoptype(cand, OP_POW) || !isoptype(ast_ChildGet(cand, 0), OP_DIV))
        return;
    for(n = 2; n <= 6 && !integ_is_value(ast_ChildGet(cand, 1), 1, n); n++)
        ;
    top = ast_ChildGet(ast_ChildGet(cand, 0), 0);
    bottom = ast_ChildGet(ast_ChildGet(cand, 0), 1);
    if(n > 6 || (a1 = integ_linear(top, x)) == NULL)
        return;
    if((a2 = integ_linear(bottom, x)) == NULL) {
        ast_Cleanup(a1);
        return;
    }
    zero = ast_MakeInt(0);
    b1 = ast_Copy(top);
    b2 = ast_Copy(bottom);
    substitute(b1, x, zero);
    substitute(b2, x, zero);
    D = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_Copy(a1), ast_Copy(b2)), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_MULT, ast_Copy(a2), ast_Copy(b1))));
    simplify(D, SIMP_ALL);
    E = ast_MakeBinary(OP_ADD, ast_Copy(a1), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_MULT, ast_Copy(a2), ast_MakeBinary(OP_POW, ast_Copy(u), ast_MakeInt(n)))));
    L1 = ast_Copy(top);
    L2 = ast_Copy(bottom);
    simplify(L1, how);
    simplify(L2, how);
    if(approx_double(D, &dv) && dv > 0) /*the fractional powers first, u is positive there*/
        ratio_powers(q, L1, L2, u, n, D, E);
    ast_Cleanup(D);
    ast_Cleanup(E);
    ast_Cleanup(L1);
    ast_Cleanup(L2);
    back = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, b2, ast_MakeBinary(OP_POW, ast_Copy(u), ast_MakeInt(n))), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), b1)),
                          ast_MakeBinary(OP_ADD, a1, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_MULT, a2, ast_MakeBinary(OP_POW, ast_Copy(u), ast_MakeInt(n))))));
    substitute(q, x, back);
    expand(q, EXP_DISTRIB_NUMBERS | EXP_DISTRIB_MULTIPLICATION | EXP_EXPAND_POWERS | EXP_COLLECT_TERMS);
    simplify(q, how);
    ast_Cleanup(back);
    ast_Cleanup(zero);
}

/*u = ln(x), q still has an x (cos(ln(x))) so x = e^u*/
static void x_from_ln(pcas_ast_t *q, pcas_ast_t *cand, pcas_ast_t *u, pcas_ast_t *x, unsigned short how) {
    pcas_ast_t *back;

    if(!isoptype(cand, OP_LOG) || !ast_Compare(ast_ChildGet(cand, 1), x) || ast_ChildGet(cand, 0)->type != NODE_SYMBOL || ast_ChildGet(cand, 0)->op.symbol != SYM_EULER)
        return;
    back = ast_MakeBinary(OP_POW, ast_MakeSymbol(SYM_EULER), ast_Copy(u));
    substitute(q, x, back);
    simplify(q, how);
    ast_Cleanup(back);
}

static bool is_recip_symbol(pcas_ast_t *e) {
    return isoptype(e, OP_DIV) && is_ast_int(ast_ChildGet(e, 0), 1) && ast_ChildGet(e, 1)->type == NODE_SYMBOL;
}

/*u = 1/x, q still has an x (cos(1/x)/x^5) so x = 1/u*/
static void x_from_recip(pcas_ast_t *q, pcas_ast_t *cand, pcas_ast_t *u, pcas_ast_t *x, unsigned short how) {
    pcas_ast_t *back;

    if(!is_recip_symbol(cand) || !ast_Compare(ast_ChildGet(cand, 1), x))
        return;
    back = ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(u));
    substitute(q, x, back);
    simplify(q, how);
    ast_Cleanup(back);
}

/*x^4, x^6 and so on somewhere in e. x/(x^4+1) wants u = x^2, which isn't a piece of it*/
static bool high_even_power(pcas_ast_t *e, pcas_ast_t *x) {
    pcas_ast_t *c;
    mp_small n;

    if(e->type != NODE_OPERATOR)
        return false;
    if(isoptype(e, OP_POW) && ast_Compare(ast_ChildGet(e, 0), x) && whole_number(ast_ChildGet(e, 1), &n) && n > 2 && n % 2 == 0)
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(high_even_power(c, x))
            return true;
    return false;
}

/*the first trig function in e whose angle is a x + b, its angle in *first, and whether another one has a different angle (sec(2x) cos(x))*/
static bool mixed_angles(pcas_ast_t *e, pcas_ast_t *x, pcas_ast_t **first) {
    pcas_ast_t *c, *a;

    if(e->type != NODE_OPERATOR)
        return false;
    if((isoptype(e, OP_SIN) || isoptype(e, OP_COS) || integ_is_tan_family(optype(e))) && (a = integ_linear(ast_ChildGet(e, 0), x)) != NULL) {
        ast_Cleanup(a);
        if(*first == NULL)
            *first = ast_ChildGet(e, 0);
        else if(!ast_Compare(*first, ast_ChildGet(e, 0)))
            return true;
    }
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(mixed_angles(c, x, first))
            return true;
    return false;
}

/*the lcm of the bottoms of the fractional exponents of x in e (x^(2/3) and sqrt(x) make 6), 1 for none, 0 when it's over ROOT_MAX*/
static int root_index(pcas_ast_t *e, pcas_ast_t *x, int n) {
    pcas_ast_t *c;
    double v;
    int q;

    if(e->type != NODE_OPERATOR || n == 0)
        return n;
    if((isoptype(e, OP_POW) && ast_Compare(ast_ChildGet(e, 0), x) && approx_double(ast_ChildGet(e, 1), &v))
       || (isoptype(e, OP_ROOT) && ast_Compare(ast_ChildGet(e, 1), x) && approx_double(ast_ChildGet(e, 0), &v) && v != 0 && (v = 1 / v))) {
        for(q = 1; q <= ROOT_MAX && fabs(v * q - floor(v * q + 0.5)) > 1e-9; q++)
            ;
        if(q > ROOT_MAX)
            return 0;
        n = n / (int)gcd_small(n, q) * q;
        if(n > ROOT_MAX)
            return 0;
    }
    for(c = ast_ChildGet(e, 0); c != NULL && n != 0; c = c->next)
        n = root_index(c, x, n);
    return n;
}

/*the k of every e^(k x) in e, up to 6 of them. false when an exponent has x in it some other way (e^(x^2), e^(x+1))*/
static bool exp_rates(pcas_ast_t *e, pcas_ast_t *x, double *k, int *n) {
    pcas_ast_t *c, *ratio;
    bool ok = true;

    if(e->type != NODE_OPERATOR)
        return true;
    if(isoptype(e, OP_POW) && ast_ChildGet(e, 0)->type == NODE_SYMBOL && ast_ChildGet(e, 0)->op.symbol == SYM_EULER && has_symbol(ast_ChildGet(e, 1), x->op.symbol)) {
        ratio = ast_MakeBinary(OP_DIV, ast_Copy(ast_ChildGet(e, 1)), ast_Copy(x));
        if(ratio == NULL)
            return false;
        simplify(ratio, SIMP_ALL);
        ok = *n < 6 && !has_symbol(ratio, x->op.symbol) && approx_double(ratio, &k[*n]) && k[*n] != 0;
        (*n)++;
        ast_Cleanup(ratio);
        return ok;
    }
    for(c = ast_ChildGet(e, 0); c != NULL && ok; c = c->next)
        ok = exp_rates(c, x, k, n);
    return ok;
}

/*e^(s x) for the biggest s that all of the e^(k x) in f are whole powers of, 1/(e^x+e^(-x)) and 1/(e^(2x)+1) are both u = e^x. NULL when there's one rate or none*/
static pcas_ast_t *exp_step(pcas_ast_t *f, pcas_ast_t *x) {
    double k[6];
    long num, g = 0;
    int n = 0, q, i;

    if(!exp_rates(f, x, k, &n) || n < 2)
        return NULL;
    for(q = 1; q <= ROOT_MAX; q++) {
        for(i = 0; i < n && fabs(k[i] * q - floor(k[i] * q + 0.5)) < 1e-9; i++)
            ;
        if(i == n)
            break;
    }
    if(q > ROOT_MAX)
        return NULL;
    for(i = 0; i < n; i++) {
        num = (long)fabs(floor(k[i] * q + 0.5));
        g = gcd_small(g, num);
    }
    return ast_MakeBinary(OP_POW, ast_MakeSymbol(SYM_EULER), ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt(g), ast_MakeInt(q)), ast_Copy(x)));
}

/*a piece none of power_of_u, pythagoras and the x_from_* fixes in usub look at (x^2+1, (x^2+1)^3, abs, atan, tan, sec, sinh...)*/
static bool no_fixups(pcas_ast_t *cand, pcas_ast_t *x) {
    OperatorType t;
    mp_small n;

    if(cand->type != NODE_OPERATOR)
        return false;
    t = optype(cand);
    if(t == OP_POW) { /*power_of_u takes x^k and e^(kx), the roots and ratios take a 1/n power*/
        if(!has_symbol(ast_ChildGet(cand, 0), x->op.symbol) || ast_Compare(ast_ChildGet(cand, 0), x))
            return false;
        for(n = 2; n <= 6; n++)
            if(integ_is_value(ast_ChildGet(cand, 1), 1, n))
                return false;
        return true;
    }
    return t != OP_MULT && t != OP_DIV && t != OP_ROOT && t != OP_LOG && t != OP_SIN && t != OP_COS;
}

/*q = f/g' with g as u after a pass without the identities, does it still have the x. a copy, q is left alone*/
static bool still_has_x(pcas_ast_t *q, pcas_ast_t *cand, pcas_ast_t *u, pcas_ast_t *x) {
    pcas_ast_t *lq = ast_Copy(q), *lg = ast_Copy(cand);
    bool stuck;

    simplify(lq, SIMP_ALL ^ SIMP_ID_ALL);
    simplify(lg, SIMP_ALL ^ SIMP_ID_ALL);
    if(lq != NULL && lg != NULL) {
        substitute(lq, cand, u);
        substitute(lq, lg, u);
    }
    stuck = lq != NULL && lg != NULL && !pcas_cancelled && has_symbol(lq, x->op.symbol);
    ast_Cleanup(lq);
    ast_Cleanup(lg);
    return stuck;
}

/*u = some piece g where f/g' is all g, 2x cos(x^2) is cos(u) with u = x^2. the integral of f dx becomes the one of f/g' du*/
const char *integ_usub(pcas_ast_t *e, subs_t *subs) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *cand[CANDS_MAX], *g, *q, *u, *d, *top, *t, *angle = NULL, *sq = NULL, *rt = NULL, *ex = NULL, *ra = NULL, *co = NULL;
    unsigned short how = SIMP_ALL; /*the identity passes were most of the time on a plain fraction, nothing in it for them*/
    int n, i, root;
    bool noid = false, second_go;

    second_go = has_operator(f, OP_SIN) || has_operator(f, OP_COS);
    if(algebraic_only(f))
        how = SIMP_LIGHT | SIMP_LIKE_TERMS;

    if((has_operator(f, OP_SEC) || has_operator(f, OP_CSC) || has_operator(f, OP_TAN) || has_operator(f, OP_COT)) && mixed_angles(f, x, &angle))
        return NULL; /*simplify of f over the slope takes 20 s+ with a second angle, sec(2x) cos(x)*/
    if(subs->n >= SUBS_MAX || (u = integ_fresh(subs)) == NULL)
        return NULL;
    n = candidates(f, f, x, cand, 0);
    if(n < CANDS_MAX && high_even_power(f, x) && (sq = ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeInt(2))) != NULL)
        cand[n++] = sq; /*tried last*/
    root = root_index(f, x, 1);
    if(n < CANDS_MAX && root > 1 && (rt = ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeFraction(1, root))) != NULL) {
        cand[n++] = rt; /*x^(2/3) and x^(1/2) are u^4 and u^3 for u = x^(1/6)*/
        cand[n - 1] = cand[0]; /*first, the sqrt(x) candidate leaves |u|^(2/3) behind*/
        cand[0] = rt;
    }
    if((ex = exp_step(f, x)) != NULL)
        cand[n < CANDS_MAX ? n++ : n - 1] = ex; /*in even when full, e^(3x)/(e^(2x)+1)^3 has pieces enough*/
    if(n < CANDS_MAX && (t = integ_first_sin_cos(f, x, false)) != NULL && (co = ast_MakeUnary(isoptype(t, OP_SIN) ? OP_COS : OP_SIN, ast_Copy(ast_ChildGet(t, 0)))) != NULL) {
        for(i = 0; i < n && !ast_Compare(cand[i], co); i++)
            ;
        if(i == n)
            cand[n++] = co; /*cos(x)/(2cos(x)^2 - 1) is u = sin(x), nothing in it says so*/
        else {
            ast_Cleanup(co);
            co = NULL;
        }
    }
    if(n < CANDS_MAX && (ra = ratio_step(f, x)) != NULL) { /*1/(sqrt(1+x) (1-x)^(3/2)) is u = sqrt((1+x)/(1-x))*/
        cand[n++] = cand[0]; /*first, the pieces of it as u take all of the places otherwise*/
        cand[0] = ra;
    }
    for(i = 0; i < n; i++) /*a 1/x piece is a second go too, x = 1/u*/
        if(is_recip_symbol(cand[i]))
            second_go = true;
again:
    for(i = 0; i < n && !pcas_cancelled; i++) {
        d = slope_of(cand[i], x);
        if(d != NULL && is_ast_int(d, 0)) { /*sin(x)^2 + cos(x)^2 never moves, dividing by its slope is 1/0*/
            ast_Cleanup(d);
            continue;
        }
        top = ast_Copy(f);
        if((isoptype(cand[i], OP_TAN) || isoptype(cand[i], OP_COT)) && d != NULL && !has_operator(d, OP_SEC) && !has_operator(d, OP_CSC))
            integ_to_sin_cos(top, false); /*sec^2 over tan's 1/cos^2 wouldn't cancel, cot's slope is csc^2 so those are left alone*/
        q = ast_MakeBinary(OP_DIV, top, d);
        if(q != NULL && no_fixups(cand[i], x) && still_has_x(q, cand[i], u, x)) { /*x_from_* and the rest only work for the pieces above, an x left after the light pass stays*/
            ast_Cleanup(q);
            continue;
        }
        g = ast_Copy(cand[i]);
        simplify(q, noid ? SIMP_ALL & ~SIMP_ID_TRIG : how); /*second go, 2cos(x)^2 - 1 stays and isn't cos(2x)*/
        simplify(g, how); /*how it looks in q now, x^2+1 or 1+x^2*/
        if(q != NULL && g != NULL) {
            substitute(q, cand[i], u);
            substitute(q, g, u);
        }
        ast_Cleanup(g);
        if(q != NULL && has_symbol(q, x->op.symbol) && isoptype(cand[i], OP_POW)
           && (!has_symbol(ast_ChildGet(cand[i], 0), x->op.symbol) || ast_Compare(ast_ChildGet(cand[i], 0), x))) { /*e^x, or x^2 so x^4 is u^2*/
            power_of_u(q, cand[i], u, x->op.symbol);
            simplify(q, how);
        }
        if(q != NULL && has_symbol(q, x->op.symbol) && (isoptype(cand[i], OP_SIN) || isoptype(cand[i], OP_COS))) {
            g = ast_MakeUnary(isoptype(cand[i], OP_SIN) ? OP_COS : OP_SIN, ast_Copy(ast_ChildGet(cand[i], 0)));
            integ_pythagoras(q, g, u);
            simplify(q, SIMP_ALL);
            ast_Cleanup(g);
        }
        if(q != NULL && has_symbol(q, x->op.symbol))
            x_from_root(q, cand[i], u, x, how);
        if(q != NULL && has_symbol(q, x->op.symbol))
            x_from_ratio(q, cand[i], u, x, how);
        if(q != NULL && has_symbol(q, x->op.symbol))
            x_from_ln(q, cand[i], u, x, how);
        if(noid && q != NULL && has_symbol(q, x->op.symbol))
            x_from_recip(q, cand[i], u, x, how);
        if(q != NULL && !pcas_cancelled && !has_symbol(q, x->op.symbol)) {
            subs->u[subs->n] = u; /*not a copy, an oom one is NULL and fresh() reads it*/
            subs->g[subs->n++] = ast_Copy(cand[i]);
            replace_node(e, integ_integral(q, u));
            ast_Cleanup(sq);
            ast_Cleanup(rt);
            ast_Cleanup(ex);
            ast_Cleanup(ra);
            ast_Cleanup(co);
            return "u = g(x), du = g'(x) dx";
        }
        ast_Cleanup(q);
    }
    if(!noid && how == SIMP_ALL && second_go && !pcas_cancelled) { /*nothing went, every one again with 2cos(x)^2 - 1 left alone*/
        noid = true;
        goto again;
    }
    ast_Cleanup(sq);
    ast_Cleanup(rt);
    ast_Cleanup(ex);
    ast_Cleanup(ra);
    ast_Cleanup(co);
    ast_Cleanup(u);
    return NULL;
}
