#include "shared.h"

/*((1 + sign cos(2u))/2)^k, u copied*/
static pcas_ast_t *half_angle(pcas_ast_t *u, int sign, mp_small k) {
    pcas_ast_t *cos2u = ast_MakeUnary(OP_COS, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(u)));

    return ast_MakeBinary(OP_POW, /*the sum as the base, expand only does the power of one*/
            ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(2)),
                ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt(sign), ast_MakeInt(2)), cos2u)),
            ast_MakeInt(k));
}

/*sin(u)^n and cos(u)^n, u linear, n 2 to 6*/
const char *integ_trig_power(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *b, *u, *a, *g, *trig;
    mp_small n;
    bool sine;

    if(!isoptype(f, OP_POW) || !whole_number(ast_ChildGet(f, 1), &n) || n < 2 || n > 6)
        return NULL;
    b = ast_ChildGet(f, 0);
    if(!isoptype(b, OP_SIN) && !isoptype(b, OP_COS))
        return NULL;
    u = ast_ChildGet(b, 0);
    if((a = integ_linear(u, x)) == NULL)
        return NULL;
    ast_Cleanup(a);
    sine = isoptype(b, OP_SIN);
    if(n % 2 == 0) {
        g = half_angle(u, sine ? -1 : 1, n / 2);
    } else {
        trig = ast_MakeUnary(sine ? OP_COS : OP_SIN, ast_Copy(u)); /*one out front, the rest (1-cos(u)^2)^((n-1)/2) for u-substitution*/
        g = ast_MakeBinary(OP_MULT, ast_Copy(b),
                ast_MakeBinary(OP_POW,
                    ast_MakeBinary(OP_ADD, ast_MakeInt(1),
                        ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_POW, trig, ast_MakeInt(2)))),
                    ast_MakeInt((int)((n - 1) / 2))));
    }
    integ_split_terms(e, g, x);
    if(n % 2 == 0)
        return sine ? "sin(x)^2 = (1 - cos(2x))/2" : "cos(x)^2 = (1 + cos(2x))/2";
    return sine ? "sin(x)^2 = 1 - cos(x)^2" : "cos(x)^2 = 1 - sin(x)^2";
}

/*f is e^E times something or something/e^E (the simplifier writes e^(-x) that way). the e power and the something, over set for the *dih*vision*/
static bool exp_split(pcas_ast_t *f, pcas_ast_t **ex, pcas_ast_t **tr, bool *integ_over) {
    pcas_ast_t *c;

    *ex = *tr = NULL;
    *integ_over = isoptype(f, OP_DIV);
    if(*integ_over) {
        *tr = ast_ChildGet(f, 0);
        *ex = ast_ChildGet(f, 1);
        return integ_is_e_power(*ex);
    }
    if(!isoptype(f, OP_MULT) || ast_ChildLength(f) != 2)
        return false;
    for(c = ast_ChildGet(f, 0); c != NULL; c = c->next) {
        if(integ_is_e_power(c)) {
            *ex = c;
        } else if(isoptype(c, OP_DIV) && is_ast_int(ast_ChildGet(c, 0), 1) && integ_is_e_power(ast_ChildGet(c, 1))) { /*cos(x) times 1/e^x*/
            *ex = ast_ChildGet(c, 1);
            *integ_over = true;
        } else {
            *tr = c;
        }
    }
    return *ex != NULL && *tr != NULL;
}

/*e^E sin(T) in one go, E = ax+c and T = bx+d: e^E (a sin T - b cos T)/(a^2+b^2), and a cos T + b sin T on top for cos(T)*/
const char *integ_exp_trig(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *ex, *tr, *a, *b, *num, *den, *s, *co, *expo;
    bool sine, integ_over;

    if(!exp_split(f, &ex, &tr, &integ_over) || (!isoptype(tr, OP_SIN) && !isoptype(tr, OP_COS)))
        return NULL;
    expo = integ_over ? ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(ast_ChildGet(ex, 1))) : ast_Copy(ast_ChildGet(ex, 1));
    a = integ_linear(expo, x);
    b = integ_linear(ast_ChildGet(tr, 0), x);
    if(a == NULL || b == NULL) {
        ast_Cleanup(a);
        ast_Cleanup(b);
        ast_Cleanup(expo);
        return NULL;
    }
    sine = isoptype(tr, OP_SIN);
    s = ast_MakeUnary(OP_SIN, ast_Copy(ast_ChildGet(tr, 0)));
    co = ast_MakeUnary(OP_COS, ast_Copy(ast_ChildGet(tr, 0)));
    num = sine ? ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_Copy(a), s),
                                ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_MULT, ast_Copy(b), co)))
               : ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_Copy(a), co), ast_MakeBinary(OP_MULT, ast_Copy(b), s));
    den = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, a, ast_MakeInt(2)), ast_MakeBinary(OP_POW, b, ast_MakeInt(2)));
    replace_node(e, ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_POW, ast_MakeSymbol(SYM_EULER), expo), ast_MakeBinary(OP_DIV, num, den)));
    return sine ? "int e^(ax) sin(bx) dx = e^(ax) (a sin(bx) - b cos(bx))/(a^2 + b^2)"
                : "int e^(ax) cos(bx) dx = e^(ax) (a cos(bx) + b sin(bx))/(a^2 + b^2)";
}

/*b^k, a number for 0 and b itself for 1. b copied*/
static pcas_ast_t *power_of(pcas_ast_t *b, long k) {
    if(k == 0)
        return ast_MakeInt(1);
    return k == 1 ? ast_Copy(b) : ast_MakeBinary(OP_POW, ast_Copy(b), ast_MakeInt((mp_small)k));
}

/*tan(u)^n and cot(u)^n from 2, sec(u)^n and csc(u)^n from 3, u linear. reduction formula, a power 2 lower left to integrate*/
const char *integ_trig_reduce(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *b, *a, *first, *rest, *low;
    OperatorType op;
    mp_small n;
    bool plain;

    if(!isoptype(f, OP_POW) || !whole_number(ast_ChildGet(f, 1), &n) || n < 2 || n > 8 || ast_ChildGet(f, 0)->type != NODE_OPERATOR)
        return NULL;
    b = ast_ChildGet(f, 0);
    op = optype(b);
    plain = op == OP_TAN || op == OP_COT; /*the sec and csc ones carry a tan or cot*/
    if(!(plain || ((op == OP_SEC || op == OP_CSC) && n >= 3)) || (a = integ_linear(ast_ChildGet(b, 0), x)) == NULL)
        return NULL;
    low = integ_integral(power_of(b, n - 2), x);
    if(plain) { /*tan^(n-1)/(a(n-1)) - tan^(n-2)*/
        first = ast_MakeBinary(OP_DIV, power_of(b, n - 1), ast_MakeBinary(OP_MULT, a, ast_MakeInt((mp_small)(n - 1))));
        if(op == OP_COT)
            first = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), first);
        rest = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), low);
    } else { /*sec^(n-2) tan/(a(n-1)) + (n-2)/(n-1) sec^(n-2)*/
        first = ast_MakeBinary(OP_DIV,
                    ast_MakeBinary(OP_MULT, power_of(b, n - 2), ast_MakeUnary(op == OP_SEC ? OP_TAN : OP_COT, ast_Copy(ast_ChildGet(b, 0)))),
                    ast_MakeBinary(OP_MULT, a, ast_MakeInt((mp_small)(n - 1))));
        if(op == OP_CSC)
            first = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), first);
        rest = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt((mp_small)(n - 2)), ast_MakeInt((mp_small)(n - 1))), low);
    }
    replace_node(e, ast_MakeBinary(OP_ADD, first, rest));
    if(plain)
        return op == OP_TAN ? "int tan^n = tan^(n-1)/(n-1) - int tan^(n-2)" : "int cot^n = -cot^(n-1)/(n-1) - int cot^(n-2)";
    return op == OP_SEC ? "int sec^n = (sec^(n-2) tan)/(n-1) + (n-2)/(n-1) int sec^(n-2)"
                        : "int csc^n = -(csc^(n-2) cot)/(n-1) + (n-2)/(n-1) int csc^(n-2)";
}

