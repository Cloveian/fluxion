#include "shared.h"

bool integ_is_inverse_trig(pcas_ast_t *e) {
    return isoptype(e, OP_SIN_INV) || isoptype(e, OP_COS_INV) || isoptype(e, OP_TAN_INV);
}

/*which piece goes first as u in by parts (LIATE), 0 when it isn't one of those: 5 log, 4 inverse trig and hyperbolic, 3 a power of x, 2 sin or cos, 1 a number to the x*/
int integ_liate(pcas_ast_t *p, pcas_ast_t *x) {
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
        if(integ_is_inverse_trig(ast_ChildGet(p, 0)) && !has_symbol(ast_ChildGet(p, 1), s))
            return 4; /*asin(x)^2 too*/
        return !has_symbol(ast_ChildGet(p, 0), s) ? 1 : 0;
    default:
        return 0;
    }
}

void integ_parts_free(subs_t *subs) {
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
            rank = integ_liate(c, x);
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
    } else if(integ_liate(f, x) >= 4) {
        u = f;
        dv = ast_MakeInt(1);
    } else {
        return NULL;
    }
    if(dv == NULL)
        return NULL;

    dvd = subs->lines ? with_d(dv, x) : NULL;
    I = integ_integral(dv, x);
    depth++;
    v = I != NULL ? integ_integral_of(I, NULL) : NULL;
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
        integ_parts_free(subs);
        subs->part[0] = ast_Copy(u);
        subs->part[1] = dvd;
        subs->part[2] = with_d(du, x);
        subs->part[3] = ast_Copy(v);
    }
    uv = ast_MakeBinary(OP_MULT, ast_Copy(u), ast_Copy(v)); /*uv first, v is handed on below*/
    replace_node(e, ast_MakeBinary(OP_ADD, uv,
        ast_MakeBinary(OP_MULT, ast_MakeInt(-1), integ_integral(ast_MakeBinary(OP_MULT, v, du), x))));
    return "int u dv = uv - int v du";
}

/*by_parts_of on the integrand as it is, or as a product when the bottom is just a power of x: atan(x)/x^2 is atan(x) times x^-2. any other bottom sends it round in circles (sin(x)/(x^2-1))*/
const char *integ_by_parts(pcas_ast_t *e, subs_t *subs) {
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

/*steps: u = x, dv = e^x dx and du = dx, v = e^x folded under the by parts line. part goes to the page*/
void integ_parts_lines(steps_t *s, subs_t *subs, Symbol var) {
    int sub = var == SYM_U || var == SYM_V; /*after a substitution u is taken, so p and q*/
    Symbol u = sub ? SYM_P : SYM_U, v = sub ? SYM_Q : SYM_V;
    int i;

    steps_in(s);
    integ_eq_pair(s, ast_MakeSymbol(u), subs->part[0], ast_MakeBinary(OP_MULT, ast_MakeSymbol(SYM_D), ast_MakeSymbol(v)), subs->part[1]);
    integ_eq_pair(s, ast_MakeBinary(OP_MULT, ast_MakeSymbol(SYM_D), ast_MakeSymbol(u)), subs->part[2], ast_MakeSymbol(v), subs->part[3]);
    steps_out(s);
    for(i = 0; i < 4; i++)
        subs->part[i] = NULL;
}
