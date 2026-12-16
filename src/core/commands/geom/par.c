#if !defined(FLX_NO_PAR) || !defined(FLX_NO_PERP)

#include "core/commands/geom/geom_cmds.h"
#include "core/commands/geom.h"

#include "core/values.h"

#include "engine/cas/cas.h"

/* par( and perp( are the same line through the point, perp( with the slope flipped */
static void line_calc(geom_job_t *j, bool perp) {
    pcas_ast_t *m = ast_Copy(j->a[0]);

    if(m == NULL)
        return; /* out of memory, said in the driver */
    simplify(m, SIMP_ALL);
    if(perp) {
        /* flat line, so the perpendicular one is straight up and down */
        if(is_ast_int(m, 0)) {
            ast_Cleanup(m);
            j->f = ast_Copy(j->a[1]);
            simplify(j->f, SIMP_ALL);
            return;
        }
        m = ast_MakeBinary(OP_DIV, ast_MakeInt(-1), m);
        simplify(m, SIMP_ALL);
    }
    /* y = m x + b with b = y1 - m x1 */
    j->e = ast_MakeBinary(OP_ADD, ast_MakeBinary(OP_MULT, ast_Copy(m), ast_MakeSymbol(SYM_X)),
                          minus(ast_Copy(j->a[2]), ast_MakeBinary(OP_MULT, m, ast_Copy(j->a[1]))));
    simplify(j->e, SIMP_ALL);
}

static ans_t *line_answer(geom_job_t *j) {
    if(j->e == NULL)
        return solutions_ans('x', &j->f, 1);
    return solutions_ans('y', &j->e, 1);
}

#ifndef FLX_NO_PAR
static void par_calc(geom_job_t *j) {
    line_calc(j, false);
}

const geom_cmd_t geom_par_cmd = { "par", "par(m, (x1,y1))", 3, par_calc, line_answer };
#endif

#ifndef FLX_NO_PERP
static void perp_calc(geom_job_t *j) {
    line_calc(j, true);
}

const geom_cmd_t geom_perp_cmd = { "perp", "perp(m, (x1,y1))", 3, perp_calc, line_answer };
#endif

#endif
