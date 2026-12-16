#ifndef FLX_NO_DIST

#include "core/commands/geom/geom_cmds.h"
#include "core/commands/geom.h"

#include "core/values.h"

#include "engine/cas/cas.h"

static pcas_ast_t *squared(pcas_ast_t *e) {
    return ast_MakeBinary(OP_POW, e, ast_MakeInt(2));
}

static void dist_calc(geom_job_t *j) {
    j->e = ast_MakeBinary(OP_ROOT, ast_MakeInt(2),
                          ast_MakeBinary(OP_ADD, squared(minus(ast_Copy(j->a[2]), ast_Copy(j->a[0]))),
                                         squared(minus(ast_Copy(j->a[3]), ast_Copy(j->a[1])))));
    simplify(j->e, SIMP_ALL);
}

static ans_t *dist_answer(geom_job_t *j) {
    return value_ans(j->e);
}

const geom_cmd_t geom_dist_cmd = { "dist", "dist((x1,y1),(x2,y2))", 4, dist_calc, dist_answer };

#endif
