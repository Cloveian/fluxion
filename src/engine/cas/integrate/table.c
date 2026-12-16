#include "shared.h"

/*u is a*x + b: a, new. NULL for anything else (or a = 0)*/
pcas_ast_t *integ_linear(pcas_ast_t *u, pcas_ast_t *x) {
    pcas_ast_t *a = slope_of(u, x);

    if(a != NULL && (has_symbol(a, x->op.symbol) || is_ast_int(a, 0))) {
        ast_Cleanup(a);
        return NULL;
    }
    return a;
}

/*e^something*/
bool integ_is_e_power(pcas_ast_t *n) {
    return isoptype(n, OP_POW) && ast_ChildGet(n, 0)->type == NODE_SYMBOL && ast_ChildGet(n, 0)->op.symbol == SYM_EULER;
}

/*an e^something anywhere in e*/
bool integ_has_e_power(pcas_ast_t *e) {
    pcas_ast_t *c;

    if(integ_is_e_power(e))
        return true;
    if(e->type == NODE_OPERATOR)
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            if(integ_has_e_power(c))
                return true;
    return false;
}

/*F/a, both taken. a = 1 is just F*/
pcas_ast_t *integ_over(pcas_ast_t *F, pcas_ast_t *a) {
    if(a != NULL && is_ast_int(a, 1)) {
        ast_Cleanup(a);
        return F;
    }
    return ast_MakeBinary(OP_DIV, F, a);
}

/*e is the number p/q, as one number or a/b of two (simplify leaves -1/2 like that)*/
bool integ_is_value(pcas_ast_t *e, long p, long q) {
    mp_rat r;
    bool is;

    if(e->type == NODE_NUMBER)
        return mp_rat_compare_value(e->op.num, p, q) == 0;
    if(!isoptype(e, OP_DIV) || ast_ChildGet(e, 0)->type != NODE_NUMBER || ast_ChildGet(e, 1)->type != NODE_NUMBER
       || is_ast_int(ast_ChildGet(e, 1), 0) || (r = num_Copy(ast_ChildGet(e, 0)->op.num)) == NULL)
        return false;
    is = mp_rat_div(r, ast_ChildGet(e, 1)->op.num, r) == MP_OK && mp_rat_compare_value(r, p, q) == 0;
    num_Cleanup(r);
    return is;
}

/*ln|u|, u taken. with i in u it is ln(u), |x + i| would drop the imaginary part*/
pcas_ast_t *integ_ln_abs(pcas_ast_t *u) {
    if(u != NULL && has_symbol(u, SYM_IMAG))
        return ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), u);
    return ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), ast_MakeUnary(OP_ABS, u));
}

/*over 0 whatever the letters are: a number, an even power (Y^2), or sums and products of those*/
static bool positive_const(pcas_ast_t *e) {
    pcas_ast_t *c;
    double v;
    bool nonneg = true;

    if(e == NULL) /*oom*/
        return false;
    if(approx_double(e, &v))
        return v > 0;
    if(isoptype(e, OP_POW)) {
        mp_small n;

        return whole_number(ast_ChildGet(e, 1), &n) && n > 0 && n % 2 == 0;
    }
    if(!isoptype(e, OP_ADD) && !isoptype(e, OP_MULT))
        return false;
    for(c = ast_ChildGet(e, 0); c != NULL && nonneg; c = c->next)
        nonneg = positive_const(c);
    return nonneg;
}