/*sin(u)^m cos(u)^n with both even: half angles, multiplied out*/
const char *integ_trig_product(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *p, *q, *s = NULL, *c = NULL, *u, *a, *g;
    mp_small m, n;

    if(!isoptype(f, OP_MULT) || ast_ChildLength(f) != 2)
        return NULL;
    for(p = ast_ChildGet(f, 0); p != NULL; p = p->next) {
        if(!isoptype(p, OP_POW) || ast_ChildGet(p, 0)->type != NODE_OPERATOR)
            return NULL;
        q = ast_ChildGet(p, 0);
        if(isoptype(q, OP_SIN))
            s = p;
        else if(isoptype(q, OP_COS))
            c = p;
    }
    if(s == NULL || c == NULL)
        return NULL;
    u = ast_ChildGet(ast_ChildGet(s, 0), 0);
    if(!ast_Compare(u, ast_ChildGet(ast_ChildGet(c, 0), 0)) || !whole_number(ast_ChildGet(s, 1), &m) || !whole_number(ast_ChildGet(c, 1), &n)
       || m < 2 || n < 2 || m % 2 != 0 || n % 2 != 0 || m + n > 8 || (a = integ_linear(u, x)) == NULL)
        return NULL;
    ast_Cleanup(a);
    g = ast_MakeBinary(OP_MULT, half_angle(u, -1, m / 2), half_angle(u, 1, n / 2));
    integ_split_terms(e, g, x);
    return "sin^2 = (1 - cos(2x))/2, cos^2 = (1 + cos(2x))/2";
}

/*e^E sin(u)^n or cos(u)^n, n 2 to 7: odd as multiples of u, 4 sin(u)^3 = 3 sin(u) - sin(3u), even through half angles, each term an exp_trig one*/
const char *integ_exp_trig_pow(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *ex, *tp, *b, *u, *a, *sum, *q, *g;
    mp_small n;
    bool sine, integ_over;
    long choose = 1;
    int k;

    if(!exp_split(f, &ex, &tp, &integ_over) || !isoptype(tp, OP_POW) || !whole_number(ast_ChildGet(tp, 1), &n) || n < 2 || n > 7)
        return NULL;
    b = ast_ChildGet(tp, 0);
    if(!isoptype(b, OP_SIN) && !isoptype(b, OP_COS))
        return NULL;
    u = ast_ChildGet(b, 0);
    if((a = integ_linear(u, x)) == NULL)
        return NULL;
    ast_Cleanup(a);
    sine = isoptype(b, OP_SIN);
    if(n % 2 == 0) { /*cos(2u)^j left over come back through here*/
        q = half_angle(u, sine ? -1 : 1, n / 2);
        g = integ_over ? ast_MakeBinary(OP_DIV, q, ast_Copy(ex)) : ast_MakeBinary(OP_MULT, ast_Copy(ex), q);
        integ_split_terms(e, g, x);
        return sine ? "sin(x)^2 = (1 - cos(2x))/2" : "cos(x)^2 = (1 + cos(2x))/2";
    }
    if((sum = ast_MakeOperator(OP_ADD)) == NULL)
        return NULL;
    for(k = 0; k <= (int)n / 2; k++) { /*C(n,k) trig((n-2k)u), alternating for the sine*/
        long sign = sine && k % 2 == 1 ? -1 : 1;

        ast_ChildAppend(sum, ast_MakeBinary(OP_MULT, ast_MakeInt((mp_small)(sign * choose)),
            ast_MakeUnary(sine ? OP_SIN : OP_COS, ast_MakeBinary(OP_MULT, ast_MakeInt((mp_small)(n - 2 * k)), ast_Copy(u)))));
        choose = choose * (long)(n - k) / (k + 1);
    }
    q = ast_MakeBinary(OP_DIV, sum, ast_MakeInt((mp_small)(sine && (n / 2) % 2 == 1 ? -(1L << (n - 1)) : (1L << (n - 1)))));
    g = integ_over ? ast_MakeBinary(OP_DIV, q, ast_Copy(ex)) : ast_MakeBinary(OP_MULT, ast_Copy(ex), q);
    if(g == NULL) /*oom*/
        return NULL;
    integ_split_terms(e, g, x);
    return sine ? "sin(x)^3 = (3 sin(x) - sin(3x))/4" : "cos(x)^3 = (3 cos(x) + cos(3x))/4";
}

