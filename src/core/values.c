#include "values.h"
#include "form.h"
#include "names.h"
#include "numval.h"

#include "engine/ast.h"
#include "engine/cas/cas.h"

#include <string.h>

/* put the plain number first in a root's sum (or the top of its fraction) so
   (-3 - 2sqrt(6))/5, (-3 + 2sqrt(6))/5 read as a pair. the layout keeps the
   order of same-degree terms, so just moving it in the tree is enough (i think) */
static void number_first(pcas_ast_t *e) {
    pcas_ast_t *k;
    unsigned i = 0;

    if(isoptype(e, OP_DIV))
        e = ast_ChildGet(e, 0);
    if(!isoptype(e, OP_ADD))
        return;
    for(k = ast_ChildGet(e, 0); k != NULL; k = k->next, i++) {
        if(k->type == NODE_NUMBER && i > 0) {
            ast_ChildInsert(e, ast_ChildRemoveIndex(e, i), 0);
            return;
        }
    }
}

#define RADICALS_MAX 15 /* past this comdenom takes minutes (cubic roots squared and added) */

static int radicals(pcas_ast_t *e) {
    pcas_ast_t *c;
    int n = 0;

    if(e == NULL || e->type != NODE_OPERATOR)
        return 0;
    if(isoptype(e, OP_ROOT))
        n = 1;
    else if(isoptype(e, OP_POW)) {
        pcas_ast_t *exp = ast_ChildGet(e, 1);

        if(exp != NULL && (exp->type != NODE_NUMBER || !mp_rat_is_integer(exp->op.num)))
            n = 1;
    }
    for(c = e->op.operator.base; c != NULL; c = c->next)
        n += radicals(c);
    return n;
}

/* 7 digits, for an integral with no antiderivative */
ans_t *numeric_value_ans(double v) {
    char text[40];

    num_text(v, 7, text);
    strcat(text, " (numeric)");
    return ans_text(text, 0);
}

/* one answer value, over one denominator, number first. the trig families stay
   as a sum, pi/6 + 2pi n reads better than (12pi n + pi)/6 */
ans_t *value_ans(pcas_ast_t *v) {
    if(v == NULL)
        return ans_expr(NULL, false); /* out of memory upstream, flags it */
    if(radicals(v) > RADICALS_MAX && !has_symbol(v, SYM_N)) {
        ans_t *row = ans_row(0);

        approx(v);
        simplify(v, SIMP_BASIC | SIMP_EVAL);
        ans_add(row, ans_expr(ast_Copy(v), true));
        ans_add(row, ans_space(2));
        ans_add(row, ans_text("(numeric)", 0));
        return row;
    }
    if(!has_symbol(v, SYM_N))
        comdenom(v, false);
    simplify_canonical_form(v, form_canon());
    if(form_get() == FORM_DECIMAL) {
        approx(v);
        simplify(v, SIMP_BASIC | SIMP_EVAL);
    }
    number_first(v);
    return ans_expr(ast_Copy(v), false);
}

static void add_values(ans_t *row, pcas_ast_t **v, int n) {
    int i;

    for(i = 0; i < n; i++) {
        if(i > 0) {
            ans_add(row, ans_text(",", 0));
            ans_add(row, ans_space(2));
        }
        ans_add(row, value_ans(v[i]));
    }
}

/* -5, 6 */
ans_t *values_ans(pcas_ast_t **v, int n) {
    ans_t *row = ans_row(0);

    add_values(row, v, n);
    return row;
}

/* x = -5, 6 */
ans_t *solutions_ans(char var, pcas_ast_t **roots, int n) {
    char one[2];
    ans_t *row = ans_row(0);

    ans_add(row, ans_text(names_shown(var, one), 0));
    ans_add(row, ans_space(1));
    ans_add(row, ans_text("=", 0));
    ans_add(row, ans_space(1));
    add_values(row, roots, n);
    return row;
}

/* ( a, b ) */
ans_t *point_ans(pcas_ast_t *x, pcas_ast_t *y) {
    ans_t *row = ans_row(0);

    ans_add(row, ans_text("(", 0));
    ans_add(row, value_ans(x));
    ans_add(row, ans_text(",", 0));
    ans_add(row, ans_space(2));
    ans_add(row, value_ans(y));
    ans_add(row, ans_text(")", 0));
    return row;
}

/* "vertical    x = -2, 2", one line of an asym() answer. takes the values */
ans_t *labelled_ans(const char *label, ans_t *values) {
    ans_t *row = ans_row(0);

    ans_add(row, ans_text(label, 0));
    ans_add(row, ans_space(3));
    ans_add(row, values);
    return row;
}
