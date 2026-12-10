#include "shared.h"

/*cos(3x) times a number plus a number: a trig function of something that grows keeps going round, no limit at inf*/
bool limit_keeps_going_round(pcas_ast_t *e, pcas_ast_t *var) {
    pcas_ast_t *c, *rest = NULL, *k;
    bool ok;

    if(e->type != NODE_OPERATOR || !has_symbol(e, var->op.symbol))
        return false;
    switch(optype(e)) {
    case OP_SIN: case OP_COS: case OP_TAN: case OP_SEC: case OP_CSC: case OP_COT:
        k = slope_of(ast_ChildGet(e, 0), var);
        ok = k != NULL && !has_symbol(k, var->op.symbol) && !is_ast_int(k, 0); /*3x+1 goes round at a steady rate, x^2 and sqrt(x) don't*/
        ast_Cleanup(k);
        return ok;
    case OP_ADD: case OP_MULT:
        for(c = ast_ChildGet(e, 0); c != NULL; c = c->next) {
            if(!has_symbol(c, var->op.symbol))
                continue;
            if(rest != NULL)
                return false;
            rest = c;
        }
        return rest != NULL && limit_keeps_going_round(rest, var);
    default:
        return false;
    }
}

/*0 for a sin or cos with no value at a times something going to 0 (x^2 cos(9/x)), it's stuck between -1 and 1. at inf one always is, over somthing going there too (sin(x)/x). new, NULL if not. s and l are the page, *last the line it ended on*/
pcas_ast_t *limit_squeezed(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir, steps_t *s, step_t *l, step_t **last) {
    pcas_ast_t *c, *rest, *t, *top, *out = NULL;
    bool limit_far = inf_sign(a) != 0, over = limit_far && isoptype(f, OP_DIV);

    top = over ? ast_ChildGet(f, 0) : f;
    if(over && (isoptype(top, OP_SIN) || isoptype(top, OP_COS))) {
        rest = ast_MakeBinary(OP_DIV, ast_MakeInt(1), ast_Copy(ast_ChildGet(f, 1)));
        t = limit_limit_of(rest, var, a, NULL, false, dir);
        if(t != NULL && is_ast_int(t, 0)) {
            limit_squeeze_lines(s, l, f, var, a, dir, rest, isoptype(top, OP_SIN), last);
            ast_Cleanup(rest);
            return t;
        }
        ast_Cleanup(rest);
        ast_Cleanup(t);
        return NULL;
    }
    if(!isoptype(top, OP_MULT))
        return NULL;
    for(c = ast_ChildGet(top, 0); c != NULL && out == NULL; c = c->next) {
        if((!isoptype(c, OP_SIN) && !isoptype(c, OP_COS)) || (!limit_far && limit_defined_at(c, var, a)))
            continue;
        rest = others(top, c);
        if(rest != NULL && over)
            rest = ast_MakeBinary(OP_DIV, rest, ast_Copy(ast_ChildGet(f, 1)));
        if(rest == NULL || pcas_cancelled) { /*oom, a copy short a factor would say 0 wrong*/
            ast_Cleanup(rest);
            return NULL;
        }
        t = limit_limit_of(rest, var, a, NULL, false, dir);
        if(t != NULL && is_ast_int(t, 0)) {
            out = t;
            limit_squeeze_lines(s, l, f, var, a, dir, rest, isoptype(c, OP_SIN), last);
        } else {
            ast_Cleanup(t);
        }
        ast_Cleanup(rest);
    }
    return out;
}