/*c + k u^2 (sign 1), c - k u^2 (sign -1) or k u^2 - c (sign 2), c over 0 (see positive_const, any_c skips that for sign 1, a letter c is ok for sign -1) and k a number over 0: u, with c and k new. else NULL*/
static pcas_ast_t *square_plus(pcas_ast_t *e, pcas_ast_t *x, int sign, bool any_c, pcas_ast_t **c, pcas_ast_t **k) {
    pcas_ast_t *a, *b, *sq, *flipped = NULL;
    double kv;
    bool const_ok, kpos;

    if(!isoptype(e, OP_ADD) || ast_ChildLength(e) != 2)
        return NULL;
    a = ast_ChildGet(e, 0);
    b = ast_ChildGet(e, 1);
    sq = has_symbol(a, x->op.symbol) ? a : b;
    a = sq == a ? b : a; /*the constant*/
    if(has_symbol(a, x->op.symbol))
        return NULL;
    if(sign == 2) { /*-9 and -A^2 are 9 and A^2 flipped*/
        flipped = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(a));
        simplify(flipped, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL | SIMP_LIKE_TERMS);
        const_ok = positive_const(flipped);
        a = flipped;
    } else if(sign < 0) { /*real only where c is over 0, so a letter is fine and -9 or -A^2 aren't*/
        flipped = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(a));
        simplify(flipped, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL | SIMP_LIKE_TERMS);
        const_ok = approx_double(a, &kv) ? kv > 0 : !positive_const(flipped);
        ast_Cleanup(flipped);
        flipped = NULL;
    } else {
        const_ok = any_c || positive_const(a);
    }
    if(!const_ok) {
        ast_Cleanup(flipped);
        return NULL;
    }
    if(isoptype(sq, OP_MULT) && ast_ChildLength(sq) == 2 && !has_symbol(ast_ChildGet(sq, 0), x->op.symbol)) { /*9x^2*/
        *k = ast_Copy(ast_ChildGet(sq, 0));
        sq = ast_ChildGet(sq, 1);
    } else {
        *k = ast_MakeInt(1);
    }
    if(sign < 0)
        *k = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), *k);
    if(*k != NULL)
        simplify(*k, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL | SIMP_LIKE_TERMS);
    kpos = *k != NULL && positive_const(*k); /*9, or a^2 in a^2 x^2*/
    if(*k == NULL || !kpos || !isoptype(sq, OP_POW) || !integ_is_value(ast_ChildGet(sq, 1), 2, 1)) {
        ast_Cleanup(*k);
        ast_Cleanup(flipped);
        return NULL;
    }
    *c = ast_Copy(a);
    ast_Cleanup(flipped);
    return ast_ChildGet(sq, 0);
}

/*sqrt(c - k u^2), sqrt(c + k u^2), 1/sqrt(c + k u^2), u = ax+b. 1/sqrt(c - k u^2) is the asin in table_pow*/
static const char *sqrt_forms(pcas_ast_t *b, pcas_ast_t *n, pcas_ast_t *x, pcas_ast_t **F) {
    pcas_ast_t *u, *c, *k, *a, *sk, *root, *plus, *second, *G;
    int half = integ_is_value(n, 1, 2) ? 1 : integ_is_value(n, -1, 2) ? -1 : 0, sg;

    for(sg = 1; half != 0 && sg != 0; sg = sg == 1 ? -1 : sg == -1 ? 2 : sg == 2 ? 3 : 0) { /*3 = plus form again, any c*/
        if(half < 0 && sg == -1)
            continue;
        if((u = square_plus(b, x, sg == 3 ? 1 : sg, sg == 3, &c, &k)) == NULL)
            continue;
        if((a = integ_linear(u, x)) != NULL) {
            sk = sqrt_of(ast_Copy(k));
            root = sqrt_of(ast_Copy(b));
            plus = integ_ln_abs(ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_Copy(sk), ast_Copy(u)), ast_Copy(root)));
            if(half < 0) {
                G = ast_MakeBinary(OP_DIV, plus, ast_Copy(sk));
            } else {
                if(sg == 1 || sg == 3) {
                    second = plus;
                } else if(sg == 2) { /*the c is minus here*/
                    second = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), plus);
                } else {
                    second = ast_MakeUnary(OP_SIN_INV, ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(sk), ast_Copy(u)), sqrt_of(ast_Copy(c))));
                    ast_Cleanup(plus);
                }
                G = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(u), ast_Copy(root)), ast_MakeInt(2)),
                                   ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_Copy(c), ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(sk))), second));
            }
            ast_Cleanup(sk);
            ast_Cleanup(root);
            *F = integ_over(G, a);
        }
        ast_Cleanup(c);
        ast_Cleanup(k);
        if(a != NULL)
            return half < 0 ? (sg == 2 ? "int dx/sqrt(x^2 - a^2) = ln|x + sqrt(x^2 - a^2)|" : "int dx/sqrt(x^2 + a^2) = ln|x + sqrt(x^2 + a^2)|")
                   : sg == 2 ? "int sqrt(x^2 - a^2) dx = (x sqrt(x^2 - a^2) - a^2 ln|x + sqrt(x^2 - a^2)|)/2"
                   : sg < 0 ? "int sqrt(a^2 - x^2) dx = (x sqrt(a^2 - x^2) + a^2 asin(x/a))/2"
                   : "int sqrt(x^2 + a^2) dx = (x sqrt(x^2 + a^2) + a^2 ln|x + sqrt(x^2 + a^2)|)/2";
    }
    return NULL;
}

