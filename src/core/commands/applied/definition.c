#ifndef FLX_NO_DEFINITION

#include "core/commands/applied/applied_cmds.h"
#include "core/commands/applied/shared.h"

#include "core/values.h"
#include "core/commands/geom.h"

/* definition( and its steps */

/* steps page: f(x+h), the *dih*ference, then the limit of that over h and its working */
static void definition_note(steps_t *st, pcas_ast_t *shifted, pcas_ast_t *setup, pcas_ast_t *lim) {
    step_t *l;

    if(st->n > 0 || (l = steps_expr(st, ast_Copy(shifted))) == NULL)
        return;
    steps_rule(l, "- f(x)");
    if((l = steps_expr(st, ast_Copy(setup))) == NULL)
        return;
    steps_rule(l, "/h, h -> 0");
    if(steps_expr(st, ast_Copy(lim)) == NULL || !steps_calc(lim, &scratch) || !steps_append(st, &scratch))
        steps_cut(st, 0);
}

/* f' from the limit of (f(x+h) - f(x))/h, set up above the answer. a is NULL for f'(x), a number for f'(a) */
/* limit(num / h, h, 0), takes num */
static pcas_ast_t *limit_over_h(pcas_ast_t *num, Symbol h) {
    pcas_ast_t *lim = ast_MakeOperator(OP_LIMIT);

    ast_ChildAppend(lim, ast_MakeBinary(OP_DIV, num, ast_MakeSymbol((Symbol)h)));
    ast_ChildAppend(lim, ast_MakeSymbol((Symbol)h));
    ast_ChildAppend(lim, ast_MakeInt(0));
    return lim;
}

static ans_t *applied_definition(pcas_ast_t *f, pcas_ast_t *a, Symbol var, const char **message) {
    static const Symbol spare[] = { SYM_H, SYM_K, SYM_J, SYM_M };
    static const char *const names[2][3] = { { "f(x+h) =", "f(x+h)-f(x) =", "f'(x) =" }, { "f(a+h) =", "f(a+h)-f(a) =", "f'(a) =" } };
    pcas_ast_t *at, *plus, *shifted, *level, *letter, *lim, *setup, *raw;
    const char *const *name = names[a != NULL];
    ans_t *col = NULL;
    Symbol h = 0;
    unsigned i;

    for(i = 0; i < sizeof spare / sizeof spare[0] && h == 0; i++)
        if(spare[i] != var && !has_symbol(f, spare[i]) && (a == NULL || !has_symbol(a, spare[i])))
            h = spare[i];
    if(h == 0) {
        *message = "f: uses h k j m";
        return NULL;
    }
    at = a != NULL ? ast_Copy(a) : ast_MakeSymbol((Symbol)var);
    plus = ast_MakeBinary(OP_ADD, ast_Copy(at), ast_MakeSymbol((Symbol)h));
    shifted = ast_Copy(f);
    level = ast_Copy(f);
    letter = ast_MakeSymbol((Symbol)var);
    if(at == NULL || plus == NULL || shifted == NULL || level == NULL || letter == NULL) {
        ast_Cleanup(at);
        ast_Cleanup(plus);
        ast_Cleanup(shifted);
        ast_Cleanup(level);
        ast_Cleanup(letter);
        *message = "no memory";
        return NULL;
    }
    substitute(shifted, letter, plus);
    substitute(level, letter, at);
    simplify(shifted, SIMP_ALL);
    setup = minus(ast_Copy(shifted), level); /* takes level */
    raw = ast_Copy(setup);
    simplify(setup, SIMP_ALL);
    lim = limit_over_h(ast_Copy(setup), h);
    if(applied_rec != NULL)
        definition_note(applied_rec, shifted, setup, lim);
    simplify(lim, SIMP_ALL);
    if(applied_has_op(lim, OP_LIMIT) && raw != NULL && !pcas_cancelled) { /* spread over h, the limit can't take the terms (4x^4+2x^3+x^2+4) */
        ast_Cleanup(lim);
        lim = limit_over_h(raw, h);
        raw = NULL; /* the limit has it */
        simplify(lim, SIMP_ALL);
    }
    ast_Cleanup(raw);
    if(applied_has_op(lim, OP_LIMIT)) {
        if(!pcas_cancelled)
            *message = "no limit";
    } else if(!pcas_cancelled) {
        col = ans_col(0);
        ans_add(col, labelled_ans(name[0], value_ans(shifted)));
        ans_add(col, labelled_ans(name[1], value_ans(setup)));
        ans_add(col, labelled_ans(name[2], value_ans(lim)));
    }
    ast_Cleanup(shifted);
    ast_Cleanup(at);
    ast_Cleanup(plus);
    ast_Cleanup(letter);
    ast_Cleanup(lim);
    ast_Cleanup(setup);
    return col;
}

static ans_t *definition_calc(applied_job_t *j) {
    return applied_definition(j->a[0], j->parsed > 1 ? j->a[1] : NULL, j->var, j->message);
}

static int add_x(char **piece, int n) {
    if(n == 1) {
        piece[1] = (char *)"X"; /* f' of x */
        n = 2;
    }
    return n;
}

const applied_cmd_t applied_definition_cmd = { "definition", "definition(f [,x=a])", 1, 3, LETTER_ALWAYS, false, true, add_x, NULL, NULL, definition_calc };

#endif
