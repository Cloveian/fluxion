#include "core/commands/calc1.h"
#include "core/commands/calc1/calc1_cmds.h"

#include "core/core.h"
#include "core/args.h"
#include "core/work.h"
#include "engine/cas/steps.h"

#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"

#define ARGS_MAX 4

/* a build leaves one out with -DFLX_NO_<NAME> */
static const calc1_cmd_t *const cmds[] = {
#ifndef FLX_NO_TANGENT
    &calc1_tangent_cmd,
#endif
#ifndef FLX_NO_CRITICAL
    &calc1_critical_cmd,
#endif
#ifndef FLX_NO_EXTREMA
    &calc1_extrema_cmd,
#endif
#ifndef FLX_NO_INFLECT
    &calc1_inflect_cmd,
#endif
#ifndef FLX_NO_IMPLICIT
    &calc1_implicit_cmd,
#endif
#ifndef FLX_NO_INCREASING
    &calc1_increasing_cmd,
#endif
#ifndef FLX_NO_TAYLOR
    &calc1_taylor_cmd,
#endif
#ifndef FLX_NO_NORMAL
    &calc1_normal_cmd,
#endif
#ifndef FLX_NO_SUBST
    &calc1_subst_cmd,
#endif
    NULL
};

/* the row for cmd, NULL if it isn't one of these */
static const calc1_cmd_t *command_row(const char *cmd) {
    int i;

    for(i = 0; cmd != NULL && cmds[i] != NULL; i++)
        if(strcmp(cmd, cmds[i]->name) == 0)
            return cmds[i];
    return NULL;
}

/* the pieces of a command (not implicit): the function in a[0], the point in a[1] for a tangent or taylor, the order in a[2] for taylor, the variable from a letter at the end, x if there isn't one. what's wrong with them, or NULL. a[] is the caller's to free either way */
static const char *read_command(const calc1_cmd_t *c, char **piece, int n, pcas_ast_t **a, Symbol *var, char *shown) {
    pcas_error_t err = E_SUCCESS;
    int i;

    *var = SYM_X;
    *shown = 'x';
    if(n == c->most && !args_var(piece[n - 1], var, shown))
        return c->usage;
    for(i = 0; i < c->parsed; i++)
        if((a[i] = args_parse(piece[i], &err)) == NULL)
            return error_text[err];
    return NULL;
}

bool calc1_run(const char *cmd, char *src) {
    pcas_ast_t *a[ARGS_MAX] = { NULL };
    char *piece[ARGS_MAX + 1];
    const char *message = NULL;
    const calc1_cmd_t *c = command_row(cmd);
    calc1_job_t job;
    ans_t *out = NULL;
    clock_t start;
    Symbol var = SYM_X;
    char shown = 'x';
    int n, i;

    if(c == NULL)
        return false;

    n = args_split(src, piece, ARGS_MAX);
    if(n > 0 && c->raw == NULL)
        n = args_forms(piece, n, ARGS_MAX + 1, -1, true, &message);
    if(n < 0) {
        push_ans(NULL, message, 0);
        return true;
    }
    if(n < c->least || n > c->most) {
        push_ans(NULL, c->usage, 0);
        return true;
    }
    if(c->raw != NULL) {
        c->raw(piece, n);
        return true;
    }
    message = read_command(c, piece, n, a, &var, &shown);
    if(message != NULL) {
        push_ans(NULL, message, 0);
        for(i = 0; i < ARGS_MAX; i++)
            ast_Cleanup(a[i]);
        return true;
    }

    start = clock();
    for(i = 0; i < c->parsed; i++)
        simplify(a[i], SIMP_ALL);
    job.a = a;
    job.var = var;
    job.shown = shown;
    job.message = &message;
    out = c->calc(&job);

    if(pcas_cancelled && out == NULL)
        message = pcas_oom ? "no memory" : "break";
    push_ans(out, message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
    for(i = 0; i < ARGS_MAX; i++)
        ast_Cleanup(a[i]);
    return true;
}

bool calc1_has(const char *cmd) {
    return command_row(cmd) != NULL;
}

const char *calc1_work(const char *cmd, char *src) {
    pcas_ast_t *a[ARGS_MAX] = { NULL };
    char *piece[ARGS_MAX + 1], shown;
    const char *message = NULL;
    const calc1_cmd_t *c = command_row(cmd);
    Symbol var;
    int n, i, order = 0;

    if(c == NULL)
        return "no steps";
    n = args_split(src, piece, ARGS_MAX);
    if(n > 0 && c->raw == NULL)
        n = args_forms(piece, n, ARGS_MAX + 1, -1, true, &message);
    if(n < 0)
        return message;
    if(n < c->least || n > c->most)
        return c->usage;
    if(c->raw != NULL) {
        message = c->raw_work(piece, n, a);
        for(i = 0; i < ARGS_MAX; i++)
            ast_Cleanup(a[i]);
        return message;
    }
    message = read_command(c, piece, n, a, &var, &shown);
    if(message == NULL && c->order != NULL)
        message = c->order(a, &order);
    if(message == NULL)
        message = work_open_command(c->steps, a[0], a[1], order, var);
    for(i = 0; i < ARGS_MAX; i++) /*the page copies what it keeps*/
        ast_Cleanup(a[i]);
    return message;
}
