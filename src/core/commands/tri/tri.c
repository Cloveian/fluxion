#include "core/commands/tri.h"
#include "core/commands/tri/tri_cmds.h"

#include "core/core.h"
#include "core/values.h"
#include "core/args.h"

#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"

/*
    triangle(, amplitude(, pand( and por(. the line gets cut at the top level
    commas like in geom.c and each piece is parsed on its own. the triangle one
    is plain float maths, it's a numbers tool and nobody wants acos(11/14) as an
    answer. the other three stay exact
*/

/* a build leaves one out with -DFLX_NO_<NAME> */
static const tri_cmd_t *const cmds[] = {
#ifndef FLX_NO_TRIANGLE
    &tri_triangle_cmd,
#endif
#ifndef FLX_NO_AMPLITUDE
    &tri_amplitude_cmd,
#endif
#ifndef FLX_NO_PAND
    &tri_pand_cmd,
#endif
#ifndef FLX_NO_POR
    &tri_por_cmd,
#endif
    NULL
};

bool tri_run(const char *cmd, char *src) {
    char *piece[ARGS_MAX];
    const tri_cmd_t *c = NULL;
    tri_job_t job;
    clock_t start;
    int n, i;

    for(i = 0; cmd != NULL && cmds[i] != NULL; i++)
        if(strcmp(cmd, cmds[i]->name) == 0)
            c = cmds[i];
    if(c == NULL)
        return false;

    n = args_split(src, piece, ARGS_MAX);
    if(n < c->least || n > c->most) {
        push_ans(NULL, c->usage, 0);
        return true;
    }

    start = clock();
    memset(&job, 0, sizeof job);
    job.piece = piece;
    job.n = n;
    c->run(&job);

    if(pcas_cancelled) {
        job.message = pcas_oom ? "no memory" : "break";
        ans_free(job.out);
        job.out = NULL;
    } else if(job.message == NULL && job.out == NULL)
        job.out = value_ans(job.e);
    push_ans(job.out, job.message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));

    ast_Cleanup(job.e);
    for(i = 0; i < 2; i++)
        ast_Cleanup(job.a[i]);
    return true;
}