/*b^n off the table, F new*/
static const char *table_pow(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **F) {
    pcas_ast_t *b = ast_ChildGet(f, 0), *n = ast_ChildGet(f, 1), *u, *a, *c, *k, *G;
    Symbol s = x->op.symbol;
    OperatorType op;
    int sign;

    if(!has_symbol(n, s) && (a = integ_linear(b, x)) != NULL) {
        if(integ_is_value(n, -1, 1)) {
            pcas_ast_t *inside = ast_MakeBinary(OP_DIV, ast_Copy(b), ast_Copy(a));

            simplify(inside, SIMP_ALL); /*ln|(2u+2)/2| is ln|u+1|, the ln(2) is only a constant*/
            *F = integ_over(integ_ln_abs(inside), a);
            return "int 1/x dx = ln|x|";
        }
        *F = integ_over(ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_POW, ast_Copy(b), ast_MakeBinary(OP_ADD, ast_Copy(n), ast_MakeInt(1))),
            ast_MakeBinary(OP_ADD, ast_Copy(n), ast_MakeInt(1))), a);
        return POWER_RULE;
    }
    if(!has_symbol(b, s) && (a = integ_linear(n, x)) != NULL) {
        if(b->type == NODE_SYMBOL && b->op.symbol == SYM_EULER) {
            *F = integ_over(ast_Copy(f), a);
            return "int e^x dx = e^x";
        }
        *F = integ_over(ast_MakeBinary(OP_DIV, ast_Copy(f), ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), ast_Copy(b))), a);
        return "int a^x dx = a^x/ln(a)";
    }

    /*|u|^n with u = ax+b is u|u|^n/(n+1) over a, on both sides of 0. x^(2/3) is |x|^(2/3) once simplify has it*/
    if(isoptype(b, OP_ABS) && !has_symbol(n, s) && !integ_is_value(n, -1, 1) && (a = integ_linear(u = ast_ChildGet(b, 0), x)) != NULL) {
        *F = integ_over(ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(u), ast_Copy(f)), ast_MakeBinary(OP_ADD, ast_Copy(n), ast_MakeInt(1))), a);
        return "int |x|^n dx = x|x|^n/(n+1)";
    }

    /*sec^2 as 1/cos^2 and the rest*/
    if(b->type == NODE_OPERATOR && ast_ChildLength(b) == 1 && (a = integ_linear(u = ast_ChildGet(b, 0), x)) != NULL) {
        op = optype(b);
        if((op == OP_COS && integ_is_value(n, -2, 1)) || (op == OP_SEC && integ_is_value(n, 2, 1))) {
            *F = integ_over(ast_MakeUnary(OP_TAN, ast_Copy(u)), a);
            return "int sec^2 x dx = tan x";
        }
        if((op == OP_SIN && integ_is_value(n, -2, 1)) || (op == OP_CSC && integ_is_value(n, 2, 1))) {
            *F = integ_over(ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeUnary(OP_COT, ast_Copy(u))), a);
            return "int csc^2 x dx = -cot x";
        }
        if(op == OP_COSH && integ_is_value(n, -2, 1)) { /*sech^2*/
            *F = integ_over(ast_MakeUnary(OP_TANH, ast_Copy(u)), a);
            return "int sech^2 x dx = tanh x";
        }
        if(op == OP_SINH && integ_is_value(n, -2, 1)) {
            *F = integ_over(ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_DIV, ast_MakeUnary(OP_COSH, ast_Copy(u)), ast_MakeUnary(OP_SINH, ast_Copy(u)))), a);
            return "int csch^2 x dx = -coth x";
        }
        ast_Cleanup(a);
    }
    /*1/(c + k u^2) is atan(sqrt(k/c) u)/sqrt(ck), (c - k u^2)^(-1/2) is asin(sqrt(k/c) u)/sqrt(k). each over a*/
    sign = integ_is_value(n, -1, 1) ? 1 : integ_is_value(n, -1, 2) ? -1 : 0;
    if(sign != 0 && (u = square_plus(b, x, sign, false, &c, &k)) != NULL) {
        if((a = integ_linear(u, x)) != NULL) {
            pcas_ast_t *r;
            pcas_ast_t *bottom;

            if(sign > 0)
                r = sqrt_of(ast_MakeBinary(OP_DIV, ast_Copy(k), ast_Copy(c)));
            else
                r = ast_MakeBinary(OP_DIV, sqrt_of(ast_Copy(k)), sqrt_of(ast_Copy(c))); /*sqrt(k/c) wont split for a letter c*/
            bottom = sqrt_of(sign > 0 ? ast_MakeBinary(OP_MULT, ast_Copy(c), ast_Copy(k)) : ast_Copy(k));

            G = ast_MakeUnary(sign > 0 ? OP_TAN_INV : OP_SIN_INV, ast_MakeBinary(OP_MULT, r, ast_Copy(u)));
            *F = integ_over(ast_MakeBinary(OP_DIV, G, bottom), a);
        }
        ast_Cleanup(c);
        ast_Cleanup(k);
        if(a != NULL)
            return sign > 0 ? "int 1/(1 + x^2) dx = atan x" : "int 1/sqrt(1 - x^2) dx = asin x";
    }
    return sqrt_forms(b, n, x, F);
}

