#ifndef LIMIT_SHARED_H
#define LIMIT_SHARED_H

#include "../cas.h"
#include "../steps.h"
#include "../../parser.h"

#include <math.h>

/* what more than one file in here uses. the limit_ prefix is cuz the engine is one C namespace */

#define TRIES_MAX 6 /*cancels and l'hopitals before it gives up, (1-cos(x))/x^2 takes 2*/
#define FAR_CALLS 2000 /*far() calls one limit gets, the test limits use 405 at most*/
#define FAR_NODES 150 /*biggest function it tries, the test ones are 23 nodes and 1/(1+x^4)'s antiderivative 54*/

/*where a piece of f heads as x -> inf. FAR_FIN hands the value back, new*/
#define FAR_FIN  0
#define FAR_UP   1
#define FAR_DOWN (-1)
#define FAR_NONE 2 /*no limit, or none this can find*/

#define DEG_MAX 10000L /*n and d stay under it, so n*d < 10^8 fits the CE's 32 bit long*/

/*a degree n/d. sqrt(x^2+x) grows like x^1, sqrt(x) like x^(1/2)*/
typedef struct {
    long n, d;
} deg_t;

#define CONJUGATE_NODES 40 /*conjugates that work are 17 nodes at most, a 150 node one squares into thousands of terms*/

pcas_ast_t *limit_limit_of(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, steps_t *s, bool root, int dir);
int limit_side(pcas_ast_t *e);
pcas_ast_t *limit_real_limit(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, steps_t *s, bool root, int dir);
pcas_ast_t *limit_value_at(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a);
bool limit_has_letter(pcas_ast_t *e);
bool limit_narrow(OperatorType op);
bool limit_real(pcas_ast_t *v);
bool limit_real_beside(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir);
bool limit_defined_at(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a);
pcas_ast_t *lim(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir);
step_t *limit_step(steps_t *s, step_t *l, const char *rule, pcas_ast_t *e);
pcas_ast_t *limit_plug_in(steps_t *s, step_t *l, pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a, pcas_ast_t *v);
step_t *limit_conjugate_steps(steps_t *s, step_t *l, pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a);
void limit_squeeze_lines(steps_t *s, step_t *l, pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir, pcas_ast_t *g, bool is_sin, step_t **last);
step_t *limit_round_lines(steps_t *s, step_t *l, pcas_ast_t *f, pcas_ast_t *var);
bool limit_keeps_going_round(pcas_ast_t *e, pcas_ast_t *var);
bool limit_pole_goes_round(pcas_ast_t *e, pcas_ast_t *var, double av, int dir);
pcas_ast_t *limit_squeezed(pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a, int dir, steps_t *s, step_t *l, step_t **last);
int limit_sign_of(pcas_ast_t *v);
int limit_drop_abs(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t *a, int dir);
bool limit_has_root(pcas_ast_t *e);
int limit_far_pow(pcas_ast_t *base, pcas_ast_t *ex, pcas_ast_t *var, pcas_ast_t **v, int tries);
int limit_far(pcas_ast_t *e, pcas_ast_t *var, pcas_ast_t **v, int tries);
pcas_ast_t *limit_limit_far(pcas_ast_t *f, pcas_ast_t *var, int side, bool root);
pcas_ast_t *limit_spread(pcas_ast_t *p, pcas_ast_t *var, int n);
step_t *limit_over_power(steps_t *s, step_t *l, pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a);
int limit_term_degree(pcas_ast_t *t, pcas_ast_t *var);
pcas_ast_t *limit_term_over(pcas_ast_t *t, pcas_ast_t *var, int m);
step_t *limit_inf_lhopital(steps_t *s, step_t *l, pcas_ast_t *f, pcas_ast_t *var, pcas_ast_t *a);

#endif
