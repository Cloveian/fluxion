/*Fluxion: what the steps calls turn into in a build with no steps (-DFLX_NO_STEPS), nothing is recorded and the callers' page code never runs. not in upstream PineappleCAS.*/

#include "steps.h"

#ifdef FLX_NO_STEPS

void steps_in(steps_t *s) {
    (void)s;
}

void steps_out(steps_t *s) {
    (void)s;
}

void steps_free(steps_t *s) {
    (void)s;
}

void steps_cut(steps_t *s, int n) {
    (void)s;
    (void)n;
}

void steps_shown(steps_t *s) {
    (void)s;
}

void steps_rule(step_t *l, const char *name) {
    (void)l;
    (void)name;
}

/*they take what they're given, so a caller that expected the page to keep it doesn't leak*/
step_t *steps_expr(steps_t *s, pcas_ast_t *e) {
    (void)s;
    ast_Cleanup(e);
    return NULL;
}

step_t *steps_eq(steps_t *s, pcas_ast_t *left, pcas_ast_t *right) {
    (void)s;
    ast_Cleanup(left);
    ast_Cleanup(right);
    return NULL;
}

step_t *steps_eq_typed(steps_t *s, pcas_ast_t *left, pcas_ast_t *right) {
    return steps_eq(s, left, right);
}

pcas_ast_t *steps_plug_in(pcas_ast_t *e, pcas_ast_t *x, pcas_ast_t *a) {
    (void)x;
    (void)a;
    return ast_Copy(e);
}

bool steps_append(steps_t *s, steps_t *t) {
    (void)s;
    (void)t;
    return false;
}

bool steps_derivative(pcas_ast_t *d, steps_t *out) {
    (void)d;
    (void)out;
    return false;
}

bool steps_solve(pcas_ast_t *left, pcas_ast_t *right, Symbol var, Method m, steps_t *out) {
    (void)left;
    (void)right;
    (void)var;
    (void)m;
    (void)out;
    return false;
}

bool steps_system(pcas_ast_t **eqs, int n, const Symbol *vars, steps_t *out) {
    (void)eqs;
    (void)n;
    (void)vars;
    (void)out;
    return false;
}

bool steps_expand(pcas_ast_t *e, steps_t *out) {
    (void)e;
    (void)out;
    return false;
}

bool steps_factor(pcas_ast_t *e, steps_t *out) {
    (void)e;
    (void)out;
    return false;
}

bool steps_command(int kind, pcas_ast_t *f, pcas_ast_t *a, int n, Symbol var, steps_t *out) {
    (void)kind;
    (void)f;
    (void)a;
    (void)n;
    (void)var;
    (void)out;
    return false;
}

bool steps_simplify(pcas_ast_t *e, steps_t *out) {
    (void)e;
    (void)out;
    return false;
}

bool steps_ineq(pcas_ast_t *left, pcas_ast_t *right, char rel, Symbol var, steps_t *out) {
    (void)left;
    (void)right;
    (void)rel;
    (void)var;
    (void)out;
    return false;
}

bool steps_calc(pcas_ast_t *e, steps_t *out) {
    (void)e;
    (void)out;
    return false;
}

void steps_append_tree(char *buf, unsigned size, pcas_ast_t *e) {
    (void)buf;
    (void)size;
    (void)e;
}

#ifdef COMPILE_PC
void steps_text(const steps_t *s, char *got, unsigned size) {
    (void)s;
    (void)size;
    got[0] = '\0';
}
#endif

#endif