/*sin(u), ln(u), ... with u = ax+b*/
static const char *table_fn(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **F) {
    pcas_ast_t *u = ast_ChildGet(f, ast_ChildLength(f) - 1), *a, *G = NULL;
    const char *name = NULL;

    if((a = integ_linear(u, x)) == NULL)
        return NULL;
    switch(optype(f)) {
    case OP_SIN:  G = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeUnary(OP_COS, ast_Copy(u))); name = "int sin x dx = -cos x"; break;
    case OP_COS:  G = ast_MakeUnary(OP_SIN, ast_Copy(u)); name = "int cos x dx = sin x"; break;
    case OP_TAN:  G = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), integ_ln_abs(ast_MakeUnary(OP_COS, ast_Copy(u)))); name = "int tan x dx = -ln|cos x|"; break;
    case OP_COT:  G = integ_ln_abs(ast_MakeUnary(OP_SIN, ast_Copy(u))); name = "int cot x dx = ln|sin x|"; break;
    case OP_SEC: G = integ_ln_abs(ast_MakeBinary(OP_ADD, ast_Copy(f), ast_MakeUnary(OP_TAN, ast_Copy(u)))); name = "int sec x dx = ln|sec x + tan x|"; break;
    case OP_CSC: G = integ_ln_abs(ast_MakeBinary(OP_ADD, ast_Copy(f), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeUnary(OP_COT, ast_Copy(u))))); name = "int csc x dx = ln|csc x - cot x|"; break;
    case OP_ABS: G = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(u), ast_Copy(f)), ast_MakeInt(2)); name = "int |x| dx = x|x|/2"; break;
    case OP_SINH: G = ast_MakeUnary(OP_COSH, ast_Copy(u)); name = "int sinh x dx = cosh x"; break;
    case OP_COSH: G = ast_MakeUnary(OP_SINH, ast_Copy(u)); name = "int cosh x dx = sinh x"; break;
    case OP_LOG: /*u ln u - u, over ln(b) for log base b*/
        if(has_symbol(ast_ChildGet(f, 0), x->op.symbol))
            break;
        G = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_Copy(u), ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), ast_Copy(u))),
            ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(u)));
        name = "int ln x dx = x ln x - x";
        if(!(ast_ChildGet(f, 0)->type == NODE_SYMBOL && ast_ChildGet(f, 0)->op.symbol == SYM_EULER)) {
            G = ast_MakeBinary(OP_DIV, G, ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), ast_Copy(ast_ChildGet(f, 0))));
            name = "int log_a x dx = (x ln x - x)/ln(a)";
        }
        break;
    default:
        break;
    }
    if(G == NULL) {
        ast_Cleanup(a);
        return NULL;
    }
    *F = integ_over(G, a);
    return name;
}

