#ifndef FLUXION_APPLIED_CMDS_H
#define FLUXION_APPLIED_CMDS_H

#include <stdbool.h>

#include "core/answer.h"
#include "engine/ast.h"

/* one entry point per applied command, applied_run's ladder calls these. each gives NULL and sets message when it can't */

ans_t *applied_average(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message);
ans_t *applied_area(pcas_ast_t *f, pcas_ast_t *g, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message);
ans_t *applied_volume(pcas_ast_t *f, pcas_ast_t *g, pcas_ast_t *a, pcas_ast_t *b, pcas_ast_t *c, Symbol var, char axis, const char **message);
ans_t *applied_absolute(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message);
ans_t *applied_riemann(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, pcas_ast_t *count, pcas_ast_t *side, Symbol var, const char **message);
ans_t *applied_linear(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *x0, Symbol var, const char **message);
ans_t *applied_newton(pcas_ast_t *f, pcas_ast_t *x1, pcas_ast_t *count, Symbol var, const char **message);
ans_t *applied_definition(pcas_ast_t *f, pcas_ast_t *a, Symbol var, const char **message);
ans_t *applied_differential(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *dx, Symbol var, const char **message);
ans_t *applied_toint(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message);
ans_t *applied_tosum(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message);
ans_t *applied_curve_length(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, bool surface, const char **message);
ans_t *applied_initial(pcas_ast_t *g, int order, pcas_ast_t **c, int nc, Symbol var, const char **message);
ans_t *applied_mean_value(pcas_ast_t *f, pcas_ast_t *a, pcas_ast_t *b, Symbol var, const char **message);
ans_t *applied_continuity(pcas_ast_t *f, pcas_ast_t *a, Symbol var, const char **message);

/* applied_run's two arg cutters that live with their command */
const char *applied_side_word(const char *s);
int applied_initial_forms(char **piece, int n);

#endif
