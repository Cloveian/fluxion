/*Fluxion: integrals, the way you'd do them on paper. not in upstream PineappleCAS.*/

#include "cas.h"
#include "steps.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SUBS_MAX 6 /*u-substitutions in one integral*/
#define CANDS_MAX 8 /*pieces tried as u, each one a d/dx and a full simplify*/
#define ROUNDS_MAX 16 /*lines of rules before it gives up*/
#define ROOT_MAX 12 /*biggest n for u = x^(1/n), and half the biggest whole power of u*/

/*each u and the x thing it stands for, put back at the end*/
typedef struct {
    pcas_ast_t *u[SUBS_MAX], *g[SUBS_MAX];
    pcas_ast_t *all; /*the whole integral, U+2x cos(x^2) has a U outside f*/
    int n;
    int parts; /*integrations by parts so far*/
    pcas_ast_t *part[4]; /*u, dv, du, v of the last by parts (dv and du with their dx on), until the page has them*/
    bool lines; /*a page is being written, so part is kept*/
} subs_t;

#define PARTS_MAX 12 /*x^8 e^x needs 8, a second poly in the integrand adds more*/

static pcas_ast_t *integral_of(pcas_ast_t *I, steps_t *s);
static void trig_basic(pcas_ast_t *e);
static void to_sin_cos(pcas_ast_t *e, bool tan_too);
static bool is_tan_family(OperatorType op);
static bool trig_first; /*second try, completing the square and trig substitution go before u-substitution*/

/*u is a*x + b: a, new. NULL for anything else (or a = 0)*/
static pcas_ast_t *linear(pcas_ast_t *u, pcas_ast_t *x) {
    pcas_ast_t *a = slope_of(u, x);

    if(a != NULL && (has_symbol(a, x->op.symbol) || is_ast_int(a, 0))) {
        ast_Cleanup(a);
        return NULL;
    }
    return a;
}

/*e^something*/
static bool is_e_power(pcas_ast_t *n) {
    return isoptype(n, OP_POW) && ast_ChildGet(n, 0)->type == NODE_SYMBOL && ast_ChildGet(n, 0)->op.symbol == SYM_EULER;
}

/*an e^something anywhere in e*/
static bool has_e_power(pcas_ast_t *e) {
    pcas_ast_t *c;

    if(is_e_power(e))
        return true;
    if(e->type == NODE_OPERATOR)
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            if(has_e_power(c))
                return true;
    return false;
}

/*F/a, both taken. a = 1 is just F*/
static pcas_ast_t *over(pcas_ast_t *F, pcas_ast_t *a) {
    if(a != NULL && is_ast_int(a, 1)) {
        ast_Cleanup(a);
        return F;
    }
    return ast_MakeBinary(OP_DIV, F, a);
}

/*e is the number p/q, as one number or a/b of two (simplify leaves -1/2 like that)*/
static bool is_value(pcas_ast_t *e, long p, long q) {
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

/*ln|u|, u taken*/
static pcas_ast_t *ln_abs(pcas_ast_t *u) {
    return ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), ast_MakeUnary(OP_ABS, u));
}

/*c + k u^2 (sign 1) or c - k u^2 (sign -1), c and k plain numbers over 0: u, with c and k new. else NULL*/
static pcas_ast_t *square_plus(pcas_ast_t *e, pcas_ast_t *x, int sign, pcas_ast_t **c, pcas_ast_t **k) {
    pcas_ast_t *a, *b, *sq;
    double cv, kv;

    if(!isoptype(e, OP_ADD) || ast_ChildLength(e) != 2)
        return NULL;
    a = ast_ChildGet(e, 0);
    b = ast_ChildGet(e, 1);
    sq = has_symbol(a, x->op.symbol) ? a : b;
    a = sq == a ? b : a; /*the constant*/
    if(has_symbol(a, x->op.symbol) || !approx_double(a, &cv) || cv <= 0)
        return NULL;
    if(isoptype(sq, OP_MULT) && ast_ChildLength(sq) == 2 && !has_symbol(ast_ChildGet(sq, 0), x->op.symbol)) { /*9x^2*/
        *k = ast_Copy(ast_ChildGet(sq, 0));
        sq = ast_ChildGet(sq, 1);
    } else {
        *k = ast_MakeInt(1);
    }
    if(sign < 0)
        *k = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), *k);
    if(*k == NULL || !approx_double(*k, &kv) || kv <= 0 || !isoptype(sq, OP_POW) || !is_value(ast_ChildGet(sq, 1), 2, 1)) {
        ast_Cleanup(*k);
        return NULL;
    }
    *c = ast_Copy(a);
    return ast_ChildGet(sq, 0);
}

/*sqrt(c - k u^2), sqrt(c + k u^2), 1/sqrt(c + k u^2), u = ax+b. 1/sqrt(c - k u^2) is the asin in table_pow*/
static const char *sqrt_forms(pcas_ast_t *b, pcas_ast_t *n, pcas_ast_t *x, pcas_ast_t **F) {
    pcas_ast_t *u, *c, *k, *a, *sk, *root, *plus, *second, *G;
    int half = is_value(n, 1, 2) ? 1 : is_value(n, -1, 2) ? -1 : 0, sg;

    for(sg = 1; half != 0 && sg >= -1; sg -= 2) {
        if(half < 0 && sg < 0)
            continue;
        if((u = square_plus(b, x, sg, &c, &k)) == NULL)
            continue;
        if((a = linear(u, x)) != NULL) {
            sk = sqrt_of(ast_Copy(k));
            root = sqrt_of(ast_Copy(b));
            plus = ln_abs(ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_Copy(sk), ast_Copy(u)), ast_Copy(root)));
            if(half < 0) {
                G = ast_MakeBinary(OP_DIV, plus, ast_Copy(sk));
            } else {
                if(sg > 0) {
                    second = plus;
                } else {
                    second = ast_MakeUnary(OP_SIN_INV, ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(sk), ast_Copy(u)), sqrt_of(ast_Copy(c))));
                    ast_Cleanup(plus);
                }
                G = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(u), ast_Copy(root)), ast_MakeInt(2)),
                                   ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_Copy(c), ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(sk))), second));
            }
            ast_Cleanup(sk);
            ast_Cleanup(root);
            *F = over(G, a);
        }
        ast_Cleanup(c);
        ast_Cleanup(k);
        if(a != NULL)
            return half < 0 ? "int dx/sqrt(x^2 + a^2) = ln|x + sqrt(x^2 + a^2)|"
                   : sg < 0 ? "int sqrt(a^2 - x^2) dx = (x sqrt(a^2 - x^2) + a^2 asin(x/a))/2"
                   : "int sqrt(x^2 + a^2) dx = (x sqrt(x^2 + a^2) + a^2 ln|x + sqrt(x^2 + a^2)|)/2";
    }
    return NULL;
}

#define POWER_RULE "int x^n dx = x^(n+1)/(n+1)"

/*b^n off the table, F new*/
static const char *table_pow(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **F) {
    pcas_ast_t *b = ast_ChildGet(f, 0), *n = ast_ChildGet(f, 1), *u, *a, *c, *k, *G;
    Symbol s = x->op.symbol;
    OperatorType op;
    int sign;

    if(!has_symbol(n, s) && (a = linear(b, x)) != NULL) {
        if(is_value(n, -1, 1)) {
            pcas_ast_t *inside = ast_MakeBinary(OP_DIV, ast_Copy(b), ast_Copy(a));

            simplify(inside, SIMP_ALL); /*ln|(2u+2)/2| is ln|u+1|, the ln(2) is only a constant*/
            *F = over(ln_abs(inside), a);
            return "int 1/x dx = ln|x|";
        }
        *F = over(ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_POW, ast_Copy(b), ast_MakeBinary(OP_ADD, ast_Copy(n), ast_MakeInt(1))),
            ast_MakeBinary(OP_ADD, ast_Copy(n), ast_MakeInt(1))), a);
        return POWER_RULE;
    }
    if(!has_symbol(b, s) && (a = linear(n, x)) != NULL) {
        if(b->type == NODE_SYMBOL && b->op.symbol == SYM_EULER) {
            *F = over(ast_Copy(f), a);
            return "int e^x dx = e^x";
        }
        *F = over(ast_MakeBinary(OP_DIV, ast_Copy(f), ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), ast_Copy(b))), a);
        return "int a^x dx = a^x/ln(a)";
    }

    /*|u|^n with u = ax+b is u|u|^n/(n+1) over a, on both sides of 0. x^(2/3) is |x|^(2/3) once simplify has it*/
    if(isoptype(b, OP_ABS) && !has_symbol(n, s) && !is_value(n, -1, 1) && (a = linear(u = ast_ChildGet(b, 0), x)) != NULL) {
        *F = over(ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(u), ast_Copy(f)), ast_MakeBinary(OP_ADD, ast_Copy(n), ast_MakeInt(1))), a);
        return "int |x|^n dx = x|x|^n/(n+1)";
    }

    /*sec^2 as 1/cos^2 and the rest*/
    if(b->type == NODE_OPERATOR && ast_ChildLength(b) == 1 && (a = linear(u = ast_ChildGet(b, 0), x)) != NULL) {
        op = optype(b);
        if((op == OP_COS && is_value(n, -2, 1)) || (op == OP_SEC && is_value(n, 2, 1))) {
            *F = over(ast_MakeUnary(OP_TAN, ast_Copy(u)), a);
            return "int sec^2 x dx = tan x";
        }
        if((op == OP_SIN && is_value(n, -2, 1)) || (op == OP_CSC && is_value(n, 2, 1))) {
            *F = over(ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeUnary(OP_COT, ast_Copy(u))), a);
            return "int csc^2 x dx = -cot x";
        }
        if(op == OP_COSH && is_value(n, -2, 1)) { /*sech^2*/
            *F = over(ast_MakeUnary(OP_TANH, ast_Copy(u)), a);
            return "int sech^2 x dx = tanh x";
        }
        if(op == OP_SINH && is_value(n, -2, 1)) {
            *F = over(ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_DIV, ast_MakeUnary(OP_COSH, ast_Copy(u)), ast_MakeUnary(OP_SINH, ast_Copy(u)))), a);
            return "int csch^2 x dx = -coth x";
        }
        ast_Cleanup(a);
    }
    /*1/(c + k u^2) is atan(sqrt(k/c) u)/sqrt(ck), (c - k u^2)^(-1/2) is asin(sqrt(k/c) u)/sqrt(k). each over a*/
    sign = is_value(n, -1, 1) ? 1 : is_value(n, -1, 2) ? -1 : 0;
    if(sign != 0 && (u = square_plus(b, x, sign, &c, &k)) != NULL) {
        if((a = linear(u, x)) != NULL) {
            pcas_ast_t *r = sqrt_of(ast_MakeBinary(OP_DIV, ast_Copy(k), ast_Copy(c)));
            pcas_ast_t *bottom = sqrt_of(sign > 0 ? ast_MakeBinary(OP_MULT, ast_Copy(c), ast_Copy(k)) : ast_Copy(k));

            G = ast_MakeUnary(sign > 0 ? OP_TAN_INV : OP_SIN_INV, ast_MakeBinary(OP_MULT, r, ast_Copy(u)));
            *F = over(ast_MakeBinary(OP_DIV, G, bottom), a);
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

    if((a = linear(u, x)) == NULL)
        return NULL;
    switch(optype(f)) {
    case OP_SIN:  G = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeUnary(OP_COS, ast_Copy(u))); name = "int sin x dx = -cos x"; break;
    case OP_COS:  G = ast_MakeUnary(OP_SIN, ast_Copy(u)); name = "int cos x dx = sin x"; break;
    case OP_TAN:  G = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ln_abs(ast_MakeUnary(OP_COS, ast_Copy(u)))); name = "int tan x dx = -ln|cos x|"; break;
    case OP_COT:  G = ln_abs(ast_MakeUnary(OP_SIN, ast_Copy(u))); name = "int cot x dx = ln|sin x|"; break;
    case OP_SEC: G = ln_abs(ast_MakeBinary(OP_ADD, ast_Copy(f), ast_MakeUnary(OP_TAN, ast_Copy(u)))); name = "int sec x dx = ln|sec x + tan x|"; break;
    case OP_CSC: G = ln_abs(ast_MakeBinary(OP_ADD, ast_Copy(f), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeUnary(OP_COT, ast_Copy(u))))); name = "int csc x dx = ln|csc x - cot x|"; break;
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
    *F = over(G, a);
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
    if(!((op == OP_SEC && optype(q) == OP_TAN) || (op == OP_CSC && optype(q) == OP_COT)) || (a = linear(ast_ChildGet(p, 0), x)) == NULL)
        return NULL;
    *F = ast_MakeUnary(op, ast_Copy(ast_ChildGet(p, 0)));
    if(op == OP_CSC)
        *F = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), *F);
    *F = over(*F, a);
    return op == OP_SEC ? "int sec x tan x dx = sec x" : "int csc x cot x dx = -csc x";
}

