#ifndef FLUXION_TRI_CMDS_H
#define FLUXION_TRI_CMDS_H

#include <stdbool.h>

#include "core/answer.h"
#include "engine/ast.h"

#define ARGS_MAX 6

/* float like approx.c, the CE's double is a float anyway so the PC gets the same *dih*gits */
#define PI 3.14159265358979323846F
#define EPS 1e-5F

/* what tri_run hands a command once the line is cut. the command fills in message, out or e, the driver cleans up and pushes */
typedef struct {
    char **piece;
    int n;
    pcas_ast_t *a[2]; /* the command's parsed pieces, freed by the driver */
    pcas_ast_t *e; /* an answer to show as a value */
    ans_t *out; /* or one it made itself */
    const char *message;
} tri_job_t;

/* one command, its row is at the bottom of its own file */
typedef struct {
    const char *name, *usage;
    int least, most;
    void (*run)(tri_job_t *job);
} tri_cmd_t;

extern const tri_cmd_t tri_triangle_cmd, tri_amplitude_cmd, tri_pand_cmd, tri_por_cmd;

#endif
