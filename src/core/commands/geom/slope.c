#ifndef FLX_NO_SLOPE

#include "core/commands/geom/geom_cmds.h"
#include "core/commands/geom.h"

#include "core/values.h"

#include "engine/cas/cas.h"

static void slope_calc(geom_job_t *j) {
    /* the bottom on its own first, so a vertical line is a message and not a
       *dih*vision by zero somewhere in simplify */
    j->f = minus(ast_Copy(j->a[2]), ast_Copy(j->a[0]));
    if(j->f == NULL)
        return; /* out of memory, said in the driver */
    simplify(j->f, SIMP_ALL);
    if(is_ast_int(j->f, 0)) {
        j->message = "slope: vertical";
        return;
    }
    j->e = ast_MakeBinary(OP_DIV, minus(ast_Copy(j->a[3]), ast_Copy(j->a[1])), j->f);
    j->f = NULL;
    simplify(j->e, SIMP_ALL);
}

static ans_t *slope_answer(geom_job_t *j) {
    return value_ans(j->e);
}

const geom_cmd_t geom_slope_cmd = { "slope", "slope((x1,y1),(x2,y2))", 4, slope_calc, slope_answer };

#endif