/*straight off the table, f(ax+b) for any of them. the rule's name, NULL when it isn't on there*/
static const char *table(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **F) {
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
static pcas_ast_t *integral(pcas_ast_t *f, pcas_ast_t *x) {
    pcas_ast_t *i = ast_MakeOperator(OP_INTEGRAL);

    if(i == NULL) {
        ast_Cleanup(f);
        return NULL;
    }
    ast_ChildAppend(i, f);
    ast_ChildAppend(i, ast_Copy(x));
    return i;
}

/*the factors of a product with no x, pulled out front. NULL when there's none, or nothing but*/
static pcas_ast_t *constant_part(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **rest) {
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
static pcas_ast_t *fresh(subs_t *subs) {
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
static void pythagoras(pcas_ast_t *e, pcas_ast_t *other, pcas_ast_t *u) {
    pcas_ast_t *c, *k;
    double kv;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        pythagoras(c, other, u);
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
    for(n = 2; n <= 6 && !is_value(ast_ChildGet(cand, 1), 1, n); n++)
        ;
    if(n > 6)
        return;
    if((a = linear(ast_ChildGet(cand, 0), x)) == NULL)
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
    if((root || isoptype(e, OP_POW)) && v != 0 && v != floor(v) && isoptype(base, OP_ADD) && has_symbol(base, x->op.symbol) && (a = linear(base, x)) != NULL) {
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
        pcas_ast_t *s1 = linear(lin[0], x), *s2 = linear(lin[1], x), *z = ast_MakeInt(0), *c1 = ast_Copy(lin[0]), *c2 = ast_Copy(lin[1]), *t;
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
    for(n = 2; n <= 6 && !is_value(ast_ChildGet(cand, 1), 1, n); n++)
        ;
    top = ast_ChildGet(ast_ChildGet(cand, 0), 0);
    bottom = ast_ChildGet(ast_ChildGet(cand, 0), 1);
    if(n > 6 || (a1 = linear(top, x)) == NULL)
        return;
    if((a2 = linear(bottom, x)) == NULL) {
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
    if((isoptype(e, OP_SIN) || isoptype(e, OP_COS) || is_tan_family(optype(e))) && (a = linear(ast_ChildGet(e, 0), x)) != NULL) {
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

static pcas_ast_t *first_sin_cos(pcas_ast_t *e, pcas_ast_t *x, bool all);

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
            if(is_value(ast_ChildGet(cand, 1), 1, n))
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
static const char *usub(pcas_ast_t *e, subs_t *subs) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *cand[CANDS_MAX], *g, *q, *u, *d, *top, *t, *angle = NULL, *sq = NULL, *rt = NULL, *ex = NULL, *ra = NULL, *co = NULL;
    unsigned short how = SIMP_ALL; /*the identity passes were most of the time on a plain fraction, nothing in it for them*/
    int n, i, root;
    bool noid = false, second_go;

    second_go = has_operator(f, OP_SIN) || has_operator(f, OP_COS);
    if(algebraic_only(f))
        how = SIMP_LIGHT | SIMP_LIKE_TERMS;

    if((has_operator(f, OP_SEC) || has_operator(f, OP_CSC) || has_operator(f, OP_TAN) || has_operator(f, OP_COT)) && mixed_angles(f, x, &angle))
        return NULL; /*simplify of f over the slope takes 20 s+ with a second angle, sec(2x) cos(x)*/
    if(subs->n >= SUBS_MAX || (u = fresh(subs)) == NULL)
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
    if(n < CANDS_MAX && (t = first_sin_cos(f, x, false)) != NULL && (co = ast_MakeUnary(isoptype(t, OP_SIN) ? OP_COS : OP_SIN, ast_Copy(ast_ChildGet(t, 0)))) != NULL) {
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
            to_sin_cos(top, false); /*sec^2 over tan's 1/cos^2 wouldn't cancel, cot's slope is csc^2 so those are left alone*/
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
            pythagoras(q, g, u);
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
            replace_node(e, integral(q, u));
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

static bool is_inverse_trig(pcas_ast_t *e) {
    return isoptype(e, OP_SIN_INV) || isoptype(e, OP_COS_INV) || isoptype(e, OP_TAN_INV);
}

/*which piece goes first as u in by parts (LIATE), 0 when it isn't one of those: 5 log, 4 inverse trig and hyperbolic, 3 a power of x, 2 sin or cos, 1 a number to the x*/
static int liate(pcas_ast_t *p, pcas_ast_t *x) {
    Symbol s = x->op.symbol;

    if(ast_Compare(p, x))
        return 3;
    if(p->type != NODE_OPERATOR || !has_symbol(p, s))
        return 0;
    switch(optype(p)) {
    case OP_LOG: /*ln(sec(x) + tan(x)) by parts is x sec(x) again, round and round*/
        return has_operator(p, OP_TAN) || has_operator(p, OP_SEC) || has_operator(p, OP_CSC) || has_operator(p, OP_COT) ? 0 : 5;
    case OP_SIN_INV: case OP_COS_INV: case OP_TAN_INV: case OP_SINH_INV: case OP_COSH_INV: case OP_TANH_INV: case OP_COT_INV: case OP_SEC_INV: case OP_CSC_INV: return 4;
    case OP_SIN: case OP_COS: return 2;
    case OP_POW:
        if(ast_Compare(ast_ChildGet(p, 0), x) && !has_symbol(ast_ChildGet(p, 1), s))
            return 3;
        if(isoptype(ast_ChildGet(p, 0), OP_LOG) && !has_symbol(ast_ChildGet(p, 1), s)) /*ln(x)^2 goes first like ln(x)*/
            return 5;
        if(is_inverse_trig(ast_ChildGet(p, 0)) && !has_symbol(ast_ChildGet(p, 1), s))
            return 4; /*asin(x)^2 too*/
        return !has_symbol(ast_ChildGet(p, 0), s) ? 1 : 0;
    default:
        return 0;
    }
}

static void parts_free(subs_t *subs) {
    int i;

    for(i = 0; i < 4; i++) {
        ast_Cleanup(subs->part[i]);
        subs->part[i] = NULL;
    }
}

/*d times e, dx or 3dx: the e of a differential*/
static pcas_ast_t *with_d(pcas_ast_t *e, pcas_ast_t *x) {
    pcas_ast_t *m = ast_MakeOperator(OP_MULT);

    if(m == NULL) /*oom, the pieces below would leak*/
        return NULL;
    if(!is_ast_int(e, 1))
        ast_ChildAppend(m, ast_Copy(e));
    ast_ChildAppend(m, ast_MakeSymbol(SYM_D));
    ast_ChildAppend(m, ast_Copy(x));
    return m;
}

/*integral u dv = u v - integral v du. u is the higest of LIATE in a product, or the whole of a log or inverse trig with dv = 1. v has to come out whole (no integral left in it), the new integral goes round the rules again*/
static const char *by_parts_of(pcas_ast_t *e, pcas_ast_t *f, subs_t *subs) {
    static int depth; /*v is worked out by integral_of, which can want its own parts*/
    pcas_ast_t *x = ast_ChildGet(e, 1), *u = NULL, *dv, *dvd, *c, *v, *du, *I, *uv;
    int rank = 0, best = 0, tie = 0;

    if(subs->parts >= PARTS_MAX || depth > 1)
        return NULL;
    if(isoptype(f, OP_MULT)) {
        for(c = ast_ChildGet(f, 0); c != NULL; c = c->next) {
            rank = liate(c, x);
            if(rank > best) {
                best = rank;
                u = c;
                tie = 0;
            } else if(rank == best && rank > 0) {
                tie = 1;
            }
        }
        if(u == NULL || tie)
            return NULL;
        dv = ast_MakeOperator(OP_MULT);
        for(c = ast_ChildGet(f, 0); c != NULL && dv != NULL; c = c->next)
            if(c != u)
                ast_ChildAppend(dv, ast_Copy(c));
        if(dv != NULL && ast_ChildLength(dv) == 1) { /*a product of one is just it*/
            c = ast_ChildRemoveIndex(dv, 0);
            ast_Cleanup(dv);
            dv = c;
        }
    } else if(liate(f, x) >= 4) {
        u = f;
        dv = ast_MakeInt(1);
    } else {
        return NULL;
    }
    if(dv == NULL)
        return NULL;

    dvd = subs->lines ? with_d(dv, x) : NULL;
    I = integral(dv, x);
    depth++;
    v = I != NULL ? integral_of(I, NULL) : NULL;
    depth--;
    ast_Cleanup(I);
    du = v != NULL ? slope_of(u, x) : NULL;
    if(v == NULL || du == NULL || pcas_cancelled) {
        ast_Cleanup(v);
        ast_Cleanup(du);
        ast_Cleanup(dvd);
        return NULL;
    }
    subs->parts++;
    if(subs->lines) {
        parts_free(subs);
        subs->part[0] = ast_Copy(u);
        subs->part[1] = dvd;
        subs->part[2] = with_d(du, x);
        subs->part[3] = ast_Copy(v);
    }
    uv = ast_MakeBinary(OP_MULT, ast_Copy(u), ast_Copy(v)); /*uv first, v is handed on below*/
    replace_node(e, ast_MakeBinary(OP_ADD, uv,
        ast_MakeBinary(OP_MULT, ast_MakeInt(-1), integral(ast_MakeBinary(OP_MULT, v, du), x))));
    return "int u dv = uv - int v du";
}

/*by_parts_of on the integrand as it is, or as a product when the bottom is just a power of x: atan(x)/x^2 is atan(x) times x^-2. any other bottom sends it round in circles (sin(x)/(x^2-1))*/
static const char *by_parts(pcas_ast_t *e, subs_t *subs) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *own = NULL, *den;
    const char *name;
    mp_small n;

    den = isoptype(f, OP_DIV) ? ast_ChildGet(f, 1) : NULL;
    if(den != NULL && (ast_Compare(den, x) || (isoptype(den, OP_POW) && ast_Compare(ast_ChildGet(den, 0), x) && !has_symbol(ast_ChildGet(den, 1), x->op.symbol)))) {
        own = ast_MakeBinary(OP_MULT, ast_Copy(ast_ChildGet(f, 0)), ast_MakeBinary(OP_POW, ast_Copy(ast_ChildGet(f, 1)), ast_MakeInt(-1)));
        simplify(own, SIMP_NORMALIZE | SIMP_COMMUTATIVE); /*not eval, that writes x^-2 back as a bottom*/
        f = own;
    } else if(den != NULL && isoptype(den, OP_POW) && (isoptype(ast_ChildGet(den, 0), OP_SIN) || isoptype(ast_ChildGet(den, 0), OP_COS)) && whole_number(ast_ChildGet(den, 1), &n) && n % 2 == 0) {
        /*x/cos(x)^2 is x sec(x)^2, the by parts rules know those. even only, x sec(x)^3 ran past a minute*/
        own = ast_MakeBinary(OP_MULT, ast_Copy(ast_ChildGet(f, 0)), ast_MakeBinary(OP_POW,
                ast_MakeUnary(isoptype(ast_ChildGet(den, 0), OP_COS) ? OP_SEC : OP_CSC, ast_Copy(ast_ChildGet(ast_ChildGet(den, 0), 0))), ast_Copy(ast_ChildGet(den, 1))));
        f = own;
    }
    name = by_parts_of(e, f, subs);
    ast_Cleanup(own);
    return name;
}

/*e becomes the integrals of the terms of g multiplied out. g taken*/
static void split_terms(pcas_ast_t *e, pcas_ast_t *g, pcas_ast_t *x) {
    if(g == NULL) /*oom upstream*/
        return;
    expand(g, EXP_ALL);
    simplify(g, SIMP_LIGHT);
    if(isoptype(g, OP_ADD)) { /*a term each, the like terms pass would factor 1/4+cos/2+cos^2/4 back into a square*/
        pcas_ast_t *sum = ast_MakeOperator(OP_ADD), *t;

        for(t = ast_ChildGet(g, 0); t != NULL && sum != NULL; t = t->next)
            ast_ChildAppend(sum, integral(ast_Copy(t), x));
        ast_Cleanup(g);
        g = sum;
        replace_node(e, g);
    } else {
        replace_node(e, integral(g, x));
    }
}

/*((1 + sign cos(2u))/2)^k, u copied*/
static pcas_ast_t *half_angle(pcas_ast_t *u, int sign, mp_small k) {
    pcas_ast_t *cos2u = ast_MakeUnary(OP_COS, ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(u)));

    return ast_MakeBinary(OP_POW, /*the sum as the base, expand only does the power of one*/
            ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(2)),
                ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt(sign), ast_MakeInt(2)), cos2u)),
            ast_MakeInt(k));
}

/*sin(u)^n and cos(u)^n, u linear, n 2 to 6*/
static const char *trig_power(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *b, *u, *a, *g, *trig;
    mp_small n;
    bool sine;

    if(!isoptype(f, OP_POW) || !whole_number(ast_ChildGet(f, 1), &n) || n < 2 || n > 6)
        return NULL;
    b = ast_ChildGet(f, 0);
    if(!isoptype(b, OP_SIN) && !isoptype(b, OP_COS))
        return NULL;
    u = ast_ChildGet(b, 0);
    if((a = linear(u, x)) == NULL)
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
    split_terms(e, g, x);
    if(n % 2 == 0)
        return sine ? "sin(x)^2 = (1 - cos(2x))/2" : "cos(x)^2 = (1 + cos(2x))/2";
    return sine ? "sin(x)^2 = 1 - cos(x)^2" : "cos(x)^2 = 1 - sin(x)^2";
}

/*f is e^E times something or something/e^E (the simplifier writes e^(-x) that way). the e power and the something, over set for the *dih*vision*/
static bool exp_split(pcas_ast_t *f, pcas_ast_t **ex, pcas_ast_t **tr, bool *over) {
    pcas_ast_t *c;

    *ex = *tr = NULL;
    *over = isoptype(f, OP_DIV);
    if(*over) {
        *tr = ast_ChildGet(f, 0);
        *ex = ast_ChildGet(f, 1);
        return is_e_power(*ex);
    }
    if(!isoptype(f, OP_MULT) || ast_ChildLength(f) != 2)
        return false;
    for(c = ast_ChildGet(f, 0); c != NULL; c = c->next) {
        if(is_e_power(c)) {
            *ex = c;
        } else if(isoptype(c, OP_DIV) && is_ast_int(ast_ChildGet(c, 0), 1) && is_e_power(ast_ChildGet(c, 1))) { /*cos(x) times 1/e^x*/
            *ex = ast_ChildGet(c, 1);
            *over = true;
        } else {
            *tr = c;
        }
    }
    return *ex != NULL && *tr != NULL;
}

/*e^E sin(T) in one go, E = ax+c and T = bx+d: e^E (a sin T - b cos T)/(a^2+b^2), and a cos T + b sin T on top for cos(T)*/
static const char *exp_trig(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *ex, *tr, *a, *b, *num, *den, *s, *co, *expo;
    bool sine, over;

    if(!exp_split(f, &ex, &tr, &over) || (!isoptype(tr, OP_SIN) && !isoptype(tr, OP_COS)))
        return NULL;
    expo = over ? ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(ast_ChildGet(ex, 1))) : ast_Copy(ast_ChildGet(ex, 1));
    a = linear(expo, x);
    b = linear(ast_ChildGet(tr, 0), x);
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
static const char *trig_reduce(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *b, *a, *first, *rest, *low;
    OperatorType op;
    mp_small n;
    bool plain;

    if(!isoptype(f, OP_POW) || !whole_number(ast_ChildGet(f, 1), &n) || n < 2 || n > 8 || ast_ChildGet(f, 0)->type != NODE_OPERATOR)
        return NULL;
    b = ast_ChildGet(f, 0);
    op = optype(b);
    plain = op == OP_TAN || op == OP_COT; /*the sec and csc ones carry a tan or cot*/
    if(!(plain || ((op == OP_SEC || op == OP_CSC) && n >= 3)) || (a = linear(ast_ChildGet(b, 0), x)) == NULL)
        return NULL;
    low = integral(power_of(b, n - 2), x);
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
static const char *trig_product(pcas_ast_t *e) {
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
       || m < 2 || n < 2 || m % 2 != 0 || n % 2 != 0 || m + n > 8 || (a = linear(u, x)) == NULL)
        return NULL;
    ast_Cleanup(a);
    g = ast_MakeBinary(OP_MULT, half_angle(u, -1, m / 2), half_angle(u, 1, n / 2));
    split_terms(e, g, x);
    return "sin^2 = (1 - cos(2x))/2, cos^2 = (1 + cos(2x))/2";
}

/*e^E sin(u)^n or cos(u)^n, n 2 to 7: odd as multiples of u, 4 sin(u)^3 = 3 sin(u) - sin(3u), even through half angles, each term an exp_trig one*/
static const char *exp_trig_pow(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *ex, *tp, *b, *u, *a, *sum, *q, *g;
    mp_small n;
    bool sine, over;
    long choose = 1;
    int k;

    if(!exp_split(f, &ex, &tp, &over) || !isoptype(tp, OP_POW) || !whole_number(ast_ChildGet(tp, 1), &n) || n < 2 || n > 7)
        return NULL;
    b = ast_ChildGet(tp, 0);
    if(!isoptype(b, OP_SIN) && !isoptype(b, OP_COS))
        return NULL;
    u = ast_ChildGet(b, 0);
    if((a = linear(u, x)) == NULL)
        return NULL;
    ast_Cleanup(a);
    sine = isoptype(b, OP_SIN);
    if(n % 2 == 0) { /*cos(2u)^j left over come back through here*/
        q = half_angle(u, sine ? -1 : 1, n / 2);
        g = over ? ast_MakeBinary(OP_DIV, q, ast_Copy(ex)) : ast_MakeBinary(OP_MULT, ast_Copy(ex), q);
        split_terms(e, g, x);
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
    g = over ? ast_MakeBinary(OP_DIV, q, ast_Copy(ex)) : ast_MakeBinary(OP_MULT, ast_Copy(ex), q);
    if(g == NULL) /*oom*/
        return NULL;
    split_terms(e, g, x);
    return sine ? "sin(x)^3 = (3 sin(x) - sin(3x))/4" : "cos(x)^3 = (3 cos(x) + cos(3x))/4";
}

/*sin(A) cos(B) and the other two pairs, both linear in x. sin(3x) cos(2x) is (sin(5x) + sin(x))/2*/
static const char *product_to_sum(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *p, *q, *A, *B, *k, *plus, *minus, *g, *c, *rest = NULL, *den = NULL;
    const char *name;

    if(isoptype(f, OP_DIV) && is_e_power(ast_ChildGet(f, 1))) { /*sin(x) cos(2x)/e^x*/
        den = ast_ChildGet(f, 1);
        f = ast_ChildGet(f, 0);
    }
    if(!isoptype(f, OP_MULT) || ast_ChildLength(f) < 2 || ast_ChildLength(f) > 3)
        return NULL;
    if(ast_ChildLength(f) == 3) { /*e^x sin(x) cos(2x), the e power rides along*/
        for(c = ast_ChildGet(f, 0); c != NULL; c = c->next)
            if(is_e_power(c))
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
    if(ast_Compare(A, B) || (k = linear(A, x)) == NULL)
        return NULL;
    ast_Cleanup(k);
    if((k = linear(B, x)) == NULL)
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
    split_terms(e, ast_MakeBinary(OP_DIV, g, ast_MakeInt(2)), x);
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
static const char *one_plus_trig(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *d, *t, *u, *a, *F, *first, *second;
    bool sine, minus = false;

    if(!isoptype(f, OP_DIV) || !is_ast_int(ast_ChildGet(f, 0), 1))
        return NULL;
    d = ast_ChildGet(f, 1);
    if((t = one_pm_term(d, &minus)) == NULL)
        return NULL;
    if(t == NULL || !(isoptype(t, OP_SIN) || isoptype(t, OP_COS)) || (a = linear(u = ast_ChildGet(t, 0), x)) == NULL)
        return NULL;
    sine = isoptype(t, OP_SIN);
    first = ast_MakeUnary(sine ? OP_TAN : OP_CSC, ast_Copy(u));
    second = ast_MakeUnary(sine ? OP_SEC : OP_COT, ast_Copy(u));
    if(!sine && minus)
        first = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), first);
    if(!sine || !minus)
        second = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), second);
    F = ast_MakeBinary(OP_ADD, first, second);
    replace_node(e, over(F, a));
    return sine ? (minus ? "int dx/(1 - sin(x)) = tan(x) + sec(x)" : "int dx/(1 + sin(x)) = tan(x) - sec(x)")
                : (minus ? "int dx/(1 - cos(x)) = -csc(x) - cot(x)" : "int dx/(1 + cos(x)) = csc(x) - cot(x)");
}

/*sqrt(1 + cos(u)) is sqrt(2)|cos(u/2)|, sqrt(1 - cos(u)) sqrt(2)|sin(u/2)|, u linear. the sign stays on the answer like the other abs ones*/
static const char *half_angle_root(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *d, *t, *a, *T;
    bool minus = false;

    if(isoptype(f, OP_POW) && is_value(ast_ChildGet(f, 1), 1, 2))
        d = ast_ChildGet(f, 0);
    else if(isoptype(f, OP_ROOT) && is_ast_int(ast_ChildGet(f, 0), 2))
        d = ast_ChildGet(f, 1);
    else
        return NULL;
    if((t = one_pm_term(d, &minus)) == NULL)
        return NULL;
    if(t == NULL || !isoptype(t, OP_COS) || (a = linear(ast_ChildGet(t, 0), x)) == NULL)
        return NULL;
    ast_Cleanup(a);
    T = ast_MakeUnary(minus ? OP_SIN : OP_COS, ast_MakeBinary(OP_DIV, ast_Copy(ast_ChildGet(t, 0)), ast_MakeInt(2)));
    replace_node(e, ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_ROOT, ast_MakeInt(2), ast_MakeInt(2)),
                                   ast_MakeBinary(OP_MULT, ast_MakeUnary(OP_SIGN, ast_Copy(T)), integral(T, x))));
    return minus ? "sqrt(1 - cos(x)) = sqrt(2)|sin(x/2)|" : "sqrt(1 + cos(x)) = sqrt(2)|cos(x/2)|";
}

