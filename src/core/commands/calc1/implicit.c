#ifndef FLX_NO_IMPLICIT

#include "core/commands/calc1/calc1_cmds.h"
#include "core/commands/calc1.h"

#include "core/core.h"
#include "core/values.h"
#include "core/args.h"
#include "core/commands/ineq.h"
#include "core/work.h"
#include "engine/cas/steps.h"

#include <math.h>
#include <string.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"

/* implicit(x^2+y^2=25, y, x): left - right in *f, y and x in dep and ind (defaults when missing), their letters go in label. what's wrong with it, or NULL */
static const char *read_implicit(char **piece, int n, pcas_ast_t **f, Symbol *dep, Symbol *ind, char *label) {
    pcas_ast_t *l, *r = NULL;
    pcas_error_t err = E_SUCCESS;
    char *eq = strchr(piece[0], '=');

    *dep = SYM_Y;
    *ind = SYM_X;
    if(eq == NULL || (n > 1 && !args_var(piece[1], dep, &label[1])) || (n > 2 && !args_var(piece[2], ind, &label[4])) || *dep == *ind)
        return calc1_implicit_cmd.usage;
    *eq = '\0';
    l = args_parse(piece[0], &err);
    if(l != NULL)
        r = args_parse(eq + 1, &err);
    if(l == NULL || r == NULL) {
        ast_Cleanup(l);
        return error_text[err];
    }
    *f = ast_MakeBinary(OP_ADD, l, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), r));
    return NULL;
}

/* implicit(x^2+y^2=25, y, x): dy/dx = -(dF/dx)/(dF/dy) of F = left - right */
static void implicit(char **piece, int n) {
    pcas_ast_t *f = NULL, *x, *y, *fx, *fy, *answer;
    Symbol dep, ind;
    char label[12] = "dy/dx =";
    const char *message = read_implicit(piece, n, &f, &dep, &ind, label);
    ans_t *out = NULL;

    if(message != NULL) {
        push_ans(NULL, message, 0);
        return;
    }
    x = ast_MakeSymbol((Symbol)ind);
    y = ast_MakeSymbol((Symbol)dep);
    fx = slope_of(f, x);
    fy = slope_of(f, y);
    if(fx == NULL || fy == NULL)
        message = pcas_oom ? "no memory" : "break";
    else if(is_ast_int(fy, 0))
        message = "no y: no dy/dx";
    else {
        answer = ast_MakeBinary(OP_DIV, ast_MakeBinary(OP_MULT, ast_MakeInt(-1), ast_Copy(fx)), ast_Copy(fy));
        simplify(answer, SIMP_ALL);
        if(pcas_cancelled) {
            message = pcas_oom ? "no memory" : "break";
        } else {
            out = labelled_ans(label, value_ans(answer));
        }
        ast_Cleanup(answer);
    }
    push_ans(out, message, 0);
    ast_Cleanup(f);
    ast_Cleanup(x);
    ast_Cleanup(y);
    ast_Cleanup(fx);
    ast_Cleanup(fy);
}

static const char *implicit_work(char **piece, int n, pcas_ast_t **a) {
    char label[12];
    Symbol dep, ind;
    const char *message = read_implicit(piece, n, &a[0], &dep, &ind, label);

    if(message == NULL) {
        a[1] = ast_MakeSymbol((Symbol)dep); /*the y, for the steps*/
        message = work_open_command(STEPS_IMPLICIT, a[0], a[1], 0, ind);
    }
    return message;
}

const calc1_cmd_t calc1_implicit_cmd = { "implicit", "implicit(eq [,y [,x]])", 1, 3, 1, STEPS_IMPLICIT, NULL, implicit, implicit_work, NULL };

#endif
