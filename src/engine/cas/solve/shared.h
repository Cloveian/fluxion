#ifndef SOLVE_SHARED_H
#define SOLVE_SHARED_H

#include "../cas.h"

#include <math.h>

/* what more than one of the files in here uses, the solve_ is cuz the whole engine is one C namespace */

#define SIMP_SOLVE (SIMP_NORMALIZE | SIMP_COMMUTATIVE | SIMP_RATIONAL | SIMP_EVAL | SIMP_LIKE_TERMS)
/*no identity passes in here, solve doesnt need them and theyre the slow ones*/

typedef struct {
    int deg;
    pcas_ast_t *c[3];   /*coefficients of var^0, var^1, var^2; NULL = 0*/
    pcas_ast_t *lead;   /*coefficient of var^deg, whatever deg is (asym wants it)*/
    bool numeric;       /*every coefficient (all degrees) is a number*/
} coefs_t;

bool has_symbol(const pcas_ast_t *e, Symbol s);
bool solve_is_zero(pcas_ast_t *e);
pcas_ast_t *solve_cbrt_surd(mp_small a, mp_small b, mp_small m, mp_small d);
pcas_ast_t *rest_of(pcas_ast_t *e, pcas_ast_t *skip, OperatorType op);
bool whole_number(pcas_ast_t *e, mp_small *n);
pcas_ast_t *approx_number(pcas_ast_t *e);
bool approx_double(pcas_ast_t *e, double *v);
int solve_ex(pcas_ast_t *expr, Symbol var, pcas_ast_t **out, bool complex);
bool solve_algebraic(pcas_ast_t *e);
void solve_coefs_free(coefs_t *p);
bool solve_read_poly(pcas_ast_t *e, Symbol var, coefs_t *p);
pcas_ast_t *solve_coef(coefs_t *p, int k);
bool solve_coef_small(coefs_t *p, int i, long *v);
bool solve_coef_rat(pcas_ast_t *e, mp_rat r);
void solve_clear_denominators(pcas_ast_t **e);
pcas_ast_t *solve_linear_root(coefs_t *p);
pcas_ast_t *solve_quadratic_root(mp_rat mid, mp_rat q, int sign);
int solve_add_root(pcas_ast_t **out, int n, pcas_ast_t *r);
int solve_solve_quadratic(coefs_t *p, pcas_ast_t **out, int n, bool complex);
int solve_solve_quadratic_sym(coefs_t *p, pcas_ast_t **out, int n);
bool solve_mul_small(mp_small a, mp_small b, mp_small *out);
mp_small solve_take_powers(mp_small *m, int k);
bool solve_root_parts(mp_rat r, int k, mp_small *front, mp_small *m, mp_small *d);
pcas_ast_t *solve_root_rat(mp_rat r, int k);
int solve_solve_factor(pcas_ast_t *f, Symbol var, pcas_ast_t **out, int n, bool complex);
bool solve_nth_roots(pcas_ast_t *p, int n, pcas_ast_t **out);
int solve_isolate(pcas_ast_t *e, Symbol var, pcas_ast_t **out, bool complex);
pcas_ast_t *turns_of(int k);
pcas_ast_t *solve_at_n(pcas_ast_t *root, pcas_ast_t *sym, int k);
int solve_drop_undefined(pcas_ast_t **out, int n);
bool solve_half_power(pcas_ast_t *e);
int solve_checks_out(pcas_ast_t *expr, Symbol var, pcas_ast_t *root, bool exact);
bool solve_has_root_of(pcas_ast_t *e, Symbol var);
bool solve_near_zero(pcas_ast_t *v);
void solve_clear_roots(pcas_ast_t **out);
int solve_keep_checked(pcas_ast_t *expr, Symbol var, pcas_ast_t **out, int n, bool logs);
bool bottom_zero(pcas_ast_t *e, Symbol var, pcas_ast_t *root);
int solve_solve_root_away(pcas_ast_t *e, pcas_ast_t *expr, Symbol var, pcas_ast_t **out, bool complex);
int solve_solve_fraction_powers(pcas_ast_t *e, pcas_ast_t *expr, Symbol var, pcas_ast_t **out);
int solve_solve_exp_bases(pcas_ast_t *e, pcas_ast_t *expr, Symbol var, pcas_ast_t **out, bool complex);
int solve_solve_logs(pcas_ast_t *e, pcas_ast_t *expr, Symbol var, pcas_ast_t **out, bool complex);
int solve_log_base(pcas_ast_t *e, pcas_ast_t *expr, Symbol var, pcas_ast_t **out);
pcas_ast_t *solve_atom_of(pcas_ast_t *e, Symbol var);
bool solve_swap_atom(pcas_ast_t *e, pcas_ast_t *g, Symbol var, Symbol u);
pcas_ast_t *solve_smaller_base(pcas_ast_t *e, Symbol var, pcas_ast_t *cur);
int solve_solve_trig_tan(pcas_ast_t *e, pcas_ast_t *expr, Symbol var, pcas_ast_t **out);
int solve_solve_double_angle(pcas_ast_t *e, Symbol var, pcas_ast_t **out, bool complex);
int solve_solve_sin_cos(pcas_ast_t *e, Symbol var, pcas_ast_t **out, bool complex);
int solve_solve_trig_ratio(pcas_ast_t *e, Symbol var, pcas_ast_t **out, bool complex);

#endif
