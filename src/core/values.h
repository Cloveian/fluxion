#ifndef FLUXION_CORE_VALUES_H
#define FLUXION_CORE_VALUES_H

/* answer values with the form on top (core/form.h), as the answer model (answer.h) */

#include "answer.h"
#include "engine/ast.h"

/* one value over one denominator, number first. changes v, doesn't keep it */
ans_t *value_ans(pcas_ast_t *v);
ans_t *numeric_value_ans(double v); /* 1.047605 (numeric) */
ans_t *values_ans(pcas_ast_t **v, int n); /* -5, 6 */
ans_t *solutions_ans(char var, pcas_ast_t **roots, int n); /* x = -5, 6 */
ans_t *point_ans(pcas_ast_t *x, pcas_ast_t *y); /* ( a, b ) */
/* "vertical    x = -2, 2", one line of an asym() answer. takes the values */
ans_t *labelled_ans(const char *label, ans_t *values);

#endif