/*sin(A) cos(B) and the other two pairs, both linear in x. sin(3x) cos(2x) is (sin(5x) + sin(x))/2*/
const char *integ_product_to_sum(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *p, *q, *A, *B, *k, *plus, *minus, *g, *c, *rest = NULL, *den = NULL;
    const char *name;

    if(isoptype(f, OP_DIV) && integ_is_e_power(ast_ChildGet(f, 1))) { /*sin(x) cos(2x)/e^x*/
        den = ast_ChildGet(f, 1);
        f = ast_ChildGet(f, 0);
    }
    if(!isoptype(f, OP_MULT) || ast_ChildLength(f) < 2 || ast_ChildLength(f) > 3)
        return NULL;
    if(ast_ChildLength(f) == 3) { /*e^x sin(x) cos(2x), the e power rides along*/
        for(c = ast_ChildGet(f, 0); c != NULL; c = c->next)
            if(integ_is_e_power(c))
                rest = c;
        if(rest == NULL)
            return NULL;
    }
    p = ast_ChildGet(f, 0) != rest ? ast_ChildGet(f, 0) : ast_ChildGet(f, 0)->next;
    q = p->next != rest ? p->next : p->next->next;
    if(q == NULL || !(isoptype(p, OP_SIN) || isoptype(p, OP_COS)) || !(isoptype(q, OP_SIN) || isoptype(q, OP_COS)))
        return NULL;
    if(isoptype(p, OP_COS) && isoptype(q, OP_SIN)) { /*the sine goes first*/
        c = p;
        p = q;
        q = c;
    }
    A = ast_ChildGet(p, 0);
    B = ast_ChildGet(q, 0);
    if(ast_Compare(A, B) || (k = integ_linear(A, x)) == NULL)
        return NULL;
    ast_Cleanup(k);
    if((k = integ_linear(B, x)) == NULL)
        return NULL;
    ast_Cleanup(k);

    plus = ast_MakeBinary(OP_ADD, ast_Copy(A), ast_Copy(B));
    minus = ast_MakeBinary(OP_ADD, ast_Copy(A), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(B)));
    simplify(plus, SIMP_ALL);
    simplify(minus, SIMP_ALL);
    if(isoptype(p, OP_SIN) && isoptype(q, OP_COS)) {
        g = ast_MakeBinary(OP_ADD, ast_MakeUnary(OP_SIN, plus), ast_MakeUnary(OP_SIN, minus));
        name = "sin(a) cos(b) = (sin(a + b) + sin(a - b))/2";
    } else if(isoptype(p, OP_SIN)) {
        g = ast_MakeBinary(OP_ADD, ast_MakeUnary(OP_COS, minus), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeUnary(OP_COS, plus)));
        name = "sin(a) sin(b) = (cos(a - b) - cos(a + b))/2";
    } else {
        g = ast_MakeBinary(OP_ADD, ast_MakeUnary(OP_COS, minus), ast_MakeUnary(OP_COS, plus));
        name = "cos(a) cos(b) = (cos(a - b) + cos(a + b))/2";
    }
    if(rest != NULL)
        g = ast_MakeBinary(OP_MULT, ast_Copy(rest), g);
    if(den != NULL)
        g = ast_MakeBinary(OP_DIV, g, ast_Copy(den));
    integ_split_terms(e, ast_MakeBinary(OP_DIV, g, ast_MakeInt(2)), x);
    return name;
}

/*the term of 1 + t or 1 - t, minus set for the second*/
static pcas_ast_t *one_pm_term(pcas_ast_t *d, bool *minus) {
    pcas_ast_t *t;

    if(!isoptype(d, OP_ADD) || ast_ChildLength(d) != 2)
        return NULL;
    t = is_ast_int(ast_ChildGet(d, 0), 1) ? ast_ChildGet(d, 1) : is_ast_int(ast_ChildGet(d, 1), 1) ? ast_ChildGet(d, 0) : NULL;
    if(t != NULL && isoptype(t, OP_MULT) && ast_ChildLength(t) == 2 && is_ast_int(ast_ChildGet(t, 0), -1)) {
        *minus = true;
        t = ast_ChildGet(t, 1);
    }
    return t;
}

/*1/(1 + sin u) is tan u - sec u, 1/(1 - sin u) tan u + sec u, 1/(1 + cos u) csc u - cot u, 1/(1 - cos u) -csc u - cot u. u linear*/
const char *integ_one_plus_trig(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *d, *t, *u, *a, *F, *first, *second;
    bool sine, minus = false;

    if(!isoptype(f, OP_DIV) || !is_ast_int(ast_ChildGet(f, 0), 1))
        return NULL;
    d = ast_ChildGet(f, 1);
    if((t = one_pm_term(d, &minus)) == NULL)
        return NULL;
    if(t == NULL || !(isoptype(t, OP_SIN) || isoptype(t, OP_COS)) || (a = integ_linear(u = ast_ChildGet(t, 0), x)) == NULL)
        return NULL;
    sine = isoptype(t, OP_SIN);
    first = ast_MakeUnary(sine ? OP_TAN : OP_CSC, ast_Copy(u));
    second = ast_MakeUnary(sine ? OP_SEC : OP_COT, ast_Copy(u));
    if(!sine && minus)
        first = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), first);
    if(!sine || !minus)
        second = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), second);
    F = ast_MakeBinary(OP_ADD, first, second);
    replace_node(e, integ_over(F, a));
    return sine ? (minus ? "int dx/(1 - sin(x)) = tan(x) + sec(x)" : "int dx/(1 + sin(x)) = tan(x) - sec(x)")
                : (minus ? "int dx/(1 - cos(x)) = -csc(x) - cot(x)" : "int dx/(1 + cos(x)) = csc(x) - cot(x)");
}

/*sqrt(1 + cos(u)) is sqrt(2)|cos(u/2)|, sqrt(1 - cos(u)) sqrt(2)|sin(u/2)|, u linear. the sign stays on the answer like the other abs ones*/
const char *integ_half_angle_root(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *d, *t, *a, *T;
    bool minus = false;

    if(isoptype(f, OP_POW) && integ_is_value(ast_ChildGet(f, 1), 1, 2))
        d = ast_ChildGet(f, 0);
    else if(isoptype(f, OP_ROOT) && is_ast_int(ast_ChildGet(f, 0), 2))
        d = ast_ChildGet(f, 1);
    else
        return NULL;
    if((t = one_pm_term(d, &minus)) == NULL)
        return NULL;
    if(t == NULL || !isoptype(t, OP_COS) || (a = integ_linear(ast_ChildGet(t, 0), x)) == NULL)
        return NULL;
    ast_Cleanup(a);
    T = ast_MakeUnary(minus ? OP_SIN : OP_COS, ast_MakeBinary(OP_DIV, ast_Copy(ast_ChildGet(t, 0)), ast_MakeInt(2)));
    replace_node(e, ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_ROOT, ast_MakeInt(2), ast_MakeInt(2)),
                                   ast_MakeBinary(OP_MULT, ast_MakeUnary(OP_SIGN, ast_Copy(T)), integ_integral(T, x))));
    return minus ? "sqrt(1 - cos(x)) = sqrt(2)|sin(x/2)|" : "sqrt(1 + cos(x)) = sqrt(2)|cos(x/2)|";
}

/*polynomial left as a power or product of sums, (u^2-1)^2 from a substitution, multiplied out for the sum rule. so is (sin(x)+cos(x))^2, and e^x(sin(x)-cos(x)) from by parts*/
const char *integ_multiply_out(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *c;
    mp_small n;
    bool sum_power = isoptype(f, OP_POW) && isoptype(ast_ChildGet(f, 0), OP_ADD) && whole_number(ast_ChildGet(f, 1), &n) && n >= 2 && n <= 6;
    bool sum_factor = false, sum_over = false;

    if(isoptype(f, OP_MULT))
        for(c = ast_ChildGet(f, 0); c != NULL && !sum_factor; c = c->next)
            sum_factor = isoptype(c, OP_ADD);
    if(isoptype(f, OP_DIV) && !isoptype(ast_ChildGet(f, 1), OP_ADD) && isoptype(ast_ChildGet(f, 0), OP_POW) && isoptype(ast_ChildGet(ast_ChildGet(f, 0), 0), OP_ADD)
       && whole_number(ast_ChildGet(ast_ChildGet(f, 0), 1), &n) && n >= 2 && n <= 6)
        sum_over = true; /*(sin(x) + cos(x))^2/sin(x)*/
    if(poly_degree(f, x->op.symbol, NULL) < 2 && !sum_power && !sum_factor && !sum_over)
        return NULL;
    integ_split_terms(e, ast_Copy(f), x);
    return "(a + b)(c + d) = ac + ad + bc + bd";
}

