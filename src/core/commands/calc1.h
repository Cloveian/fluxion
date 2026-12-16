#ifndef FLUXION_CALC1_H
#define FLUXION_CALC1_H

#include <stdbool.h>
#include "core/answer.h"
#include "engine/ast.h"

/* tangent( critical( extrema( inflect( increasing( taylor(, calc 1 on top of the derivative and solve. true if cmd
   was one of these, and then the answer (or a message) is already pushed. src is cut up at the commas */
bool calc1_run(const char *cmd, char *src);

/* d/dvar of f, times over. NULL on oom or cancelled */
pcas_ast_t *derive(pcas_ast_t *f, Symbol var, int times);

/* f'(a) worked out. NULL on oom, or with a message when f or f' is undefined at a */
pcas_ast_t *slope_at(pcas_ast_t *f, Symbol var, pcas_ast_t *a, const char **message);

/* f with v put in for var, worked out */
pcas_ast_t *value_at(pcas_ast_t *f, Symbol var, pcas_ast_t *v);

/* the holes of d (a derivative of f) that f is defined at, |x| and x^(2/3) at 0, put in roots in order. new count back */
int calc1_add_holes(pcas_ast_t *f, pcas_ast_t *d, Symbol var, pcas_ast_t **roots, int k);

/* var -> a from one side (-1 or 1), worked out. a limit node when it doesn't come out */
pcas_ast_t *limit_at(pcas_ast_t *f, Symbol var, pcas_ast_t *a, int side);

/* r a thousandth to one side (side is -1 or 1), not worked out */
pcas_ast_t *beside(pcas_ast_t *r, int side);

/* equal to about 9 digits, relative once past 1 */
bool numbers_same(double a, double b);

/* a value that came out: no infinity or DNE in it, letters are fine */
bool value_finite(pcas_ast_t *e);

/* p and q the same value, numbers by numbers_same and anything with letters when their *dih*ference is 0 */
bool values_same(pcas_ast_t *p, pcas_ast_t *q);

/* the answer under a continuity answer. NULL left, right or at say undefined, verdict is the last line */
ans_t *limits_ans(pcas_ast_t *left, pcas_ast_t *right, pcas_ast_t *at, const char *verdict);

/* cmd is one of this family's commands that's built in */
bool calc1_has(const char *cmd);

/* the steps page for tangent(, critical(, extremma( or inflect(, src is what's inside. NULL when it opened, or what to say */
const char *calc1_work(const char *cmd, char *src);

#endif
