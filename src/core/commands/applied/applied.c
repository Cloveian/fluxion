#include "core/commands/applied.h"
#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/args.h"

#include <string.h>
#include <time.h>

/* a first course's uses of the integral, *dih*rivative and limit, cut at the commas like calc1's */

enum { P_AVERAGE, P_AREA, P_MVT, P_CONTINUOUS, P_VOLUME, P_ABSOLUTE, P_INITIAL, P_RIEMANN, P_LINEAR, P_NEWTON, P_DEFINITION, P_DIFFERENTIAL, P_ARCLENGTH, P_SURFACE, P_TOINT, P_TOSUM, P_COUNT };

static const struct {
    const char *name, *usage;
    int least, most;
} cmds[P_COUNT] = {
    { "average", "average(f, a<=x<=b)", 3, 4 },
    { "area", "area(f, g [,a<=x<=b])", 2, 5 },
    { "mvt", "mvt(f, a<=x<=b)", 3, 4 },
    { "continuous", "continuous(f, x=a)", 2, 3 },
    { "volume", "volume(f, g, a<=x<=b, y=c|x=c)", 5, 6 },
    { "absolute", "absolute(f, a<=x<=b)", 3, 4 },
    { "initial", "initial(g, f(a)=A [,f(b)=B])", 4, 7 },
    { "riemann", "riemann(f, a<=x<=b, n [,side])", 5, 6 },
    { "linear", "linear(f, x=a, x0)", 3, 4 },
    { "newton", "newton(f, x=x1, n)", 3, 4 },
    { "definition", "definition(f [,x=a])", 1, 3 },
    { "delta", "delta(f, x=a, dx)", 3, 4 }, /* "differential" is a letter too long for the editor's function node */
    { "arclength", "arclength(f, a<=x<=b)", 3, 4 },
    { "surface", "surface(f, a<=x<=b)", 3, 4 },
    { "toint", "toint(f, a<=x<=b)", 3, 4 },
    { "tosum", "tosum(f, a<=x<=b)", 3, 4 },
};

/* cmds row for cmd, -1 if it isn't one of these */
static int command_index(const char *cmd) {
    int c;

    for(c = 0; cmd != NULL && c < P_COUNT; c++)
        if(strcmp(cmd, cmds[c].name) == 0)
            return c;
    return -1;
}

bool applied_run(const char *cmd, char *src) {
    pcas_ast_t *a[ARGS_MAX] = { NULL };
    pcas_error_t err = E_SUCCESS;
    char *piece[ARGS_MAX + 1];
    const char *message = NULL, *side;
    ans_t *out = NULL;
    clock_t start;
    Symbol var = SYM_X;
    char shown = 'x', axis = 'X';
    int c, n, parsed, i;
    bool has_var;

    c = command_index(cmd);
    if(c < 0)
        return false;

    n = args_split(src, piece, ARGS_MAX);
    if(c == P_DEFINITION && n == 1) {
        piece[1] = (char *)"X"; /* f' of x */
        n = 2;
    }
    if(n > 0 && c == P_INITIAL)
        n = applied_initial_forms(piece, n);
    if(n > 0)
        n = args_forms(piece, n, ARGS_MAX + 1, -1, c != P_VOLUME && c != P_INITIAL, &message);
    if(n < 0) {
        applied_put(NULL, message, 0);
        return true;
    }
    if(c == P_RIEMANN && n >= 5 && (side = applied_side_word(piece[4])) != NULL)
        piece[4] = (char *)side;
    if(c == P_RIEMANN && (n == 4 || (n == 5 && args_var(piece[4], &var, NULL)))) {
        /* no side is the middle */
        piece[n] = piece[4];
        piece[4] = (char *)"0";
        n++;
    }
    if(n < cmds[c].least || n > cmds[c].most) {
        applied_put(NULL, cmds[c].usage, 0);
        return true;
    }
    /* a letter on the end is the variable, when there's room for one. area has two forms, f g x and f g a b x */
    has_var = c == P_AREA ? n == 3 || n == 5 : c == P_INITIAL ? args_var(piece[n - 1], &var, &shown) : c == P_DEFINITION ? true : n == cmds[c].most;
    parsed = has_var ? n - 1 : n;
    if(has_var && !args_var(piece[n - 1], &var, &shown))
        message = cmds[c].usage;
    if(c == P_VOLUME && message == NULL) {
        /* axis typed y=3 or x=0, cut at the = */
        axis = piece[4][0];
        if((axis != 'X' && axis != 'Y') || piece[4][1] != '=' || (var != SYM_X && var != SYM_Y))
            message = cmds[c].usage;
        else
            piece[4] += 2;
    }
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
    for(i = c == P_AREA || c == P_VOLUME ? 2 : 1; i < parsed; i++)
        simplify(a[i], SIMP_ALL);
    if(has_var && !has_symbol(a[0], var) && !((c == P_AREA || c == P_VOLUME) && has_symbol(a[1], var)))        message = "f: no such letter";
    else if(c == P_AVERAGE)
        out = applied_average(a[0], a[1], a[2], var, &message);
    else if(c == P_AREA)
        out = applied_area(a[0], a[1], parsed > 3 ? a[2] : NULL, parsed > 3 ? a[3] : NULL, var, &message);
    else if(c == P_VOLUME)
        out = applied_volume(a[0], a[1], a[2], a[3], a[4], var, axis, &message);
    else if(c == P_ABSOLUTE)
        out = applied_absolute(a[0], a[1], a[2], var, &message);
    else if(c == P_RIEMANN)
        out = applied_riemann(a[0], a[1], a[2], a[3], a[4], var, &message);
    else if(c == P_LINEAR)
        out = applied_linear(a[0], a[1], a[2], var, &message);
    else if(c == P_NEWTON)
        out = applied_newton(a[0], a[1], a[2], var, &message);
    else if(c == P_DEFINITION)
        out = applied_definition(a[0], parsed > 1 ? a[1] : NULL, var, &message);
    else if(c == P_DIFFERENTIAL)
        out = applied_differential(a[0], a[1], a[2], var, &message);
    else if(c == P_TOINT)
        out = applied_toint(a[0], a[1], a[2], var, &message);
    else if(c == P_TOSUM)
        out = applied_tosum(a[0], a[1], a[2], var, &message);
    else if(c == P_ARCLENGTH || c == P_SURFACE)
        out = applied_curve_length(a[0], a[1], a[2], var, c == P_SURFACE, &message);
    else if(c == P_INITIAL) {
        double order;

        /* f' takes a, A. f'' takes a, A, B or a, A, b, B */
        if(!approx_double(a[1], &order) || !((order == 1 && parsed == 4) || (order == 2 && (parsed == 5 || parsed == 6))))
            message = cmds[c].usage;
        else
            out = applied_initial(a[0], (int)order, a + 2, parsed - 2, var, &message);
    } else if(c == P_MVT)
        out = applied_mean_value(a[0], a[1], a[2], var, &message);
    else
        out = applied_continuity(a[0], a[1], var, &message);

    if(pcas_cancelled && out == NULL)
        message = pcas_oom ? "no memory" : "break";
    applied_put(out, message, (unsigned long)((clock() - start) * 1000 / CLOCKS_PER_SEC));
    for(i = 0; i < ARGS_MAX; i++)
        ast_Cleanup(a[i]);
    return true;
}

bool applied_has(const char *cmd) {
    return command_index(cmd) >= 0;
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
