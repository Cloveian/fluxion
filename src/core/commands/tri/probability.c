#if !defined(FLX_NO_PAND) || !defined(FLX_NO_POR)

#include "core/commands/tri/tri_cmds.h"

#include "core/core.h"
#include "core/values.h"
#include "core/args.h"
#include "core/numval.h"

#include "engine/ast.h"
#include "engine/cas/cas.h"

/* pand( and por( share this, or is the one with the overlap taken off */
static void probability_run(tri_job_t *j, bool or) {
    pcas_error_t err = E_SUCCESS;
    int i;

    for(i = 0; i < 2 && j->message == NULL; i++) {
        if((j->a[i] = args_parse(j->piece[i], &err)) == NULL)
            j->message = error_text[err];
        else {
            pcas_ast_t *v;
            float x;

            simplify(j->a[i], SIMP_ALL);
            /* letters are fine, 3/2 isn't a probability of anything */
            v = ast_Copy(j->a[i]);
            approx(v);
            if(num_float(v, &x) && (x < -EPS || x > 1 + EPS))
                j->message = "p: 0 to 1";
            ast_Cleanup(v);
        }
    }
    if(j->message == NULL) {
        /* independent, so P(A and B) = pa pb, and P(A or B) takes the overlap off once */
        j->e = ast_MakeBinary(OP_MULT, ast_Copy(j->a[0]), ast_Copy(j->a[1]));
        if(or)
            j->e = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_ADD, ast_Copy(j->a[0]), ast_Copy(j->a[1])),
                                  ast_MakeBinary(OP_MULT, ast_MakeInt(-1), j->e));
        simplify(j->e, SIMP_ALL);
    }
}

#ifndef FLX_NO_PAND
static void pand_run(tri_job_t *j) {
    probability_run(j, false);
}

const tri_cmd_t tri_pand_cmd = { "pand", "pand(pa, pb)", 2, 2, pand_run };
#endif

#ifndef FLX_NO_POR
static void por_run(tri_job_t *j) {
    probability_run(j, true);
}

const tri_cmd_t tri_por_cmd = { "por", "por(pa, pb)", 2, 2, por_run };
#endif

#endif