bool integ_is_tan_family(OperatorType op) {
    return op == OP_TAN || op == OP_SEC || op == OP_CSC || op == OP_COT;
}

/*tan, sec, csc and cot to powers and nothing else, multiplied*/
static bool reciprocal_powers(pcas_ast_t *f) {
    pcas_ast_t *c;

    if(isoptype(f, OP_MULT)) {
        for(c = ast_ChildGet(f, 0); c != NULL; c = c->next)
            if(!reciprocal_powers(c))
                return false;
        return true;
    }
    if(isoptype(f, OP_POW) && ast_ChildGet(f, 1)->type == NODE_NUMBER)
        f = ast_ChildGet(f, 0);
    return f->type == NODE_OPERATOR && integ_is_tan_family(optype(f));
}

/*tan(u) is sin(u)/cos(u) and so on, in e. without tan_too only the sec and csc*/
void integ_to_sin_cos(pcas_ast_t *e, bool tan_too) {
    pcas_ast_t *c, *u, *top, *bot;
    OperatorType op;

    if(e == NULL || e->type != NODE_OPERATOR)
        return;
    op = optype(e);
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        integ_to_sin_cos(c, tan_too);
    if(!integ_is_tan_family(op) || (!tan_too && op != OP_SEC && op != OP_CSC))
        return;
    u = ast_ChildGet(e, 0);
    top = op == OP_TAN || op == OP_COT ? ast_MakeUnary(op == OP_TAN ? OP_SIN : OP_COS, ast_Copy(u)) : ast_MakeInt(1);
    bot = ast_MakeUnary(op == OP_TAN || op == OP_SEC ? OP_COS : OP_SIN, ast_Copy(u));
    replace_node(e, ast_MakeBinary(OP_DIV, top, bot));
}

/*tan(x)^3 sec(x)^2 and the like, all sin and cos for the rules that take those*/
const char *integ_sin_cos_form(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *g;

    if(!reciprocal_powers(f) || (!isoptype(f, OP_MULT) && !isoptype(f, OP_POW)))
        return NULL;
    g = ast_Copy(f);
    integ_to_sin_cos(g, true);
    simplify(g, SIMP_LIGHT | SIMP_LIKE_TERMS);
    replace_node(e, integ_integral(g, x));
    return "tan(x) = sin(x)/cos(x)";
}

/*sin or cos of some w anywhere in e*/
static bool has_sin_cos_of(pcas_ast_t *e, pcas_ast_t *w) {
    pcas_ast_t *c;

    if(e->type != NODE_OPERATOR)
        return false;
    if((isoptype(e, OP_SIN) || isoptype(e, OP_COS)) && ast_Compare(ast_ChildGet(e, 0), w))
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(has_sin_cos_of(c, w))
            return true;
    return false;
}

/*a sin or cos of 2w somewhere in f with trig of w next to it*/
static bool double_next_to_single(pcas_ast_t *f, pcas_ast_t *e) {
    pcas_ast_t *c, *a;

    if(e->type != NODE_OPERATOR)
        return false;
    a = ast_ChildGet(e, 0);
    if((isoptype(e, OP_SIN) || isoptype(e, OP_COS)) && isoptype(a, OP_MULT) && ast_ChildLength(a) == 2 && is_ast_int(ast_ChildGet(a, 0), 2)
       && has_sin_cos_of(f, ast_ChildGet(a, 1)))
        return true;
    for(c = a; c != NULL; c = c->next)
        if(double_next_to_single(f, c))
            return true;
    return false;
}

/*the whole k when u is k x, 0 for anything else*/
static int multiple_of(pcas_ast_t *u, pcas_ast_t *x) {
    pcas_ast_t *a = integ_linear(u, x), *rest;
    double v;
    int k = 0;

    if(a == NULL)
        return 0;
    if(approx_double(a, &v) && v == floor(v) && fabs(v) <= MULTI_MAX && v != 0) {
        rest = ast_MakeBinary(OP_ADD, ast_Copy(u), ast_MakeBinary(OP_MULT, ast_MakeInt(-(long)v), ast_Copy(x)));
        if(rest != NULL) {
            simplify(rest, SIMP_ALL);
            if(is_ast_int(rest, 0))
                k = (int)v;
        }
        ast_Cleanup(rest);
    }
    ast_Cleanup(a);
    return k;
}

/*every trig function in e has an angle k x, the different |k| go in ks. false for anything else or past MULTI_MAX of them*/
static bool trig_multiples(pcas_ast_t *e, pcas_ast_t *x, int ks[], int *n) {
    pcas_ast_t *c;
    OperatorType op;
    int k, i;

    if(e->type != NODE_OPERATOR)
        return true;
    op = optype(e);
    if(op == OP_SIN || op == OP_COS || integ_is_tan_family(op)) {
        if((k = multiple_of(ast_ChildGet(e, 0), x)) == 0)
            return false;
        k = abs(k);
        for(i = 0; i < *n && ks[i] != k; i++)
            ;
        if(i == *n) {
            if(*n == MULTI_MAX)
                return false;
            ks[(*n)++] = k;
        }
        return true;
    }
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(!trig_multiples(c, x, ks, n))
            return false;
    return true;
}

/*the polynomial of degree d with these integer coefficients (lowest first) in cos(x)*/
static pcas_ast_t *cos_poly(const long *co, int d, pcas_ast_t *x) {
    pcas_ast_t *sum = ast_MakeOperator(OP_ADD);
    int j;

    for(j = 0; j <= d; j++)
        if(co[j] != 0)
            ast_ChildAppend(sum, ast_MakeBinary(OP_MULT, ast_MakeInt(co[j]), ast_MakeBinary(OP_POW, ast_MakeUnary(OP_COS, ast_Copy(x)), ast_MakeInt(j))));
    return sum;
}

