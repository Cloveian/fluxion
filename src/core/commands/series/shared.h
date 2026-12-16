#ifndef FLUXION_SERIES_SHARED_H
#define FLUXION_SERIES_SHARED_H

#include <stdbool.h>

#include "core/answer.h"
#include "engine/ast.h"
#include "engine/cas/steps.h"

/* what more than one of the series files uses, the series_ is cuz the whole app is one C namespace */

#define TERMS_MAX 100 /* each one is a substitute and a simplify */

bool series_whole_value(pcas_ast_t *e, mp_small *n);
void series_even_signs(pcas_ast_t *e, pcas_ast_t *k);

extern Symbol series_head_k;
extern pcas_ast_t *series_head_lo, *series_head_hi;
step_t *series_note_term(steps_t *st, pcas_ast_t *f, const char *rule);
step_t *series_note_eq(steps_t *st, step_t *after, const char *rule, pcas_ast_t *left, pcas_ast_t *right, char rel);
step_t *series_note_key(steps_t *st, step_t *after, const char *rule, Symbol key, pcas_ast_t *value);
step_t *series_note_expr(steps_t *st, step_t *after, const char *rule, pcas_ast_t *e);

pcas_ast_t *series_step_ratio(pcas_ast_t *f, pcas_ast_t *k);
pcas_ast_t *series_limit_inf(pcas_ast_t *f, pcas_ast_t *k);
pcas_ast_t *series_infinite_sum(pcas_ast_t *f, pcas_ast_t *k, pcas_ast_t *first, const char **message, steps_t *st);

/* the commands' own entry points, series_run and series_work pick between them */
bool series_sum_run(const char *cmd, char *src);
const char *series_sum_work(const char *cmd, char *src);
void series_radius_run(char *src);
const char *series_radius_work(char *src);

#endif
