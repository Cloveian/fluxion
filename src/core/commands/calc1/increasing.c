#ifndef FLX_NO_INCREASING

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

/* what ineq_ans says when no x does it */
static bool never(const ans_t *a) {
    return a->kind == ANS_TEXT && a->text != NULL && strcmp(a->text, "false") == 0;
}

/* f' >= 0 (or <= 0 for CH_LE) holds for every x */
static bool flat_at_most(pcas_ast_t *d, Symbol var, char shown, char rel) {
    const char *why = NULL;
    ans_t *a = ineq_ans(d, var, shown, rel, true, &why);
    bool all = a != NULL && a->kind == ANS_TEXT && a->text != NULL && strcmp(a->text, "true") == 0;

    ans_free(a);
    return all;
}

/* where f' is over 0 and where it's under, one line each, none for a side that never happens */
static ans_t *slopes(pcas_ast_t *f, Symbol var, char shown, const char **message) {
    pcas_ast_t *d = derive(f, var, 1);
    ans_t *col = NULL, *up, *down;
    const char *why = NULL;

    if(d == NULL)
        return NULL;
    if(!has_symbol(d, var)) { /* a line, or a constant */
        *message = "slope: constant";
        ast_Cleanup(d);
        return NULL;
    }
    up = ineq_ans(d, var, shown, '>', true, &why);
    down = up != NULL ? ineq_ans(d, var, shown, '<', true, &why) : NULL;
    if(up != NULL && down != NULL) {
        col = ans_col(0);
        if(never(down) && !never(up) && flat_at_most(d, var, shown, CH_GE)) { /* x^3 has a slope of 0 at one x and still only goes up */
            ans_free(up);
            up = ans_text("all reals", 0);
        } else if(never(up) && !never(down) && flat_at_most(d, var, shown, CH_LE)) {
            ans_free(down);
            down = ans_text("all reals", 0);
        }
        if(never(up))
            ans_free(up);
        else
            ans_add(col, labelled_ans("increasing", up));
        if(never(down))
            ans_free(down);
        else
            ans_add(col, labelled_ans("decreasing", down));
        if(col->child == NULL) { /* both said no x at all */
            ans_free(col);
            col = NULL;
            *message = "direction: undecided";
        }
    } else {
        ans_free(up);
        ans_free(down);
        *message = why;
    }
    ast_Cleanup(d);
    return col;
}

static ans_t *increasing_calc(calc1_job_t *j) {
    return slopes(j->a[0], j->var, j->shown, j->message);
}

const calc1_cmd_t calc1_increasing_cmd = { "increasing", "increasing(f [,x])", 1, 2, 1, STEPS_INCREASING, increasing_calc, NULL, NULL, NULL };

#endif