/*sin(k x) and friends as sin(x) and cos(x), in place. T = cos(kx) in cos(x), U with sin(kx) = sin(x) U*/
static void open_one(pcas_ast_t *e, pcas_ast_t *x, int k) {
    pcas_ast_t *T, *S, *s1;
    OperatorType op = optype(e);
    long t[MULTI_MAX + 2][MULTI_MAX + 2], u[MULTI_MAX + 2][MULTI_MAX + 2];
    int a, j;

    a = abs(k);
    memset(t, 0, sizeof t);
    memset(u, 0, sizeof u);
    t[0][0] = 1;
    t[1][1] = 1;
    u[0][0] = 1;
    u[1][1] = 2;
    for(j = 2; j <= a; j++) { /*T_n = 2c T_(n-1) - T_(n-2), same for U*/
        int i;

        for(i = 0; i <= j; i++) {
            t[j][i] = (i > 0 ? 2 * t[j - 1][i - 1] : 0) - t[j - 2][i];
            u[j][i] = (i > 0 ? 2 * u[j - 1][i - 1] : 0) - u[j - 2][i];
        }
    }
    T = cos_poly(t[a], a, x);
    S = ast_MakeBinary(OP_MULT, ast_MakeUnary(OP_SIN, ast_Copy(x)), cos_poly(u[a - 1], a - 1, x));
    if(k < 0 && (op == OP_SIN || op == OP_TAN || op == OP_COT || op == OP_CSC))
        S = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), S);
    switch(op) {
    case OP_SIN: s1 = S; ast_Cleanup(T); break;
    case OP_COS: s1 = T; ast_Cleanup(S); break;
    case OP_TAN: s1 = ast_MakeBinary(OP_DIV, S, T); break;
    case OP_COT: s1 = ast_MakeBinary(OP_DIV, T, S); break;
    case OP_SEC: s1 = ast_MakeBinary(OP_DIV, ast_MakeInt(1), T); ast_Cleanup(S); break;
    default: s1 = ast_MakeBinary(OP_DIV, ast_MakeInt(1), S); ast_Cleanup(T); break; /*csc*/
    }
    replace_node(e, s1);
}

void open_multiples(pcas_ast_t *e, pcas_ast_t *x) {
    pcas_ast_t *c;
    OperatorType op;
    int k;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        open_multiples(c, x);
    op = optype(e);
    if((op != OP_SIN && op != OP_COS && !integ_is_tan_family(op)) || (k = multiple_of(ast_ChildGet(e, 0), x)) == 0 || (abs(k) == 1 && (op == OP_SIN || op == OP_COS)))
        return;
    open_one(e, x, k);
}

/*ln|sqrt(y)| is ln|y|/2, what u = sqrt(x) leaves in an answer*/
void integ_halve_logs(pcas_ast_t *e) {
    pcas_ast_t *c, *a, *y = NULL;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        integ_halve_logs(c);
    if(!isoptype(e, OP_LOG) || ast_ChildLength(e) != 2 || !isoptype(ast_ChildGet(e, 1), OP_ABS) || ast_ChildLength(ast_ChildGet(e, 1)) != 1)
        return;
    a = ast_ChildGet(ast_ChildGet(e, 1), 0);
    if(isoptype(a, OP_ROOT) && is_ast_int(ast_ChildGet(a, 0), 2))
        y = ast_ChildGet(a, 1);
    else if(isoptype(a, OP_POW) && integ_is_value(ast_ChildGet(a, 1), 1, 2))
        y = ast_ChildGet(a, 0);
    if(y != NULL)
        replace_node(e, ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(2)),
                                       ast_MakeBinary(OP_LOG, ast_Copy(ast_ChildGet(e, 0)), ast_MakeUnary(OP_ABS, ast_Copy(y)))));
}

/*sin(4 asin(x)) and the like in an answer, 2 to MULTI_MAX times an inverse trig function, in sin(asin(x)) and cos(asin(x)) that simplify knows*/
void integ_open_inverse_multiples(pcas_ast_t *e) {
    pcas_ast_t *c, *w, *inv;
    double k;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        integ_open_inverse_multiples(c);
    w = ast_ChildGet(e, 0);
    if((!isoptype(e, OP_SIN) && !isoptype(e, OP_COS)) || w == NULL || !isoptype(w, OP_MULT) || ast_ChildLength(w) != 2)
        return;
    inv = ast_ChildGet(w, 1);
    if(!integ_is_inverse_trig(inv) || !approx_double(ast_ChildGet(w, 0), &k) || k != floor(k) || k < 2 || k > MULTI_MAX)
        return;
    inv = ast_Copy(inv);
    open_one(e, inv, (int)k);
    simplify(e, SIMP_ALL & ~SIMP_ID_TRIG); /*that one puts 2c^2 - 1 back as cos(2u)*/
    ast_Cleanup(inv);
}

/*sin(6x)^3 cos(x), cos(x) tan(3x): angles that are different whole multiples of x, all of them written in sin(x) and cos(x)*/
const char *integ_multiple_angle(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *g;
    int ks[MULTI_MAX], n = 0;

    if(x->type != NODE_SYMBOL || !trig_multiples(f, x, ks, &n) || n < 2)
        return NULL;
    g = ast_Copy(f);
    open_multiples(g, x);
    expand(g, EXP_DISTRIB_NUMBERS | EXP_DISTRIB_MULTIPLICATION | EXP_DISTRIB_DIVISION | EXP_EXPAND_POWERS | EXP_COLLECT_TERMS);
    simplify(g, SIMP_LIGHT | SIMP_LIKE_TERMS);
    n = 0;
    if(!trig_multiples(g, x, ks, &n) || n > 1) { /*the identities pass puts 2cos(x)^2 - 1 back as cos(2x)*/
        ast_Cleanup(g);
        return NULL;
    }
    replace_node(e, integ_integral(g, x));
    return "sin(kx) and cos(kx) in sin(x) and cos(x)";
}

/*sec(x)^2 cos(x) is 1/cos(x), by parts on it never ended*/
const char *integ_reciprocal_pair(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *g;

    if(!(has_operator(f, OP_SEC) && has_operator(f, OP_COS)) && !(has_operator(f, OP_CSC) && has_operator(f, OP_SIN)))
        return NULL;
    g = ast_Copy(f);
    integ_to_sin_cos(g, false);
    simplify(g, SIMP_LIGHT | SIMP_LIKE_TERMS);
    if(ast_Compare(g, f)) {
        ast_Cleanup(g);
        return NULL;
    }
    replace_node(e, integ_integral(g, ast_ChildGet(e, 1)));
    return "sec(x) = 1/cos(x)";
}

/*sin(2x)/(1+cos(x)): the double angle opened up so u = cos(x) fits*/
const char *integ_double_angle(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *g;

    if(!double_next_to_single(f, f))
        return NULL;
    g = ast_Copy(f);
    integ_trig_basic(g);
    simplify(g, SIMP_LIGHT | SIMP_LIKE_TERMS);
    replace_node(e, integ_integral(g, x));
    return "sin(2x) = 2 sin(x) cos(x)";
}

/*sin(u) cos(u) next to other factors is sin(2u)/2, e^x sin(x) cos(x)*/
const char *integ_sin_cos_pair(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *s = NULL, *c = NULL, *k, *g;

    if(!isoptype(f, OP_MULT) || ast_ChildLength(f) < 3)
        return NULL;
    for(k = ast_ChildGet(f, 0); k != NULL; k = k->next) {
        if(isoptype(k, OP_SIN))
            s = k;
        else if(isoptype(k, OP_COS))
            c = k;
    }
    if(s == NULL || c == NULL || !ast_Compare(ast_ChildGet(s, 0), ast_ChildGet(c, 0)))
        return NULL;
    g = ast_MakeOperator(OP_MULT);
    for(k = ast_ChildGet(f, 0); k != NULL && g != NULL; k = k->next)
        if(k != s && k != c)
            ast_ChildAppend(g, ast_Copy(k));
    if(g == NULL)
        return NULL;
    ast_ChildAppend(g, ast_MakeBinary(OP_DIV, ast_MakeUnary(OP_SIN, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(ast_ChildGet(s, 0)))), ast_MakeInt(2)));
    simplify(g, SIMP_LIGHT | SIMP_LIKE_TERMS);
    replace_node(e, integ_integral(g, x));
    return "sin(x) cos(x) = sin(2x)/2";
}

