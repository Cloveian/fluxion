/*Fluxion: the tree helpers the steps code made first and the rest of the app calls too, so they stay when a build leaves steps out. not in upstream PineappleCAS.*/

#include "steps.h"

int steps_find(pcas_ast_t *e, OperatorType op, pcas_ast_t **d, int n) {
    pcas_ast_t *c;

    if(e->type != NODE_OPERATOR || n >= STEPS_FOUND_MAX)
        return n;
    if(isoptype(e, op)) {
        d[n] = e;
        return n + 1;
    }
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        n = steps_find(c, op, d, n);
    return n;
}

/*sqrt(8) as written*/
pcas_ast_t *sqrt_of(pcas_ast_t *v) {
    return ast_MakeBinary(OP_POW, v, ast_MakeFraction(1, 2));
}

int steps_size(const pcas_ast_t *e) {
    const pcas_ast_t *k;
    int n = 1;

    if(e->type == NODE_OPERATOR)
        for(k = e->op.operator.base; k != NULL; k = k->next)
            n += steps_size(k);
    return n;
}

pcas_ast_t *taylor_term(pcas_ast_t *c, pcas_ast_t *a, Symbol var, int k) {
    pcas_ast_t *x = ast_MakeSymbol(var), *base;

    if(k == 0) {
        ast_Cleanup(x);
        return c;
    }
    base = is_ast_int(a, 0) ? x : ast_MakeBinary(OP_ADD, x, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(a)));
    c = ast_MakeBinary(OP_MULT, c, k == 1 ? base : ast_MakeBinary(OP_POW, base, ast_MakeInt(k)));
    simplify(c, SIMP_ALL);
    return c;
}

bool steps_same(pcas_ast_t *a, pcas_ast_t *b) {
    pcas_ast_t *x = ast_Copy(a), *y = ast_Copy(b);
    bool same;

    simplify_canonical_form(x, CANONICAL_ALL);
    simplify_canonical_form(y, CANONICAL_ALL);
    same = ast_Compare(x, y);
    ast_Cleanup(x);
    ast_Cleanup(y);
    return same;
}
