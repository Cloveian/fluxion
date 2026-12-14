#ifndef FLUXION_INTEGRATE_SHARED_H
#define FLUXION_INTEGRATE_SHARED_H

#include "../cas.h"
#include "../steps.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

/* what more than one of the integral files uses, the integ_ is cuz the whole engine is one C namespace */

#define SUBS_MAX 6 /*u-substitutions in one integral*/
#define CANDS_MAX 8 /*pieces tried as u, each one a d/dx and a full simplify*/
#define ROUNDS_MAX 16 /*lines of rules before it gives up*/
#define ROOT_MAX 12 /*biggest n for u = x^(1/n), and half the biggest whole power of u*/

/*each u and the x thing it stands for, put back at the end*/
typedef struct {
    pcas_ast_t *u[SUBS_MAX], *g[SUBS_MAX];
    pcas_ast_t *all; /*the whole integral, U+2x cos(x^2) has a U outside f*/
    int n;
    int parts; /*integrations by parts so far*/
    pcas_ast_t *part[4]; /*u, dv, du, v of the last by parts (dv and du with their dx on), until the page has them*/
    bool lines; /*a page is being written, so part is kept*/
} subs_t;

#define PARTS_MAX 12 /*x^8 e^x needs 8, a second poly in the integrand adds more*/

#define POWER_RULE "int x^n dx = x^(n+1)/(n+1)"

#define MULTI_MAX 4 /*biggest k of sin(k x) opened up, 6x cubed took over a minute*/

#define FACTORS_MAX 6 /*different factors in a bottom taken by reduction*/

#define CYCLO_MAX 16

extern bool integ_trig_first; /*second try, completing the square and trig substitution go before u-substitution*/