/*sin(u)^n or cos(u)^n, op is OP_SIN or OP_COS*/
static pcas_ast_t *trig_pow(int op, pcas_ast_t *u, long n) {
    return ast_MakeBinary(OP_POW, ast_MakeUnary(op, ast_Copy(u)), ast_MakeInt(n));
}

/*tan(u) as sin(u) cos(u)^-1, so the powers collect with the other cos ones*/
static pcas_ast_t *tan_parts(pcas_ast_t *u) {
    return ast_MakeBinary(OP_MULT, ast_MakeUnary(OP_SIN, ast_Copy(u)), trig_pow(OP_COS, u, -1));
}

/*asin or acos anywhere in e, their slope has a root of a quadratic (atan's doesn't)*/
bool integ_has_inverse_trig(pcas_ast_t *e) {
    pcas_ast_t *c;

    if(e->type != NODE_OPERATOR)
        return false;
    if(isoptype(e, OP_SIN_INV) || isoptype(e, OP_COS_INV))
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(integ_has_inverse_trig(c))
            return true;
    return false;
}

/*s is the substituted x, sin(u) or tan(u) (sine true / false): asin(s) and atan(s) are u, acos(s) is pi/2 - u. simplify leaves these alone since u could be anywhere*/
static void inverse_of_sub(pcas_ast_t *e, pcas_ast_t *s, pcas_ast_t *u, bool sine) {
    pcas_ast_t *c;

    if(e == NULL || e->type != NODE_OPERATOR) /*oom*/
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        inverse_of_sub(c, s, u, sine);
    if(!ast_Compare(ast_ChildGet(e, 0), s))
        return;
    if(isoptype(e, sine ? OP_SIN_INV : OP_TAN_INV)) {
        replace_node(e, ast_Copy(u));
    } else if(sine && isoptype(e, OP_COS_INV)) {
        pcas_ast_t *half_pi = ast_MakeBinary(OP_DIV, ast_MakeSymbol(SYM_PI), ast_MakeInt(2));

        replace_node(e, ast_MakeBinary(OP_ADD, half_pi, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(u))));
    }
}

/*1, -1 or 0 (can't tell) for the c or k of a quadratic: a number, a square of a letter (a^2 is over 0 for the a that matter), a minus of one, a product of those*/
static int quad_sign(pcas_ast_t *e) {
    pcas_ast_t *ch;
    double v;
    int sign = 1, t;

    if(approx_double(e, &v))
        return v > 0 ? 1 : v < 0 ? -1 : 0;
    if(known_positive(e) || (isoptype(e, OP_POW) && is_even_node(ast_ChildGet(e, 1)) && !has_imaginary_node(e)))
        return 1;
    if(!isoptype(e, OP_MULT))
        return 0;
    for(ch = ast_ChildGet(e, 0); ch != NULL; ch = ch->next) {
        if((t = quad_sign(ch)) == 0)
            return 0;
        sign *= t;
    }
    return sign;
}

/*sqrt(c - k x^2) is x = a sin(u), sqrt(c + k x^2) x = a tan(u), sqrt(k x^2 - c) x = a sec(u), a = sqrt(c/k). the power of that root is c^n times a power of cos or tan, u in the range where those are over 0*/
const char *integ_trig_sub(pcas_ast_t *e, subs_t *subs) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *cq[3] = {NULL}, *P, *u, *a = NULL, *c = NULL, *k = NULL;
    pcas_ast_t *R, *Rb, *T, *xr, *dx, *q, *g, *two_n;
    const char *name = NULL;
    int av, cv;
    int kind, i, par = 1;

    if(subs->n >= SUBS_MAX || (integ_has_inverse_trig(f) && !integ_trig_first) || (P = integ_quad_root(f, x, cq)) == NULL) /*acos(sin(u)) doesn't simplify, by parts goes first and this is the second try*/
        return NULL;
    if(cq[1] != NULL && is_ast_int(cq[1], 0) && (u = integ_fresh(subs)) != NULL) {
        av = quad_sign(cq[2]);
        cv = quad_sign(cq[0]);
        kind = av < 0 && cv > 0 ? 1 : av > 0 && cv > 0 ? 2 : av > 0 && cv < 0 ? 3 : 0;
        if(kind == 3)
            par = integ_parity(f, x); /*x = a sec(u) is the x over a side, the other one needs |x| in the answer and a sign for an even f*/
        if(kind == 0 || par == 0) {
            ast_Cleanup(u);
        } else {
            k = kind == 1 ? ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(cq[2])) : ast_Copy(cq[2]);
            c = kind == 3 ? ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(cq[0])) : ast_Copy(cq[0]);
            a = sqrt_of(ast_MakeBinary(OP_DIV, ast_Copy(c), ast_Copy(k)));
            simplify(a, SIMP_ALL);
            /*x, dx and the quadradic itself, all in u. sec is cos^-1 so the powers collect*/
            if(kind == 1) {
                xr = ast_MakeUnary(OP_SIN, ast_Copy(u));
                dx = ast_MakeUnary(OP_COS, ast_Copy(u));
                T = ast_MakeUnary(OP_COS, ast_Copy(u));
            } else if(kind == 2) {
                xr = tan_parts(u);
                dx = trig_pow(OP_COS, u, -2);
                T = ast_MakeUnary(OP_COS, ast_Copy(u));
            } else {
                xr = trig_pow(OP_COS, u, -1);
                dx = ast_MakeBinary(OP_MULT, ast_MakeUnary(OP_SIN, ast_Copy(u)), trig_pow(OP_COS, u, -2));
                T = tan_parts(u);
            }
            xr = ast_MakeBinary(OP_MULT, ast_Copy(a), xr);
            dx = ast_MakeBinary(OP_MULT, ast_Copy(a), dx);
            two_n = ast_MakeBinary(OP_MULT, ast_MakeInt(kind == 2 ? -2 : 2), ast_Copy(ast_ChildGet(P, 1)));
            R = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_POW, ast_Copy(c), ast_Copy(ast_ChildGet(P, 1))), ast_MakeBinary(OP_POW, ast_Copy(T), two_n));
            Rb = ast_MakeBinary(OP_MULT, ast_Copy(c), ast_MakeBinary(OP_POW, T, ast_MakeInt(kind == 2 ? -2 : 2))); /*the base on its own, rationalized roots leave one*/
            q = ast_Copy(f);
            substitute(q, P, R);
            substitute(q, ast_ChildGet(P, 0), Rb);
            substitute(q, x, xr);
            if(kind != 3 && is_ast_int(a, 1)) /*acos(a sin(u)) is only pi/2 - u for a = 1*/
                inverse_of_sub(q, xr, u, kind == 1);
            q = ast_MakeBinary(OP_MULT, q, dx);
            simplify(q, SIMP_ALL);
            g = kind == 1 ? ast_MakeUnary(OP_SIN_INV, ast_MakeBinary(OP_DIV, ast_Copy(x), ast_Copy(a)))
                : kind == 2 ? ast_MakeUnary(OP_TAN_INV, ast_MakeBinary(OP_DIV, ast_Copy(x), ast_Copy(a)))
                : ast_MakeUnary(OP_COS_INV, ast_MakeBinary(OP_DIV, ast_Copy(a), ast_MakeUnary(OP_ABS, ast_Copy(x))));
            simplify(g, SIMP_LIGHT); /*asin(x/1) is asin(x) on the u = line*/
            if(!pcas_cancelled && !has_symbol(q, x->op.symbol)) {
                subs->u[subs->n] = u;
                subs->g[subs->n++] = g;
                if(kind == 3 && par > 0)
                    replace_node(e, ast_MakeBinary(OP_MULT, ast_MakeUnary(OP_SIGN, ast_Copy(x)), integ_integral(q, u)));
                else
                    replace_node(e, integ_integral(q, u));
                name = kind == 1 ? "x = a sin(u)" : kind == 2 ? "x = a tan(u)" : "x = a sec(u)";
            } else {
                ast_Cleanup(q);
                ast_Cleanup(g);
                ast_Cleanup(u);
            }
            ast_Cleanup(R);
            ast_Cleanup(Rb);
            ast_Cleanup(xr);
        }
    }
    ast_Cleanup(a);
    ast_Cleanup(c);
    ast_Cleanup(k);
    for(i = 0; i < 3; i++)
        ast_Cleanup(cq[i]);
    return name;
}

