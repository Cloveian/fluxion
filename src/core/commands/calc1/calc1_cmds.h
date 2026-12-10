#ifndef FLUXION_CALC1_CMDS_H
#define FLUXION_CALC1_CMDS_H

#include <stdbool.h>

#include "core/answer.h"
#include "engine/ast.h"

/* what calc1_run hands a command once the pieces are read */
typedef struct {
    pcas_ast_t **a; /* the pieces, parsed and simplified */
    Symbol var;
    char shown;
    const char **message;
} calc1_job_t;

/* one command, its row is at the bottom of its own file */
typedef struct {
    const char *name, *usage;
    int least, most;
    int parsed; /* leading pieces that are expressions, 3 taylor, 2 tangent normal subst, 1 the rest */
    int steps; /* the STEPS_ kind of its page */
    ans_t *(*calc)(calc1_job_t *job);
    void (*raw)(char **piece, int n); /* implicit cuts and answers on its own, NULL for the rest */
    const char *(*raw_work)(char **piece, int n, pcas_ast_t **a); /* and opens its steps page, what to say when it can't */
    const char *(*order)(pcas_ast_t **a, int *order); /* taylor checks its order for the steps page, what's wrong or NULL */
} calc1_cmd_t;

extern const calc1_cmd_t calc1_tangent_cmd, calc1_critical_cmd, calc1_extrema_cmd, calc1_inflect_cmd, calc1_implicit_cmd,
    calc1_increasing_cmd, calc1_taylor_cmd, calc1_normal_cmd, calc1_subst_cmd;

/* the roots of f = 0 and how many, a message when there's no list of them */
int calc1_zeros_of(pcas_ast_t *f, Symbol var, pcas_ast_t **roots, const char **message);
/* holes of d = f' that f is defined at, added to roots in order, returns the new count */
int calc1_add_holes(pcas_ast_t *f, pcas_ast_t *d, Symbol var, pcas_ast_t **roots, int k);

/* the points where f' = 0 and changes sign (f'' for inflection), a line each */
ans_t *calc1_turning_points(pcas_ast_t *f, Symbol var, bool inflection, const char **message);

#endif