void integ_split_terms(pcas_ast_t *e, pcas_ast_t *g, pcas_ast_t *x);
void integ_eq_pair(steps_t *s, pcas_ast_t *a, pcas_ast_t *b, pcas_ast_t *c, pcas_ast_t *d);
pcas_ast_t *integ_integral_of(pcas_ast_t *I, steps_t *s);
pcas_ast_t *integ_linear(pcas_ast_t *u, pcas_ast_t *x);
bool integ_is_e_power(pcas_ast_t *n);
bool integ_has_e_power(pcas_ast_t *e);
pcas_ast_t *integ_over(pcas_ast_t *F, pcas_ast_t *a);
bool integ_is_value(pcas_ast_t *e, long p, long q);
pcas_ast_t *integ_ln_abs(pcas_ast_t *u);
const char *integ_table(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **F);
pcas_ast_t *integ_integral(pcas_ast_t *f, pcas_ast_t *x);
pcas_ast_t *integ_constant_part(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **rest);
pcas_ast_t *integ_fresh(subs_t *subs);
void integ_pythagoras(pcas_ast_t *e, pcas_ast_t *other, pcas_ast_t *u);
const char *integ_usub(pcas_ast_t *e, subs_t *subs);
bool integ_is_inverse_trig(pcas_ast_t *e);
int integ_liate(pcas_ast_t *p, pcas_ast_t *x);
void integ_parts_free(subs_t *subs);
const char *integ_by_parts(pcas_ast_t *e, subs_t *subs);
void integ_parts_lines(steps_t *s, subs_t *subs, Symbol var);
const char *integ_trig_power(pcas_ast_t *e);
const char *integ_exp_trig(pcas_ast_t *e);
const char *integ_trig_reduce(pcas_ast_t *e);
const char *integ_trig_product(pcas_ast_t *e);
const char *integ_exp_trig_pow(pcas_ast_t *e);
const char *integ_product_to_sum(pcas_ast_t *e);
const char *integ_one_plus_trig(pcas_ast_t *e);
const char *integ_half_angle_root(pcas_ast_t *e);
const char *integ_multiply_out(pcas_ast_t *e);
bool integ_is_tan_family(OperatorType op);
void integ_to_sin_cos(pcas_ast_t *e, bool tan_too);
const char *integ_sin_cos_form(pcas_ast_t *e);
void integ_halve_logs(pcas_ast_t *e);
void integ_open_inverse_multiples(pcas_ast_t *e);
const char *integ_multiple_angle(pcas_ast_t *e);
const char *integ_reciprocal_pair(pcas_ast_t *e);
const char *integ_double_angle(pcas_ast_t *e);
const char *integ_sin_cos_pair(pcas_ast_t *e);
bool integ_has_inverse_trig(pcas_ast_t *e);
const char *integ_trig_sub(pcas_ast_t *e, subs_t *subs);
pcas_ast_t *integ_first_sin_cos(pcas_ast_t *e, pcas_ast_t *x, bool all);
const char *integ_pyth_rule(pcas_ast_t *e);
const char *integ_reciprocal_trig(pcas_ast_t *e);
const char *integ_tangent_sub(pcas_ast_t *e, subs_t *subs, bool half);
void integ_trig_basic(pcas_ast_t *e);
bool integ_over_one(pcas_ast_t *e, pcas_ast_t **N, pcas_ast_t **D);
const char *integ_fraction_bottom(pcas_ast_t *e);
const char *integ_long_division(pcas_ast_t *e);
const char *integ_quad_over_quad(pcas_ast_t *e);
const char *integ_letter_roots(pcas_ast_t *e);
const char *integ_letter_linear_bottom(pcas_ast_t *e);
const char *integ_letter_linear_power(pcas_ast_t *e);
const char *integ_squared_split(pcas_ast_t *e);
pcas_ast_t *integ_factor_power(pcas_ast_t *b, int p);
bool integ_split_factors(pcas_ast_t *g, Symbol var, pcas_ast_t *base[], int mult[], int max, int *nf, pcas_ast_t **scale);
const char *integ_partial_fractions(pcas_ast_t *e);
bool integ_numbers_and(pcas_ast_t *e, Symbol var);
pcas_ast_t *integ_poly_tidy(pcas_ast_t *e);
void integ_roots_over_x(pcas_ast_t *e, Symbol var); /*sqrt(1 + 1/(4x)) is sqrt(x + 1/4)/sqrt(x)*/
const char *integ_reduction(pcas_ast_t *e);
const char *integ_quadratic_power(pcas_ast_t *e);
pcas_ast_t *integ_coef_copy(pcas_ast_t *c);
bool integ_poly_split(pcas_ast_t *p, pcas_ast_t *x, pcas_ast_t *c[], int max);
const char *integ_quartic_one(pcas_ast_t *e);
const char *integ_scale_binomial(pcas_ast_t *e, subs_t *subs);
const char *integ_quartic_over_five(pcas_ast_t *e, subs_t *subs);
const char *integ_cyclotomic_minus(pcas_ast_t *e, subs_t *subs);
const char *integ_cyclotomic(pcas_ast_t *e);
const char *integ_quadratic_bottom(pcas_ast_t *e);
const char *integ_biquadratic(pcas_ast_t *e);
const char *integ_exp_pole(pcas_ast_t *e);
pcas_ast_t *integ_quad_root(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t **cq);
const char *integ_shift_square(pcas_ast_t *e, subs_t *subs);
const char *integ_quadratic_squared(pcas_ast_t *e);
const char *integ_abs_times_poly(pcas_ast_t *e);
const char *integ_hyperbolic_form(pcas_ast_t *e);
void integ_asinh_logs(pcas_ast_t *e, pcas_ast_t *x);
void integ_bases_to_e(pcas_ast_t *e, Symbol var);
int integ_parity(pcas_ast_t *f, pcas_ast_t *x);
bool integ_defined_between(pcas_ast_t *I);
bool integ_jumps_between(pcas_ast_t *F, pcas_ast_t *x, pcas_ast_t *pa, pcas_ast_t *pb);
pcas_ast_t *integ_between(pcas_ast_t *I, pcas_ast_t *F, steps_t *s);
pcas_ast_t *integ_improper(pcas_ast_t *I);
pcas_ast_t *integ_integral_between(pcas_ast_t *f, pcas_ast_t *x, pcas_ast_t *lo, pcas_ast_t *hi);
bool integ_improper_steps(pcas_ast_t *I, steps_t *out);

#endif