/*polynomial left as a power or product of sums, (u^2-1)^2 from a substitution, multiplied out for the sum rule. so is (sin(x)+cos(x))^2, and e^x(sin(x)-cos(x)) from by parts*/
static const char *multiply_out(pcas_ast_t *e) {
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
    split_terms(e, ast_Copy(f), x);
    return "(a + b)(c + d) = ac + ad + bc + bd";
}

static bool is_tan_family(OperatorType op) {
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
    return f->type == NODE_OPERATOR && is_tan_family(optype(f));
}

/*tan(u) is sin(u)/cos(u) and so on, in e. without tan_too only the sec and csc*/
static void to_sin_cos(pcas_ast_t *e, bool tan_too) {
    pcas_ast_t *c, *u, *top, *bot;
    OperatorType op;

    if(e == NULL || e->type != NODE_OPERATOR)
        return;
    op = optype(e);
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        to_sin_cos(c, tan_too);
    if(!is_tan_family(op) || (!tan_too && op != OP_SEC && op != OP_CSC))
        return;
    u = ast_ChildGet(e, 0);
    top = op == OP_TAN || op == OP_COT ? ast_MakeUnary(op == OP_TAN ? OP_SIN : OP_COS, ast_Copy(u)) : ast_MakeInt(1);
    bot = ast_MakeUnary(op == OP_TAN || op == OP_SEC ? OP_COS : OP_SIN, ast_Copy(u));
    replace_node(e, ast_MakeBinary(OP_DIV, top, bot));
}

/*tan(x)^3 sec(x)^2 and the like, all sin and cos for the rules that take those*/
static const char *sin_cos_form(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *g;

    if(!reciprocal_powers(f) || (!isoptype(f, OP_MULT) && !isoptype(f, OP_POW)))
        return NULL;
    g = ast_Copy(f);
    to_sin_cos(g, true);
    simplify(g, SIMP_LIGHT | SIMP_LIKE_TERMS);
    replace_node(e, integral(g, x));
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

#define MULTI_MAX 4 /*biggest k of sin(k x) opened up, 6x cubed took over a minute*/

/*the whole k when u is k x, 0 for anything else*/
static int multiple_of(pcas_ast_t *u, pcas_ast_t *x) {
    pcas_ast_t *a = linear(u, x), *rest;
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
    if(op == OP_SIN || op == OP_COS || is_tan_family(op)) {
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
    if((op != OP_SIN && op != OP_COS && !is_tan_family(op)) || (k = multiple_of(ast_ChildGet(e, 0), x)) == 0 || (abs(k) == 1 && (op == OP_SIN || op == OP_COS)))
        return;
    open_one(e, x, k);
}

/*ln|sqrt(y)| is ln|y|/2, what u = sqrt(x) leaves in an answer*/
static void halve_logs(pcas_ast_t *e) {
    pcas_ast_t *c, *a, *y = NULL;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        halve_logs(c);
    if(!isoptype(e, OP_LOG) || ast_ChildLength(e) != 2 || !isoptype(ast_ChildGet(e, 1), OP_ABS) || ast_ChildLength(ast_ChildGet(e, 1)) != 1)
        return;
    a = ast_ChildGet(ast_ChildGet(e, 1), 0);
    if(isoptype(a, OP_ROOT) && is_ast_int(ast_ChildGet(a, 0), 2))
        y = ast_ChildGet(a, 1);
    else if(isoptype(a, OP_POW) && is_value(ast_ChildGet(a, 1), 1, 2))
        y = ast_ChildGet(a, 0);
    if(y != NULL)
        replace_node(e, ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(2)),
                                       ast_MakeBinary(OP_LOG, ast_Copy(ast_ChildGet(e, 0)), ast_MakeUnary(OP_ABS, ast_Copy(y)))));
}

/*sin(4 asin(x)) and the like in an answer, 2 to MULTI_MAX times an inverse trig function, in sin(asin(x)) and cos(asin(x)) that simplify knows*/
static void open_inverse_multiples(pcas_ast_t *e) {
    pcas_ast_t *c, *w, *inv;
    double k;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        open_inverse_multiples(c);
    w = ast_ChildGet(e, 0);
    if((!isoptype(e, OP_SIN) && !isoptype(e, OP_COS)) || w == NULL || !isoptype(w, OP_MULT) || ast_ChildLength(w) != 2)
        return;
    inv = ast_ChildGet(w, 1);
    if(!is_inverse_trig(inv) || !approx_double(ast_ChildGet(w, 0), &k) || k != floor(k) || k < 2 || k > MULTI_MAX)
        return;
    inv = ast_Copy(inv);
    open_one(e, inv, (int)k);
    simplify(e, SIMP_ALL & ~SIMP_ID_TRIG); /*that one puts 2c^2 - 1 back as cos(2u)*/
    ast_Cleanup(inv);
}

/*sin(6x)^3 cos(x), cos(x) tan(3x): angles that are different whole multiples of x, all of them written in sin(x) and cos(x)*/
static const char *multiple_angle(pcas_ast_t *e) {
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
    replace_node(e, integral(g, x));
    return "sin(kx) and cos(kx) in sin(x) and cos(x)";
}

/*sec(x)^2 cos(x) is 1/cos(x), by parts on it never ended*/
static const char *reciprocal_pair(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *g;

    if(!(has_operator(f, OP_SEC) && has_operator(f, OP_COS)) && !(has_operator(f, OP_CSC) && has_operator(f, OP_SIN)))
        return NULL;
    g = ast_Copy(f);
    to_sin_cos(g, false);
    simplify(g, SIMP_LIGHT | SIMP_LIKE_TERMS);
    if(ast_Compare(g, f)) {
        ast_Cleanup(g);
        return NULL;
    }
    replace_node(e, integral(g, ast_ChildGet(e, 1)));
    return "sec(x) = 1/cos(x)";
}

/*sin(2x)/(1+cos(x)): the double angle opened up so u = cos(x) fits*/
static const char *double_angle(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *g;

    if(!double_next_to_single(f, f))
        return NULL;
    g = ast_Copy(f);
    trig_basic(g);
    simplify(g, SIMP_LIGHT | SIMP_LIKE_TERMS);
    replace_node(e, integral(g, x));
    return "sin(2x) = 2 sin(x) cos(x)";
}

/*sin(u) cos(u) next to other factors is sin(2u)/2, e^x sin(x) cos(x)*/
static const char *sin_cos_pair(pcas_ast_t *e) {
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
    replace_node(e, integral(g, x));
    return "sin(x) cos(x) = sin(2x)/2";
}

/*top divided by Q: integral of q (or q/Q) plus integral of the remainder over rem_bottom. e is the integral node*/
static const char *divide_split(pcas_ast_t *e, pcas_ast_t *Q, pcas_ast_t *rem_bottom, bool q_over_Q) {
    pcas_ast_t *top = ast_ChildGet(ast_ChildGet(e, 0), 0), *x = ast_ChildGet(e, 1), *q, *r, *sum;
    bool exact;

    if((q = poly_quotient(top, Q, x->op.symbol, &exact)) == NULL)
        return NULL;
    if(q_over_Q)
        q = ast_MakeBinary(OP_DIV, q, ast_Copy(Q));
    if(exact) {
        replace_node(e, integral(q, x));
        return "a/b = q";
    }
    r = poly_remainder(top, Q, x->op.symbol);
    if(r == NULL || (sum = ast_MakeOperator(OP_ADD)) == NULL) {
        ast_Cleanup(q);
        ast_Cleanup(r);
        return NULL;
    }
    ast_ChildAppend(sum, integral(q, x));
    ast_ChildAppend(sum, integral(ast_MakeBinary(OP_DIV, r, ast_Copy(rem_bottom)), x));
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
static bool over_one(pcas_ast_t *e, pcas_ast_t **N, pcas_ast_t **D) {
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
                ok = over_one(c, &ns[m], &ds[m]) && ++m > 0;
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

        if(!over_one(ast_ChildGet(e, 0), &n, &d))
            return false;
        if(!over_one(ast_ChildGet(e, 1), &n2, &d2)) {
            ast_Cleanup(n);
            ast_Cleanup(d);
            return false;
        }
        *N = ast_MakeBinary(OP_MULT, n, d2);
        *D = ast_MakeBinary(OP_MULT, d, n2);
        return true;
    }
    if(isoptype(e, OP_POW) && whole_number(ast_ChildGet(e, 1), &p) && p > 0 && over_one(ast_ChildGet(e, 0), &n, &d)) {
        *N = ast_MakeBinary(OP_POW, n, ast_MakeInt(p));
        *D = ast_MakeBinary(OP_POW, d, ast_MakeInt(p));
        return true;
    }
    if(isoptype(e, OP_MULT)) {
        *N = ast_MakeOperator(OP_MULT);
        *D = ast_MakeOperator(OP_MULT);
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next) {
            if(!over_one(c, &n, &d)) {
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
static const char *fraction_bottom(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *N, *D;

    if(!isoptype(f, OP_DIV) || !has_fraction(ast_ChildGet(f, 1)) || !over_one(ast_ChildGet(f, 1), &N, &D))
        return NULL;
    replace_node(e, integral(ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_Copy(ast_ChildGet(f, 0)), D), N), x)); /*top D over N*/
    return "one fraction on the bottom, 1/X + 1 = (X + 1)/X";
}

/*P/Q with P as big as Q or bigger, long *dih*vision: the quotient plus the remainder over Q*/
static const char *long_division(pcas_ast_t *e) {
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
        ok = roots[i]->type == NODE_NUMBER;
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
static const char *squared_split(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *bottom;
    int dp;

    if(!isoptype(f, OP_DIV))
        return NULL;
    bottom = ast_ChildGet(f, 1);
    dp = poly_degree(ast_ChildGet(f, 0), x->op.symbol, NULL);
    if(!isoptype(bottom, OP_POW) || !is_value(ast_ChildGet(bottom, 1), 2, 1) || poly_degree(ast_ChildGet(bottom, 0), x->op.symbol, NULL) != 2 || dp < 2 || dp > 3)
        return NULL;
    return divide_split(e, ast_ChildGet(bottom, 0), bottom, true);
}

/*b^p as a factor, 1 for p = 0*/
static pcas_ast_t *factor_power(pcas_ast_t *b, int p) {
    if(p == 0)
        return ast_MakeInt(1);
    return p == 1 ? ast_Copy(b) : ast_MakeBinary(OP_POW, ast_Copy(b), ast_MakeInt(p));
}

/*g after factor(): the number part into *scale (new, from what it is going in) and each factor with var in it as base[i]^mult[i], base pointing into g. false for a power that isn't a whole number from 2 up, or more than max factors or a power over max*/
static bool split_factors(pcas_ast_t *g, Symbol var, pcas_ast_t *base[], int mult[], int max, int *nf, pcas_ast_t **scale) {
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
static pcas_ast_t *partial_general(pcas_ast_t *top, pcas_ast_t *bottom, Symbol var) {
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
    if(!split_factors(g, var, base, mult, SYSTEM_MAX, &nf, &scale))
        goto done;
    for(i = 0; i < nf; i++) {
        dg[i] = poly_degree(base[i], var, &lead);
        if(dg[i] < 1 || dg[i] > 2 || lead == NULL || lead->type != NODE_NUMBER) /*3x+1 is fine, a letter in the lead isn't*/
            goto done;
        ast_Cleanup(lead);
        lead = NULL;
        deg += mult[i] * dg[i];
    }
    if(deg != dq || (nf == 1 && (mult[0] == 1 || dg[0] == 2))) /*one factor on its own is quadratic_bottom's, a quadratic to a power splits into itself*/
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
            term = ast_MakeBinary(OP_MULT, term, factor_power(base[j], j == it_b[i] ? mult[j] - it_j[i] : mult[j]));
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
        pcas_ast_t *num, *den = ast_Copy(scale), *pw = factor_power(base[it_b[i]], it_j[i]);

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

static const char *partial_fractions(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *sum, *each, *t;

    if(!isoptype(f, OP_DIV))
        return NULL;
    if((sum = partial_sum(ast_ChildGet(f, 0), ast_ChildGet(f, 1), x->op.symbol)) != NULL) {
        replace_node(e, integral(sum, x));
        return "P/Q = A/(x - a) + B/(x - b)";
    }
    if((sum = partial_general(ast_ChildGet(f, 0), ast_ChildGet(f, 1), x->op.symbol)) == NULL)
        return NULL;
    /*one integral a term, the like terms pass would put the fractions back over one bottom*/
    if((each = ast_MakeOperator(OP_ADD)) != NULL)
        for(t = ast_ChildGet(sum, 0); t != NULL; t = t->next)
            ast_ChildAppend(each, integral(ast_Copy(t), x));
    ast_Cleanup(sum);
    if(each == NULL)
        return NULL;
    replace_node(e, each);
    return "P/Q = A/(x - a)^j + (Bx + C)/(x^2 + b)^j";
}

/*numbers and var only, sums products powers and fractoins of them*/
static bool numbers_and(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *c;

    if(e->type == NODE_NUMBER)
        return true;
    if(e->type == NODE_SYMBOL)
        return e->op.symbol == var;
    if(!isoptype(e, OP_ADD) && !isoptype(e, OP_MULT) && !isoptype(e, OP_POW) && !isoptype(e, OP_DIV))
        return false;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(!numbers_and(c, var))
            return false;
    return true;
}

/*a polynomial multiplied out, e taken*/
static pcas_ast_t *poly_tidy(pcas_ast_t *e) {
    expand(e, EXP_ALL);
    simplify(e, SIMP_LIGHT | SIMP_LIKE_TERMS);
    return e;
}

static pcas_ast_t *poly_mult(pcas_ast_t *a, pcas_ast_t *b) {
    return poly_tidy(ast_MakeBinary(OP_MULT, ast_Copy(a), ast_Copy(b)));
}

static pcas_ast_t *poly_minus(pcas_ast_t *a, pcas_ast_t *b) {
    return poly_tidy(ast_MakeBinary(OP_ADD, ast_Copy(a), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(b))));
}

static pcas_ast_t *poly_mod(pcas_ast_t *a, pcas_ast_t *b, Symbol var) {
    pcas_ast_t *r = poly_remainder(a, b, var);

    return r != NULL ? poly_tidy(r) : NULL;
}

/*a/b when it divides evenly, NULL when it doesn't*/
static pcas_ast_t *poly_exact(pcas_ast_t *a, pcas_ast_t *b, Symbol var) {
    bool exact;
    pcas_ast_t *q = poly_quotient(a, b, var, &exact);

    if(q == NULL || exact)
        return q != NULL ? poly_tidy(q) : NULL;
    ast_Cleanup(q);
    return NULL;
}

/*s with s a = 1 mod b by Euclid on the remainders, the t of t0 - q t1 riding along. new, NULL when a and b share a factor*/
static pcas_ast_t *inverse_mod(pcas_ast_t *a, pcas_ast_t *b, Symbol var) {
    pcas_ast_t *r0 = poly_tidy(ast_Copy(b)), *r1 = poly_mod(a, b, var), *t0 = ast_MakeInt(0), *t1 = ast_MakeInt(1), *q, *r2, *t2, *qt, *s = NULL;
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
        s = poly_tidy(ast_MakeBinary(OP_MULT, ast_Copy(t1), ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(r1))));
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
        poly_tidy(dV);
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
            den = ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_MULT, ast_Copy(scale), ast_MakeInt(m - 1)), factor_power(V, m - 1));
            simplify(den, SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL);
            ast_ChildAppend(sum, ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(B1)), den));
            top = poly_tidy(ast_MakeBinary(OP_ADD, ast_Copy(C1), ast_MakeBinary(OP_MULT, dB1, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(m - 1)))));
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
        ast_ChildAppend(sum, integral(ast_MakeBinary(OP_DIV, cur, den), x));
        cur = NULL;
    }
    ast_Cleanup(cur);
    ast_Cleanup(dV);
    ast_Cleanup(s);
    return ok;
}

