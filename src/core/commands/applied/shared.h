#ifndef FLUXION_APPLIED_SHARED_H
#define FLUXION_APPLIED_SHARED_H

#include <stdbool.h>

#include "core/answer.h"
#include "core/work.h"
#include "engine/ast.h"
#include "engine/cas/steps.h"

/* what more than one of the applied commands uses, the applied_ is cuz the whole app is one C namespace */

#define ARGS_MAX 7

#define scratch (*work_scratch()) /* working of one limit / integral / equation on its way onto the page, the one spare page work.c keeps */

extern steps_t *applied_rec;
extern bool applied_rec_flat;
extern const char *applied_rec_message;
extern int applied_rec_base;

bool applied_has_op(pcas_ast_t *e, OperatorType op);
pcas_ast_t *applied_integral_of(pcas_ast_t *f, Symbol var, pcas_ast_t *a, pcas_ast_t *b);
bool applied_between(double v, double lo, double hi);
int applied_roots_between(pcas_ast_t *d, Symbol var, bool bounded, double lo, double hi, pcas_ast_t **roots);
void applied_put(ans_t *out, const char *message, unsigned long ms);
bool applied_integrals_under(steps_t *st, pcas_ast_t **found, int n);
ans_t *applied_integral_answer(const char *label, pcas_ast_t *e, const char **message);
pcas_ast_t *applied_midpoint(pcas_ast_t *p, pcas_ast_t *q);
bool applied_bound(pcas_ast_t *e, double *v);
pcas_ast_t *applied_gap_point(pcas_ast_t *p, pcas_ast_t *q);
pcas_ast_t *applied_typed_minus(pcas_ast_t *a, pcas_ast_t *b);
bool applied_derivative_lines(steps_t *st, pcas_ast_t *f, pcas_ast_t *at, Symbol var);
bool applied_point_lines(steps_t *st, pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **cand, pcas_ast_t **y, int from, int n);

#endif
