#include "shared.h"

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
const char *integ_hyperbolic_form(pcas_ast_t *e) {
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
            integ_split_terms(e, terms, x);
            return has_sinh ? "sinh(x) = (e^x - e^(-x))/2" : "cosh(x) = (e^x + e^(-x))/2";
        }
        ast_Cleanup(terms);
    }
    simplify(g, SIMP_LIGHT);
    if(integ_over_one(g, &N, &D)) { /*one fraction, 1/(e^x+1/e^x) is e^x/(e^(2x)+1)*/
        ast_Cleanup(g);
        g = ast_MakeBinary(OP_DIV, N, D);
    } else {
        comdenom(g, false);
    }
    simplify(g, SIMP_ALL);
    replace_node(e, integ_integral(g, x));
    if(has_tanh)
        return "tanh(x) = (e^x - e^(-x))/(e^x + e^(-x))";
    return has_sinh ? "sinh(x) = (e^x - e^(-x))/2" : "cosh(x) = (e^x + e^(-x))/2";
}

/*ln(x + sqrt(x^2 + 1)) as asinh(x) and ln(x + sqrt(x^2 - 1)) as acosh(x), by parts has no way to cancel the slope of those*/
void integ_asinh_logs(pcas_ast_t *e, pcas_ast_t *x) {
    pcas_ast_t *c, *arg, *r = NULL, *q, *k;
    int i;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        integ_asinh_logs(c, x);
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
        if(isoptype(r, OP_POW) && integ_is_value(ast_ChildGet(r, 1), 1, 2))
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
void integ_bases_to_e(pcas_ast_t *e, Symbol var) {
    pcas_ast_t *c, *r;

    if(e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        integ_bases_to_e(c, var);
    if(isoptype(e, OP_POW) && ast_ChildLength(e) == 2 && ast_ChildGet(e, 0)->type == NODE_NUMBER && has_symbol(ast_ChildGet(e, 1), var)) {
        r = ast_MakeBinary(OP_POW, ast_MakeSymbol(SYM_EULER),
                           ast_MakeBinary(OP_MULT, ast_Copy(ast_ChildGet(e, 1)), ast_MakeBinary(OP_LOG, ast_MakeSymbol(SYM_EULER), ast_Copy(ast_ChildGet(e, 0)))));
        if(r != NULL) /*out of memory leaves it as it was*/
            replace_node(e, r);
    }
}