#define FACTORS_MAX 6 /*different factors in a bottom taken by reduction*/

/*gcd of two polynomials in var by Euclid, new, any scale*/
static pcas_ast_t *poly_gcd(pcas_ast_t *a, pcas_ast_t *b, Symbol var) {
    pcas_ast_t *r0 = poly_tidy(ast_Copy(a)), *r1 = poly_tidy(ast_Copy(b)), *r2;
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
    return poly_tidy(ast_MakeBinary(OP_DIV, ast_Copy(p), lead));
}

/*Yun's square-free split of g: the product of base[i]^mult[i] times the lead of g. the bases are new, monic and have no repeated factor in them, though they needn't be irreducable. false when there's more than max of them*/
static bool squarefree_split(pcas_ast_t *g, pcas_ast_t *x, pcas_ast_t *base[], int mult[], int max, int *nf, pcas_ast_t **scale) {
    Symbol var = x->op.symbol;
    pcas_ast_t *P = poly_tidy(ast_Copy(g)), *lead = NULL, *dP, *a, *b, *c, *d, *ai, *db, *t;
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
    dP = poly_tidy(slope_of(P, x));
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

/*P/Q for any Q that factors, P of a lower degree: each factor b^m split off by B U + C b^m = P (extended gcd), then b^m taken down to b a power at a time. no cap on the degree, partial_general's system of unknowns was*/
static const char *reduction(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *g, *scale = ast_MakeInt(1), *sum = ast_MakeOperator(OP_ADD), *A = NULL, *W, *U, *s, *B, *C, *base[FACTORS_MAX];
    Symbol var = x->op.symbol;
    int mult[FACTORS_MAX], nf = 0, i, j, dq, dp;
    bool ok, own = false; /*own: the bases are new trees from squarefree_split, not parts of g*/

    if(!isoptype(f, OP_DIV) || x->type != NODE_SYMBOL || !numbers_and(f, var)) {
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
    ok = split_factors(g, var, base, mult, FACTORS_MAX, &nf, &scale) && nf > 0 && (A = poly_tidy(ast_Copy(ast_ChildGet(f, 0)))) != NULL;
    for(i = 0; ok && i < nf && !own; i++) { /*factor() leaves a squared quartic multiplied out as one factor, or a whole cube*/
        if(mult[i] == 1 && poly_degree(base[i], var, NULL) >= 3) {
            s = poly_tidy(slope_of(base[i], x));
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
        W = factor_power(base[i], mult[i]);
        B = C = NULL;
        if(i == nf - 1) {
            B = ast_Copy(A);
        } else {
            U = ast_MakeOperator(OP_MULT);
            for(j = i + 1; j < nf; j++)
                ast_ChildAppend(U, factor_power(base[j], mult[j]));
            poly_tidy(U);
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

/*1/(x^4 + 1) and x^2/(x^4 + 1) through (x^2 + sqrt(2)x + 1)(x^2 - sqrt(2)x + 1), P and M below. the atan part is shared, the ln flips sign*/
static const char *quartic_one(pcas_ast_t *e) {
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

#define CYCLO_MAX 16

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
        ast_ChildAppend(sum, integral(ast_MakeBinary(OP_DIV, ast_Copy(term), ast_Copy(ast_ChildGet(f, 1))), x));
    if(sum == NULL)
        return NULL;
    replace_node(e, sum);
    return "int (u + v)/w dx = int u/w dx + int v/w dx";
}

/*p(x)/(x^n + k), 1/(x^3 - 2), k with an irrational nth root: u = x/c with c^n = |k| leaves u^n +- 1. n 3 to 8*/
static const char *scale_binomial(pcas_ast_t *e, subs_t *subs) {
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
    if((u = fresh(subs)) == NULL) {
        ast_Cleanup(c);
        return NULL;
    }
    q = ast_Copy(ast_ChildGet(f, 0)); /*the bottom by hand, a (c u)^n + k is k (1 +- u^n) and simplify doesn't get there*/
    substitute(q, x, ast_MakeBinary(OP_MULT, ast_Copy(c), ast_Copy(u)));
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
    replace_node(e, integral(q, u));
    return "u = x/c, c^n = |k|";
}

/*p(x)/(x^4 - x^3 + x^2 - x + 1) is p(x)(x + 1)/(x^5 + 1), and with + x^3 + x the same over x - 1 and x^5 - 1*/
static const char *quartic_over_five(pcas_ast_t *e, subs_t *subs) {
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
            pcas_ast_t *top = ast_Copy(ast_ChildGet(f, 0)), *neg = ast_Copy(bot), *u = fresh(subs), *minus_u;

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
            replace_node(e, integral(ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeBinary(OP_DIV, top, neg)), u));
            return "u = -x";
        }
        if(same) {
            pcas_ast_t *top = ast_MakeBinary(OP_MULT, ast_Copy(ast_ChildGet(f, 0)), ast_MakeBinary(OP_ADD, ast_Copy(x), ast_MakeInt(1)));

            expand(top, EXP_ALL);
            simplify(top, SIMP_LIGHT);
            replace_node(e, integral(ast_MakeBinary(OP_DIV, top, ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(x), ast_MakeInt(5)), ast_MakeInt(1))), x));
            return "(x + 1)(x^4 - x^3 + x^2 - x + 1) = x^5 + 1";
        }
    }
    return NULL;
}

/*x^m/(x^5 - 1) is u = -x, (-1)^m u^m/(u^5 + 1) for cyclotomic*/
static const char *cyclotomic_minus(pcas_ast_t *e, subs_t *subs) {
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
    if(m < 0 || m >= 5 || m == 2 || (u = fresh(subs)) == NULL)
        return NULL;
    q = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(m % 2 == 0 ? 1 : -1), ast_MakeBinary(OP_POW, ast_Copy(u), ast_MakeInt(m))),
                       ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, ast_Copy(u), ast_MakeInt(5)), ast_MakeInt(1)));
    subs->u[subs->n] = u;
    subs->g[subs->n++] = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(x));
    replace_node(e, integral(q, u));
    return "u = -x";
}

/*x^m/(x^n + 1), m < n, n from 5 to CYCLO_MAX, only where cos_part is exact (n = 5 and 8 by hand). roots e^(i t) with t = (2k-1)pi/n pair up into x^2 - 2cos(t)x + 1, each over -(2/n)(cos((m+1)t)x - cos(mt)). odd n has -1 left over. the pieces go back through quadratic_bottom*/
static const char *cyclotomic(pcas_ast_t *e) {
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
                               integral(ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeBinary(OP_ADD, ast_Copy(x), ast_MakeInt(1))), x));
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
        ast_ChildAppend(sum, integral(ast_MakeBinary(OP_DIV, piece, Q), x));
    }
    replace_node(e, sum);
    return "x^n + 1 = product of (x^2 - 2cos((2k-1)pi/n)x + 1)";
}

/*a coefficient poly_coefs left (NULL is 0), as its own copy*/
static pcas_ast_t *coef_copy(pcas_ast_t *c) {
    return c != NULL ? ast_Copy(c) : ast_MakeInt(0);
}

/*(p x + q)/(a x^2 + b x + c) with roots that aren't rational (partial fractions took those): p/(2a) ln|Q| + (q - p b/(2a)) times 1/Q. 1/Q is an atan when b^2-4ac is under 0, a ln of the roots over 0 and -2/(2ax+b) at 0*/
static const char *quadratic_bottom(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *Q = ast_ChildGet(f, 1), *cq[3], *ct[3] = {NULL};
    pcas_ast_t *A, *B, *C, *p, *q, *twoA, *lin, *D, *r = NULL, *inv = NULL, *res;
    double dv;
    int i, dv_top;

    if(!isoptype(f, OP_DIV) || poly_degree(Q, x->op.symbol, NULL) != 2
       || (dv_top = poly_degree(ast_ChildGet(f, 0), x->op.symbol, NULL)) < 0 || dv_top > 1)
        return NULL;
    poly_coefs(Q, x->op.symbol, cq);
    poly_coefs(ast_ChildGet(f, 0), x->op.symbol, ct);
    A = coef_copy(cq[2]);
    B = coef_copy(cq[1]);
    C = coef_copy(cq[0]);
    p = coef_copy(ct[1]);
    q = coef_copy(ct[0]);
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
                                 ln_abs(ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ADD, ast_Copy(lin), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(r))),
                                                       ast_MakeBinary(OP_ADD, ast_Copy(lin), ast_Copy(r)))));
        } else {
            inv = ast_MakeBinary(OP_DIV, ast_MakeInt(-2), ast_Copy(lin));
        }
        res = ast_MakeBinary(OP_ADD,
                ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_Copy(p), ast_Copy(twoA)), ln_abs(ast_Copy(Q))),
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

/*the coefficients of p in x up to degree max, new trees (a zero is a 0 node). false when something doesn't divide out*/
static bool poly_split(pcas_ast_t *p, pcas_ast_t *x, pcas_ast_t *c[], int max) {
    pcas_ast_t *cur = poly_tidy(ast_Copy(p)), *t;
    int k;

    for(k = 0; k <= max; k++)
        c[k] = NULL;
    for(k = 0; k <= max; k++) {
        c[k] = poly_mod(cur, x, x->op.symbol);
        if(c[k] == NULL)
            break;
        t = poly_minus(cur, c[k]);
        ast_Cleanup(cur);
        cur = is_ast_int(t, 0) ? t : poly_exact(t, x, x->op.symbol);
        if(cur != t)
            ast_Cleanup(t);
        if(cur == NULL)
            break;
    }
    ast_Cleanup(cur);
    if(k <= max) {
        for(k = 0; k <= max; k++)
            ast_Cleanup(c[k]);
        return false;
    }
    return true;
}

#define SUM(a, b) ast_MakeBinary(OP_ADD, a, b)
#define PROD(a, b) ast_MakeBinary(OP_MULT, a, b)
#define QUOT(a, b) ast_MakeBinary(OP_DIV, a, b)
#define NEG(a) ast_MakeBinary(OP_MULT, ast_MakeInt(-1), a)
#define COPY(a) ast_Copy(a)

