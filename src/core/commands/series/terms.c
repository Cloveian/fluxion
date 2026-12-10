#if !defined(FLX_NO_SUM) || !defined(FLX_NO_PRODUCT) || !defined(FLX_NO_RADIUS)

#include "core/commands/series/shared.h"

#include "core/core.h"
#include "core/values.h"
#include "core/numval.h"
#include "core/args.h"
#include "core/commands/calc1.h"
#include "core/work.h"

#include <math.h>
#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/parser.h"
#include "engine/cas/cas.h"
#include "engine/cas/derivative.h"

/* (-1)^(2k) is 1 and (-1)^(2k+1) is -1 with k a whole number, simplify leaves them. in place */
void series_even_signs(pcas_ast_t *e, pcas_ast_t *k) {
    pcas_ast_t *c, *lead = NULL, *zero, *b;
    mp_small a, bv;

    if(e == NULL || e->type != NODE_OPERATOR)
        return;
    for(c = ast_ChildGet(e, 0); c != NULL; c = c->next)
        series_even_signs(c, k);
    if(!isoptype(e, OP_POW) || !is_ast_int(ast_ChildGet(e, 0), -1) || !has_symbol(ast_ChildGet(e, 1), k->op.symbol))
        return;
    if(poly_degree(ast_ChildGet(e, 1), k->op.symbol, &lead) != 1) {
        ast_Cleanup(lead);
        return;
    }
    zero = ast_MakeInt(0);
    b = value_at(ast_ChildGet(e, 1), k->op.symbol, zero);
    ast_Cleanup(zero);
    if(series_whole_value(lead, &a) && a % 2 == 0 && b != NULL && series_whole_value(b, &bv))
        replace_node(e, ast_MakeInt(bv % 2 == 0 ? 1 : -1));
    ast_Cleanup(lead);
    ast_Cleanup(b);
}

/* e as a whole number once simplified, false when it isn't one */
bool series_whole_value(pcas_ast_t *e, mp_small *n) {
    pcas_ast_t *c = ast_Copy(e);
    bool ok;

    if(c == NULL) /* oom */
        return false;
    simplify(c, SIMP_ALL);
    ok = whole_number(c, n);
    ast_Cleanup(c);
    return ok;
}

Symbol series_head_k; /* the sigma over the term on a sum page: k = head_lo to head_hi, 0 on a product. set by sum_value */
pcas_ast_t *series_head_lo, *series_head_hi;

/* steps page: the term with the rule on it, NULL (and nothing added) when st is NULL or a line is there alredy. rule strings stay as pointers, so literals */
step_t *series_note_term(steps_t *st, pcas_ast_t *f, const char *rule) {
    step_t *l;

    if(st == NULL || st->n > 0)
        return NULL;
    l = steps_expr(st, ast_Copy(f));
    if(l != NULL && series_head_k != 0) {
        st->sum_var = (char)series_head_k;
        st->sum_lo = ast_Copy(series_head_lo);
        st->sum_hi = ast_Copy(series_head_hi);
    }
    steps_rule(l, rule);
    return l;
}

/* the next line is left rel right (rel 0 is =, < > or l g). takes both. a NULL after just frees them */
step_t *series_note_eq(steps_t *st, step_t *after, const char *rule, pcas_ast_t *left, pcas_ast_t *right, char rel) {
    step_t *l;

    if(after == NULL) {
        ast_Cleanup(left);
        ast_Cleanup(right);
        return NULL;
    }
    if(rule != NULL)
        steps_rule(after, rule);
    l = steps_eq(st, left, right);
    if(l != NULL)
        l->eq[0].rel = rel;
    return l;
}

/* key = value as the next line, rule on the one before */
step_t *series_note_key(steps_t *st, step_t *after, const char *rule, Symbol key, pcas_ast_t *value) {
    return series_note_eq(st, after, rule, ast_MakeSymbol(key), value, 0);
}

/* the next line is just e, as it's written, with the rule on the one before. takes e */
step_t *series_note_expr(steps_t *st, step_t *after, const char *rule, pcas_ast_t *e) {
    step_t *l;

    if(after == NULL) {
        ast_Cleanup(e);
        return NULL;
    }
    steps_rule(after, rule);
    l = steps_expr(st, e);
    if(l != NULL)
        l->as_is = true;
    return l;
}

#endif