/*t to an even power over 1 on top (sign 1), or t under the bar (sign -1, a negative power, a power in a bottom, or t itself there)*/
static bool has_trig_pow(pcas_ast_t *e, pcas_ast_t *t, int sign, bool bottom) {
    pcas_ast_t *c;
    double kv = 1;

    if(e->type != NODE_OPERATOR)
        return false;
    if(sign < 0 && bottom && ast_Compare(e, t))
        return true;
    if(isoptype(e, OP_POW) && ast_Compare(ast_ChildGet(e, 0), t) && approx_double(ast_ChildGet(e, 1), &kv) && kv == floor(kv)) {
        if(sign > 0 && !bottom && kv >= 2 && (long)kv % 2 == 0)
            return true;
        if(sign < 0 && (bottom ? kv >= 1 : kv < 0))
            return true;
    }
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(has_trig_pow(c, t, sign, bottom || (isoptype(e, OP_DIV) && c != ast_ChildGet(e, 0))))
            return true;
    return false;
}

/*the first sin or cos of something with x in it, or any of the six when all is set*/
pcas_ast_t *integ_first_sin_cos(pcas_ast_t *e, pcas_ast_t *x, bool all) {
    pcas_ast_t *c, *r;

    if(e->type != NODE_OPERATOR)
        return NULL;
    if((isoptype(e, OP_SIN) || isoptype(e, OP_COS) || (all && integ_is_tan_family(optype(e)))) && has_symbol(e, x->op.symbol))
        return e;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if((r = integ_first_sin_cos(c, x, all)) != NULL)
            return r;
    return NULL;
}

/*cos^2/sin^2, the even power of one goes to 1 minus the other squared and what's left is powers of the other (cot^2 is csc^2 - 1)*/
const char *integ_pyth_rule(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *t = integ_first_sin_cos(f, x, false), *s, *c, *q;
    int pass;

    if(t == NULL)
        return NULL;
    s = ast_MakeUnary(OP_SIN, ast_Copy(ast_ChildGet(t, 0)));
    c = ast_MakeUnary(OP_COS, ast_Copy(ast_ChildGet(t, 0)));
    for(pass = 0; pass < 2; pass++) {
        pcas_ast_t *num = pass == 0 ? c : s, *den = pass == 0 ? s : c;

        if(!has_trig_pow(f, num, 1, false) || !has_trig_pow(f, den, -1, false))
            continue;
        q = ast_Copy(f);
        if(q == NULL) /*oom*/
            continue;
        integ_pythagoras(q, num, den);
        expand(q, EXP_ALL);
        simplify(q, SIMP_ALL);
        if(!pcas_cancelled) {
            replace_node(e, integ_integral(q, x));
            ast_Cleanup(s);
            ast_Cleanup(c);
            return pass == 0 ? "cos(x)^2 = 1 - sin(x)^2" : "sin(x)^2 = 1 - cos(x)^2";
        }
        ast_Cleanup(q);
    }
    ast_Cleanup(s);
    ast_Cleanup(c);
    return NULL;
}

/*1/cos(u)^n is sec(u)^n and 1/sin(u)^n is csc(u)^n for the rules that know those, n over 1*/
const char *integ_reciprocal_trig(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *b, *t;
    double kv;
    bool cosine;

    if(!isoptype(f, OP_DIV) || !is_ast_int(ast_ChildGet(f, 0), 1) || !isoptype(ast_ChildGet(f, 1), OP_POW))
        return NULL;
    b = ast_ChildGet(f, 1);
    t = ast_ChildGet(b, 0);
    if(!(isoptype(t, OP_COS) || isoptype(t, OP_SIN)) || !approx_double(ast_ChildGet(b, 1), &kv) || kv < 2 || kv != floor(kv))
        return NULL;
    cosine = isoptype(t, OP_COS);
    replace_node(e, integ_integral(ast_MakeBinary(OP_POW, ast_MakeUnary(cosine ? OP_SEC : OP_CSC, ast_Copy(ast_ChildGet(t, 0))), ast_Copy(ast_ChildGet(b, 1))), x));
    return cosine ? "1/cos(x) = sec(x)" : "1/sin(x) = csc(x)";
}

/*1 + sign t^2*/
static pcas_ast_t *one_plus_square(pcas_ast_t *t, int sign) {
    pcas_ast_t *sq = ast_MakeBinary(OP_POW, ast_Copy(t), ast_MakeInt(2));

    return ast_MakeBinary(OP_ADD, ast_MakeInt(1), sign > 0 ? sq : ast_MakeBinary(OP_MULT, ast_MakeInt(-1), sq));
}