/*(c3 x^3 + c2 x^2 + c1 x + c0)/(x^4 + a x^2 + b) with q = sqrt(b) (any b > 0) and p^2 = 2q - a over 0, as (alpha x + beta)/(x^2 + px + q) + (gamma x + delta)/(x^2 - px + q). 1/(x^4+1) is a case of it, 1/(x^4 - x^2 + 1) with p = sqrt(3) another. the pieces go on to quadratic_bottom*/
static const char *biquadratic(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *cb[5], *ct[4], *a, *b, *q, *p2, *p, *c[4], *w, *v, *Q1, *Q2, *sum;
    pcas_ast_t *piece[4];
    double bv, pv;
    int i;

    if(!isoptype(f, OP_DIV) || x->type != NODE_SYMBOL || poly_degree(ast_ChildGet(f, 1), x->op.symbol, NULL) != 4)
        return NULL;
    i = poly_degree(ast_ChildGet(f, 0), x->op.symbol, NULL);
    if(i < 0 || i > 3 || !numbers_and(ast_ChildGet(f, 1), x->op.symbol) || !numbers_and(ast_ChildGet(f, 0), x->op.symbol))
        return NULL;
    if(!poly_split(ast_ChildGet(f, 1), x, cb, 4))
        return NULL;
    if(!poly_split(ast_ChildGet(f, 0), x, ct, 3)) {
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
                integral(QUOT(SUM(PROD(COPY(piece[0]), COPY(x)), COPY(piece[2])), Q1), x),
                integral(QUOT(SUM(PROD(COPY(piece[1]), COPY(x)), COPY(piece[3])), Q2), x));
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
static const char *exp_pole(pcas_ast_t *e) {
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
    if(!isoptype(L, OP_ADD) || (a1 = linear(L, x)) == NULL)
        return NULL;
    if(is_e_power(top))
        ex = top;
    else if(isoptype(top, OP_MULT))
        for(c = ast_ChildGet(top, 0); c != NULL && ex == NULL; c = c->next)
            if(is_e_power(c))
                ex = c;
    a = ex != NULL ? linear(ast_ChildGet(ex, 1), x) : NULL;
    if(a == NULL || !numbers_and(a, x->op.symbol)) { /*the exponent is a x, a a number*/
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
    poly_tidy(shifted);
    sum = ast_MakeOperator(OP_ADD);
    poly = ast_MakeOperator(OP_ADD);
    for(k = 0; k < 12; k++)
        cf[k] = C[k] = NULL;
    if(is_ast_int(chk, 0) && deg >= 0 && deg <= 9 && numbers_and(N, x->op.symbol) && poly_split(shifted, x, cf, deg)) {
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
                ast_ChildAppend(sum, integral(ast_MakeBinary(OP_MULT, ast_Copy(poly), ast_Copy(ex)), x));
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
static pcas_ast_t *quad_root(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **cq) {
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
        if((p = quad_root(c, x, cq)) != NULL)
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
    if(!isoptype(bottom, OP_POW) || !is_value(ast_ChildGet(bottom, 1), 2, 1))
        return false;
    Q = ast_ChildGet(bottom, 0);
    dv_top = poly_degree(ast_ChildGet(f, 0), x->op.symbol, NULL);
    if(poly_degree(Q, x->op.symbol, NULL) != 2 || dv_top < 0 || dv_top > 1)
        return false;
    poly_coefs(Q, x->op.symbol, cq);
    return true;
}

/*root of a x^2 + b x + c, or the quadratic squared under a line, with b not 0 goes to u = x + b/2a, only the square term left*/
static const char *shift_square(pcas_ast_t *e, subs_t *subs) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *cq[3] = {NULL}, *u, *h, *g, *q, *back;
    const char *name = NULL;
    double a, b;
    int i;
    bool squared = false;

    if(subs->n >= SUBS_MAX)
        return NULL;
    if(quad_root(f, x, cq) == NULL) {
        if(!squared_bottom(f, x, cq))
            return NULL;
        squared = true;
    }
    if(approx_double(cq[2], &a) && approx_double(cq[1], &b) && a != 0 && b != 0 && (u = fresh(subs)) != NULL) {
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
            replace_node(e, integral(q, u));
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

/*1 when f(-x) is f(x), -1 when it's -f(x), 0 for neither*/
static int parity(pcas_ast_t *f, pcas_ast_t *x) {
    pcas_ast_t *m = ast_Copy(f), *neg = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(x)), *d;
    int r = 0, pass;

    substitute(m, x, neg);
    for(pass = 0; pass < 2 && r == 0 && !pcas_cancelled; pass++) {
        d = ast_MakeBinary(OP_ADD, ast_Copy(m), ast_MakeBinary(OP_MULT, ast_MakeInt(pass == 0 ? -1 : 1), ast_Copy(f)));
        simplify(d, SIMP_ALL);
        if(is_ast_int(d, 0))
            r = pass == 0 ? 1 : -1;
        ast_Cleanup(d);
    }
    ast_Cleanup(m);
    ast_Cleanup(neg);
    return r;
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
static bool has_inverse_trig(pcas_ast_t *e) {
    pcas_ast_t *c;

    if(e->type != NODE_OPERATOR)
        return false;
    if(isoptype(e, OP_SIN_INV) || isoptype(e, OP_COS_INV))
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(has_inverse_trig(c))
            return true;
    return false;
}

/*acos(s) is pi/2 - u where s stands for sin(u) (the substituted x)*/
static void acos_of_sin(pcas_ast_t *e, pcas_ast_t *s, pcas_ast_t *u) {
    pcas_ast_t *c;

    if(e == NULL || e->type != NODE_OPERATOR) /*oom*/
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        acos_of_sin(c, s, u);
    if(isoptype(e, OP_COS_INV) && ast_Compare(ast_ChildGet(e, 0), s)) {
        pcas_ast_t *half_pi = ast_MakeBinary(OP_DIV, ast_MakeSymbol(SYM_PI), ast_MakeInt(2));

        replace_node(e, ast_MakeBinary(OP_ADD, half_pi, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(u))));
    }
}

/*sqrt(c - k x^2) is x = a sin(u), sqrt(c + k x^2) x = a tan(u), sqrt(k x^2 - c) x = a sec(u), a = sqrt(c/k). the power of that root is c^n times a power of cos or tan, u in the range where those are over 0*/
static const char *trig_sub(pcas_ast_t *e, subs_t *subs) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *cq[3] = {NULL}, *P, *u, *a = NULL, *c = NULL, *k = NULL;
    pcas_ast_t *R, *Rb, *T, *xr, *dx, *q, *g, *two_n;
    const char *name = NULL;
    double av, cv;
    int kind, i, par = 1;

    if(subs->n >= SUBS_MAX || (has_inverse_trig(f) && !trig_first) || (P = quad_root(f, x, cq)) == NULL) /*acos(sin(u)) doesn't simplify, by parts goes first and this is the second try*/
        return NULL;
    if(cq[1] != NULL && approx_double(cq[2], &av) && approx_double(cq[0], &cv) && is_ast_int(cq[1], 0) && (u = fresh(subs)) != NULL) {
        kind = av < 0 && cv > 0 ? 1 : av > 0 && cv > 0 ? 2 : av > 0 && cv < 0 ? 3 : 0;
        if(kind == 3)
            par = parity(f, x); /*x = a sec(u) is the x over a side, the other one needs |x| in the answer and a sign for an even f*/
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
            if(kind == 1)
                acos_of_sin(q, xr, u);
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
                    replace_node(e, ast_MakeBinary(OP_MULT, ast_MakeUnary(OP_SIGN, ast_Copy(x)), integral(q, u)));
                else
                    replace_node(e, integral(q, u));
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
static pcas_ast_t *first_sin_cos(pcas_ast_t *e, pcas_ast_t *x, bool all) {
    pcas_ast_t *c, *r;

    if(e->type != NODE_OPERATOR)
        return NULL;
    if((isoptype(e, OP_SIN) || isoptype(e, OP_COS) || (all && is_tan_family(optype(e)))) && has_symbol(e, x->op.symbol))
        return e;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if((r = first_sin_cos(c, x, all)) != NULL)
            return r;
    return NULL;
}

/*cos^2/sin^2, the even power of one goes to 1 minus the other squared and what's left is powers of the other (cot^2 is csc^2 - 1)*/
static const char *pyth_rule(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *t = first_sin_cos(f, x, false), *s, *c, *q;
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
        pythagoras(q, num, den);
        expand(q, EXP_ALL);
        simplify(q, SIMP_ALL);
        if(!pcas_cancelled) {
            replace_node(e, integral(q, x));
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
static const char *reciprocal_trig(pcas_ast_t *e) {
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
    replace_node(e, integral(ast_MakeBinary(OP_POW, ast_MakeUnary(cosine ? OP_SEC : OP_CSC, ast_Copy(ast_ChildGet(t, 0))), ast_Copy(ast_ChildGet(b, 1))), x));
    return cosine ? "1/cos(x) = sec(x)" : "1/sin(x) = csc(x)";
}

/*(p x + q)/(A x^2 + C)^2 with A and C not 0: -p/(2(x^2+k)) and q (x/(2k(x^2+k)) + atan(x/a)/(2k a)) all over A^2, k = C/A and a = sqrt(k)*/
static const char *quadratic_squared(pcas_ast_t *e) {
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
        px = ast_MakeBinary(OP_MULT, coef_copy(cn[1]), ast_MakeBinary(OP_DIV, ast_MakeInt(-1), ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(Qk))));
        qq = ast_MakeBinary(OP_MULT, coef_copy(cn[0]), ast_MakeBinary(OP_ADD,
                ast_MakeBinary(OP_DIV, ast_Copy(x), ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_MakeBinary(OP_MULT, ast_Copy(k), ast_Copy(Qk)))),
                neg ? ast_MakeBinary(OP_DIV, integral(ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(Qk)), x), ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(k)))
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

/*|u| times a polynomial, u = ax+b: |u| = sign(u) u, so the answer is |u|/u (G(x) - G(r)) with G the integral of u times the polynomial and r = -b/a where u is 0, no jump there. x^2 |x| is x^3 |x|/4 on both sides of 0*/
static const char *abs_times_poly(pcas_ast_t *e) {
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
    if(ab == NULL || (a = linear(u = ast_ChildGet(ab, 0), x)) == NULL)
        return NULL;
    rest = ast_MakeOperator(OP_MULT);
    for(c = ast_ChildGet(f, 0); c != NULL && rest != NULL; c = c->next)
        if(c != ab)
            ast_ChildAppend(rest, ast_Copy(c));
    h = ast_MakeBinary(OP_MULT, ast_Copy(u), rest);
    expand(h, EXP_ALL);
    simplify(h, SIMP_LIGHT | SIMP_LIKE_TERMS);
    I = integral(h, x);
    G = I != NULL ? integral_of(I, NULL) : NULL; /*no abs left in it, so it can't come back here*/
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

/*e^(sign g), g copied*/
static pcas_ast_t *e_to(pcas_ast_t *g, int sign) {
    return ast_MakeBinary(OP_POW, ast_MakeSymbol(SYM_EULER), sign < 0 ? ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(g)) : ast_Copy(g));
}

/*sinh, cosh and tanh of g as e^g and e^-g, in place*/
void hyper_to_exp(pcas_ast_t *e) {
    pcas_ast_t *c, *g, *top;
    OperatorType op;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        hyper_to_exp(c);
    op = optype(e);
    if(op != OP_SINH && op != OP_COSH && op != OP_TANH)
        return;
    g = ast_ChildGet(e, 0);
    if(op == OP_TANH) { /*e^(2g) so tanh(2x) doesn't come out over e^(2x) + e^(6x) with a common factor*/
        top = ast_MakeBinary(OP_POW, ast_MakeSymbol(SYM_EULER), ast_MakeBinary(OP_MULT, ast_MakeInt(2), ast_Copy(g)));
        replace_node(e, ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_ADD, ast_Copy(top), ast_MakeInt(-1)), ast_MakeBinary(OP_ADD, top, ast_MakeInt(1))));
        return;
    }
    top = ast_MakeBinary(OP_ADD, e_to(g, 1), op == OP_COSH ? e_to(g, -1) : ast_MakeBinary(OP_MULT, ast_MakeInt(-1), e_to(g, -1)));
    /*half of the sum, a product so expand takes it into the terms*/
    replace_node(e, ast_MakeBinary(OP_MULT, ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_MakeInt(2)), top));
}

/*snh, cosh and tanh in the integrand as exponentials, what is left goes round the rules again (1/cosh(x) is 2e^x/(e^(2x)+1), u = e^x). after the rules that know them, sinh(x)/(2+cosh(x)) is a u-substitution*/
static const char *hyperbolic_form(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *g, *N, *D;
    bool has_tanh = has_operator(f, OP_TANH), has_sinh = has_operator(f, OP_SINH); /*before replace_node takes f*/

    if(!has_tanh && !has_sinh && !has_operator(f, OP_COSH))
        return NULL;
    if((g = ast_Copy(f)) == NULL)
        return NULL;
    hyper_to_exp(g);
    if(!has_tanh && !has_operator(f, OP_DIV)) { /*a polynomial in e^x and e^-x, a term each, the full simplify would put it back as a square over e^(2x)*/
        pcas_ast_t *terms = ast_Copy(g);

        expand(terms, EXP_ALL); /*sinh(x)^3 cosh(x)^2 doesnt come out as a sum, it goes over e^(5x) below*/
        simplify(terms, SIMP_LIGHT);
        if(terms != NULL && isoptype(terms, OP_ADD)) {
            ast_Cleanup(g);
            split_terms(e, terms, x);
            return has_sinh ? "sinh(x) = (e^x - e^(-x))/2" : "cosh(x) = (e^x + e^(-x))/2";
        }
        ast_Cleanup(terms);
    }
    simplify(g, SIMP_LIGHT);
    if(over_one(g, &N, &D)) { /*one fraction, 1/(e^x+1/e^x) is e^x/(e^(2x)+1)*/
        ast_Cleanup(g);
        g = ast_MakeBinary(OP_DIV, N, D);
    } else {
        comdenom(g, false);
    }
    simplify(g, SIMP_ALL);
    replace_node(e, integral(g, x));
    if(has_tanh)
        return "tanh(x) = (e^x - e^(-x))/(e^x + e^(-x))";
    return has_sinh ? "sinh(x) = (e^x - e^(-x))/2" : "cosh(x) = (e^x + e^(-x))/2";
}

/*a fraction in sin and cos of one angle g as one in t = tan(g/2), 1/(2+cos(x)) is 2/(t^2+3) dt. without half it is t = tan(g) and even powers only, 1/(1+sin(x)^2) is 1/(1+2t^2) dt, tried first since the half angle bottom has degree 4 there*/
static const char *tangent_sub(pcas_ast_t *e, subs_t *subs, bool half) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *tr = first_sin_cos(f, x, true), *u, *a, *q, *dx, *tg;

    if(tr == NULL || subs->n >= SUBS_MAX || (u = fresh(subs)) == NULL)
        return NULL;
    if((a = linear(ast_ChildGet(tr, 0), x)) == NULL) {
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
            replace_node(e, integral(q, u));
            return half ? "t = tan(x/2), dx = 2 dt/(1 + t^2)" : "t = tan(x), dx = dt/(1 + t^2)";
        }
    } else {
        ast_Cleanup(a);
    }
    ast_Cleanup(q);
    ast_Cleanup(u);
    return NULL;
}

/*(sin(x)+cos(x))/e^x as a term over the bottom each, only when every one comes out. the integrals side by side get put back over one bottom and it loops*/
static const char *split_numerator(pcas_ast_t *e) {
    static int depth;
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *sum, *t, *I, *v;
    bool all;

    if(depth > 0 || !isoptype(f, OP_DIV) || !isoptype(ast_ChildGet(f, 0), OP_ADD) || !has_symbol(ast_ChildGet(f, 1), x->op.symbol))
        return NULL;
    sum = ast_MakeOperator(OP_ADD);
    all = sum != NULL;
    depth++;
    for(t = ast_ChildGet(ast_ChildGet(f, 0), 0); t != NULL && all && !pcas_cancelled; t = t->next) {
        I = integral(ast_MakeBinary(OP_DIV, ast_Copy(t), ast_Copy(ast_ChildGet(f, 1))), x);
        v = I != NULL ? integral_of(I, NULL) : NULL;
        ast_Cleanup(I);
        all = v != NULL;
        if(all)
            ast_ChildAppend(sum, v);
    }
    depth--;
    if(all && !pcas_cancelled) {
        replace_node(e, sum);
        return "(a + b)/c = a/c + b/c";
    }
    ast_Cleanup(sum);
    return NULL;
}

/*one rule on the integral node e, in place. its name, NULL when nothing fits*/
static const char *one_rule(pcas_ast_t *e, subs_t *subs) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *n, *c, *rest;
    const char *name;


    if(!has_symbol(f, x->op.symbol)) { /*3 is 3x*/
        replace_node(e, ast_MakeBinary(OP_MULT, ast_Copy(f), ast_Copy(x)));
        return "int c dx = cx";
    }
    if(isoptype(f, OP_ADD)) {
        n = ast_MakeOperator(OP_ADD);
        for(c = ast_ChildGet(f, 0); c != NULL && n != NULL; c = c->next)
            ast_ChildAppend(n, integral(ast_Copy(c), x));
        replace_node(e, n);
        return "int (u + v) dx = int u dx + int v dx";
    }
    if(isoptype(f, OP_MULT) && (c = constant_part(f, x, &rest)) != NULL) {
        replace_node(e, ast_MakeBinary(OP_MULT, c, integral(rest, x)));
        return "int cu dx = c int u dx";
    }
    if(isoptype(f, OP_DIV) && !has_symbol(ast_ChildGet(f, 1), x->op.symbol)) { /*x^2/2*/
        replace_node(e, ast_MakeBinary(OP_DIV, integral(ast_Copy(ast_ChildGet(f, 0)), x), ast_Copy(ast_ChildGet(f, 1))));
        return "int cu dx = c int u dx";
    }
    if(isoptype(f, OP_DIV) && !has_symbol(ast_ChildGet(f, 0), x->op.symbol) && !is_ast_int(ast_ChildGet(f, 0), 1)) { /*3/x*/
        replace_node(e, ast_MakeBinary(OP_MULT, ast_Copy(ast_ChildGet(f, 0)),
            integral(ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(ast_ChildGet(f, 1))), x)));
        return "int cu dx = c int u dx";
    }
    if(isoptype(f, OP_DIV) && isoptype(ast_ChildGet(f, 1), OP_MULT) && (c = constant_part(ast_ChildGet(f, 1), x, &rest)) != NULL) { /*1/(2e^(2x))*/
        replace_node(e, ast_MakeBinary(OP_DIV, integral(ast_MakeBinary(OP_DIV, ast_Copy(ast_ChildGet(f, 0)), rest), x), c));
        return "int cu dx = c int u dx";
    }
    if(isoptype(f, OP_DIV) && isoptype(ast_ChildGet(f, 0), OP_MULT) && (c = constant_part(ast_ChildGet(f, 0), x, &rest)) != NULL) { /*2sin(2x)/e^x*/
        replace_node(e, ast_MakeBinary(OP_MULT, c, integral(ast_MakeBinary(OP_DIV, rest, ast_Copy(ast_ChildGet(f, 1))), x)));
        return "int cu dx = c int u dx";
    }
    if(isoptype(f, OP_ABS) && isoptype(ast_ChildGet(f, 0), OP_POW) && ast_ChildGet(ast_ChildGet(f, 0), 1)->type == NODE_NUMBER) { /*|x^5|*/
        c = ast_ChildGet(f, 0);
        replace_node(e, integral(ast_MakeBinary(OP_POW, ast_MakeUnary(OP_ABS, ast_Copy(ast_ChildGet(c, 0))), ast_Copy(ast_ChildGet(c, 1))), x));
        return "|u^n| = |u|^n";
    }
    if((name = table(f, x, &n)) != NULL) {
        replace_node(e, n);
        return name;
    }
    if((name = reciprocal_trig(e)) != NULL)
        return name;
    if((name = trig_power(e)) != NULL)
        return name;
    if((name = trig_reduce(e)) != NULL)
        return name;
    if((name = trig_product(e)) != NULL)
        return name;
    if((name = exp_trig_pow(e)) != NULL)
        return name;
    if((name = product_to_sum(e)) != NULL)
        return name;
    if((name = one_plus_trig(e)) != NULL)
        return name;
    if((name = half_angle_root(e)) != NULL)
        return name;
    if((name = pyth_rule(e)) != NULL)
        return name;
    if(trig_first) {
        if((name = shift_square(e, subs)) != NULL)
            return name;
        if((name = trig_sub(e, subs)) != NULL)
            return name;
    }
    if((name = abs_times_poly(e)) != NULL)
        return name;
    if(isoptype(f, OP_POW) && isoptype(ast_ChildGet(f, 0), OP_ADD) && has_e_power(ast_ChildGet(f, 0)) && (name = multiply_out(e)) != NULL)
        return name; /*(e^x+e^-x)^3, the substitution u = e^x doesn't get anywhere with an odd power*/
    if((name = exp_pole(e)) != NULL)
        return name;
    if((name = usub(e, subs)) != NULL)
        return name;
    if((name = multiply_out(e)) != NULL)
        return name;
    if((name = sin_cos_form(e)) != NULL)
        return name;
    if((name = double_angle(e)) != NULL)
        return name;
    if((name = sin_cos_pair(e)) != NULL)
        return name;
    if((name = shift_square(e, subs)) != NULL)
        return name;
    if((name = trig_sub(e, subs)) != NULL)
        return name;
    if((name = exp_trig(e)) != NULL)
        return name;
    if((name = fraction_bottom(e)) != NULL)
        return name;
    if((name = long_division(e)) != NULL)
        return name;
    if((name = quadratic_squared(e)) != NULL)
        return name;
    if((name = squared_split(e)) != NULL)
        return name;
    if((name = partial_fractions(e)) != NULL)
        return name;
    if((name = quadratic_bottom(e)) != NULL)
        return name;
    if((name = quartic_one(e)) != NULL)
        return name;
    if((name = biquadratic(e)) != NULL)
        return name;
    if((name = cyclotomic(e)) != NULL)
        return name;
    if((name = cyclotomic_minus(e, subs)) != NULL)
        return name;
    if((name = quartic_over_five(e, subs)) != NULL)
        return name;
    if((name = scale_binomial(e, subs)) != NULL)
        return name;
    if((name = reduction(e)) != NULL)
        return name;
    if((has_e_power(f) || has_operator(f, OP_SIN) || has_operator(f, OP_COS)) && (name = hyperbolic_form(e)) != NULL) /*e^x sinh(2x) and sinh(x) cos(x) go round in circles by parts*/
        return name;
    if((name = multiple_angle(e)) != NULL)
        return name;
    if((name = reciprocal_pair(e)) != NULL)
        return name;
    if((name = by_parts(e, subs)) != NULL)
        return name;
    if((name = hyperbolic_form(e)) != NULL)
        return name;
    if((name = tangent_sub(e, subs, false)) != NULL)
        return name;
    if((name = tangent_sub(e, subs, true)) != NULL)
        return name;
    if(isoptype(f, OP_DIV) && liate(ast_ChildGet(f, 1), x) == 1 && isoptype(ast_ChildGet(f, 1), OP_POW)) { /*X/e^(2X) is X e^(-2X), simplify wrote it the first way*/
        pcas_ast_t *bottom = ast_ChildGet(f, 1), *as = ast_MakeBinary(OP_MULT, ast_Copy(ast_ChildGet(f, 0)),
            ast_MakeBinary(OP_POW, ast_Copy(ast_ChildGet(bottom, 0)), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(ast_ChildGet(bottom, 1)))));

        simplify(as, SIMP_NORMALIZE | SIMP_COMMUTATIVE); /*not eval, that writes the -2X back as a bottom*/
        n = integral(as, x);
        if(n != NULL && (name = by_parts(n, subs)) != NULL) {
            replace_node(e, n);
            return name;
        }
        ast_Cleanup(n);
    }
    return split_numerator(e);
}

