#include "core/commands/polyfn.h"
#include "core/commands/polyfn/polyfn_cmds.h"

#include "core/core.h"
#include "core/args.h"
#include "core/work.h"

#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"

/*
    fromroots(, inverse(, *dih*scriminant(, apart( and divide(, run by run.c like geom's. same deal: the line gets
    cut at the top level commas and each piece parsed on its own. roots( isn't
    here, it's just solve( with a *dih*ferent name so run.c sends it to run_solve
*/

/* a build leaves one out with -DFLX_NO_<NAME> */
static const polyfn_cmd_t *const cmds[] = {
#ifndef FLX_NO_FROMROOTS
    &polyfn_fromroots_cmd,
#endif
#ifndef FLX_NO_INVERSE
    &polyfn_inverse_cmd,
#endif
#ifndef FLX_NO_APART
    &polyfn_apart_cmd,
#endif
#ifndef FLX_NO_DIVIDE
    &polyfn_divide_cmd,
#endif
#ifndef FLX_NO_DISCRIMINANT
    &polyfn_discriminant_cmd,
#endif
#ifndef FLX_NO_PARABOLA
    &polyfn_parabola_cmd,
#endif
    NULL
};

/* the row for cmd, NULL if it isn't one of these */
static const polyfn_cmd_t *command_row(const char *cmd) {
    int i;

    for(i = 0; cmd != NULL && cmds[i] != NULL; i++)
        if(strcmp(cmd, cmds[i]->name) == 0)
            return cmds[i];
    return NULL;
}

/* the pieces of src into a and how many, parsed. what's wrong with them (a parse error or the usage) or NULL. a is cleaned up when there's something wrong */
static const char *read_pieces(const polyfn_cmd_t *c, char *src, pcas_ast_t **a, int *n) {
    pcas_error_t err = E_SUCCESS;
    int i;

    *n = args_read(src, a, ARGS_MAX, &err);
    if(*n < c->least || *n > c->most || (c->var_at >= 0 && *n == c->var_at + 1 && !polyfn_is_var(a[c->var_at]))) {
        const char *why = *n < 0 ? error_text[err] : c->usage;

        for(i = 0; i < *n; i++)
            ast_Cleanup(a[i]);
        *n = 0;
        return why;
    }
    return NULL;
}

bool polyfn_run(const char *cmd, char *src) {
    pcas_ast_t *a[ARGS_MAX] = { NULL };
    const char *message = NULL;
    const polyfn_cmd_t *c = command_row(cmd);
    polyfn_job_t job;
    ans_t *out = NULL;
    clock_t start;
    int n, i;

    if(c == NULL)
        return false;
    if(c->raw != NULL) {
        c->raw(src);
        return true;
    }
    message = read_pieces(c, src, a, &n);
    if(message != NULL) {
        push_ans(NULL, message, 0);
        return true;
    }

    start = clock();
    job.a = a;
    job.n = n;
    job.var = c->var_at >= 0 && n > c->var_at ? a[c->var_at]->op.symbol : SYM_X;
    job.message = &message;
    out = c->calc(&job);

    if(pcas_cancelled && out == NULL)
        message = pcas_oom ? "no memory" : "break";
    push_ans(out, message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));

    for(i = 0; i < n; i++)
        ast_Cleanup(a[i]);
    return true;
}

bool polyfn_has(const char *cmd) {
    return command_row(cmd) != NULL;
}

const char *polyfn_work(const char *cmd, char *src) {
    pcas_ast_t *a[ARGS_MAX] = { NULL };
    const polyfn_cmd_t *c = command_row(cmd);
    const char *why = "no steps";
    polyfn_job_t job;
    steps_t *st;
    int n, i;

    if(c == NULL || c->lines == NULL)
        return why;
    why = read_pieces(c, src, a, &n);
    if(why != NULL)
        return why;
    why = "no steps";
    job.a = a;
    job.n = n;
    job.var = c->var_at >= 0 && n > c->var_at ? a[c->var_at]->op.symbol : SYM_X;
    job.message = NULL;
    st = work_prepare();
    if(c->lines(st, &job) && st->n > 1) {
        steps_shown(st);
        why = work_open_prepared();
    } else {
        steps_free(st);
    }
    for(i = 0; i < n; i++)
        ast_Cleanup(a[i]);
    return why;
}
