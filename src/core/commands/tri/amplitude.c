#ifndef FLX_NO_AMPLITUDE

#include "core/commands/tri/tri_cmds.h"

#include "core/core.h"
#include "core/values.h"
#include "core/args.h"
#include "core/numval.h"
#include "core/settings.h"

#include <math.h>
#include <string.h>
#include <time.h>

#include "engine/ast.h"
#include "engine/cas/cas.h"
#include "editor/editor.h"

/* t as coef * sin(u) or coef * cos(u), coef free of var, u not. a copy of coef
   in *coef, the sin or cos itself (not copied) in *wave */
static bool wave_term(pcas_ast_t *t, Symbol var, pcas_ast_t **coef, pcas_ast_t **wave) {
    pcas_ast_t *k, *found = NULL;

    if(isoptype(t, OP_SIN) || isoptype(t, OP_COS)) {
        if(!has_symbol(t, var))
            return false;
        *coef = ast_MakeInt(1);
        *wave = t;
        return true;
    }
    if(isoptype(t, OP_DIV)) {
        pcas_ast_t *bottom = ast_ChildGet(t, 1);

        if(has_symbol(bottom, var) || !wave_term(ast_ChildGet(t, 0), var, coef, wave))
            return false;
        *coef = ast_MakeBinary(OP_DIV, *coef, ast_Copy(bottom));
        return true;
    }
    if(!isoptype(t, OP_MULT))
        return false;

    /* one factor with the variable in it, and that one's the sin or cos */
    for(k = ast_ChildGet(t, 0); k != NULL; k = k->next) {
        if(!has_symbol(k, var))
            continue;
        if(found != NULL || !(isoptype(k, OP_SIN) || isoptype(k, OP_COS)))
            return false;
        found = k;
    }
    if(found == NULL)
        return false;
    *coef = ast_MakeOperator(OP_MULT);
    for(k = ast_ChildGet(t, 0); k != NULL; k = k->next)
        if(k != found)
            ast_ChildAppend(*coef, ast_Copy(k));
    *wave = found;
    return true;
}

/* NULL when it's not one of the shapes. A sin(Bx + C) + D (or cos) is |A|, and
   a sin(u) + b cos(u) is the sqrt(a^2 + b^2) one, the same wave shifted. the
   sins and the coss get added up first, simplify splits (1 - sqrt(2))cos(x) in two */
static pcas_ast_t *amplitude(pcas_ast_t *f, Symbol var) {
    pcas_ast_t *coef[2] = { NULL, NULL }, *inside = NULL, *k, *c, *w, *e = NULL;
    int i;
    bool sum = isoptype(f, OP_ADD);

    for(k = sum ? ast_ChildGet(f, 0) : f; k != NULL; k = sum ? k->next : NULL) {
        if(!has_symbol(k, var))
            continue;
        if(!wave_term(k, var, &c, &w))
            goto done;
        if(inside != NULL && !ast_Compare(inside, ast_ChildGet(w, 0))) {
            ast_Cleanup(c);
            goto done;
        }
        inside = ast_ChildGet(w, 0);
        i = isoptype(w, OP_COS);
        if(coef[i] == NULL)
            coef[i] = ast_MakeOperator(OP_ADD);
        ast_ChildAppend(coef[i], c);
    }
    if(inside == NULL)
        goto done;

    for(i = 0; i < 2; i++)
        if(coef[i] != NULL)
            simplify(coef[i], SIMP_ALL);

    if(coef[0] == NULL || coef[1] == NULL || is_ast_int(coef[0], 0) || is_ast_int(coef[1], 0)) {
        pcas_ast_t *v;
        float x;

        /* just the one. the engine leaves |1/2| as it is and makes |-k| into k,
           so a plain number gets its sign looked at here and only letters keep
           the bars, with the minus taken off first */
        i = coef[0] == NULL || (coef[1] != NULL && is_ast_int(coef[0], 0));
        v = ast_Copy(coef[i]);
        approx(v);
        if(num_float(v, &x))
            e = x < 0 ? ast_MakeBinary(OP_MULT, ast_MakeInt(-1), coef[i]) : coef[i];
        else {
            absolute_val(coef[i]);
            e = ast_MakeUnary(OP_ABS, coef[i]);
        }
        ast_Cleanup(v);
        coef[i] = NULL;
    } else {
        e = ast_MakeBinary(OP_ROOT, ast_MakeInt(2),
                           ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_POW, coef[0], ast_MakeInt(2)),
                                          ast_MakeBinary(OP_POW, coef[1], ast_MakeInt(2))));
        coef[0] = coef[1] = NULL;
    }
    simplify(e, SIMP_ALL);

done:
    for(i = 0; i < 2; i++)
        ast_Cleanup(coef[i]);
    return e;
}

static void amplitude_run(tri_job_t *j) {
    pcas_error_t err = E_SUCCESS;
    Symbol var = SYM_X;

    if(j->n == 2 && !args_var(j->piece[1], &var, NULL))
        j->message = tri_amplitude_cmd.usage;
    else if((j->a[0] = args_parse(j->piece[0], &err)) == NULL)
        j->message = error_text[err];
    else {
        /* no trig identities, they'd turn sin(2x) into 2sin(x)cos(x) and
           that's not a shape this knows */
        simplify(j->a[0], SIMP_ALL & ~SIMP_ID_TRIG);
        j->e = amplitude(j->a[0], var);
        if(j->e == NULL && !pcas_cancelled)
            j->message = "no amplitude";
    }
}

const tri_cmd_t tri_amplitude_cmd = { "amplitude", "amplitude(f [,x])", 1, 2, amplitude_run };

#endif