/*sec, csc and cot as sin and cos, sin(2w) and cos(2w) as w, so the answer of a trig substitution goes back to x*/
static void trig_basic(pcas_ast_t *e) {
    pcas_ast_t *c, *w, *r;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        trig_basic(c);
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

/*a = b, c = d on one line, all four taken*/
static void eq_pair(steps_t *s, pcas_ast_t *a, pcas_ast_t *b, pcas_ast_t *c, pcas_ast_t *d) {
    step_t *l = steps_eq(s, a, b);

    if(l == NULL) {
        ast_Cleanup(c);
        ast_Cleanup(d);
        return;
    }
    l->list = l->as_is = true;
    l->eq[1].left = c;
    l->eq[1].right = d;
    l->eqs = 2;
}

/*steps: u = x, dv = e^x dx and du = dx, v = e^x folded under the by parts line. part goes to the page*/
static void parts_lines(steps_t *s, subs_t *subs, Symbol var) {
    int sub = var == SYM_U || var == SYM_V; /*after a substitution u is taken, so p and q*/
    Symbol u = sub ? SYM_P : SYM_U, v = sub ? SYM_Q : SYM_V;
    int i;

    steps_in(s);
    eq_pair(s, ast_MakeSymbol(u), subs->part[0], ast_MakeBinary(OP_MULT, ast_MakeSymbol(SYM_D), ast_MakeSymbol(v)), subs->part[1]);
    eq_pair(s, ast_MakeBinary(OP_MULT, ast_MakeSymbol(SYM_D), ast_MakeSymbol(u)), subs->part[2], ast_MakeSymbol(v), subs->part[3]);
    steps_out(s);
    for(i = 0; i < 4; i++)
        subs->part[i] = NULL;
}

/*a fraction or a non-whole number anywhere in e*/
static bool has_part_number(pcas_ast_t *e) {
    pcas_ast_t *c;

    if(e->type == NODE_NUMBER)
        return !mp_rat_is_integer(e->op.num);
    if(isoptype(e, OP_DIV))
        return true;
    if(e->type != NODE_OPERATOR)
        return false;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(has_part_number(c))
            return true;
    return false;
}

/*a power of a sum with x and a fraction in it, (x - 2/3)^2. (x + 1)^2 reads fine as it is*/
static bool has_square_of_sum(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *c;

    if(e->type != NODE_OPERATOR)
        return false;
    if(isoptype(e, OP_POW) && isoptype(ast_ChildGet(e, 0), OP_ADD) && has_symbol(ast_ChildGet(e, 0), var) && has_part_number(ast_ChildGet(e, 0)))
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(has_square_of_sum(c, var))
            return true;
    return false;
}

/*sums under a power, root or fraction bar with a (x - 2/3)^2 in them get written out, 3x^2 - 4x + 2 over 3(x - 2/3)^2 + 2/3*/
static void expand_bases(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *c, *t;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        expand_bases(c, var);
    if(!isoptype(e, OP_POW) && !isoptype(e, OP_ROOT) && !isoptype(e, OP_DIV))
        return;
    c = ast_ChildGet(e, isoptype(e, OP_POW) ? 0 : 1); /*a base, a radicand, or what's under the bar*/
    if(isoptype(c, OP_ADD)) {
        if(numbers_and(c, var) && has_symbol(c, var) && has_square_of_sum(c, var) && (t = poly_tidy(ast_Copy(c))) != NULL)
            replace_node(c, t);
    }
}

/*ln(x + sqrt(x^2 + 1)) as asinh(x) and ln(x + sqrt(x^2 - 1)) as acosh(x), by parts has no way to cancel the slope of those*/
static void asinh_logs(pcas_ast_t *e, pcas_ast_t *x) {
    pcas_ast_t *c, *arg, *r = NULL, *q, *k;
    int i;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        asinh_logs(c, x);
    if(!isoptype(e, OP_LOG) || ast_ChildLength(e) != 2 || ast_ChildGet(e, 0)->type != NODE_SYMBOL || ast_ChildGet(e, 0)->op.symbol != SYM_EULER)
        return;
    arg = ast_ChildGet(e, 1);
    if(!isoptype(arg, OP_ADD) || ast_ChildLength(arg) != 2)
        return;
    for(i = 0; i < 2; i++) { /*the x and the root, either way round*/
        c = ast_ChildGet(arg, i);
        r = ast_ChildGet(arg, 1 - i);
        if(!ast_Compare(c, x))
            continue;
        if(isoptype(r, OP_POW) && is_value(ast_ChildGet(r, 1), 1, 2))
            q = ast_ChildGet(r, 0);
        else if(isoptype(r, OP_ROOT) && is_ast_int(ast_ChildGet(r, 0), 2))
            q = ast_ChildGet(r, 1);
        else
            continue;
        if(!isoptype(q, OP_ADD) || ast_ChildLength(q) != 2)
            continue;
        k = isoptype(ast_ChildGet(q, 0), OP_POW) ? ast_ChildGet(q, 1) : ast_ChildGet(q, 0);
        c = k == ast_ChildGet(q, 1) ? ast_ChildGet(q, 0) : ast_ChildGet(q, 1);
        if(!isoptype(c, OP_POW) || !ast_Compare(ast_ChildGet(c, 0), x) || !is_ast_int(ast_ChildGet(c, 1), 2) || (!is_ast_int(k, 1) && !is_ast_int(k, -1)))
            continue;
        replace_node(e, ast_MakeUnary(is_ast_int(k, 1) ? OP_SINH_INV : OP_COSH_INV, ast_Copy(x)));
        return;
    }
}

/*3^x as e^(x ln(3)), so the e^(a x) rules take it*/
static void bases_to_e(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *c, *r;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        bases_to_e(c, var);
    if(isoptype(e, OP_POW) && ast_ChildLength(e) == 2 && ast_ChildGet(e, 0)->type == NODE_NUMBER && has_symbol(ast_ChildGet(e, 1), var)) {
        r = ast_MakeBinary(OP_POW, ast_MakeSymbol(SYM_EULER),
                           ast_MakeBinary(OP_MULT, ast_Copy(ast_ChildGet(e, 1)), ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), ast_Copy(ast_ChildGet(e, 0)))));
        if(r != NULL) /*out of memory leaves it as it was*/
            replace_node(e, r);
    }
}

/*F for the integral node I, new. NULL when some piece has no rule. the lines go in s when it isn't NULL*/
static pcas_ast_t *integral_run(pcas_ast_t *I, steps_t *s) {
    pcas_ast_t *cur, *found[STEPS_FOUND_MAX], *x = ast_ChildGet(I, 1), *t, *raw;
    const char *name;
    step_t *l = NULL;
    subs_t subs;
    int n = 0, i, had, parts0, top, rounds = 0, head = -1;
    Symbol round_var = SYM_X;

    subs.n = 0;
    subs.parts = 0;
    subs.lines = s != NULL;
    for(i = 0; i < 4; i++)
        subs.part[i] = NULL;
    if((cur = integral(ast_Copy(ast_ChildGet(I, 0)), x)) == NULL)
        return NULL;
    subs.all = cur;
    simplify(ast_ChildGet(cur, 0), SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_EVAL); /*sqrt(x) is x^(1/2) for the rules*/
    if(x != NULL && x->type == NODE_SYMBOL && (has_operator(ast_ChildGet(cur, 0), OP_SIN) || has_operator(ast_ChildGet(cur, 0), OP_COS)))
        bases_to_e(ast_ChildGet(cur, 0), x->op.symbol);
    if(x != NULL && x->type == NODE_SYMBOL && has_operator(ast_ChildGet(cur, 0), OP_LOG))
        asinh_logs(ast_ChildGet(cur, 0), x);
    if(s != NULL && (t = ast_Copy(I)) != NULL) {
        simplify(ast_ChildGet(t, 0), SIMP_LIGHT);
        l = steps_expr(s, t);
    }

    while(!pcas_cancelled && (n = steps_find(cur, OP_INTEGRAL, found, 0)) > 0) {
        if(++rounds > ROUNDS_MAX)
            break;
        had = subs.n;
        parts0 = subs.parts;
        round_var = ast_ChildGet(found[0], 1)->op.symbol; /*what this round integrates in, u after a substitution*/
        for(i = 0; i < n && (name = one_rule(found[i], &subs)) != NULL; i++) {
            steps_rule(l, name);
            if(s != NULL && l != NULL && i + 1 < n && subs.n == had && subs.parts == parts0) /*a line a piece, one move each*/
                l = steps_expr(s, ast_Copy(cur));
        }
        if(i < n)
            break;
        raw = s != NULL && l != NULL && subs.n == had && subs.parts == parts0 ? ast_Copy(cur) : NULL; /*before the tidy*/
        simplify(cur, SIMP_LIGHT | SIMP_LIKE_TERMS);
        top = s != NULL ? s->n - 1 : -1; /*the line the rules wnet on*/
        if(subs.part[0] != NULL) {
            if(top >= 0 && subs.parts - parts0 == 1) /*two in a round would be one group for two lines*/
                parts_lines(s, &subs, round_var);
            else
                parts_free(&subs);
        }
        if(had == 0 && subs.n > 0 && top >= 0) { /*first u, working from its u = line on is under the line that took it*/
            head = top;
            steps_in(s);
        }
        for(i = had; i < subs.n && s != NULL; i++) /*u = x^2 on its own line*/
            steps_eq(s, ast_Copy(subs.u[i]), ast_Copy(subs.g[i]));
        if(raw != NULL && !steps_same(raw, cur)) { /*the rules' result as it is, then the tidy of it*/
            l = steps_expr(s, raw);
            steps_rule(l, STEPS_TIDY);
        } else {
            ast_Cleanup(raw);
        }
        if(s != NULL)
            l = steps_expr(s, ast_Copy(cur));
    }
    if(head >= 0)
        steps_out(s);
    if(pcas_cancelled || steps_find(cur, OP_INTEGRAL, found, 0) > 0) /*a piece with no rule*/
        n = -1;
    for(i = subs.n - 1; i >= 0 && n >= 0; i--) { /*the u's go back the other way round, a later u can have earlier one in it*/
        if(is_inverse_trig(subs.g[i]))
            trig_basic(cur);
        substitute(cur, subs.u[i], subs.g[i]);
    }
    for(i = 0; i < subs.n; i++) {
        ast_Cleanup(subs.u[i]);
        ast_Cleanup(subs.g[i]);
    }
    parts_free(&subs); /*a rule loop that broke off before the page wrote them*/
    if(n < 0) {
        ast_Cleanup(cur);
        return NULL;
    }
    if(subs.n > 0) {
        steps_rule(head >= 0 ? &s->line[head] : l, "u = g(x)"); /*a move on the last working line would hide with it*/
        if(s != NULL)
            steps_expr(s, ast_Copy(cur));
    }
    open_inverse_multiples(cur);
    halve_logs(cur);
    expand_bases(cur, x->op.symbol);
    return cur;
}

/*the first try is u-substitution first. sqrt(x^2-4)/x takes u = x^2 and then nothing fits, so the roots of quadratics get another go with the trig way first*/
static pcas_ast_t *integral_of(pcas_ast_t *I, steps_t *s) {
    pcas_ast_t *F, *cq[3] = {NULL}, *x = ast_ChildGet(I, 1);
    int n0 = s != NULL ? s->n : 0, i;
    bool retry;

    F = integral_run(I, s);
    if(F != NULL || trig_first || pcas_cancelled)
        return F;
    retry = quad_root(ast_ChildGet(I, 0), x, cq) != NULL || has_inverse_trig(ast_ChildGet(I, 0)); /*x^2 asin(x) by parts leaves x^3/sqrt(1-x^2)*/
    for(i = 0; i < 3; i++)
        ast_Cleanup(cq[i]);
    if(!retry)
        return NULL;
    if(s != NULL)
        steps_cut(s, n0);
    trig_first = true;
    F = integral_run(I, s);
    trig_first = false;
    return F;
}

/*e with x = pt, as a float*/
bool float_at(pcas_ast_t *e, pcas_ast_t *x, pcas_ast_t *pt, double *v) {
    pcas_ast_t *c = ast_Copy(e);
    bool ok = false;

    if(c != NULL) {
        substitute(c, x, pt); /*its true is just 'found an x', the e in e^x is fine without one*/
        ok = approx_float(c, v);
    }
    ast_Cleanup(c);
    return ok;
}

/*for what domain can't pin down: tan sec cot csc of ax+b by where ax+b goes, a root of a quadratic or less by its lowest point (an end or the vertex)*/
static bool fine_between(pcas_ast_t *e, pcas_ast_t *x, pcas_ast_t *pa, pcas_ast_t *pb) {
    pcas_ast_t *c, *u, *k;
    double ua, ub, lo, hi, off, n, q[3], A, B, C, m, v;
    int i;

    if(e->type != NODE_OPERATOR || !has_symbol(e, x->op.symbol))
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(!fine_between(c, x, pa, pb))
            return false;

    switch(optype(e)) {
    case OP_TAN: case OP_SEC: case OP_COT: case OP_CSC:
        u = ast_ChildGet(e, 0);
        if((k = linear(u, x)) == NULL)
            return false;
        ast_Cleanup(k);
        if(!float_at(u, x, pa, &ua) || !float_at(u, x, pb, &ub))
            return false;
        lo = ua < ub ? ua : ub;
        hi = ua < ub ? ub : ua;
        off = optype(e) == OP_TAN || optype(e) == OP_SEC ? 1.5707963267949 : 0;
        n = ceil((lo - off) / 3.14159265358979 - 1e-9);
        return off + n * 3.14159265358979 > hi + 1e-9;
    case OP_POW: case OP_ROOT:
        u = isoptype(e, OP_POW) ? ast_ChildGet(e, 0) : ast_ChildGet(e, 1);
        c = isoptype(e, OP_POW) ? ast_ChildGet(e, 1) : NULL;
        if(c != NULL && c->type == NODE_NUMBER && mp_rat_is_integer(c->op.num))
            return true;    /*a whole power, real anywhere*/
        if(isoptype(u, OP_ABS) && (c == NULL || (c->type == NODE_NUMBER && mp_rat_compare_zero(c->op.num) > 0)))
            return true;    /*|u| to a power over 0 or a root of it too*/
        if(!has_symbol(u, x->op.symbol)) /*a^x, real only for a over 0*/
            return float_at(u, x, pa, &v) && v > 0;
        /*A x^2 + B x + C off its values at -1 0 1, and 2 to make sure that's all it is*/
        for(i = 0; i < 3; i++) {
            k = ast_MakeInt(i - 1);
            if(k == NULL || !float_at(u, x, k, &q[i])) {
                ast_Cleanup(k);
                return false;
            }
            ast_Cleanup(k);
        }
        C = q[1];
        A = (q[0] + q[2]) / 2 - C;
        B = (q[2] - q[0]) / 2;
        k = ast_MakeInt(2);
        if(k == NULL || !float_at(u, x, k, &v) || fabs(v - (4 * A + 2 * B + C)) > 1e-6 * (1 + fabs(v))) {
            ast_Cleanup(k);
            return false;
        }
        ast_Cleanup(k);
        if(!float_at(u, x, pa, &ua) || !float_at(u, x, pb, &ub))
            return false;
        m = ua < ub ? ua : ub;
        if(A > 0) { /*the vertex, if it's inside*/
            v = -B / (2 * A);
            if(!float_at(x, x, pa, &lo) || !float_at(x, x, pb, &hi))
                return false;
            if(v > (lo < hi ? lo : hi) && v < (lo < hi ? hi : lo)) {
                if(A * v * v + B * v + C <= 1e-9)
                    return false;
            }
        }
        return m >= -1e-9;
    case OP_DIV: case OP_ADD: case OP_MULT: case OP_SIN: case OP_COS: case OP_TAN_INV: case OP_ABS:
        return true;
    default:
        return false;
    }
}

