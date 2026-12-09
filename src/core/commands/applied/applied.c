#include "core/commands/applied.h"
#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/args.h"

#include <string.h>
#include <time.h>

/* a first course's uses of the integral, *dih*rivative and limit, cut at the commas like calc1's */

/* a build leaves one out with -DFLX_NO_<NAME> */
static const applied_cmd_t *const cmds[] = {
#ifndef FLX_NO_AVERAGE
    &applied_average_cmd,
#endif
#ifndef FLX_NO_AREA
    &applied_area_cmd,
#endif
#ifndef FLX_NO_MVT
    &applied_mvt_cmd,
#endif
#ifndef FLX_NO_CONTINUOUS
    &applied_continuous_cmd,
#endif
#ifndef FLX_NO_VOLUME
    &applied_volume_cmd,
#endif
#ifndef FLX_NO_ABSOLUTE
    &applied_absolute_cmd,
#endif
#ifndef FLX_NO_INITIAL
    &applied_initial_cmd,
#endif
#ifndef FLX_NO_RIEMANN
    &applied_riemann_cmd,
#endif
#ifndef FLX_NO_LINEAR
    &applied_linear_cmd,
#endif
#ifndef FLX_NO_NEWTON
    &applied_newton_cmd,
#endif
#ifndef FLX_NO_DEFINITION
    &applied_definition_cmd,
#endif
#ifndef FLX_NO_DELTA
    &applied_delta_cmd,
#endif
#ifndef FLX_NO_ARCLENGTH
    &applied_arclength_cmd,
#endif
#ifndef FLX_NO_SURFACE
    &applied_surface_cmd,
#endif
#ifndef FLX_NO_TOINT
    &applied_toint_cmd,
#endif
#ifndef FLX_NO_TOSUM
    &applied_tosum_cmd,
#endif
};

/* the row for cmd, NULL if it isn't one of these */
static const applied_cmd_t *command_row(const char *cmd) {
    unsigned i;

    for(i = 0; cmd != NULL && i < sizeof cmds / sizeof cmds[0]; i++)
        if(strcmp(cmd, cmds[i]->name) == 0)
            return cmds[i];
    return NULL;
}

bool applied_run(const char *cmd, char *src) {
    pcas_ast_t *a[ARGS_MAX] = { NULL };
    pcas_error_t err = E_SUCCESS;
    char *piece[ARGS_MAX + 1];
    const char *message = NULL;
    const applied_cmd_t *c = command_row(cmd);
    applied_job_t job;
    ans_t *out = NULL;
    clock_t start;
    Symbol var = SYM_X;
    char shown = 'x', axis = 'X';
    int n, parsed, i;
    bool has_var;

    if(c == NULL)
        return false;

    n = args_split(src, piece, ARGS_MAX);
    if(n > 0 && c->before != NULL)
        n = c->before(piece, n);
    if(n > 0)
        n = args_forms(piece, n, ARGS_MAX + 1, -1, c->points, &message);
    if(n < 0) {
        applied_put(NULL, message, 0);
        return true;
    }
    if(c->after != NULL)
        n = c->after(piece, n, &var);
    if(n < c->least || n > c->most) {
        applied_put(NULL, c->usage, 0);
        return true;
    }
    /* a letter on the end is the variable, when there's room for one */
    has_var = c->letter == LETTER_AREA ? n == 3 || n == 5 : c->letter == LETTER_INITIAL ? args_var(piece[n - 1], &var, &shown) : c->letter == LETTER_ALWAYS ? true : n == c->most;
    parsed = has_var ? n - 1 : n;
    if(has_var && !args_var(piece[n - 1], &var, &shown))
        message = c->usage;
    if(c->axis != NULL && message == NULL)
        message = c->axis(piece, var, &axis);
    for(i = 0; i < parsed && message == NULL; i++)
        if((a[i] = args_parse(piece[i], &err)) == NULL)
            message = error_text[err];
    if(message != NULL) {
        applied_put(NULL, message, 0);
        for(i = 0; i < ARGS_MAX; i++)
            ast_Cleanup(a[i]);
        return true;
    }

    start = clock();
    /* the ends and the point, not f and g: the full simplify splits (x^2-1)/(x-1) into a sum whose limits don't come out */
    for(i = c->two_f ? 2 : 1; i < parsed; i++)
        simplify(a[i], SIMP_ALL);
    if(has_var && !has_symbol(a[0], var) && !(c->two_f && has_symbol(a[1], var))) {
        message = "f: no such letter";
    } else {
        job.a = a;
        job.parsed = parsed;
        job.var = var;
        job.axis = axis;
        job.message = &message;
        out = c->calc(&job);
    }

    if(pcas_cancelled && out == NULL)
        message = pcas_oom ? "no memory" : "break";
    applied_put(out, message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
    for(i = 0; i < ARGS_MAX; i++)
        ast_Cleanup(a[i]);
    return true;
}

bool applied_has(const char *cmd) {
    return command_row(cmd) != NULL;
}

const char *applied_work(const char *cmd, char *src) {
    const char *why = "no steps";

    applied_rec = work_prepare();
    applied_rec_base = 0;
    applied_rec_flat = false;
    applied_rec_message = NULL;
    if(applied_run(cmd, src) && applied_rec->n > 1) {
        steps_shown(applied_rec);
        why = work_open_prepared();
    } else if(applied_rec_message != NULL) {
        why = applied_rec_message;
    }
    if(why != NULL)
        steps_free(applied_rec);
    applied_rec = NULL;
    return why;
}
