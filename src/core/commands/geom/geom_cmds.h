#ifndef FLUXION_GEOM_CMDS_H
#define FLUXION_GEOM_CMDS_H

#include <stdbool.h>

#include "core/answer.h"
#include "engine/ast.h"

#define ARGS_MAX 4

/* calc fills e and f (or a message), answer turns them into the history line */
typedef struct {
    pcas_ast_t **a;
    pcas_ast_t *e, *f;
    const char *message;
} geom_job_t;

/* one command, its row is at the bottom of its own file */
typedef struct {
    const char *name, *usage;
    int args;
    void (*calc)(geom_job_t *job);
    ans_t *(*answer)(geom_job_t *job);
} geom_cmd_t;

extern const geom_cmd_t geom_slope_cmd, geom_dist_cmd, geom_mid_cmd, geom_par_cmd, geom_perp_cmd;

#endif
