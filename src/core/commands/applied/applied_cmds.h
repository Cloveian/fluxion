#ifndef FLUXION_APPLIED_CMDS_H
#define FLUXION_APPLIED_CMDS_H

#include <stdbool.h>

#include "core/answer.h"
#include "engine/ast.h"

/* what applied_run hands a command once the pieces are read. message is the command's to set when it gives NULL */
typedef struct {
    pcas_ast_t **a; /* the pieces, parsed */
    int parsed;
    Symbol var;
    char axis; /* X or Y, volume's */
    const char **message;
} applied_job_t;

/* when a letter on the end is the variable */
typedef enum {
    LETTER_FULL, /* only with all the pieces there */
    LETTER_AREA, /* area has two forms, f g x and f g a b x */
    LETTER_INITIAL, /* if the last one is a letter */
    LETTER_ALWAYS
} letter_t;

/* one command, its row is at the bottom of its own file */
typedef struct {
    const char *name, *usage;
    int least, most;
    letter_t letter;
    bool two_f; /* f and g, the ends start after them */
    bool points; /* args_forms' points, off for the ones with y=c or f(a)=A pieces */
    int (*before)(char **piece, int n); /* rewrties the pieces before args_forms, NULL for none. new count */
    int (*after)(char **piece, int n, Symbol *var); /* and after it */
    const char *(*axis)(char **piece, Symbol var, char *axis); /* volume's y=c, what's wrong or NULL */
    ans_t *(*calc)(applied_job_t *job);
} applied_cmd_t;

extern const applied_cmd_t applied_average_cmd, applied_area_cmd, applied_mvt_cmd, applied_continuous_cmd, applied_volume_cmd, applied_absolute_cmd,
    applied_initial_cmd, applied_riemann_cmd, applied_linear_cmd, applied_newton_cmd, applied_definition_cmd, applied_delta_cmd,
    applied_arclength_cmd, applied_surface_cmd, applied_toint_cmd, applied_tosum_cmd;

#endif
