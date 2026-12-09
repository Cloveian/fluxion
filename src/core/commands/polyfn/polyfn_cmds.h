#ifndef FLUXION_POLYFN_CMDS_H
#define FLUXION_POLYFN_CMDS_H

#include <stdbool.h>

#include "core/answer.h"
#include "engine/ast.h"
#include "engine/cas/steps.h"

#define ARGS_MAX 12

/* what polyfn_run hands a command once the pieces are read */
typedef struct {
    pcas_ast_t **a; /* the pieces, parsed */
    int n;
    Symbol var; /* the letter on the end, x when there isn't one */
    const char **message;
} polyfn_job_t;

/* one command, its row is at the bottom of its own file */
typedef struct {
    const char *name, *usage;
    int least, most;
    int var_at; /* the piece that may be the variable, -1 for none */
    ans_t *(*calc)(polyfn_job_t *job); /* NULL for parabola */
    bool (*lines)(steps_t *st, polyfn_job_t *job); /* the steps page, NULL for none */
    void (*raw)(char *src); /* parabola cuts and answers on its own */
} polyfn_cmd_t;

extern const polyfn_cmd_t polyfn_fromroots_cmd, polyfn_inverse_cmd, polyfn_apart_cmd, polyfn_divide_cmd, polyfn_discriminant_cmd, polyfn_parabola_cmd;

/* a letter on its own (or theta), so it can be the variable */
bool polyfn_is_var(const pcas_ast_t *e);

/* e multiplied out the way expand( does it */
void polyfn_multiply_out(pcas_ast_t *e);

#endif