/*sin, cos, tan, sec, csc and cot of g as t = tan(g/2) has them, e taken apart in place. false for an x outside the trig or another angle*/
bool half_tangent(pcas_ast_t *e, pcas_ast_t *g, pcas_ast_t *t, pcas_ast_t *x) {
    pcas_ast_t *c, *top = NULL, *bot = NULL;
    OperatorType op;
    mp_small k;

    if(!has_symbol(e, x->op.symbol)) /*sqrt(3) and friends*/
        return true;
    if(e->type == NODE_SYMBOL)
        return e->op.symbol != x->op.symbol;
    if(e->type != NODE_OPERATOR)
        return true;
    op = optype(e);
    if(op == OP_POW && !whole_number(ast_ChildGet(e, 1), &k))
        return false;
    if(op == OP_ADD || op == OP_MULT || op == OP_DIV || op == OP_POW) {
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            if(!half_tangent(c, g, t, x))
                return false;
        return true;
    }
    if(!ast_Compare(ast_ChildGet(e, 0), g))
        return false;
    switch(op) {
    case OP_SIN: top = ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(t)); bot = one_plus_square(t, 1); break;
    case OP_COS: top = one_plus_square(t, -1); bot = one_plus_square(t, 1); break;
    case OP_TAN: top = ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(t)); bot = one_plus_square(t, -1); break;
    case OP_SEC: top = one_plus_square(t, 1); bot = one_plus_square(t, -1); break;
    case OP_CSC: top = one_plus_square(t, 1); bot = ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(t)); break;
    case OP_COT: top = one_plus_square(t, -1); bot = ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(t)); break;
    default: return false;
    }
    replace_node(e, ast_MakeBinary(OP_DIV, top, bot));
    return true;
}

/*e with the trig of the angle g as t = tan(g) has it, in place: sin^2 is t^2/(1+t^2), cos^2 is 1/(1+t^2), tan is t. only even powers of sin, cos, sec and csc (no root comes in), false for anything else*/
static bool even_tangent(pcas_ast_t *e, pcas_ast_t *g, pcas_ast_t *t, pcas_ast_t *x) {
    pcas_ast_t *c, *base, *r;
    OperatorType op;
    mp_small k;

    if(e->type == NODE_SYMBOL)
        return e->op.symbol != x->op.symbol;
    if(e->type != NODE_OPERATOR)
        return true;
    op = optype(e);
    base = ast_ChildGet(e, 0);
    if(op == OP_POW && (isoptype(base, OP_SIN) || isoptype(base, OP_COS) || isoptype(base, OP_SEC) || isoptype(base, OP_CSC)) && ast_Compare(ast_ChildGet(base, 0), g)) {
        if(!whole_number(ast_ChildGet(e, 1), &k) || k % 2 != 0)
            return false;
        r = isoptype(base, OP_SIN) ? ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_POW, ast_Copy(t), ast_MakeInt(2)), one_plus_square(t, 1))
          : isoptype(base, OP_COS) ? ast_MakeBinary(OP_DIV, ast_MakeInt(1), one_plus_square(t, 1))
          : isoptype(base, OP_SEC) ? one_plus_square(t, 1) : ast_MakeBinary(OP_DIV, one_plus_square(t, 1), ast_MakeBinary(OP_POW, ast_Copy(t), ast_MakeInt(2)));
        replace_node(e, ast_MakeBinary(OP_POW, r, ast_MakeInt(k / 2)));
        return true;
    }
    if(op == OP_ADD || op == OP_MULT || op == OP_DIV || op == OP_POW) {
        if(op == OP_POW && !whole_number(ast_ChildGet(e, 1), &k))
            return false;
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            if(!even_tangent(c, g, t, x))
                return false;
        return true;
    }
    if(!ast_Compare(ast_ChildGet(e, 0), g) || (op != OP_TAN && op != OP_COT))
        return false;
    replace_node(e, op == OP_TAN ? ast_Copy(t) : ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(t)));
    return true;
}

/*a fraction in sin and cos of one angle g as one in t = tan(g/2), 1/(2+cos(x)) is 2/(t^2+3) dt. without half it is t = tan(g) and even powers only, 1/(1+sin(x)^2) is 1/(1+2t^2) dt, tried first since the half angle bottom has degree 4 there*/
const char *integ_tangent_sub(pcas_ast_t *e, subs_t *subs, bool half) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *tr = integ_first_sin_cos(f, x, true), *u, *a, *q, *dx, *tg;

    if(tr == NULL || subs->n >= SUBS_MAX || (u = integ_fresh(subs)) == NULL)
        return NULL;
    if((a = integ_linear(ast_ChildGet(tr, 0), x)) == NULL) {
        ast_Cleanup(u);
        return NULL;
    }
    q = ast_Copy(f); /*an oom copy comes back a child short*/
    if(q != NULL && !pcas_cancelled && (half ? half_tangent(q, ast_ChildGet(tr, 0), u, x) : even_tangent(q, ast_ChildGet(tr, 0), u, x))) {
        dx = ast_MakeBinary(OP_DIV, ast_MakeInt(half ? 2 : 1), ast_MakeBinary(OP_MULT, a, one_plus_square(u, 1))); /*dx = 2/(a(1+t^2)) dt, a 1 on top without half*/
        q = ast_MakeBinary(OP_MULT, q, dx);
        simplify(q, SIMP_LIGHT);
        comdenom(q, false);
        simplify(q, SIMP_ALL);
        if(!pcas_cancelled && !has_symbol(q, x->op.symbol)) {
            tg = ast_Copy(ast_ChildGet(tr, 0));
            subs->u[subs->n] = u;
            subs->g[subs->n++] = ast_MakeUnary(OP_TAN, half ? ast_MakeBinary(OP_DIV, tg, ast_MakeInt(2)) : tg);
            replace_node(e, integ_integral(q, u));
            return half ? "t = tan(x/2), dx = 2 dt/(1 + t^2)" : "t = tan(x), dx = dt/(1 + t^2)";
        }
    } else {
        ast_Cleanup(a);
    }
    ast_Cleanup(q);
    ast_Cleanup(u);
    return NULL;
}

/*sec, csc and cot as sin and cos, sin(2w) and cos(2w) as w, so the answer of a trig substitution goes back to x*/
void integ_trig_basic(pcas_ast_t *e) {
    pcas_ast_t *c, *w, *r;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        integ_trig_basic(c);
    w = ast_ChildGet(e, 0);
    r = NULL;
    if(isoptype(e, OP_SEC))
        r = trig_pow(OP_COS, w, -1);
    else if(isoptype(e, OP_CSC))
        r = trig_pow(OP_SIN, w, -1);
    else if(isoptype(e, OP_COT))
        r = ast_MakeBinary(OP_DIV, ast_MakeUnary(OP_COS, ast_Copy(w)), ast_MakeUnary(OP_SIN, ast_Copy(w)));
    else if((isoptype(e, OP_SIN) || isoptype(e, OP_COS)) && isoptype(w, OP_MULT) && ast_ChildLength(w) == 2 && is_ast_int(ast_ChildGet(w, 0), 2)) {
        pcas_ast_t *h = ast_ChildGet(w, 1);

        if(isoptype(e, OP_SIN))
            r = ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeBinary(OP_MULT, ast_MakeUnary(OP_SIN, ast_Copy(h)), ast_MakeUnary(OP_COS, ast_Copy(h))));
        else
            r = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_MakeInt(2), trig_pow(OP_COS, h, 2)), ast_MakeInt(-1));
    }
    if(r != NULL)
        replace_node(e, r);
}
