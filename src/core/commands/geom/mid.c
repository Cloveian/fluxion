#ifndef FLX_NO_MID

#include "core/commands/geom/geom_cmds.h"

#include "core/values.h"

#include "engine/cas/cas.h"

static pcas_ast_t *over_two(pcas_ast_t *e) {
    return ast_MakeBinary(OP_DIV, e, ast_MakeInt(2));
}

static void mid_calc(geom_job_t *j) {
    j->e = over_two(ast_MakeBinary(OP_ADD, ast_Copy(j->a[0]), ast_Copy(j->a[2])));
    j->f = over_two(ast_MakeBinary(OP_ADD, ast_Copy(j->a[1]), ast_Copy(j->a[3])));
    simplify(j->e, SIMP_ALL);
    simplify(j->f, SIMP_ALL);
}

static ans_t *mid_answer(geom_job_t *j) {
    return point_ans(j->e, j->f);
}

const geom_cmd_t geom_mid_cmd = { "mid", "mid((x1,y1),(x2,y2))", 4, mid_calc, mid_answer };

#endif