/*sec(u)tan(u) and csc(u)cot(u)*/
static const char *table_pair(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **F) {
    pcas_ast_t *p = ast_ChildGet(f, 0), *q, *a;
    OperatorType op;

    if(ast_ChildLength(f) != 2 || p->type != NODE_OPERATOR)
        return NULL;
    q = p->next;
    if(optype(p) == OP_TAN || optype(p) == OP_COT) { /*either order*/
        q = p;
        p = p->next;
    }
    if(p->type != NODE_OPERATOR || q->type != NODE_OPERATOR || !ast_Compare(ast_ChildGet(p, 0), ast_ChildGet(q, 0)))
        return NULL;
    op = optype(p);
    if(!((op == OP_SEC && optype(q) == OP_TAN) || (op == OP_CSC && optype(q) == OP_COT)) || (a = integ_linear(ast_ChildGet(p, 0), x)) == NULL)
        return NULL;
    *F = ast_MakeUnary(op, ast_Copy(ast_ChildGet(p, 0)));
    if(op == OP_CSC)
        *F = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), *F);
    *F = integ_over(*F, a);
    return op == OP_SEC ? "int sec x tan x dx = sec x" : "int csc x cot x dx = -csc x";
}

/*straight off the table, f(ax+b) for any of them. the rule's name, NULL when it isn't on there*/
const char *integ_table(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **F) {
    pcas_ast_t *g;
    const char *name;

    *F = NULL;
    if(ast_Compare(f, x)) {
        *F = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeInt(2)), ast_MakeInt(2));
        return POWER_RULE;
    }
    if(f->type != NODE_OPERATOR)
        return NULL;
    switch(optype(f)) {
    case OP_POW:
        return table_pow(f, x, F);
    case OP_MULT:
        return table_pair(f, x, F);
    case OP_DIV: /*1/g and sqrt(g) as powers*/
    case OP_ROOT:
        if(isoptype(f, OP_DIV) && !is_ast_int(ast_ChildGet(f, 0), 1))
            return NULL;
        g = ast_ChildGet(f, 1);
        if(isoptype(f, OP_ROOT))
            g = ast_MakeBinary(OP_POW, ast_Copy(g), ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(ast_ChildGet(f, 0))));
        else if(isoptype(g, OP_POW)) /*1/b^k is b^-k*/
            g = ast_MakeBinary(OP_POW, ast_Copy(ast_ChildGet(g, 0)), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(ast_ChildGet(g, 1))));
        else
            g = ast_MakeBinary(OP_POW, ast_Copy(g), ast_MakeInt(-1));
        simplify(ast_ChildGet(g, 1), SIMP_NORMALIZE | SIMP_RATIONAL | SIMP_EVAL);
        name = !pcas_cancelled && isoptype(g, OP_POW) ? table_pow(g, x, F) : NULL; /*an oom leaves g a child short*/
        ast_Cleanup(g);
        return name;
    default:
        return table_fn(f, x, F);
    }
}

/*integral of f dx, f taken*/
pcas_ast_t *integ_integral(pcas_ast_t *f, pcas_ast_t *x) {
    pcas_ast_t *i = ast_MakeOperator(OP_INTEGRAL);

    if(i == NULL) {
        ast_Cleanup(f);
        return NULL;
    }
    ast_ChildAppend(i, f);
    ast_ChildAppend(i, ast_Copy(x));
    return i;
}
