#include "core/commands/geom.h"
#include "core/commands/geom/geom_cmds.h"

#include "core/core.h"
#include "core/values.h"
#include "core/args.h"

#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"

/*
    coordinate geometry, run by the app like asym( and system(. the line gets cut
    at the top level commas, each piece is parsed on its own and the answer is
    put togather from those. nothing here needs the engine to know any geometry,
    it's all + - * / and one sqrt
*/

/* a build leaves one out with -DFLX_NO_<NAME> */
static const geom_cmd_t *const cmds[] = {
#ifndef FLX_NO_SLOPE
    &geom_slope_cmd,
#endif
#ifndef FLX_NO_DIST
    &geom_dist_cmd,
#endif
#ifndef FLX_NO_MID
    &geom_mid_cmd,
#endif
#ifndef FLX_NO_PAR
    &geom_par_cmd,
#endif
#ifndef FLX_NO_PERP
    &geom_perp_cmd,
#endif
    NULL
};

bool geom_run(const char *cmd, char *src) {
    pcas_ast_t *a[ARGS_MAX] = { NULL };
    pcas_error_t err = E_SUCCESS;
    const geom_cmd_t *c = NULL;
    geom_job_t job;
    const char *message = NULL;
    ans_t *out = NULL;
    clock_t start;
    int n, i;

    for(i = 0; cmd != NULL && cmds[i] != NULL; i++)
        if(strcmp(cmd, cmds[i]->name) == 0)
            c = cmds[i];
    if(c == NULL)
        return false;

    n = args_read_forms(src, a, ARGS_MAX, -1, FORM_TUPLES, &message, &err); /* too many is 0, the wrong count for all of them */
    if(n != c->args) {
        for(i = 0; i < n; i++)
            ast_Cleanup(a[i]);
        push_ans(NULL, n < 0 ? (message != NULL ? message : error_text[err]) : c->usage, 0);
        return true;
    }

    /* x1 y1 x2 y2 for the point ones, m x1 y1 for the line ones */
    start = clock();
    job.a = a;
    job.e = job.f = NULL;
    job.message = NULL;
    c->calc(&job);

    if(pcas_cancelled)
        job.message = pcas_oom ? "no memory" : "break";
    else if(job.message == NULL)
        out = c->answer(&job);
    push_ans(out, job.message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));

    ast_Cleanup(job.e);
    ast_Cleanup(job.f);
    for(i = 0; i < n; i++)
        ast_Cleanup(a[i]);
    return true;
}