/*h(N) as v0 + per N, false when it isn't a straight line in N*/
static bool family_line(pcas_ast_t *h, double *v0, double *per) {
    pcas_ast_t *n = ast_MakeSymbol(SYM_N), *k[3];
    double v[3];
    bool ok = n != NULL;
    int i;

    for(i = 0; i < 3; i++) {
        k[i] = ast_MakeInt(i);
        ok = ok && k[i] != NULL && float_at(h, n, k[i], &v[i]);
        ast_Cleanup(k[i]);
    }
    ast_Cleanup(n);
    if(!ok)
        return false;
    *v0 = v[0];
    *per = v[1] - v[0];
    return fabs(*per) >= 1e-9 && fabs(v[2] - 2 * v[1] + v[0]) <= 1e-5 * (fabs(v[2]) + fabs(*per));
}

/*first member at or past the lower of a and b, and the spacing*/
static void family_first(double v0, double per, double a, double b, double *first, double *gap) {
    *gap = fabs(per);
    *first = v0 + ceil(((a < b ? a : b) - v0) / *gap - 1e-6) * *gap;
}

/*a hole family h(N), pi/2 + pi N, has none in a to b. straight line in N or it's not trusted*/
static bool family_clear(pcas_ast_t *h, double a, double b) {
    double v0, per, first, gap;

    if(!family_line(h, &v0, &per))
        return false;
    family_first(v0, per, a, b, &first, &gap);
    return first > (a < b ? b : a) + 1e-6 * (fabs(first) + gap); /*floats, so the slack scales with the numbers*/
}

/*f defined the whole way from a to b, so F(b) - F(a) is the area. 1/x^2 from -1 to 1 would come out -2.
false for a hole or a bound in between, or anything domain can't pin down that fine_between can't either*/
bool defined_across(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t *pa, pcas_ast_t *pb) {
    domain_t d;
    double a, b, t, h;
    bool ok;
    int i;

    if(!approx_double(pa, &a) || !approx_double(pb, &b) || !domain(f, x->op.symbol, &d))
        return false;
    if(a > b) {
        t = a;
        a = b;
        b = t;
    }
    ok = !d.empty;
    if(ok && d.partial) /*and f there at both ends, 1/sqrt(9-x^2) at 3 isn't*/
        ok = fine_between(f, x, pa, pb) && float_at(f, x, pa, &h) && float_at(f, x, pb, &h);
    if(ok && d.lower != NULL)
        ok = approx_double(d.lower, &h) && (d.lower_open ? a > h : a >= h);
    if(ok && d.upper != NULL)
        ok = approx_double(d.upper, &h) && (d.upper_open ? b < h : b <= h);
    for(i = 0; i < d.nholes && ok; i++) {
        if(has_symbol(d.holes[i], SYM_N)) /*a family, tan's pi/2 + pi n*/
            ok = family_clear(d.holes[i], a, b);
        else
            ok = approx_double(d.holes[i], &h) && (h < a || h > b);
    }
    domain_free(&d);
    return ok;
}

static bool defined_between(pcas_ast_t *I) {
    return defined_across(ast_ChildGet(I, 0), ast_ChildGet(I, 1), ast_ChildGet(I, 2), ast_ChildGet(I, 3));
}

/*F at the kth member of h(N), moved 1/100 to a side (-1 or 1)*/
static bool beside_hole(pcas_ast_t *F, pcas_ast_t *x, pcas_ast_t *h, int k, int side, double *v) {
    pcas_ast_t *n = ast_MakeSymbol(SYM_N), *at = ast_Copy(h), *kn = ast_MakeInt(k), *p;
    bool ok = false;

    if(n != NULL && at != NULL && kn != NULL) {
        substitute(at, n, kn);
        p = ast_MakeBinary(OP_ADD, at, ast_MakeBinary(OP_DIV, ast_MakeInt(side), ast_MakeInt(100)));
        at = NULL; /*p has it*/
        ok = p != NULL && float_at(F, x, p, v) && fabs(*v) < 1e30;
        ast_Cleanup(p);
    }
    ast_Cleanup(n);
    ast_Cleanup(at);
    ast_Cleanup(kn);
    return ok;
}

/*F's two sides of the kth member of h(N) come out close. 1/100 away cuz the floats go bad closer in, tan(x) - sec(x) was off by 8e-3 at 1/100000*/
static bool continuous_at(pcas_ast_t *F, pcas_ast_t *x, pcas_ast_t *h, int k) {
    double l, r;

    return beside_hole(F, x, h, k, -1, &l) && beside_hole(F, x, h, k, 1, &r) && fabs(r - l) <= 5e-2 * (1 + fabs(l));
}

/*a bound as a float, inf and -inf as +-1e300*/
static bool bound_value(pcas_ast_t *p, double *v) {
    if(inf_sign(p) == 0)
        return approx_double(p, v);
    *v = inf_sign(p) * 1e300;
    return true;
}

/*F has a hole family of its own (tan(x/2) from 1/(2+cos(x))) and jumps at a member between a and b, so F(b) - F(a) isn't the area. tan(x) - sec(x) has holes too but no jump. a memeber right at a or b counts as one, F isnt there*/
static bool jumps_between(pcas_ast_t *F, pcas_ast_t *x, pcas_ast_t *pa, pcas_ast_t *pb) {
    domain_t d;
    double a, b, v0, per, m, gap, lo, hi, slack;
    bool jump = false;
    int i, j, k;

    if(!bound_value(pa, &a) || !bound_value(pb, &b) || !domain(F, x->op.symbol, &d))
        return false;
    lo = a < b ? a : b;
    hi = a < b ? b : a;
    for(i = 0; i < d.nholes && !jump; i++) {
        if(!has_symbol(d.holes[i], SYM_N) || family_clear(d.holes[i], a, b))
            continue;
        if(!family_line(d.holes[i], &v0, &per)) {
            jump = true;
            continue;
        }
        family_first(v0, per, a, b, &m, &gap);
        for(j = 0; m <= hi + 1e-6 * (fabs(m) + gap) && !jump; j++, m += gap) {
            slack = 1e-6 * (fabs(m) + gap);
            k = (int)floor((m - v0) / per + 0.5); /*which N it is, 8 members is as many as it looks at*/
            jump = j == 8 || fabs(m - lo) < slack || fabs(m - hi) < slack || !continuous_at(F, x, d.holes[i], k);
        }
    }
    domain_free(&d);
    return jump;
}

/*F(b) - F(a), F taken. F in brackets with the ends, the pluged in line, each end worked out alone, then what it comes to*/
static pcas_ast_t *between(pcas_ast_t *I, pcas_ast_t *F, steps_t *s) {
    pcas_ast_t *x = ast_ChildGet(I, 1), *top = ast_Copy(F), *d, *tv = NULL, *fv = NULL;
    step_t *l;

    if(top != NULL)
        substitute(top, x, ast_ChildGet(I, 3));
    substitute(F, x, ast_ChildGet(I, 2));
    if(s != NULL && s->n > 0 && top != NULL) { /*the ends alone, kept only if working them out changed something*/
        tv = ast_Copy(top);
        fv = ast_Copy(F);
        if(tv != NULL && fv != NULL) {
            simplify(tv, SIMP_ALL);
            simplify(fv, SIMP_ALL);
        }
        if(tv == NULL || fv == NULL || pcas_cancelled || (steps_same(tv, top) && steps_same(fv, F))) {
            ast_Cleanup(tv);
            ast_Cleanup(fv);
            tv = fv = NULL;
        }
    }
    d = ast_MakeBinary(OP_ADD, top, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), F));
    if(d == NULL) {
        ast_Cleanup(tv);
        ast_Cleanup(fv);
        return NULL;
    }
    if(s != NULL && s->n > 0) {
        l = &s->line[s->n - 1];
        if(l->level == 0 && l->from == NULL) { /*the antiderivative as [F] from a to b, both or neither*/
            l->from = ast_Copy(ast_ChildGet(I, 2));
            l->to = ast_Copy(ast_ChildGet(I, 3));
            if(l->from == NULL || l->to == NULL) {
                ast_Cleanup(l->from);
                ast_Cleanup(l->to);
                l->from = l->to = NULL;
            }
        }
        steps_rule(l, "F(b) - F(a)");
        if((l = steps_expr(s, ast_Copy(d))) != NULL)
            l->as_is = true; /*F(b) first like on paper, sorted it puts the minus first*/
    }
    /*each end worked out before they meet, -ln(a)/2 - -ln(abs(cos(0)))/2 would join the two logs into ln(1/a) before the cos(0) is a 1*/
    if(ast_ChildLength(d) == 2 && ast_ChildLength(ast_ChildGet(d, 1)) == 2) {
        pcas_ast_t *te = ast_ChildGet(d, 0), *fe = ast_ChildGet(ast_ChildGet(d, 1), 1);

        simplify(te, SIMP_ALL);
        simplify(fe, SIMP_ALL);
    }
    simplify(d, SIMP_ALL);
    if(tv != NULL) { /*512/3 - 0, unless that already reads as the answer (sqrt(2) - 1)*/
        bool plain = fv->type == NODE_NUMBER && mp_rat_compare_zero(fv->op.num) != 0; /*a number goes in as its negative, 0 stays - 0*/
        pcas_ast_t *neg, *mid;

        if(plain) {
            mp_rat_neg(fv->op.num, fv->op.num);
            neg = fv;
        } else {
            neg = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), fv);
        }
        mid = ast_MakeBinary(OP_ADD, tv, neg);

        tv = fv = NULL;
        if(mid != NULL && steps_same(mid, d))
            ast_Cleanup(mid);
        else if((l = steps_expr(s, mid)) != NULL) /*frees mid itself when the page is full*/
            l->as_is = true;
    }
    ast_Cleanup(tv);
    ast_Cleanup(fv);
    if(s != NULL && steps_expr(s, ast_Copy(d)) == NULL) { /*page full, it would end without the answer*/
        ast_Cleanup(d);
        return NULL;
    }
    return d;
}

/*bounds that are each other's negative, -pi/4 and pi/4*/
static bool symmetric_bounds(pcas_ast_t *I) {
    pcas_ast_t *s;
    double a, b;
    bool ok;

    if(approx_double(ast_ChildGet(I, 2), &a) && approx_double(ast_ChildGet(I, 3), &b) && fabs(a + b) > 1e-9 * (fabs(a) + fabs(b)))
        return false; /*most aren't, and the simplify below isn't free*/
    s = ast_MakeBinary(OP_ADD, ast_Copy(ast_ChildGet(I, 2)), ast_Copy(ast_ChildGet(I, 3)));
    if(s == NULL)
        return false;
    simplify(s, SIMP_ALL);
    ok = is_ast_int(s, 0);
    ast_Cleanup(s);
    return ok;
}

/*from -a to a an odd term (x^3, x^8 tan(x)) comes to 0. f without them, new. NULL when none is odd*/
static pcas_ast_t *without_odd_terms(pcas_ast_t *f, pcas_ast_t *x) {
    pcas_ast_t *rest = ast_MakeOperator(OP_ADD), *flip = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(x)), *t, *g, *out;
    pcas_ast_t *pt = ast_MakeBinary(OP_DIV, ast_MakeInt(7), ast_MakeInt(10));
    double v;
    bool dropped = false, skip;

    if(rest == NULL || flip == NULL || pt == NULL) { /*oom*/
        ast_Cleanup(rest);
        ast_Cleanup(flip);
        ast_Cleanup(pt);
        return NULL;
    }
    for(t = isoptype(f, OP_ADD) ? ast_ChildGet(f, 0) : f; t != NULL; t = t == f ? NULL : t->next) {
        g = ast_Copy(t);
        if(g != NULL)
            substitute(g, x, flip);
        g = ast_MakeBinary(OP_ADD, g, ast_Copy(t)); /*f(-x) + f(x)*/
        if(g == NULL) { /*oom*/
            ast_Cleanup(rest);
            ast_Cleanup(flip);
            ast_Cleanup(pt);
            return NULL;
        }
        skip = float_at(g, x, pt, &v) && fabs(v) > 1e-6; /*plainly not odd at 0.7, no simplify needed*/
        if(!skip)
            simplify(g, SIMP_ALL);
        if(!skip && is_ast_int(g, 0))
            dropped = true;
        else
            ast_ChildAppend(rest, ast_Copy(t));
        ast_Cleanup(g);
    }
    ast_Cleanup(flip);
    ast_Cleanup(pt);
    if(!dropped || pcas_cancelled) {
        ast_Cleanup(rest);
        return NULL;
    }
    if(ast_ChildLength(rest) <= 1) { /*a lone one or none*/
        out = ast_ChildLength(rest) == 1 ? ast_Copy(ast_ChildGet(rest, 0)) : ast_MakeInt(0);
        ast_Cleanup(rest);
        return out;
    }
    return rest;
}

/*the limit of F at p from inside (side 1 from above, -1 from below, nothing for an infinite p), worked out, new*/
static pcas_ast_t *end_limit(pcas_ast_t *F, pcas_ast_t *x, pcas_ast_t *p, int side) {
    pcas_ast_t *l = ast_MakeOperator(OP_LIMIT);

    if(l == NULL) /*oom*/
        return NULL;
    ast_ChildAppend(l, ast_Copy(F));
    ast_ChildAppend(l, ast_Copy(x));
    ast_ChildAppend(l, ast_Copy(p));
    if(inf_sign(p) == 0)
        ast_ChildAppend(l, ast_MakeInt(side));
    simplify(l, SIMP_ALL);
    return l;
}

/*what a limit came to: 0 a finite value, 1 inf, -1 -inf, 2 no limit, 3 not worked out*/
static int end_kind(pcas_ast_t *v) {
    if(v == NULL || has_operator(v, OP_LIMIT))
        return 3;
    if(v->type == NODE_SYMBOL && v->op.symbol == SYM_DNE)
        return 2;
    if(inf_sign(v) != 0)
        return inf_sign(v);
    return has_symbol(v, SYM_INF) || has_symbol(v, SYM_DNE) ? 3 : 0;
}

/*an odd polynomial over a polynomial that dies away like x^-2 or faster: each half of the whole line converges and they cancel. f is already known to have no holes*/
static bool odd_and_decaying(pcas_ast_t *f, pcas_ast_t *x) {
    int top, bottom;

    if(!isoptype(f, OP_DIV) || ast_ChildLength(f) != 2 || !numbers_and(f, x->op.symbol))
        return false;
    top = poly_degree(ast_ChildGet(f, 0), x->op.symbol, NULL);
    bottom = poly_degree(ast_ChildGet(f, 1), x->op.symbol, NULL);
    return top >= 0 && bottom - top >= 2 && parity(f, x) == -1;
}

/*the integral of f from a to b where f has a hole at an end or inside, or a bound is inf: F at each end as a limit from inside, a piece at a time between the holes. a piece that doesnt setle makes the whole thing inf, -inf (all the same way) or dne. NULL when it can't tell. new*/
static pcas_ast_t *improper(pcas_ast_t *I) {
    pcas_ast_t *f = ast_ChildGet(I, 0), *x = ast_ChildGet(I, 1), *pa = ast_ChildGet(I, 2), *pb = ast_ChildGet(I, 3);
    pcas_ast_t *pts[SOLVE_MAX + 2], *J, *F, *hi, *lo, *total = NULL;
    domain_t d;
    double a, b, h;
    int n = 0, i, ka, kb;
    bool ok = true, unsure = false, none = false, up = false, down = false;

    if(!bound_value(pa, &a) || !bound_value(pb, &b) || !(a < b) || !domain(f, x->op.symbol, &d))
        return NULL;
    if(d.empty || d.partial || (d.lower != NULL && (!approx_double(d.lower, &h) || h > a + 1e-9)) || (d.upper != NULL && (!approx_double(d.upper, &h) || h < b - 1e-9)))
        ok = false;
    pts[n++] = pa;
    for(i = 0; ok && i < d.nholes; i++) {
        if(has_symbol(d.holes[i], SYM_N) || !approx_double(d.holes[i], &h))
            ok = false;
        else if(h > a + 1e-9 && h < b - 1e-9 && n < SOLVE_MAX + 1)
            pts[n++] = d.holes[i];
    }
    pts[n++] = pb;
    if(!ok) {
        domain_free(&d);
        return NULL;
    }
    if(n == 2 && inf_sign(pa) == -1 && inf_sign(pb) == 1 && odd_and_decaying(f, x)) { /*no antiderivative needed, a big one's limits run for minutes*/
        domain_free(&d);
        return ast_MakeInt(0);
    }
    J = integral(ast_Copy(f), x);
    F = J != NULL ? integral_of(J, NULL) : NULL;
    ast_Cleanup(J);
    for(i = 0; F != NULL && i + 1 < n && !pcas_cancelled && !unsure; i++) {
        lo = end_limit(F, x, pts[i], 1);
        hi = end_limit(F, x, pts[i + 1], -1);
        ka = end_kind(lo);
        kb = end_kind(hi);
        if(ka == 3 || kb == 3 || jumps_between(F, x, pts[i], pts[i + 1])) { /*F's own jumps (tan(x/2)) aren't area*/
            unsure = true;
        } else if(ka == 2 || kb == 2 || (ka != 0 && ka == kb)) { /*no limit, or inf - inf*/
            none = true;
        } else if(ka != 0 || kb != 0) { /*one end runs off and so does the piece, F(b) - F(a) with the sign that comes out*/
            if((ka != 0 ? -ka : kb) > 0)
                up = true;
            else
                down = true;
        } else {
            total = ast_MakeBinary(OP_ADD, total == NULL ? ast_MakeInt(0) : total, ast_MakeBinary(OP_ADD, ast_Copy(hi), ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(lo))));
        }
        ast_Cleanup(lo);
        ast_Cleanup(hi);
    }
    domain_free(&d);
    if(F == NULL || unsure || pcas_cancelled) {
        ast_Cleanup(F);
        ast_Cleanup(total);
        return NULL;
    }
    ast_Cleanup(F);
    if(none || (up && down)) {
        ast_Cleanup(total);
        return ast_MakeSymbol(SYM_DNE);
    }
    if(up || down) {
        ast_Cleanup(total);
        return up ? ast_MakeSymbol(SYM_INF) : ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_MakeSymbol(SYM_INF));
    }
    simplify(total, SIMP_ALL);
    return total;
}

