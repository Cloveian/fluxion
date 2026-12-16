#include "shared.h"

/*e with var = a and simplified, new. NULL once cancelled or out of memory*/
pcas_ast_t *limit_value_at(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a) {
    pcas_ast_t *v = ast_Copy(e);

    if(v == NULL)
        return NULL;
    substitute(v, var, a);
    simplify(v, SIMP_ALL);
    if(pcas_cancelled) {
        ast_Cleanup(v);
        return NULL;
    }
    return v;
}

static bool is_int_at(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a, int n) {
    pcas_ast_t *v = limit_value_at(e, var, a);
    bool is = v != NULL && is_ast_int(v, n);

    ast_Cleanup(v);
    return is;
}

/*a letter left in e, pi e i and inf aren't*/
bool limit_has_letter(pcas_ast_t *e) {
    pcas_ast_t *c;

    if(e->type == NODE_SYMBOL)
        return sym_is_variable(e->op.symbol);
    if(e->type == NODE_OPERATOR)
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
            if(limit_has_letter(c))
                return true;
    return false;
}

/*the ones only real on part of the line. sqrt(-1), ln(-3) and asin(2) aren't numbers*/
bool limit_narrow(OperatorType op) {
    switch(op) {
    case OP_POW: case OP_ROOT: case OP_LOG: case OP_SIN_INV: case OP_COS_INV:
    case OP_SEC_INV: case OP_CSC_INV: case OP_COSH_INV: case OP_TANH_INV:
        return true;
    default:
        return false;
    }
}

/*v has no letters and no i. sums, products and sin of real things are real, so only the narrow ones get
  looked at, each on its own. a decimal of all of v overlfows on a 1/e^10000 next to them*/
static bool real_node(pcas_ast_t *v) {
    pcas_ast_t *c, *b = NULL, *p = NULL;
    double d;

    if(v->type != NODE_OPERATOR)
        return true;
    for(c = ast_ChildGet(v, 0); c != NULL; c = c->next)
        if(!real_node(c))
            return false;
    if(!limit_narrow(optype(v)))
        return true;
    if(isoptype(v, OP_POW)) {
        b = ast_ChildGet(v, 0);
        p = ast_ChildGet(v, 1);
    } else if(isoptype(v, OP_ROOT)) {
        b = ast_ChildGet(v, 1);
        p = ast_ChildGet(v, 0);
    }
    /*e^10000 is real, its decimal just overflows*/
    if(b != NULL && b->type == NODE_SYMBOL && (b->op.symbol == SYM_EULER || b->op.symbol == SYM_PI))
        return true;
    /*a number to a number's power goes by the base's sign and the power's bottom. as a decimal (-1)^(1/2) took 7 s on the calc*/
    if(p != NULL)
        fold_number_divs(p);   /*the 1/2 out of the simplify is a /*/
    if(b != NULL && b->type == NODE_NUMBER && p->type == NODE_NUMBER) {
        if(mp_rat_compare_zero(b->op.num) >= 0)
            return true;
        /*x^(a/b) for a power, the n of an nth root*/
        return mp_int_is_odd(isoptype(v, OP_POW) ? mp_rat_denom_ref(p->op.num) : mp_rat_numer_ref(p->op.num));
    }
    return approx_float(v, &d);
}

/*v came out a real number. with a letter still in it there's no telling, so yes*/
bool limit_real(pcas_ast_t *v) {
    return v != NULL && !has_imaginary_node(v) && (limit_has_letter(v) || real_node(v));
}

/*just the numbers folded, a full simplify of sqrt(-1) takes the long way to i*/
static bool real_at(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a) {
    pcas_ast_t *v = ast_Copy(e);
    bool is;

    if(v != NULL) {
        substitute(v, var, a);
        simplify(v, SIMP_EVAL);
    }
    is = !pcas_cancelled && limit_real(v);
    ast_Cleanup(v);
    return is;
}

/*every piece of e that's only real on part of the line is real at a. the pieces, not all of e, a big e^(1/x)
  next to them overflows as a decimal*/
static bool parts_real_at(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a) {
    pcas_ast_t *c;

    if(e->type != NODE_OPERATOR || !has_symbol(e, var->op.symbol))
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(!parts_real_at(c, var, a))
            return false;
    return !limit_narrow(optype(e)) || real_at(e, var, a);
}

/*f is real just to one side of a, dir 1 / -1, a 10^-4 over. for a one-sided limit at a, where it
  being real at a itself doesn't say anything about the side it comes from*/
bool limit_real_beside(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir) {
    pcas_ast_t *at = ast_MakeBinary(OP_ADD, ast_Copy(a), ast_MakeBinary(OP_DIV, ast_MakeInt(dir), ast_MakeInt(10000)));
    bool is = at == NULL || parts_real_at(f, var, at);   /*oom says nothing*/

    ast_Cleanup(at);
    return is;
}

/*a value at var = a on paper: no 0 below, no ln(0) or log base 0 / 1, no 0^0 or 0^-1, no tan(pi/2). on the tree as it is, a
simplify after eats it, 0*e^(1/0) came out 0*/
bool limit_defined_at(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a) {
    pcas_ast_t *c, *v, *base, *trig;
    bool ok = true;

    if(e == NULL || pcas_cancelled) /*oom, the limit is given up on*/
        return false;
    if(e->type != NODE_OPERATOR)
        return true;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        if(!limit_defined_at(c, var, a))
            return false;
    if(!has_symbol(e, var->op.symbol))
        return true;

    switch(optype(e)) {
    case OP_DIV:
        return !is_int_at(ast_ChildGet(e, 1), var, a, 0);
    case OP_LOG:
        base = ast_ChildGet(e, 0);
        if(has_symbol(base, var->op.symbol) && (is_int_at(base, var, a, 0) || is_int_at(base, var, a, 1)))
            return false;
        return !is_int_at(ast_ChildGet(e, 1), var, a, 0) && real_at(e, var, a);
    case OP_POW:
        if(!is_int_at(ast_ChildGet(e, 0), var, a, 0)) { /*a whole power is real anywhere, x^(1/2) isn't*/
            c = ast_ChildGet(e, 1);
            return (c->type == NODE_NUMBER && mp_rat_is_integer(c->op.num)) || real_at(e, var, a);
        }
        v = limit_value_at(ast_ChildGet(e, 1), var, a);
        if(v != NULL)
            fold_number_divs(v);   /*simplify leaves the 1/2 of sqrt as a /*/
        ok = v != NULL && v->type == NODE_NUMBER && mp_rat_compare_zero(v->op.num) > 0;
        ast_Cleanup(v);
        return ok;
    case OP_TAN: case OP_SEC: case OP_COT: case OP_CSC:
        trig = ast_MakeUnary(optype(e) == OP_TAN || optype(e) == OP_SEC ? OP_COS : OP_SIN, ast_Copy(ast_ChildGet(e, 0)));
        ok = !is_int_at(trig, var, a, 0);
        ast_Cleanup(trig);
        return ok;
    default:
        return !limit_narrow(optype(e)) || real_at(e, var, a);
    }
}