/*integral(f, x, lo, hi) with f taken, the rest copied*/
static pcas_ast_t *integral_between(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t *lo, pcas_ast_t *hi) {
    pcas_ast_t *I = ast_MakeOperator(OP_INTEGRAL);

    if(I == NULL) {
        ast_Cleanup(f);
        return NULL;
    }
    ast_ChildAppend(I, f);
    ast_ChildAppend(I, ast_Copy(x));
    ast_ChildAppend(I, ast_Copy(lo));
    ast_ChildAppend(I, ast_Copy(hi));
    if(ast_ChildLength(I) != 4) { /*a copy that couldn't be made*/
        ast_Cleanup(I);
        return NULL;
    }
    return I;
}

/*an integral from a to b with an |u| in it, a term or a constant multiple at a time, and a from b to a the other way round. true when e became that*/
static bool abs_linear(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *lo = ast_ChildGet(e, 2), *hi = ast_ChildGet(e, 3), *sum, *c, *rest, *t;
    double a, b;

    if(!has_operator(f, OP_ABS) || x->type != NODE_SYMBOL)
        return false;
    if(isoptype(f, OP_ADD)) {
        if((sum = ast_MakeOperator(OP_ADD)) == NULL)
            return false;
        for(t = ast_ChildGet(f, 0); t != NULL; t = t->next)
            ast_ChildAppend(sum, integral_between(ast_Copy(t), x, lo, hi));
        replace_node(e, sum);
        return true;
    }
    if(isoptype(f, OP_MULT) && (c = constant_part(f, x, &rest)) != NULL)
        sum = ast_MakeBinary(OP_MULT, c, integral_between(rest, x, lo, hi));
    else if(approx_double(lo, &a) && approx_double(hi, &b) && a > b)
        sum = ast_MakeBinary(OP_MULT, ast_MakeInt(-1), integral_between(ast_Copy(f), x, hi, lo));
    else
        return false;
    if(sum == NULL) /*oom*/
        return false;
    replace_node(e, sum);
    return true;
}

/*integral(|q|, x, a, b), q a polynomial of degree 2 up with numbers for a and b: cut at the roots of q inside (a, b), a piece each of q or -q by the sign in the middle of it. true when e became that sum*/
static bool abs_pieces(pcas_ast_t *e) {
    pcas_ast_t *f = ast_ChildGet(e, 0), *x = ast_ChildGet(e, 1), *q, *qs, *roots[SOLVE_MAX], *cut[SOLVE_MAX + 2], *sum, *piece, *g;
    double a, b, r, mid, v, last;
    int n, k, cuts = 0, i;

    if(!isoptype(f, OP_ABS) || x->type != NODE_SYMBOL)
        return false;
    q = ast_ChildGet(f, 0);
    if(poly_degree(q, x->op.symbol, NULL) < 2 || !approx_double(ast_ChildGet(e, 2), &a) || !approx_double(ast_ChildGet(e, 3), &b) || !(a < b))
        return false;
    memset(roots, 0, sizeof roots);
    if((qs = ast_Copy(q)) == NULL)
        return false;
    n = solve(qs, x->op.symbol, roots);
    ast_Cleanup(qs);
    if(n < 0) /*every value is a root, or it can't tell*/
        return false;
    cut[cuts++] = ast_Copy(ast_ChildGet(e, 2));
    last = a;
    for(k = 0; k < n; k++) { /*smallest first*/
        if(approx_double(roots[k], &r) && r > last && r < b) {
            cut[cuts++] = roots[k];
            last = r;
        } else {
            ast_Cleanup(roots[k]);
        }
    }
    cut[cuts++] = ast_Copy(ast_ChildGet(e, 3));
    sum = ast_MakeOperator(OP_ADD);
    for(i = 0; sum != NULL && i + 1 < cuts; i++) {
        approx_double(cut[i], &mid);
        approx_double(cut[i + 1], &v);
        mid = (mid + v) / 2;
        if(!number_at(q, x, mid, &v)) {
            ast_Cleanup(sum);
            sum = NULL;
            break;
        }
        g = ast_Copy(q);
        if(g == NULL) {
            ast_Cleanup(sum);
            sum = NULL;
            break;
        }
        piece = integral_between(v < 0 ? ast_MakeBinary(OP_MULT, ast_MakeInt(-1), g) : g, x, cut[i], cut[i + 1]);
        ast_ChildAppend(sum, piece);
    }
    for(i = 0; i < cuts; i++)
        ast_Cleanup(cut[i]);
    if(sum == NULL)
        return false;
    replace_node(e, sum);
    return true;
}

bool eval_integral_nodes(pcas_ast_t *e) {
    pcas_ast_t *c, *F, *G;
    bool changed = false;

    if(pcas_cancelled || e->type != NODE_OPERATOR)
        return false;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        changed |= eval_integral_nodes(c);
    if(isoptype(e, OP_INTEGRAL) && ast_ChildLength(e) == 4 && ast_Compare(ast_ChildGet(e, 2), ast_ChildGet(e, 3))) { /*from a to a, whatever f is*/
        replace_node(e, ast_MakeInt(0));
        return true;
    }
    if(!isoptype(e, OP_INTEGRAL) || ast_ChildGet(e, 1)->type != NODE_SYMBOL || (ast_ChildLength(e) != 2 && ast_ChildLength(e) != 4))
        return changed;
    if(ast_ChildLength(e) == 4 && !defined_between(e)) { /*a hole at an end or inside, or an infinite bound*/
        if((G = improper(e)) == NULL)
            return changed;
        replace_node(e, G);
        return true;
    }
    if(ast_ChildLength(e) == 4 && symmetric_bounds(e) && (G = without_odd_terms(ast_ChildGet(e, 0), ast_ChildGet(e, 1))) != NULL) {
        if(is_ast_int(G, 0)) { /*all of it was odd*/
            ast_Cleanup(G);
            replace_node(e, ast_MakeInt(0));
            return true;
        }
        replace_node(ast_ChildGet(e, 0), G);
        changed = true;
    }
    if(ast_ChildLength(e) == 4 && (abs_linear(e) || abs_pieces(e))) {
        eval_integral_nodes(e); /*each piece on its own*/
        return true;
    }
    if((F = integral_of(e, NULL)) == NULL)
        return changed;
    if(ast_ChildLength(e) == 4 && jumps_between(F, ast_ChildGet(e, 1), ast_ChildGet(e, 2), ast_ChildGet(e, 3))) {
        ast_Cleanup(F);
        return changed;
    }
    if(ast_ChildLength(e) == 4 && (F = between(e, F, NULL)) == NULL)
        return changed;
    simplify(F, SIMP_ALL);
    open_inverse_multiples(F); /*the simplify puts 2 sin(u) cos(u) next to sin(2u)*/
    halve_logs(F);
    replace_node(e, F);
    return true;
}

static bool improper_steps(pcas_ast_t *I, steps_t *out);

/*from -inf to inf with f defined everywhere: split at 0, each half is a page of its own under the line that splits. false for the rest*/
static bool improper_both(pcas_ast_t *I, steps_t *out) {
    pcas_ast_t *f = ast_ChildGet(I, 0), *x = ast_ChildGet(I, 1), *pa = ast_ChildGet(I, 2), *pb = ast_ChildGet(I, 3);
    pcas_ast_t *zero = ast_MakeInt(0), *I1, *I2, *r1, *r2, *res;
    domain_t d;
    bool ok;
    int head;

    if(inf_sign(pa) >= 0 || inf_sign(pb) <= 0 || x->type != NODE_SYMBOL || zero == NULL || !domain(f, x->op.symbol, &d)) {
        ast_Cleanup(zero);
        return false;
    }
    ok = !d.empty && !d.partial && d.nholes == 0 && d.lower == NULL && d.upper == NULL;
    domain_free(&d);
    I1 = ok ? integral_between(ast_Copy(f), x, pa, zero) : NULL;
    I2 = ok ? integral_between(ast_Copy(f), x, zero, pb) : NULL;
    r1 = I1 != NULL ? improper(I1) : NULL;
    r2 = I2 != NULL ? improper(I2) : NULL;
    res = r1 != NULL && r2 != NULL ? improper(I) : NULL;
    ok = res != NULL && !pcas_cancelled;
    if(ok) {
        steps_rule(steps_expr(out, ast_Copy(I)), "improper, split at 0");
        steps_expr(out, ast_MakeBinary(OP_ADD, ast_Copy(I1), ast_Copy(I2)));
        head = out->n - 1;
        steps_in(out);
        ok = improper_steps(I1, out) && improper_steps(I2, out);
        steps_out(out);
        if(ok) {
            steps_rule(&out->line[head], "each end on its own");
            steps_rule(steps_expr(out, ast_MakeBinary(OP_ADD, ast_Copy(r1), ast_Copy(r2))), "add the halves");
            ok = steps_expr(out, ast_Copy(res)) != NULL && !pcas_cancelled;
        }
        if(ok)
            steps_shown(out);
    }
    ast_Cleanup(zero);
    ast_Cleanup(I1);
    ast_Cleanup(I2);
    ast_Cleanup(r1);
    ast_Cleanup(r2);
    ast_Cleanup(res);
    return ok;
}

/*one bad end (infinite, or a number f isnt defined at), f fine up to it: integral up to t, F(t) - F(a), the limit. two infinite ends go to improper_both. false for a hole inside or both ends bad*/
static bool improper_steps(pcas_ast_t *I, steps_t *out) {
    pcas_ast_t *f = ast_ChildGet(I, 0), *x = ast_ChildGet(I, 1), *pa = ast_ChildGet(I, 2), *pb = ast_ChildGet(I, 3);
    pcas_ast_t *t, *J, *F, *Ft, *Fc, *res, *bounded, *diff, *far;
    int lo_inf = inf_sign(pa) != 0, hi_inf = inf_sign(pb) != 0, up, dir = 0, head, i;
    double a = -1e300, b = 1e300, h, v, bad_at = 0;
    domain_t d;
    bool ok;

    if(lo_inf && hi_inf)
        return improper_both(I, out);
    if(x->type != NODE_SYMBOL || (!lo_inf && !approx_double(pa, &a)) || (!hi_inf && !approx_double(pb, &b)))
        return false;
    if(lo_inf || hi_inf) {
        up = hi_inf;
    } else { /*two numbers, the end f isn't defined at is the bad one*/
        bool lo_bad = !number_at(f, x, a, &v), hi_bad = !number_at(f, x, b, &v);

        if(lo_bad == hi_bad)
            return false;
        up = hi_bad;
        dir = up ? -1 : 1;
        bad_at = up ? b : a;
    }
    if(!domain(f, x->op.symbol, &d))
        return false;
    ok = !d.empty && !d.partial && (d.lower == NULL || (approx_double(d.lower, &h) && h <= a + 1e-9)) && (d.upper == NULL || (approx_double(d.upper, &h) && h >= b - 1e-9));
    for(i = 0; ok && i < d.nholes; i++) /*a hole on the way, the integral comes in pieces. one at the bad end is fine*/
        ok = !has_symbol(d.holes[i], SYM_N) && approx_double(d.holes[i], &h) && (h < a - 1e-9 || h > b + 1e-9 || (dir != 0 && fabs(h - bad_at) < 1e-9));
    domain_free(&d);
    if(!ok || (res = improper(I)) == NULL)
        return false;
    far = up ? pb : pa;
    t = ast_MakeSymbol(x->op.symbol == SYM_T ? SYM_U : SYM_T);
    J = integral(ast_Copy(f), x);
    bounded = up ? integral_between(ast_Copy(f), x, pa, t) : integral_between(ast_Copy(f), x, t, pb);
    if(t == NULL || J == NULL || bounded == NULL) { /*oom*/
        ast_Cleanup(res);
        ast_Cleanup(t);
        ast_Cleanup(J);
        ast_Cleanup(bounded);
        return false;
    }
    steps_rule(steps_expr(out, ast_Copy(I)), "improper, a limit at the end");
    steps_expr(out, lim(bounded, t, far, dir));
    ast_Cleanup(bounded);
    head = out->n - 1; /*its rule goes on this line, the working goes under it*/
    steps_in(out);
    F = integral_of(J, out);
    steps_out(out);
    ast_Cleanup(J);
    if(F == NULL || pcas_cancelled || out->n >= STEPS_MAX - 3) {
        ast_Cleanup(F);
        ast_Cleanup(res);
        ast_Cleanup(t);
        return false;
    }
    steps_rule(&out->line[head], up ? "int f dx = F(t) - F(a)" : "int f dx = F(b) - F(t)");
    Ft = ast_Copy(F);
    Fc = ast_Copy(F);
    if(Ft != NULL && Fc != NULL) {
        substitute(Ft, x, t);
        substitute(Fc, x, up ? pa : pb);
    }
    diff = up ? ast_MakeBinary(OP_ADD, Ft, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), Fc)) : ast_MakeBinary(OP_ADD, Fc, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), Ft));
    ast_Cleanup(F);
    steps_expr(out, lim(diff, t, far, dir));
    ast_Cleanup(diff);
    ast_Cleanup(t);
    steps_rule(&out->line[out->n - 1], "the limit at the end");
    if(steps_expr(out, res) == NULL || pcas_cancelled) /*page full, it would end without the answer*/
        return false;
    steps_shown(out);
    return true;
}

bool steps_integral(pcas_ast_t *I, steps_t *out) {
    pcas_ast_t *F, *done;
    int k = ast_ChildLength(I);
    step_t *l;
    bool ok;

    out->n = 0;
    if(isoptype(I, OP_INTEGRAL) && k == 4 && ast_ChildGet(I, 1)->type == NODE_SYMBOL && !defined_between(I)) { /*improper*/
        ok = improper_steps(I, out);
        if(!ok)
            steps_free(out); /*improper_steps leaves its lines to this*/
        return ok;
    }
    if(!isoptype(I, OP_INTEGRAL) || ast_ChildGet(I, 1)->type != NODE_SYMBOL || (k != 2 && k != 4)
       || (F = integral_of(I, out)) == NULL) {
        steps_free(out);
        return false;
    }
    if(k == 4 && jumps_between(F, ast_ChildGet(I, 1), ast_ChildGet(I, 2), ast_ChildGet(I, 3))) {
        ast_Cleanup(F);
        steps_free(out);
        return false;
    }
    if(k == 4) {
        F = between(I, F, out);
    } else if((done = ast_Copy(F)) != NULL) { /*tidied if that changes it, then + C*/
        simplify(done, SIMP_ALL);
        if(!ast_Compare(done, F))
            steps_expr(out, ast_Copy(done));
        if(out->n > 0)
            steps_rule(&out->line[out->n - 1], "+ C");
        simplify_canonical_form(done, CANONICAL_ALL); /*what the rest of the lines get from steps_shown*/
        if((l = steps_expr(out, ast_MakeBinary(OP_ADD, done, ast_MakeSymbol(SYM_C)))) != NULL)
            l->as_is = true; /*the canonical form puts C first*/
        else {
            ast_Cleanup(F); /*page full, it would end without the answer*/
            F = NULL;
        }
    }
    if(F == NULL || pcas_cancelled) {
        ast_Cleanup(F);
        steps_free(out);
        return false;
    }
    ast_Cleanup(F);
    steps_shown(out);
    return true;
}
